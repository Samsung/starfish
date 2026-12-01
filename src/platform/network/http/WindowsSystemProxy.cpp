#ifdef STARFISH_WINDOWS

#include "WindowsSystemProxy.h"

#include <windows.h>
#include <winhttp.h>

#include <atomic>

namespace Starfish {

namespace {

    struct ProxyConfig : WINHTTP_CURRENT_USER_IE_PROXY_CONFIG {
        DWORD error;

        ProxyConfig()
            : WINHTTP_CURRENT_USER_IE_PROXY_CONFIG{}
            , error(WinHttpGetIEProxyConfigForCurrentUser(this)
                        ? ERROR_SUCCESS
                        : GetLastError())
        {
        }

        ~ProxyConfig()
        {
            GlobalFree(lpszAutoConfigUrl);
            GlobalFree(lpszProxy);
            GlobalFree(lpszProxyBypass);
        }
    };

    struct InternetHandle {
        HINTERNET handle = nullptr;
        ~InternetHandle()
        {
            if (handle) {
                WinHttpCloseHandle(handle);
            }
        }
    };

    struct ProxyLookup {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        std::atomic<DWORD> error{ ERROR_SUCCESS };

        ~ProxyLookup()
        {
            if (event) {
                CloseHandle(event);
            }
        }
    };

    void CALLBACK proxyLookupCallback(HINTERNET, DWORD_PTR context,
                                      DWORD status, void* info, DWORD)
    {
        auto& lookup = *reinterpret_cast<ProxyLookup*>(context);
        if (status == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
            lookup.error.store(
                static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError);
        }
        SetEvent(lookup.event);
    }

    std::wstring toWide(const std::string& text)
    {
        const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                              text.c_str(), -1, nullptr, 0);
        if (!count) {
            return {};
        }
        std::wstring wide(count, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1,
                            &wide[0], count);
        wide.pop_back();
        return wide;
    }

    std::string toUTF8(const wchar_t* wide)
    {
        const int count =
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1,
                                nullptr, 0, nullptr, nullptr);
        if (!count) {
            return {};
        }
        std::string text(count, '\0');
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, &text[0],
                            count, nullptr, nullptr);
        text.pop_back();
        return text;
    }

    bool proxyFromResult(const WINHTTP_PROXY_RESULT_ENTRY& entry,
                         std::string& proxy)
    {
        if (!entry.fProxy) {
            proxy.clear();
            return true;
        }
        const char* scheme;
        switch (entry.ProxyScheme) {
        case INTERNET_SCHEME_HTTP:
            scheme = "http://";
            break;
        case INTERNET_SCHEME_HTTPS:
            scheme = "https://";
            break;
        case INTERNET_SCHEME_SOCKS:
            scheme = "socks4://";
            break;
        default:
            return false;
        }
        if (!entry.pwszProxy) {
            return false;
        }
        std::string host = toUTF8(entry.pwszProxy);
        if (host.empty()) {
            return false;
        }
        if (host.find(':') != std::string::npos && host.front() != '[') {
            host = "[" + host + "]";
        }
        proxy = scheme + host;
        if (entry.ProxyPort) {
            proxy += ":" + std::to_string(entry.ProxyPort);
        }
        return true;
    }

} // namespace

bool resolveWindowsSystemProxy(const std::string& url, std::string& proxy)
{
    static const ProxyConfig config;
    if (config.error != ERROR_SUCCESS) {
        // A Windows account can have no user proxy settings.
        proxy.clear();
        return config.error == ERROR_FILE_NOT_FOUND;
    }
    WINHTTP_AUTOPROXY_OPTIONS options{};
    if (config.lpszAutoConfigUrl && *config.lpszAutoConfigUrl) {
        options.dwFlags |= WINHTTP_AUTOPROXY_CONFIG_URL;
        options.lpszAutoConfigUrl = config.lpszAutoConfigUrl;
    } else if (config.fAutoDetect) {
        options.dwFlags |= WINHTTP_AUTOPROXY_AUTO_DETECT;
        options.dwAutoDetectFlags =
            WINHTTP_AUTO_DETECT_TYPE_DHCP | WINHTTP_AUTO_DETECT_TYPE_DNS_A;
    }
    if (config.lpszProxy && *config.lpszProxy) {
        options.dwFlags |= WINHTTP_AUTOPROXY_ALLOW_STATIC;
    }
    if (!options.dwFlags) {
        proxy.clear();
        return true;
    }

    const std::wstring wideURL = toWide(url);
    static const InternetHandle session{ WinHttpOpen(
        L"Starfish", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC) };
    ProxyLookup lookup;
    InternetHandle resolver;
    if (wideURL.empty() || !session.handle || !lookup.event ||
        WinHttpCreateProxyResolver(session.handle, &resolver.handle) !=
            ERROR_SUCCESS ||
        WinHttpSetStatusCallback(resolver.handle, proxyLookupCallback,
                                 WINHTTP_CALLBACK_FLAG_GETPROXYFORURL_COMPLETE |
                                     WINHTTP_CALLBACK_FLAG_REQUEST_ERROR,
                                 0) == WINHTTP_INVALID_STATUS_CALLBACK) {
        return false;
    }

    // Let WinHTTP fetch the PAC without sending the user's credentials.
    DWORD error =
        WinHttpGetProxyForUrlEx(resolver.handle, wideURL.c_str(), &options,
                                reinterpret_cast<DWORD_PTR>(&lookup));
    if (error == ERROR_IO_PENDING) {
        WaitForSingleObject(lookup.event, INFINITE);
        error = lookup.error.load();
    }
    // Windows commonly enables discovery even on networks with no WPAD.
    // An explicitly configured PAC or proxy must still be honored.
    if (error == ERROR_WINHTTP_AUTODETECTION_FAILED &&
        options.dwFlags == WINHTTP_AUTOPROXY_AUTO_DETECT) {
        proxy.clear();
        return true;
    }
    if (error != ERROR_SUCCESS) {
        return false;
    }
    WINHTTP_PROXY_RESULT result{};
    if (WinHttpGetProxyResult(resolver.handle, &result) != ERROR_SUCCESS) {
        return false;
    }
    // Use the first route Windows selected. Retrying with another route could
    // resend an upload, so a failed connection stays a network error.
    const bool resolved =
        result.cEntries && proxyFromResult(result.pEntries[0], proxy);
    WinHttpFreeProxyResult(&result);
    return resolved;
}

} // namespace Starfish

#endif
