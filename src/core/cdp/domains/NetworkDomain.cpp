/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */

#if defined(STARFISH_ENABLE_CDP)

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/extra/MimeType.h"
#include "core/util/TextConverter.h"
#include "NetworkDomain.h"
#include "PageDomain.h"
#include "../CDPDispatcher.h"
#include "../CDPCommand.h"
#include "../CDPSession.h"
#include "../CDPServer.h"
#include "../TargetContext.h"
#include "core/page/WebView.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/modules/message_loop/Timer.h"
#include "core/dom/DOMException.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "platform/loader/ResourceURL.h"
#include "platform/loader/Resource.h"
#include "platform/loader/ResourceLoader.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/fetch/RequestData.h"
#include "platform/network/curl/NetworkSharedResourceManager.h"
#if defined(STARFISH_ENABLE_HTTPCACHE)
#include "platform/network/http/HTTPCache.h"
#endif
#include "../Base64.h"

#include "rapidjson/document.h"
#include "rapidjson/memorystream.h"

#include <curl/curl.h>
#include <ctime>
#include <vector>
#include <regex>
#include <algorithm>
#include <map>
#include <limits>

namespace Starfish {

std::string urlHost(const std::string& url)
{
    if (url.empty()) {
        return std::string();
    }
    ResourceURL* r = new ResourceURL(url.c_str(), url.size());
    String* h = r->hostname();
    return h ? h->toUTF8NonGCString() : std::string();
}

namespace {

    // One entry from curl's cookie jar, in the form CDP reports cookies.
    struct CookieEntry {
        std::string domain; // jar domain, may have leading '.'
        std::string path;
        bool secure = false;
        bool httpOnly = false;
        int64_t expires = 0; // epoch seconds, 0 == session cookie in the jar
        std::string name;
        std::string value;
        // Chrome-specific fields not in the Netscape jar format. Stored in a
        // side-channel (g_cookieExtra) so they survive the CDP round-trip
        // (setCookies → getCookies) even though the jar can't persist them.
        std::string priority = "Medium";    // VeryLow/Low/Medium/High/VeryHigh
        int sourcePort = 0;                 // 0 = unspecified
        std::string sourceScheme = "Unset"; // Unset/Secure/NonSecure
    };

    // Side-channel for cookie fields the Netscape jar can't store.
    // Key: domain + "\t" + path + "\t" + name (lowercased domain).
    struct CookieExtra {
        std::string priority = "Medium";
        int sourcePort = 0;
        std::string sourceScheme = "Unset";
    };
    static std::map<std::string, CookieExtra> g_cookieExtra;

    static std::string cookieExtraKey(const std::string& domain,
                                      const std::string& path,
                                      const std::string& name)
    {
        std::string d;
        d.reserve(domain.size());
        for (char c : domain) {
            d.push_back((char)std::tolower((unsigned char)c));
        }
        return d + "\t" + (path.empty() ? "/" : path) + "\t" + name;
    }

    // Split a tab-separated Netscape cookie line into its 7 fields.
    // Returns false if the line is not a cookie record (comment etc.).
    static bool parseNetscapeLine(const std::string& line, CookieEntry& out)
    {
        std::string s = line;
        bool httpOnly = false;
        const std::string httpOnlyPrefix = "#HttpOnly_";
        if (s.compare(0, httpOnlyPrefix.size(), httpOnlyPrefix) == 0) {
            httpOnly = true;
            s = s.substr(httpOnlyPrefix.size());
        } else if (!s.empty() && s[0] == '#') {
            return false; // comment line
        }

        std::vector<std::string> tok;
        size_t start = 0;
        for (size_t i = 0; i <= s.size(); ++i) {
            if (i == s.size() || s[i] == '\t') {
                tok.push_back(s.substr(start, i - start));
                start = i + 1;
            }
        }
        if (tok.size() != 7) {
            return false;
        }
        out.httpOnly = httpOnly;
        out.domain = tok[0];
        out.path = tok[2];
        out.secure = (tok[3] == "TRUE");
        out.expires = (int64_t)strtoll(tok[4].c_str(), nullptr, 10);
        out.name = tok[5];
        out.value = tok[6];
        return true;
    }

    // Read every cookie currently in the engine's master cookie store.
    static std::vector<CookieEntry> readAllCookies()
    {
        std::vector<CookieEntry> result;
        struct curl_slist* list =
            NetworkSharedResourceManager::getInstance()->allCookies();
        for (struct curl_slist* p = list; p; p = p->next) {
            if (!p->data) {
                continue;
            }
            CookieEntry e;
            if (parseNetscapeLine(p->data, e)) {
                result.push_back(e);
            }
        }
        if (list) {
            curl_slist_free_all(list);
        }
        return result;
    }

    // Write a single cookie record into the master cookie store.
    // Passing expires in the past removes a matching cookie.
    static void writeCookieLine(const CookieEntry& e)
    {
        std::string path = e.path.empty() ? "/" : e.path;
        // domain field with leading '.' marks "subdomains allowed" (flag TRUE).
        bool includeSub = (!e.domain.empty() && e.domain[0] == '.');
        std::string line;
        if (e.httpOnly) {
            line += "#HttpOnly_";
        }
        line += e.domain;
        line += "\t";
        line += includeSub ? "TRUE" : "FALSE";
        line += "\t";
        line += path;
        line += "\t";
        line += e.secure ? "TRUE" : "FALSE";
        line += "\t";
        line += std::to_string(e.expires);
        line += "\t";
        line += e.name;
        line += "\t";
        line += e.value;
        NetworkSharedResourceManager::getInstance()->addCookieLine(
            line.c_str());

        // Store Chrome-specific fields the jar can't hold, so getCookies can
        // return them (the CDP round-trip: setCookies → getCookies).
        std::string key = cookieExtraKey(e.domain, path, e.name);
        CookieExtra& extra = g_cookieExtra[key];
        extra.priority = e.priority;
        extra.sourcePort = e.sourcePort;
        extra.sourceScheme = e.sourceScheme;
    }

    static bool hasNumber(CDPCommand& cmd, const char* name)
    {
        return cmd.params() && cmd.params()->HasMember(name) &&
               (*cmd.params())[name].IsNumber();
    }

    static std::string currentUrl(WebView* wv)
    {
        if (wv) {
            BrowsingContext* bc = wv->mainBrowsingContext();
            if (bc && bc->document() && bc->document()->urlString()) {
                return bc->document()->urlString()->toUTF8NonGCString();
            }
        }
        return std::string();
    }

    static std::string urlPath(const std::string& url)
    {
        if (url.empty()) {
            return std::string();
        }
        ResourceURL* r = new ResourceURL(url.c_str(), url.size());
        String* p = r->pathname();
        return p ? p->toUTF8NonGCString() : std::string();
    }

    // Extract the explicit port from a URL (0 if none).
    static int urlPort(const std::string& url)
    {
        if (url.empty()) {
            return 0;
        }
        // scheme://host:port/path → find ':' after host
        size_t schemeEnd = url.find("://");
        if (schemeEnd == std::string::npos) {
            return 0;
        }
        size_t portStart = url.find(':', schemeEnd + 3);
        size_t pathStart = url.find('/', schemeEnd + 3);
        if (portStart == std::string::npos) {
            return 0;
        }
        if (pathStart != std::string::npos && portStart > pathStart) {
            return 0; // ':' is in the path, not the port
        }
        std::string portStr =
            url.substr(portStart + 1, pathStart == std::string::npos
                                          ? std::string::npos
                                          : pathStart - portStart - 1);
        return (int)strtol(portStr.c_str(), nullptr, 10);
    }

    // Is the URL's scheme https?
    static bool isHttpsUrl(const std::string& url)
    {
        return url.compare(0, 8, "https://") == 0;
    }

    // Default port for a URL scheme.
    static int defaultPort(bool isHttps)
    {
        return isHttps ? 443 : 80;
    }

    // Does the jar-stored cookie domain cover host? (RFC6265 domain-match.)
    static bool cookieDomainMatches(const std::string& cookieDomain,
                                    const std::string& host)
    {
        if (host.empty() || cookieDomain.empty()) {
            return false;
        }
        std::string cd = cookieDomain;
        if (!cd.empty() && cd[0] == '.') {
            cd = cd.substr(1);
        }
        if (cd == host) {
            return true;
        }
        // host ends with "." + cd
        if (host.size() > cd.size() + 1) {
            std::string suffix = host.substr(host.size() - cd.size());
            if (suffix == cd && host[host.size() - cd.size() - 1] == '.') {
                return true;
            }
        }
        return false;
    }

    static bool cookiePathMatches(const std::string& cookiePath,
                                  const std::string& reqPath)
    {
        std::string cp = cookiePath.empty() ? "/" : cookiePath;
        std::string rp = reqPath.empty() ? "/" : reqPath;
        if (rp.compare(0, cp.size(), cp) != 0) {
            return false;
        }
        if (rp.size() == cp.size()) {
            return true;
        }
        return cp.back() == '/' || rp[cp.size()] == '/';
    }

    static void addCookieObject(rapidjson::Value& arr,
                                rapidjson::Document::AllocatorType& alloc,
                                const CookieEntry& e)
    {
        rapidjson::Value c(rapidjson::kObjectType);
        addStringMember(c, "name", e.name, alloc);
        addStringMember(c, "value", e.value, alloc);
        addStringMember(c, "domain", e.domain, alloc);
        std::string path = e.path.empty() ? "/" : e.path;
        addStringMember(c, "path", path, alloc);
        bool session = (e.expires == 0);
        c.AddMember("expires", session ? -1.0 : (double)e.expires, alloc);
        c.AddMember("size", (int)(e.name.size() + e.value.size()), alloc);
        c.AddMember("httpOnly", e.httpOnly, alloc);
        c.AddMember("secure", e.secure, alloc);
        c.AddMember("session", session, alloc);
        // CDP makes sameSite optional. The jar does not retain that policy.

        // Chrome-specific fields: look up the side-channel extras stored when
        // the cookie was set via CDP. If not found (cookie came from a real
        // HTTP response, not CDP), defaults are used.
        std::string key = cookieExtraKey(e.domain, path, e.name);
        auto it = g_cookieExtra.find(key);
        if (it != g_cookieExtra.end()) {
            addStringMember(c, "priority", it->second.priority, alloc);
            // sourcePort=0 means "unspecified": report the default port for
            // the source scheme (443 for Secure, 80 for NonSecure).
            int port = it->second.sourcePort;
            if (port == 0) {
                port = (it->second.sourceScheme == "Secure") ? 443 : 80;
            }
            c.AddMember("sourcePort", port, alloc);
            addStringMember(c, "sourceScheme", it->second.sourceScheme, alloc);
        } else {
            c.AddMember("priority", "Medium", alloc);
            // The cookie came from a real HTTP response, so the jar is all
            // there is: it keeps the Secure flag but not the URL that set
            // the cookie. Report the default port of the scheme the flag
            // implies. A cookie set on a non-default port is therefore
            // reported with the default one.
            c.AddMember("sourcePort", e.secure ? 443 : 80, alloc);
            std::string ss = e.secure ? "Secure" : "NonSecure";
            addStringMember(c, "sourceScheme", ss, alloc);
        }
        arr.PushBack(c, alloc);
    }

    static std::string defaultCookiePath(std::string path)
    {
        const size_t slash = path.find_last_of('/');
        if (slash == std::string::npos || slash == 0) {
            return "/";
        }
        path.resize(slash);
        return path;
    }

    // Resolve the effective domain/path for a deleteCookies request.
    // Precedence: explicit domain/path, else derived from url, else current
    // page.
    static void resolveTarget(CDPCommand& cmd, WebView* wv, std::string& domain,
                              std::string& path)
    {
        std::string url = paramString(cmd, "url");
        std::string d = paramString(cmd, "domain");
        std::string p = paramString(cmd, "path");

        if (!d.empty()) {
            domain = d;
        } else if (!url.empty()) {
            domain = urlHost(url);
        } else {
            domain = urlHost(currentUrl(wv));
        }

        if (!p.empty()) {
            path = p;
        } else if (!url.empty()) {
            path = defaultCookiePath(urlPath(url));
        } else {
            path = "/";
        }
    }

    // Parse a single CDP cookie object (CookieParam form) into a CookieEntry.
    // domain/path precedence matches resolveTarget: explicit domain/path, else
    // derived from the cookie's url, else the supplied currentHost/currentPath.
    static CookieEntry cookieFromJson(const rapidjson::Value& cv,
                                      const std::string& currentHost,
                                      const std::string& currentPath)
    {
        CookieEntry e;
        if (cv.HasMember("name") && cv["name"].IsString()) {
            e.name = cv["name"].GetString();
        }
        if (cv.HasMember("value") && cv["value"].IsString()) {
            e.value = cv["value"].GetString();
        }
        std::string url, d, p;
        if (cv.HasMember("url") && cv["url"].IsString()) {
            url = cv["url"].GetString();
        }
        if (cv.HasMember("domain") && cv["domain"].IsString()) {
            d = cv["domain"].GetString();
        }
        if (cv.HasMember("path") && cv["path"].IsString()) {
            p = cv["path"].GetString();
        }
        if (!d.empty()) {
            e.domain = d;
        } else if (!url.empty()) {
            e.domain = urlHost(url);
        } else {
            e.domain = currentHost;
        }
        if (!p.empty()) {
            e.path = p;
        } else if (!url.empty()) {
            e.path = defaultCookiePath(urlPath(url));
        } else {
            e.path = currentPath.empty() ? "/" : currentPath;
        }
        if (cv.HasMember("secure") && cv["secure"].IsBool()) {
            e.secure = cv["secure"].GetBool();
        }
        if (cv.HasMember("httpOnly") && cv["httpOnly"].IsBool()) {
            e.httpOnly = cv["httpOnly"].GetBool();
        }
        if (cv.HasMember("expires") && cv["expires"].IsNumber()) {
            e.expires = (int64_t)cv["expires"].GetDouble();
        }
        // Chrome-specific cookie fields (not in the Netscape jar format).
        if (cv.HasMember("priority") && cv["priority"].IsString()) {
            std::string p = cv["priority"].GetString();
            if (p == "VeryLow" || p == "Low" || p == "Medium" || p == "High" ||
                p == "VeryHigh") {
                e.priority = p;
            } else {
                e.priority = "Medium"; // invalid → default
            }
        }
        if (cv.HasMember("sourcePort") && cv["sourcePort"].IsInt()) {
            e.sourcePort = cv["sourcePort"].GetInt();
        } else {
            // Unspecified: default to the scheme's default port, NOT the URL's
            // explicit port (Chromium behaviour: sourcePort=0 is stored, and
            // getCookies reports the default port for the source scheme).
            e.sourcePort = 0;
        }
        if (cv.HasMember("sourceScheme") && cv["sourceScheme"].IsString()) {
            std::string s = cv["sourceScheme"].GetString();
            if (s == "Unset" || s == "Secure" || s == "NonSecure") {
                e.sourceScheme = s;
            }
        } else {
            // Unspecified: derive from URL scheme, falling back to the secure
            // attribute.  https→Secure, http+secure→Secure, http→NonSecure.
            bool isHttps = !url.empty() && isHttpsUrl(url);
            if (isHttps) {
                e.sourceScheme = "Secure";
            } else if (e.secure) {
                e.sourceScheme = "Secure";
            } else {
                e.sourceScheme = "NonSecure";
            }
        }
        return e;
    }

    static const char* statusText(int status)
    {
        switch (status) {
        case 200:
            return "OK";
        case 201:
            return "Created";
        case 204:
            return "No Content";
        case 301:
            return "Moved Permanently";
        case 302:
            return "Found";
        case 304:
            return "Not Modified";
        case 400:
            return "Bad Request";
        case 401:
            return "Unauthorized";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 500:
            return "Internal Server Error";
        case 503:
            return "Service Unavailable";
        default:
            return "";
        }
    }

    // CDP resourceType from the engine's mime type (best effort). Subresource
    // requests in this engine carry no explicit "as" attribute through the
    // hook, so classify by mime. Document is handled by the caller.
    static const char* resourceTypeFromMime(const std::string& mime)
    {
        if (mime.compare(0, 6, "image/") == 0) {
            return "Image";
        }
        if (mime.find("javascript") != std::string::npos ||
            mime.find("ecmascript") != std::string::npos) {
            return "Script";
        }
        if (mime.compare(0, 5, "text/") == 0 &&
            mime.find("css") != std::string::npos) {
            return "Stylesheet";
        }
        if (mime.find("css") != std::string::npos) {
            return "Stylesheet";
        }
        if (mime.find("font") != std::string::npos) {
            return "Font";
        }
        return "Other";
    }

    // Chrome's setBlockedURLs patterns use '*' as a wildcard matching any run
    // of characters; every other character is literal. Greedy backtracking
    // match.
    static bool wildcardMatch(const std::string& pattern,
                              const std::string& text)
    {
        size_t p = 0, t = 0, star = std::string::npos, mark = 0;
        while (t < text.size()) {
            if (p < pattern.size() && pattern[p] == '*') {
                star = p++;
                mark = t;
            } else if (p < pattern.size() && (pattern[p] == text[t])) {
                ++p;
                ++t;
            } else if (star != std::string::npos) {
                p = star + 1;
                t = ++mark;
            } else {
                return false;
            }
        }
        while (p < pattern.size() && pattern[p] == '*') {
            ++p;
        }
        return p == pattern.size();
    }

    // This command supports the HTTP(S) URLPattern subset with literal
    // components and full wildcards. Reject the rest rather than interpreting
    // it as a glob over the serialized URL (which would widen some matches).
    static bool parseNetworkConditionPattern(const std::string& pattern,
                                             NetworkConditionRule& rule)
    {
        if (pattern.empty()) {
            return true;
        }
        size_t schemeEnd = pattern.find("://");
        if (schemeEnd == std::string::npos) {
            return false;
        }
        rule.scheme = pattern.substr(0, schemeEnd);
        if (rule.scheme != "http" && rule.scheme != "https" &&
            rule.scheme != "*") {
            return false;
        }

        size_t authorityStart = schemeEnd + 3;
        size_t pathStart = pattern.find('/', authorityStart);
        std::string authority =
            pattern.substr(authorityStart, pathStart - authorityStart);
        size_t colon = authority.find(':');
        rule.hostname = authority.substr(0, colon);
        if (rule.hostname.empty() ||
            (rule.hostname != "*" &&
             rule.hostname.find_first_not_of(
                 "abcdefghijklmnopqrstuvwxyz0123456789.-") !=
                 std::string::npos)) {
            return false;
        }
        if (colon != std::string::npos) {
            rule.port = authority.substr(colon + 1);
            if (rule.port != "*") {
                if (rule.port.empty() || rule.port.size() > 5 ||
                    rule.port.find_first_not_of("0123456789") !=
                        std::string::npos ||
                    std::stoi(rule.port) > 65535 ||
                    (rule.port.size() > 1 && rule.port.front() == '0')) {
                    return false;
                }
                if ((rule.scheme == "http" && rule.port == "80") ||
                    (rule.scheme == "https" && rule.port == "443")) {
                    rule.port.clear();
                }
            }
        }
        rule.pathname =
            pathStart == std::string::npos ? "*" : pattern.substr(pathStart);
        const auto& path = rule.pathname;
        return path.find_first_not_of(
                   "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                   "0123456789/_-.*~") == std::string::npos &&
               path.find("**") == std::string::npos &&
               path.find("/./") == std::string::npos &&
               path.find("/../") == std::string::npos &&
               (path.size() < 2 ||
                path.compare(path.size() - 2, 2, "/.") != 0) &&
               (path.size() < 3 ||
                path.compare(path.size() - 3, 3, "/..") != 0);
    }

    static bool isUTF8(const std::string& bytes)
    {
        rapidjson::MemoryStream stream(bytes.data(), bytes.size());
        while (stream.Tell() < bytes.size()) {
            unsigned codePoint;
            if (!rapidjson::UTF8<>::Decode(stream, &codePoint)) {
                return false;
            }
        }
        return true;
    }

    static bool utf8FitsLimit(String* text, size_t limit)
    {
        auto data = text->bufferAccessData();
        if (data.length > limit) {
            return false;
        }
        if (data.hasASCIIData()) {
            return true;
        }
        size_t bytes = 0;
        for (size_t i = 0; i < data.length; ++i) {
            char buffer[16];
            size_t length = utf32ToUtf8(data[i], buffer);
            if (length > limit - bytes) {
                return false;
            }
            bytes += length;
        }
        return true;
    }

    static std::string latin1ToUTF8(const std::string& bytes)
    {
        std::string text;
        text.reserve(2 * bytes.size());
        for (unsigned char byte : bytes) {
            if (byte < 0x80) {
                text.push_back(byte);
            } else {
                text.push_back(0xc0 | (byte >> 6));
                text.push_back(0x80 | (byte & 0x3f));
            }
        }
        return text;
    }

    static void evictDocumentRequestBody(CDPSession& session,
                                         CDPSession::DocumentRequestBody& body)
    {
        session.documentRequestBodyBytes -=
            body.bytes.size() + body.responseBytes;
        std::string().swap(body.bytes);
        body.responseBytes = 0;
    }

    static bool makeDocumentRequestRoom(CDPSession& session, size_t bytes)
    {
        if (bytes > session.documentRequestTotalLimit) {
            return false;
        }
        for (auto& entry : session.documentRequestBodies) {
            if (session.documentRequestBodyBytes <=
                session.documentRequestTotalLimit - bytes) {
                break;
            }
            evictDocumentRequestBody(session, entry.second);
        }
        return session.documentRequestBodyBytes <=
               session.documentRequestTotalLimit - bytes;
    }

    static void evictDocumentFetchBody(CDPSession& session,
                                       CDPSession::DocumentFetchBody& body)
    {
        session.documentFetchBodyBytes -= body.bytes().size();
        std::string().swap(body.localBytes);
        body.durableBytes.reset();
        body.evicted = true;
    }

    static void makeDocumentFetchRoom(CDPSession& session, size_t incoming)
    {
        while (session.documentFetchBodyBytes >
               session.documentFetchTotalLimit - incoming) {
            auto oldest = session.documentFetchBodies.end();
            for (auto it = session.documentFetchBodies.begin();
                 it != session.documentFetchBodies.end(); ++it) {
                if (!it->second.evicted && !it->second.bytes().empty() &&
                    (oldest == session.documentFetchBodies.end() ||
                     it->second.sequence < oldest->second.sequence)) {
                    oldest = it;
                }
            }
            if (oldest == session.documentFetchBodies.end()) {
                break;
            }
            evictDocumentFetchBody(session, oldest->second);
        }
    }

    static size_t documentRequestLimit(CDPCommand& cmd, const char* name,
                                       size_t hardLimit,
                                       bool zeroIsUnlimited = false)
    {
        auto* params = cmd.params();
        if (!params || !params->HasMember(name)) {
            return hardLimit;
        }
        const auto& value = (*params)[name];
        if (!value.IsUint64()) {
            return 0;
        }
        auto size = value.GetUint64();
        return size == 0 && zeroIsUnlimited
                   ? hardLimit
                   : std::min<uint64_t>(size, hardLimit);
    }

} // namespace

static bool isValidResponseUTF8(const ResponseBody& body)
{
    if (body.empty()) {
        return true;
    }
    rapidjson::MemoryStream stream(body.data(), body.size());
    while (stream.Tell() < body.size()) {
        unsigned codePoint;
        if (!rapidjson::UTF8<>::Decode(stream, &codePoint)) {
            return false;
        }
    }
    return true;
}

struct NetworkDomain::DurableResponses {
    struct Scope {
        uint64_t connection;
        CDPSession::BrowserRoot root;
        std::string context;

        bool matches(const CDPSession& session) const
        {
            return connection == session.documentFetchConnection &&
                   root == session.durableRoot &&
                   context == session.browserContextId;
        }
    };

    struct Entry {
        Scope scope;
        std::string sourceTarget;
        size_t totalLimit;
        CDPSession::DocumentFetchBody::SharedBytes bytes;
        CDPResponseBodyEncoding encoding;
    };

    std::map<uint32_t, Entry> entries;
    size_t bytes = 0;

    void erase(std::map<uint32_t, Entry>::iterator it)
    {
        bytes -= it->second.bytes->size();
        entries.erase(it);
    }

    template <typename Predicate>
    void removeIf(Predicate matches)
    {
        for (auto it = entries.begin(); it != entries.end();) {
            if (matches(it->second)) {
                erase(it++);
            } else {
                ++it;
            }
        }
    }

    bool makeRoom(const CDPSession& session, size_t incoming, size_t limit)
    {
        size_t scopedBytes = 0;
        for (const auto& pair : entries) {
            if (pair.second.scope.matches(session)) {
                scopedBytes += pair.second.bytes->size();
                // The pinned collector grows to the largest configuration.
                // A completed record keeps that allowance after target close.
                limit = std::max(limit, pair.second.totalLimit);
            }
        }
        if (incoming > limit ||
            bytes - scopedBytes >
                CDPSession::maxDocumentFetchTotalBytes - incoming) {
            return false;
        }
        for (auto it = entries.begin();
             scopedBytes > limit - incoming ||
             bytes > CDPSession::maxDocumentFetchTotalBytes - incoming ||
             entries.size() >= CDPSession::maxDocumentFetchEntries;) {
            if (it == entries.end()) {
                return false;
            }
            // A different authority cannot evict this scope's responses.
            if (it->second.scope.matches(session)) {
                scopedBytes -= it->second.bytes->size();
                erase(it++);
            } else {
                ++it;
            }
        }
        return true;
    }
};

NetworkDomain::NetworkDomain(CDPDispatcher* d)
    : m_dispatcher(d)
{
}

void NetworkDomain::resetConnection()
{
    m_durableResponses.reset();
}

void NetworkDomain::revokeDurableResponses(CDPSession& session)
{
    session.durableTotalLimit = 0;
    if (m_durableResponses) {
        m_durableResponses->removeIf([&](const DurableResponses::Entry& e) {
            return e.scope.matches(session) &&
                   e.sourceTarget == session.targetId;
        });
    }
}

void NetworkDomain::disposeDurableContext(const std::string& browserContextId)
{
    if (m_durableResponses) {
        m_durableResponses->removeIf([&](const DurableResponses::Entry& e) {
            return e.scope.context == browserContextId;
        });
    }
}

void NetworkDomain::detachDurableBrowserRoot()
{
    using Root = CDPSession::BrowserRoot;
    for (auto* target : m_dispatcher->contexts()) {
        auto& session = *target->session;
        if (session.durableRoot == Root::Flat) {
            session.durableRoot = Root::None;
            session.durableTotalLimit = 0;
        }
    }
    if (m_durableResponses) {
        m_durableResponses->removeIf([](const DurableResponses::Entry& e) {
            return e.scope.root == Root::Flat;
        });
    }
}

NetworkDomain::~NetworkDomain()
{
    if (m_documentFetchReceiver) {
        std::lock_guard<std::mutex> lock(m_documentFetchReceiver->mutex);
        m_documentFetchReceiver->loop = nullptr;
        m_documentFetchReceiver->domain = nullptr;
    }
}

CDPSession* NetworkDomain::sessionForWebView(WebView* wv)
{
    TargetContext* ctx = m_dispatcher->contextForWebView(wv);
    return ctx ? ctx->session : nullptr;
}

CDPSession* NetworkDomain::sessionForResource(WebView* wv,
                                              Optional<Resource*> resource)
{
    auto* session = sessionForWebView(wv);
    if (resource) {
        if (auto owner = resource->navigationEventOwner()) {
            if (!session || session != owner->session ||
                session->navigationNetworkGeneration != owner->generation ||
                session->navigationAttachmentGeneration != owner->attachment ||
                !m_dispatcher->server()->isConnectionReadyForFetch(
                    owner->connection)) {
                return nullptr;
            }
        }
    }
    return session;
}

void NetworkDomain::retireNavigationForIdle(WebView* wv, Resource* resource)
{
    auto* session = sessionForWebView(wv);
    if (!session || session->networkIdleNavigation.valueOrNull() != resource) {
        return;
    }
    session->networkIdleNavigation = nullptr;
    auto owner = resource->navigationEventOwner();
    if (session->navigationAttachmentGeneration == owner->attachment) {
        session->checkIdleAfterNavigation = true;
        scheduleNetworkIdleCheck(wv);
    }
}

void NetworkDomain::sendResourceEvent(CDPCommand& event,
                                      Optional<Resource*> resource,
                                      const char* method,
                                      rapidjson::Value& params,
                                      rapidjson::Document& doc)
{
    if (resource) {
        if (auto owner = resource->navigationEventOwner()) {
            event.sendEventIfConnection(owner->connection, method, params, doc);
            return;
        }
    }
    event.sendEvent(method, params, doc);
}

static bool offlineForTarget(CDPDispatcher* dispatcher,
                             const CDPSession& session)
{
    return session.networkOfflineConnection &&
           dispatcher->server()->isConnectionReadyForFetch(
               session.networkOfflineConnection);
}

bool NetworkDomain::isOffline(Document* document)
{
    CDPDispatcher* dispatcher = nullptr;
    auto* target = cdpTargetForDocument(document, dispatcher);
    return target && offlineForTarget(dispatcher, *target->session);
}

static bool matchesOfflineRule(CDPDispatcher* dispatcher,
                               const CDPSession& session, ResourceURL* url)
{
    if (session.networkConditionRules.empty() || !session.attached ||
        session.documentFetchAmbiguousAttachment ||
        !session.documentFetchConnection ||
        !dispatcher->server()->isConnectionReadyForFetch(
            session.documentFetchConnection)) {
        return false;
    }

    const char* scheme =
        url->protocolKind() == ResourceURL::HTTP_PROTOCOL ? "http" : "https";
    String* hostname = url->hostname();
    String* port = url->port();
    const std::string pathname = url->pathname()->toUTF8NonGCString();
    for (const auto& rule : session.networkConditionRules) {
        // Like Chromium's throttling controller, use the first match, even
        // if it specifies online conditions.
        if (rule.scheme.empty() ||
            ((rule.scheme == "*" || rule.scheme == scheme) &&
             (rule.hostname == "*" ||
              hostname->equals(rule.hostname.data(), rule.hostname.size())) &&
             (rule.port == "*" ||
              port->equals(rule.port.data(), rule.port.size())) &&
             wildcardMatch(rule.pathname, pathname))) {
            return rule.offline;
        }
    }
    return false;
}

bool NetworkDomain::blockOfflineFetch(Document* document,
                                      ResourceRequest* request)
{
    if (!request->url()->isHTTPFamilyURL()) {
        return false;
    }
    CDPDispatcher* dispatcher = nullptr;
    auto* target = cdpTargetForDocument(document, dispatcher);
    if (!target ||
        (!offlineForTarget(dispatcher, *target->session) &&
         !matchesOfflineRule(dispatcher, *target->session, request->url()))) {
        return false;
    }
    // Emulation blocks transport even when the client isn't observing events.
    dispatcher->network()->emitDocumentRequestStart(
        document, request, RequestKind::OfflineFetch, {}, false, {});
    return true;
}

Optional<DocumentRequestToken*> NetworkDomain::onDocumentFetchWillBeSent(
    Document* document, ResourceRequest* request, bool hasBlobBody,
    Optional<String*> clonedText)
{
    Optional<const std::string*> postData;
    if (hasBlobBody) {
        postData = &request->binaryRequestBody();
    }
    return emitDocumentRequestStart(document, request, RequestKind::Fetch,
                                    postData, false, clonedText);
}

Optional<DocumentRequestToken*> NetworkDomain::onDocumentXHRWillBeSent(
    Document* document, ResourceRequest* request, const std::string& postData)
{
    return emitDocumentRequestStart(document, request, RequestKind::XHR,
                                    &postData, true, {});
}

Optional<DocumentRequestToken*> NetworkDomain::emitDocumentRequestStart(
    Document* document, ResourceRequest* request, RequestKind kind,
    Optional<const std::string*> postData, bool inlineEligible,
    Optional<String*> clonedText)
{
    const bool isXHR = kind == RequestKind::XHR;
    CDPDispatcher* dispatcher = nullptr;
    TargetContext* target = cdpTargetForDocument(document, dispatcher);
    if (!target || dispatcher != m_dispatcher) {
        return nullptr;
    }
    CDPSession* session = target->session;
    Optional<uint64_t> connection =
        session->documentFetchConnection
            ? Optional<uint64_t>(session->documentFetchConnection)
            : Optional<uint64_t>();
    // Auto-attached and direct page clients can observe their own offline
    // failure, but do not gain access to Fetch headers or stored bodies.
    const bool offlineOnly = !session->documentFetchEnabled;
    if (offlineOnly) {
        if (kind != RequestKind::OfflineFetch ||
            session->networkOfflineConnection !=
                session->navigationNetworkConnection) {
            return nullptr;
        }
        connection = session->networkOfflineConnection;
    } else if (!session->attached) {
        return nullptr;
    }
    if (!session->networkEnabled || session->documentFetchAmbiguousAttachment ||
        !m_dispatcher->server()->isConnectionReadyForFetch(connection) ||
        m_requestCounter == std::numeric_limits<uint32_t>::max()) {
        return nullptr;
    }

    CDPDispatcher::ScopedTarget current(m_dispatcher, target);
    std::string frameId = m_dispatcher->page()->frameIdForBrowsingContext(
        document->browsingContext());
    if (frameId.empty()) {
        return nullptr;
    }
    uint32_t number = ++m_requestCounter;
    std::string requestId = "REQ-" + std::to_string(number);
    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId", requestId, alloc);
    addStringMember(params, "loaderId", session->loaderId, alloc);
    addStringMember(params, "frameId", frameId, alloc);
    addStringMember(params, "documentURL",
                    document->urlString()->toUTF8NonGCString(), alloc);
    rapidjson::Value details(rapidjson::kObjectType);
    addStringMember(details, "url",
                    request->url()->urlString()->toUTF8NonGCString(), alloc);
    addStringMember(details, "method", request->method()->toUTF8NonGCString(),
                    alloc);
    rapidjson::Value headers(rapidjson::kObjectType);
    std::string encodedText;
    if (clonedText &&
        utf8FitsLimit(clonedText.value(),
                      std::min(session->documentRequestResourceLimit,
                               session->documentRequestTotalLimit))) {
        // Use the same conversion as the network transport, after the
        // session checks and a byte-length check that allocates nothing.
        encodedText = clonedText->toUTF8NonGCString();
        postData = &encodedText;
    }
    const size_t postSize = postData ? postData.value()->size() : 0;
    const bool inlinePostData = inlineEligible && postSize &&
                                postSize <= session->documentRequestInlineLimit;
    const bool retainPostData =
        postSize && postSize <= session->documentRequestResourceLimit &&
        postSize <= session->documentRequestTotalLimit;
    const bool utf8 =
        !(inlinePostData || retainPostData) || isUTF8(*postData.value());
    if (postSize || (clonedText && !clonedText->isEmpty())) {
        details.AddMember("hasPostData", true, alloc);
    }
    if (postData) {
        if (inlinePostData) {
            const auto& bytes = *postData.value();
            if (utf8) {
                addStringMember(details, "postData", bytes, alloc);
            } else {
                addStringMember(details, "postData", latin1ToUTF8(bytes),
                                alloc);
            }
        }
    }
    if (!offlineOnly) {
        for (const auto& kv : request->resquestHeaderMap()) {
            if (isXHR && !StringUtils::equalsIgnoreCase(
                             kv.first, HTTPHeaderMap::kContentType)) {
                continue;
            }
            headers.AddMember(
                rapidjson::Value(kv.first.c_str(), kv.first.size(), alloc),
                rapidjson::Value(kv.second.c_str(), kv.second.size(), alloc),
                alloc);
        }
    }
    details.AddMember("headers", headers, alloc);
    details.AddMember("initialPriority", "High", alloc);
    std::string referrerPolicy =
        request->referrer()->referrerPolicyString()->toUTF8NonGCString();
    if (referrerPolicy.empty()) {
        referrerPolicy = "strict-origin-when-cross-origin";
    }
    addStringMember(details, "referrerPolicy", referrerPolicy, alloc);
    params.AddMember("request", details, alloc);
    rapidjson::Value initiator(rapidjson::kObjectType);
    initiator.AddMember("type", "script", alloc);
    params.AddMember("initiator", initiator, alloc);
    if (isXHR) {
        params.AddMember("type", "XHR", alloc);
    } else {
        params.AddMember("type", "Fetch", alloc);
    }
    double timestamp = (double)longTickCount();
    params.AddMember("timestamp", timestamp, alloc);
    params.AddMember("wallTime", timestamp, alloc);
    params.AddMember("redirectHasExtraInfo", false, alloc);
    params.AddMember("hasUserGesture", false, alloc);
    CDPCommand event(m_dispatcher, nullptr, session->sessionId, nullptr);
    if (!event.sendEventIfConnection(connection, "Network.requestWillBeSent",
                                     params, doc)) {
        return nullptr;
    }
    if (kind == RequestKind::OfflineFetch) {
        // No transport will run. Finish on the same connection without a
        // response observer or a pending request token.
        rapidjson::Value failed(rapidjson::kObjectType);
        addStringMember(failed, "requestId", requestId, alloc);
        failed.AddMember("timestamp", (double)longTickCount(), alloc);
        failed.AddMember("type", "Fetch", alloc);
        failed.AddMember("errorText", "net::ERR_INTERNET_DISCONNECTED", alloc);
        failed.AddMember("canceled", false, alloc);
        event.sendEventIfConnection(connection, "Network.loadingFailed", failed,
                                    doc);
        return nullptr;
    }
    // Do not affect existing Resource navigation idle accounting.
    auto* token = new DocumentRequestToken;
    token->connectionId = connection.value();
    token->generation = session->documentFetchGeneration;
    token->durableGeneration =
        session->durableTotalLimit ? session->durableGeneration : 0;
    token->requestNumber = number;
    if (postData || clonedText) {
        auto& bodies = session->documentRequestBodies;
        if (bodies.size() == CDPSession::maxDocumentRequestEntries) {
            auto oldest = bodies.begin();
            evictDocumentRequestBody(*session, oldest->second);
            bodies.erase(oldest);
        }
        auto& record = bodies[number];
        if (retainPostData && makeDocumentRequestRoom(*session, postSize)) {
            record.bytes = *postData.value();
            record.isUTF8 = utf8;
            session->documentRequestBodyBytes += postSize;
        }
    }
    observeDocumentResponse(request, token, session, frameId, isXHR);
    return token;
}

void NetworkDomain::observeDocumentResponse(ResourceRequest* request,
                                            DocumentRequestToken* token,
                                            CDPSession* session,
                                            const std::string& frameId,
                                            bool isXHR)
{
    // Do not observe transports that can report an intermediate proxy CONNECT
    // response as an origin header block. Start/terminal reporting is
    // unchanged.
    const bool observeHTTPHeaders =
        request->url()->protocol()->equals("http:") &&
        request->isSameOriginRequest() && !request->isSync();
    if (!observeHTTPHeaders && (isXHR || !request->url()->isDataURL())) {
        return;
    }
    auto observation = std::make_shared<DocumentFetchObservation>();
    if (observeHTTPHeaders) {
        if (!m_documentFetchReceiver) {
            m_documentFetchReceiver = std::make_shared<DocumentFetchReceiver>();
            m_documentFetchReceiver->loop =
                m_dispatcher->server()->webView()->messageLoop();
            m_documentFetchReceiver->domain = this;
        }
        observation->receiver = m_documentFetchReceiver;
    }
    // Local data: responses need the original event identity, but never
    // attach a receiver for transport headers.
    observation->connectionId = token->connectionId;
    observation->generation = token->generation;
    observation->requestNumber = token->requestNumber;
    observation->isXHR = isXHR;
    observation->sessionId = session->sessionId;
    observation->targetId = session->targetId;
    observation->loaderId = session->loaderId;
    observation->frameId = frameId;
    request->m_documentFetchObservation = std::move(observation);
}

DocumentFetchHeaders::DocumentFetchHeaders(
    std::shared_ptr<DocumentFetchReceiver> receiver, size_t cost)
    : m_receiver(std::move(receiver))
    , m_cost(cost)
{
}

std::unique_ptr<DocumentFetchHeaders> DocumentFetchHeaders::reserve(
    const std::weak_ptr<DocumentFetchReceiver>& receiver, size_t cost)
{
    auto target = receiver.lock();
    if (!target) {
        return nullptr;
    }
    constexpr size_t maxBytes = 1024 * 1024;
    constexpr size_t maxCount = 64;
    std::lock_guard<std::mutex> lock(target->mutex);
    if (!target->loop || target->pendingHeaderCount >= maxCount ||
        cost > maxBytes - target->pendingHeaderBytes) {
        return nullptr;
    }
    auto snapshot = std::unique_ptr<DocumentFetchHeaders>(
        new (std::nothrow) DocumentFetchHeaders(target, cost));
    if (!snapshot) {
        return nullptr;
    }
    target->pendingHeaderBytes += cost;
    ++target->pendingHeaderCount;
    return snapshot;
}

DocumentFetchHeaders::~DocumentFetchHeaders()
{
    headers.clear();
    std::string().swap(url);
    std::lock_guard<std::mutex> lock(m_receiver->mutex);
    m_receiver->pendingHeaderBytes -= m_cost;
    --m_receiver->pendingHeaderCount;
}

void DocumentFetchObservation::discardHeaders()
{
    std::lock_guard<std::mutex> lock(mutex);
    sealed = true;
    pending.reset();
}

void DocumentFetchObservation::deliver(
    const std::shared_ptr<DocumentFetchObservation>& observation)
{
    if (auto target = observation->receiver.lock()) {
        // Only main-thread code dereferences or clears the domain pointer.
        if (target->domain) {
            target->domain->onDocumentFetchHeaders(*observation);
            return;
        }
    }
    observation->discardHeaders();
}

void DocumentFetchObservation::schedule(
    std::shared_ptr<DocumentFetchObservation> observation)
{
    using Observation = std::shared_ptr<DocumentFetchObservation>;
    auto queued = std::unique_ptr<Observation>(new (std::nothrow)
                                                   Observation(observation));
    if (auto target = observation->receiver.lock()) {
        std::lock_guard<std::mutex> lock(target->mutex);
        if (target->loop && queued) {
            target->loop->addIdlerWithNoGCRootingInOtherThread(
                nullptr,
                [](size_t, void* data) {
                    std::unique_ptr<Observation> queued(
                        static_cast<Observation*>(data));
                    deliver(*queued);
                },
                [](void* data) {
                    std::unique_ptr<Observation> queued(
                        static_cast<Observation*>(data));
                    (*queued)->discardHeaders();
                },
                queued.release());
            return;
        }
    }
    observation->discardHeaders();
}

template <typename Headers>
static bool sendDocumentResponse(CDPDispatcher* dispatcher,
                                 const DocumentFetchObservation& observation,
                                 const std::string& url, int status,
                                 const std::string& mime,
                                 const Headers& responseHeaders,
                                 double timestamp,
                                 Optional<const std::string*> charset = {})
{
    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId",
                    "REQ-" + std::to_string(observation.requestNumber), alloc);
    addStringMember(params, "loaderId", observation.loaderId, alloc);
    addStringMember(params, "frameId", observation.frameId, alloc);
    params.AddMember("timestamp", timestamp, alloc);
    params.AddMember(
        "type", rapidjson::Value(observation.isXHR ? "XHR" : "Fetch", alloc),
        alloc);
    params.AddMember("hasExtraInfo", false, alloc);
    rapidjson::Value response(rapidjson::kObjectType);
    addStringMember(response, "url", url, alloc);
    response.AddMember("status", status, alloc);
    response.AddMember("statusText",
                       rapidjson::Value(statusText(status), alloc), alloc);
    rapidjson::Value headers(rapidjson::kObjectType);
    for (const auto& entry : responseHeaders) {
        headers.AddMember(
            rapidjson::Value(entry.first.c_str(), entry.first.size(), alloc),
            rapidjson::Value(entry.second.c_str(), entry.second.size(), alloc),
            alloc);
    }
    response.AddMember("headers", headers, alloc);
    addStringMember(response, "mimeType", mime, alloc);
    if (charset) {
        addStringMember(response, "charset", *charset.value(), alloc);
    }
    response.AddMember("connectionReused", false, alloc);
    response.AddMember("connectionId", 0, alloc);
    response.AddMember("encodedDataLength", 0, alloc);
    response.AddMember("securityState", "insecure", alloc);
    params.AddMember("response", response, alloc);
    CDPCommand event(dispatcher, nullptr, observation.sessionId, nullptr);
    return event.sendEventIfConnection(
        Optional<uint64_t>(observation.connectionId),
        "Network.responseReceived", params, doc);
}

void NetworkDomain::onDocumentFetchHeaders(
    DocumentFetchObservation& observation)
{
    std::unique_ptr<DocumentFetchHeaders> snapshot;
    {
        std::lock_guard<std::mutex> lock(observation.mutex);
        if (observation.sealed || !observation.pending) {
            return;
        }
        snapshot = std::move(observation.pending);
    }
    auto* target = m_dispatcher->contextForSession(observation.sessionId);
    Optional<uint64_t> connection(observation.connectionId);
    if (!target || target->session->targetId != observation.targetId ||
        !target->session->documentFetchEnabled ||
        target->session->documentFetchGeneration != observation.generation ||
        target->session->documentFetchConnection != observation.connectionId ||
        !m_dispatcher->server()->isConnectionReadyForFetch(connection)) {
        return;
    }
    std::string mime;
    std::string charset;
    Optional<const char*> encoding;
    auto type = snapshot->headers.find(HTTPHeaderMap::kContentType);
    if (type != snapshot->headers.end()) {
        mime = type->second.substr(0, type->second.find(';'));
        if (type->second.find(';') != std::string::npos) {
            auto contentType = MimeType::parseFromString(
                String::fromUTF8(type->second.data(), type->second.size()));
            if (auto label = contentType.charset()) {
                charset = label.value()->toUTF8NonGCString();
                encoding = webEncodingName(label.value());
            }
        }
    }
    if (!observation.isXHR) {
        using Encoding = CDPResponseBodyEncoding;
        const bool isText = mime.compare(0, 5, "text/") == 0 ||
                            mime.find("javascript") != std::string::npos ||
                            mime.find("json") != std::string::npos ||
                            mime.find("xml") != std::string::npos;
        if (!isText) {
            observation.encoding = Encoding::Base64;
        } else if (!charset.empty()) {
            // Preserve the original bytes when this CDP path has no decoder
            // for the declared charset. Do not guess based on the payload.
            observation.encoding = Encoding::Base64;
            if (encoding) {
                const char* name = encoding.value();
                if (!std::strcmp(name, "UTF-8")) {
                    observation.encoding = Encoding::UTF8;
                } else if (!std::strcmp(name, "UTF-16LE")) {
                    observation.encoding = Encoding::UTF16LE;
                } else if (!std::strcmp(name, "UTF-16BE")) {
                    observation.encoding = Encoding::UTF16BE;
                }
            }
        }
    }
    observation.reported = sendDocumentResponse(
        m_dispatcher, observation, snapshot->url, snapshot->status, mime,
        snapshot->headers, snapshot->timestamp, &charset);
}

Optional<CDPSession*> NetworkDomain::documentRequestOwner(
    Document* document, const DocumentRequestToken& token)
{
    CDPDispatcher* dispatcher = nullptr;
    TargetContext* target = cdpTargetForDocument(document, dispatcher);
    if (!target || dispatcher != m_dispatcher) {
        return nullptr;
    }
    CDPSession* session = target->session;
    Optional<uint64_t> connection(token.connectionId);
    if (!session->networkEnabled || !session->documentFetchEnabled ||
        !session->attached || session->documentFetchAmbiguousAttachment ||
        session->documentFetchConnection != token.connectionId ||
        session->documentFetchGeneration != token.generation ||
        !m_dispatcher->server()->isConnectionReadyForFetch(connection)) {
        return nullptr;
    }
    return session;
}

void NetworkDomain::onDocumentXHRTerminal(Document* document,
                                          const DocumentRequestToken& token,
                                          ProgressState outcome,
                                          size_t encodedDataLength)
{
    auto owner = documentRequestOwner(document, token);
    if (!owner) {
        return;
    }
    auto& session = *owner.value();
    auto& bodies = session.documentRequestBodies;
    auto entry = bodies.find(token.requestNumber);
    if (entry != bodies.end() && !entry->second.bytes.empty()) {
        // Blink shares the resource budget between its entity and response.
        // Charge the received byte count, without keeping any response bytes.
        auto& record = entry->second;
        if (encodedDataLength >
                session.documentRequestResourceLimit - record.bytes.size() ||
            !makeDocumentRequestRoom(session, encodedDataLength)) {
            evictDocumentRequestBody(session, record);
        } else if (!record.bytes.empty()) {
            record.responseBytes = encodedDataLength;
            session.documentRequestBodyBytes += encodedDataLength;
        }
    }
    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId",
                    "REQ-" + std::to_string(token.requestNumber), alloc);
    params.AddMember("timestamp", (double)longTickCount(), alloc);
    const char* method = "Network.loadingFinished";
    if (outcome == ProgressState::Load) {
        params.AddMember("encodedDataLength", (double)encodedDataLength, alloc);
    } else {
        bool canceled = outcome == ProgressState::Abort;
        const char* error = "net::ERR_FAILED";
        if (canceled) {
            error = "net::ERR_ABORTED";
        } else if (outcome == ProgressState::TimeOut) {
            error = "net::ERR_TIMED_OUT";
        }
        params.AddMember("type", "XHR", alloc);
        params.AddMember("canceled", canceled, alloc);
        params.AddMember("errorText", rapidjson::Value(error, alloc), alloc);
        method = "Network.loadingFailed";
    }
    CDPCommand event(m_dispatcher, nullptr, owner.value()->sessionId, nullptr);
    event.sendEventIfConnection(Optional<uint64_t>(token.connectionId), method,
                                params, doc);
}

void NetworkDomain::onDocumentFetchFinished(Document* document,
                                            DocumentRequestToken* token,
                                            ResourceRequest* request)
{
    auto observation = std::move(request->m_documentFetchObservation);
    const bool isDataURL = request->url()->isDataURL();
    if (observation && !isDataURL) {
        if (!request->isError()) {
            DocumentFetchObservation::deliver(observation);
        }
        observation->discardHeaders();
    }
    auto owner = documentRequestOwner(document, *token);
    if (!owner) {
        return;
    }
    CDPSession* session = owner.value();
    Optional<uint64_t> connection(token->connectionId);
    if (isDataURL && observation && !request->isError() &&
        session->sessionId == observation->sessionId &&
        session->targetId == observation->targetId) {
        // Report the scheme delegate's completed response, not a
        // transport header snapshot. Leave body retention unchanged.
        auto mime = request->responseMimeType()->toUTF8NonGCString();
        sendDocumentResponse(m_dispatcher, *observation,
                             request->url()->urlString()->toUTF8NonGCString(),
                             request->status(), mime.substr(0, mime.find(';')),
                             request->responseHeaderMap(),
                             (double)longTickCount());
    }

    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId",
                    "REQ-" + std::to_string(token->requestNumber), alloc);
    params.AddMember("timestamp", (double)longTickCount(), alloc);
    bool canceled = request->progressState() == ProgressState::Abort;
    const char* method;
    if (request->isError()) {
        params.AddMember("type", "Fetch", alloc);
        params.AddMember(
            "errorText",
            rapidjson::Value(canceled ? "net::ERR_ABORTED" : "net::ERR_FAILED",
                             alloc),
            alloc);
        params.AddMember("canceled", canceled, alloc);
        method = "Network.loadingFailed";
    } else {
        auto& body = request->response();
        if (observation && observation->reported) {
            auto& saved = session->documentFetchBodies;
            if (saved.size() >= CDPSession::maxDocumentFetchEntries) {
                auto oldest = std::min_element(
                    saved.begin(), saved.end(),
                    [](const std::pair<const uint32_t,
                                       CDPSession::DocumentFetchBody>& a,
                       const std::pair<const uint32_t,
                                       CDPSession::DocumentFetchBody>& b) {
                        return a.second.sequence < b.second.sequence;
                    });
                session->documentFetchBodyBytes -=
                    oldest->second.bytes().size();
                saved.erase(oldest);
            }
            const bool evicted =
                body.size() > session->documentFetchResourceLimit ||
                body.size() > session->documentFetchTotalLimit;
            if (!evicted) {
                makeDocumentFetchRoom(*session, body.size());
            }
            // A text MIME type does not guarantee that the raw bytes
            // can be represented losslessly as a CDP JSON string.
            auto encoding = observation->encoding;
            if (!evicted && encoding == CDPResponseBodyEncoding::UTF8 &&
                !isValidResponseUTF8(body)) {
                encoding = CDPResponseBodyEncoding::Base64;
            }
            CDPSession::DocumentFetchBody record{
                evicted ? std::string() : std::string(body.begin(), body.end()),
                {},
                ++session->documentFetchBodySequence,
                encoding,
                evicted
            };
            // Retain completed document Fetch bodies with the same encoding
            // as the local cache. The collector never reads other caches.
            if (!evicted && session->durableTotalLimit &&
                token->durableGeneration == session->durableGeneration &&
                body.size() <= session->durableResourceLimit) {
                DurableResponses::Scope scope{ connection.value(),
                                               session->durableRoot,
                                               session->browserContextId };
                size_t limit = session->durableTotalLimit;
                for (auto* target : m_dispatcher->contexts()) {
                    if (scope.matches(*target->session)) {
                        limit =
                            std::max(limit, target->session->durableTotalLimit);
                    }
                }
                if (!m_durableResponses) {
                    m_durableResponses.reset(new DurableResponses());
                }
                if (m_durableResponses->makeRoom(*session, body.size(),
                                                 limit)) {
                    auto bytes = std::make_shared<const std::string>(
                        std::move(record.localBytes));
                    m_durableResponses->entries.emplace(
                        token->requestNumber,
                        DurableResponses::Entry{ std::move(scope),
                                                 session->targetId, limit,
                                                 bytes, encoding });
                    m_durableResponses->bytes += body.size();
                    record.durableBytes = std::move(bytes);
                }
            }
            saved.emplace(token->requestNumber, std::move(record));
            if (!evicted) {
                session->documentFetchBodyBytes += body.size();
            }
        }
        // Newer Blink clients use this optional field for the encoded entity.
        if (observation && observation->encodedBodyLength) {
            params.AddMember("encodedBodyLength",
                             observation->encodedBodyLength.value(), alloc);
        }
        params.AddMember("encodedDataLength", (double)body.size(), alloc);
        method = "Network.loadingFinished";
    }
    CDPCommand event(m_dispatcher, nullptr, session->sessionId, nullptr);
    event.sendEventIfConnection(connection, method, params, doc);
}

std::string NetworkDomain::onResourceWillBeSent(WebView* wv, Resource* res,
                                                const std::string& postData)
{
    CDPSession* s = sessionForWebView(wv);
    if (!s || !s->networkEnabled || !res || !res->url()) {
        return std::string();
    }

    // The top-level document is loaded through the ResourceLoader with
    // RequestMode::Navigate (HTMLDocumentBuilder::build), using a plain
    // ResourceURL -- isDocumentURL() is false for it -- so detect by request
    // mode, not URL type. Subresources (script/img/css) use other modes.
    bool isDocument =
        res->resourceRequest() &&
        res->resourceRequest()->requestMode() == RequestMode::Navigate;
    std::string urlEarly = res->url()->urlString()
                               ? res->url()->urlString()->toUTF8NonGCString()
                               : std::string();
    bool isHttp = urlEarly.compare(0, 7, "http://") == 0 ||
                  urlEarly.compare(0, 8, "https://") == 0;

    // The top-level document is owned by the synthetic navigation path for
    // every scheme except real HTTP(S):
    //  - Fetch interception active: the deferred Fetch state machine emits the
    //    document events; a real one here would conflict.
    //  - data:/about: and other non-network schemes: PageDomain emits the
    //    synthetic document triple (there is no meaningful real transport), and
    //    its events fire synchronously so puppeteer's navigation response
    //    resolves. A real document event here would duplicate them.
    // Subresources are always surfaced regardless of scheme.
    if (isDocument && (s->fetchEnabled || !isHttp)) {
        return std::string();
    }
    // The top-level document reuses the loaderId as its requestId so
    // puppeteer's isNavigationRequest() (requestId === loaderId && type ===
    // "Document") associates the navigation response. Subresources get REQ-n
    // ids.
    std::string requestId;
    bool pageOwnsLoader = false;
    if (isDocument) {
        requestId = s->loaderId;
        if (wv->isPendingNavigation(
                res->loader()->document()->browsingContext())) {
            auto connection = s->navigationNetworkConnection;
            if (!connection ||
                !m_dispatcher->server()->isConnectionReadyForFetch(
                    connection)) {
                return {};
            }
            if (auto observer = wv->pendingNavigationObserver()) {
                if (!observer.value()->mayObserve(connection.value())) {
                    return {};
                }
                if (auto loader = observer.value()->loaderId()) {
                    requestId = loader.value()->toUTF8NonGCString();
                    pageOwnsLoader = true;
                }
            }
            if (!pageOwnsLoader) {
                requestId =
                    "LID-" + std::to_string(++s->loaderCounter) + "000000";
            }
            STARFISH_ASSERT(res->m_isDocumentResource);
            static_cast<DocumentResource*>(res)->m_navigationEventOwner =
                Resource::NavigationEventOwner{
                    s, connection.value(), s->navigationNetworkGeneration,
                    s->navigationAttachmentGeneration, pageOwnsLoader
                };
        } else {
            s->lastNavigationRequestId = requestId;
        }
    } else {
        if (m_requestCounter == std::numeric_limits<uint32_t>::max()) {
            // The legacy counter can wrap. Do not retain Fetch data under IDs
            // that the ResourceLoader is about to reuse.
            s->clearDocumentNetworkData();
            s->networkRequestPostData.clear();
            s->documentFetchEnabled = false;
            s->documentFetchConnection = 0;
        }
        requestId = "REQ-" + std::to_string(++m_requestCounter);
    }

    std::string url = res->url()->urlString()
                          ? res->url()->urlString()->toUTF8NonGCString()
                          : std::string();
    std::string method = "GET";
    if (res->resourceRequest() && res->resourceRequest()->method()) {
        method = res->resourceRequest()->method()->toUTF8NonGCString();
    }

    const std::string& sessionId = s->sessionId;
    double ts = (double)longTickCount();

    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId", requestId, alloc);
    addStringMember(params, "loaderId", isDocument ? requestId : s->loaderId,
                    alloc);
    addStringMember(params, "frameId", s->frameId, alloc);
    addStringMember(params, "documentURL", url, alloc);
    rapidjson::Value request(rapidjson::kObjectType);
    addStringMember(request, "url", url, alloc);
    addStringMember(request, "method", method, alloc);
    // Real request headers (includes any setExtraHTTPHeaders injected earlier).
    rapidjson::Value headers(rapidjson::kObjectType);
    if (res->resourceRequest()) {
        const HeaderMap& hm = res->resourceRequest()->resquestHeaderMap();
        for (const auto& kv : hm) {
            headers.AddMember(
                rapidjson::Value(kv.first.c_str(), kv.first.size(), alloc),
                rapidjson::Value(kv.second.c_str(), kv.second.size(), alloc),
                alloc);
        }
    }
    request.AddMember("headers", headers, alloc);
    // POST body: store it for getRequestPostData and reflect it in the event
    // (postData + hasPostData), matching Chrome's requestWillBeSent.
    if (!postData.empty()) {
        s->networkRequestPostData[requestId] = postData;
        addStringMember(request, "postData", postData, alloc);
        request.AddMember("hasPostData", true, alloc);
    }
    request.AddMember("initialPriority",
                      rapidjson::Value(isDocument ? "VeryHigh" : "High", alloc),
                      alloc);
    request.AddMember("referrerPolicy", "strict-origin-when-cross-origin",
                      alloc);
    params.AddMember("request", request, alloc);
    rapidjson::Value initiator(rapidjson::kObjectType);
    initiator.AddMember(
        "type", rapidjson::Value(isDocument ? "other" : "parser", alloc),
        alloc);
    params.AddMember("initiator", initiator, alloc);
    params.AddMember("type",
                     rapidjson::Value(isDocument ? "Document" : "Other", alloc),
                     alloc);
    params.AddMember("timestamp", ts, alloc);
    params.AddMember("wallTime", ts, alloc);
    params.AddMember("redirectHasExtraInfo", false, alloc);
    params.AddMember("hasUserGesture", false, alloc);
    CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
    sendResourceEvent(evt, res, "Network.requestWillBeSent", params, doc);

    // A provisional document is counted only if its loader becomes active.
    if (!res->navigationEventOwner()) {
        ++s->networkInFlight;
        scheduleNetworkIdleCheck(wv);
    }
    return requestId;
}

void NetworkDomain::onResourceResponse(WebView* wv,
                                       const std::string& requestId,
                                       Resource* res, ResourceRequest* rr)
{
    const bool keepsDocument = res->keepsActiveDocument();
    auto owner = res->navigationEventOwner();
    if (owner && !keepsDocument) {
        auto* active = sessionForWebView(wv);
        auto* context = res->loader()->document()->browsingContext();
        // A Network toggle revokes wire events, not the active transfer. Only
        // count at response commit, never on a pre-header failure.
        if (active && active == owner->session &&
            active->navigationAttachmentGeneration == owner->attachment &&
            wv->mainBrowsingContext() == context &&
            m_dispatcher->server()->isConnectionReadyForFetch(
                owner->connection)) {
            if (!owner->pageOwnsLoader) {
                resetNetworkIdle(wv);
                active->resources.clear();
                active->loaderId = requestId;
            }
            if (active->loaderId == requestId &&
                !active->networkIdleNavigation) {
                active->networkIdleNavigation = res;
            }
        }
    }
    CDPSession* s = sessionForResource(wv, res);
    if (!s || !s->networkEnabled || requestId.empty()) {
        return;
    }
    if (owner && !keepsDocument && s->loaderId == requestId) {
        s->lastNavigationRequestId = requestId;
    }

    bool isDocument = rr->requestMode() == RequestMode::Navigate;
    std::string url = res->url() && res->url()->urlString()
                          ? res->url()->urlString()->toUTF8NonGCString()
                          : std::string();
    int status = (int)rr->status();
    std::string mime = rr->responseMimeType()
                           ? rr->responseMimeType()->toUTF8NonGCString()
                           : std::string();
    if (mime.empty()) {
        mime = isDocument ? "text/html" : "application/octet-stream";
    }

    const std::string& sessionId = s->sessionId;
    double ts = (double)longTickCount();

    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId", requestId, alloc);
    addStringMember(params, "loaderId", isDocument ? requestId : s->loaderId,
                    alloc);
    addStringMember(params, "frameId", s->frameId, alloc);
    params.AddMember("timestamp", ts, alloc);
    const char* rtype = isDocument ? "Document" : resourceTypeFromMime(mime);
    params.AddMember("type", rapidjson::Value(rtype, alloc), alloc);
    rapidjson::Value response(rapidjson::kObjectType);
    addStringMember(response, "url", url, alloc);
    response.AddMember("status", status, alloc);
    response.AddMember("statusText",
                       rapidjson::Value(statusText(status), alloc), alloc);
    rapidjson::Value headers(rapidjson::kObjectType);
    const HeaderMap& hm = rr->responseHeaderMap();
    for (const auto& kv : hm) {
        headers.AddMember(
            rapidjson::Value(kv.first.c_str(), kv.first.size(), alloc),
            rapidjson::Value(kv.second.c_str(), kv.second.size(), alloc),
            alloc);
    }
    response.AddMember("headers", headers, alloc);
    addStringMember(response, "mimeType", mime, alloc);
    response.AddMember("connectionReused", false, alloc);
    response.AddMember("connectionId", 0, alloc);
    response.AddMember("fromDiskCache", false, alloc);
    response.AddMember("fromServiceWorker", false, alloc);
    response.AddMember("encodedDataLength", 0, alloc);
    response.AddMember("securityState", "secure", alloc);
    params.AddMember("response", response, alloc);
    params.AddMember("hasExtraInfo", false, alloc);
    CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
    sendResourceEvent(evt, res, "Network.responseReceived", params, doc);
    if (keepsDocument) {
        return;
    }

    // Record whether this body should be reported base64 (non-text payloads).
    bool isText = mime.compare(0, 5, "text/") == 0 ||
                  mime.find("javascript") != std::string::npos ||
                  mime.find("json") != std::string::npos ||
                  mime.find("xml") != std::string::npos ||
                  mime.find("ecmascript") != std::string::npos;
    s->networkBodyBase64[requestId] = !isText;

    // Record the resource for Page.getResourceTree / getResourceContent. Keyed
    // by requestId (first response wins); later phases (data/finished) fill the
    // body under the same requestId in networkBodies.
    bool seen = false;
    for (const ResourceRecord& r : s->resources) {
        if (r.requestId == requestId) {
            seen = true;
            break;
        }
    }
    if (!seen) {
        ResourceRecord rec;
        rec.url = url;
        rec.requestId = requestId;
        rec.type = rtype;
        rec.mimeType = mime;
        s->resources.push_back(rec);
    }
}

void NetworkDomain::onResourceData(WebView* wv, const std::string& requestId,
                                   const char* buf, size_t length,
                                   Resource* resource)
{
    CDPSession* s = sessionForResource(wv, resource);
    if (!s || !s->networkEnabled || requestId.empty() || !buf || !length) {
        return;
    }
    s->networkBodies[requestId].append(buf, length);
}

void NetworkDomain::onResourceFinished(WebView* wv,
                                       const std::string& requestId,
                                       Resource* resource)
{
    const bool staged = resource->navigationEventOwner().hasValue();
    if (staged) {
        retireNavigationForIdle(wv, resource);
    }
    CDPSession* s = sessionForResource(wv, resource);
    if (!s || !s->networkEnabled || requestId.empty()) {
        return;
    }
    size_t len = 0;
    auto it = s->networkBodies.find(requestId);
    if (it != s->networkBodies.end()) {
        len = it->second.size();
    }
    const std::string& sessionId = s->sessionId;
    double ts = (double)longTickCount();
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId", requestId, alloc);
    params.AddMember("timestamp", ts, alloc);
    params.AddMember("encodedDataLength", (double)len, alloc);
    CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
    sendResourceEvent(evt, resource, "Network.loadingFinished", params, doc);

    if (!staged) {
        if (s->networkInFlight > 0) {
            --s->networkInFlight;
        }
        scheduleNetworkIdleCheck(wv);
    }
}

void NetworkDomain::onResourceFailed(WebView* wv, const std::string& requestId,
                                     Resource* resource)
{
    emitLoadingFailed(wv, requestId, "net::ERR_FAILED", false, resource);
}

bool NetworkDomain::shouldBlockUrl(CDPSession* s, const std::string& url,
                                   std::string& errorText)
{
    if (!s || !s->networkEnabled) {
        return false;
    }
    // Only real network (http/https) requests are subject to offline/blocking.
    // data:/about:/file: are not network transfers and load even when offline,
    // matching Chrome.
    bool isHttp =
        url.compare(0, 7, "http://") == 0 || url.compare(0, 8, "https://") == 0;
    if (!isHttp) {
        return false;
    }
    if (offlineForTarget(m_dispatcher, *s)) {
        errorText = "net::ERR_INTERNET_DISCONNECTED";
        return true;
    }
    for (const std::string& pat : s->networkBlockedUrls) {
        if (wildcardMatch(pat, url)) {
            errorText = "net::ERR_BLOCKED_BY_CLIENT";
            return true;
        }
    }
    return false;
}

bool NetworkDomain::shouldBlockRequest(WebView* wv, Resource* res,
                                       std::string& errorText)
{
    CDPSession* s = sessionForWebView(wv);
    if (!s || !res || !res->url()) {
        return false;
    }
    std::string url = res->url()->urlString()
                          ? res->url()->urlString()->toUTF8NonGCString()
                          : std::string();
    return shouldBlockUrl(s, url, errorText);
}

void NetworkDomain::emitLoadingFailed(WebView* wv, const std::string& requestId,
                                      const std::string& errorText,
                                      bool canceled,
                                      Optional<Resource*> resource)
{
    const bool staged = resource && resource->navigationEventOwner();
    if (staged) {
        retireNavigationForIdle(wv, resource.value());
    }
    CDPSession* s = sessionForResource(wv, resource);
    if (!s || !s->networkEnabled || requestId.empty()) {
        return;
    }
    const std::string& sessionId = s->sessionId;
    double ts = (double)longTickCount();
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value params(rapidjson::kObjectType);
    addStringMember(params, "requestId", requestId, alloc);
    params.AddMember("timestamp", ts, alloc);
    addStringMember(params, "type", (canceled || staged) ? "Document" : "Other",
                    alloc);
    addStringMember(params, "errorText", errorText, alloc);
    params.AddMember("canceled", canceled, alloc);
    CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
    sendResourceEvent(evt, resource, "Network.loadingFailed", params, doc);
    if (staged) {
        return;
    }

    // A blocked real request (offline / setBlockedURLs) that already counted
    // toward in-flight is now terminal; drop it so networkidle can settle. The
    // synthetic navigate-block path passes the document loaderId without a
    // prior requestWillBeSent (in-flight 0); the guard prevents underflow
    // there.
    if (s->networkInFlight > 0) {
        --s->networkInFlight;
    }
    scheduleNetworkIdleCheck(wv);
}

void NetworkDomain::applyExtraHTTPHeaders(WebView* wv, ResourceRequest* rr)
{
    CDPSession* s = sessionForWebView(wv);
    if (!s || s->extraHTTPHeaders.empty() || !rr) {
        return;
    }
    for (const auto& kv : s->extraHTTPHeaders) {
        rr->setRequestHeader(
            String::fromUTF8(kv.first.data(), kv.first.size()),
            String::fromUTF8(kv.second.data(), kv.second.size()));
    }
}

namespace {

    // Heap payload carried by the networkidle debounce Timer. Plain malloc (not
    // GC): freed by the handler when it fires (and on cancel via removeTimer in
    // scheduleNetworkIdleCheck before re-arming). `loaderGen` snapshots the
    // session loaderId when the timer was armed so a timer that survives a new
    // navigation is recognised as stale and ignored.
    struct NetworkIdleTimerData {
        CDPDispatcher* dispatcher;
        std::string sessionId;
        std::string loaderGen;
        uint64_t attachment;
    };

    // Build + send a Page.lifecycleEvent for a networkidle level from a timer
    // context (no current-session routing). frameId/loaderId come from the
    // resolved session; sessionId tags the event envelope.
    static void sendIdleLifecycle(CDPDispatcher* dispatcher, CDPSession* s,
                                  const std::string& sessionId,
                                  const char* name)
    {
        rapidjson::Document doc;
        rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
        rapidjson::Value params(rapidjson::kObjectType);
        addStringMember(params, "frameId", s->frameId, alloc);
        addStringMember(params, "loaderId", s->loaderId, alloc);
        params.AddMember("name", rapidjson::Value(name, alloc), alloc);
        params.AddMember("timestamp", (double)longTickCount(), alloc);
        CDPCommand evt(dispatcher, Optional<int64_t>(), sessionId, nullptr);
        evt.sendEvent("Page.lifecycleEvent", params, doc);
    }

} // namespace

// Static Timer callback: the 500ms quiescence window elapsed. Emit whichever
// networkidle level the current in-flight count permits and that has not yet
// fired for this navigation.
void NetworkDomain::onNetworkIdleTimer(void* data)
{
    NetworkIdleTimerData* td = static_cast<NetworkIdleTimerData*>(data);
    CDPDispatcher* dispatcher = td->dispatcher;
    std::string sessionId = td->sessionId;
    std::string loaderGen = td->loaderGen;
    uint64_t attachment = td->attachment;
    delete td;

    TargetContext* ctx = dispatcher->contextForSession(sessionId);
    if (!ctx || !ctx->session) {
        return;
    }
    CDPSession* s = ctx->session;
    // Do not let a detached session's timer announce a stale loader.
    if (s->loaderId != loaderGen ||
        s->navigationAttachmentGeneration != attachment) {
        return;
    }
    s->networkIdleTimerId = SIZE_MAX;
    if (!s->networkEnabled) {
        return;
    }
    s->checkIdleAfterNavigation = false;

    // networkAlmostIdle: <= 2 in-flight; networkIdle: 0 in-flight. Each once
    // per navigation. Emit almostIdle before idle (Chrome's order) when both
    // apply.
    const int inFlight =
        s->networkInFlight + (s->networkIdleNavigation ? 1 : 0);
    if (inFlight <= 2 && !s->networkAlmostIdleEmitted) {
        s->networkAlmostIdleEmitted = true;
        sendIdleLifecycle(dispatcher, s, sessionId, "networkAlmostIdle");
    }
    if (inFlight == 0 && !s->networkIdleEmitted) {
        s->networkIdleEmitted = true;
        sendIdleLifecycle(dispatcher, s, sessionId, "networkIdle");
    }
}

void NetworkDomain::resetNetworkIdle(WebView* wv)
{
    CDPSession* s = sessionForWebView(wv);
    if (!s) {
        return;
    }
    if (s->networkIdleTimerId != SIZE_MAX && wv->timer()) {
        wv->timer()->removeTimer(s->networkIdleTimerId);
        s->networkIdleTimerId = SIZE_MAX;
    }
    s->networkInFlight = 0;
    s->networkIdleNavigation = nullptr;
    s->checkIdleAfterNavigation = false;
    s->networkAlmostIdleEmitted = false;
    s->networkIdleEmitted = false;
}

void NetworkDomain::scheduleNetworkIdleCheck(WebView* wv)
{
    CDPSession* s = sessionForWebView(wv);
    if (!s || !s->networkEnabled) {
        return;
    }
    GlobalScope* gs = wv->mainBrowsingContext()
                          ? wv->mainBrowsingContext()->window()
                          : nullptr;
    if (!wv->timer() || !gs) {
        return;
    }

    // Nothing left to announce: both idle levels already fired this navigation.
    if (s->networkAlmostIdleEmitted && s->networkIdleEmitted) {
        return;
    }

    // Cancel any pending window: the in-flight count just changed, so the 500ms
    // quiescence must be measured from now. A newly started request (count went
    // up) thereby resets the debounce; a completion re-measures from
    // completion.
    if (s->networkIdleTimerId != SIZE_MAX) {
        wv->timer()->removeTimer(s->networkIdleTimerId);
        s->networkIdleTimerId = SIZE_MAX;
    }

    // Only arm when an idle level is currently reachable and still unannounced:
    // <= 2 in-flight enables networkAlmostIdle, 0 enables networkIdle. While
    // more than 2 are in flight (or both levels already fired) no timer runs;
    // the next completion that drops the count re-evaluates.
    const int inFlight =
        s->networkInFlight + (s->networkIdleNavigation ? 1 : 0);
    bool almostReachable = inFlight <= 2 && !s->networkAlmostIdleEmitted;
    bool idleReachable = inFlight == 0 && !s->networkIdleEmitted;
    if (!almostReachable && !idleReachable) {
        return;
    }

    NetworkIdleTimerData* td = new NetworkIdleTimerData();
    td->dispatcher = m_dispatcher;
    td->sessionId = s->sessionId;
    td->loaderGen = s->loaderId;
    td->attachment = s->navigationAttachmentGeneration;
    s->networkIdleTimerId = wv->timer()->addTimer(
        500, gs, &NetworkDomain::onNetworkIdleTimer, td, false);
}

void NetworkDomain::handleEnable(CDPCommand& cmd, const std::string&)
{
    if (paramBool(cmd, "enableDurableMessages", false) &&
        (!cmd.params() || !cmd.params()->HasMember("maxTotalBufferSize"))) {
        cmd.sendError(
            -32602,
            "maxTotalBufferSize is required with enableDurableMessages");
        return;
    }

    CDPSession* s = m_dispatcher->session();

    auto connection = cmd.connectionId();
    const bool wasDisabled = !s->networkEnabled;
    if (wasDisabled || s->navigationNetworkConnection != connection) {
        ++s->navigationNetworkGeneration;
        s->navigationNetworkConnection = connection;
    }
    s->networkEnabled = true;
    if (wasDisabled && s->checkIdleAfterNavigation) {
        scheduleNetworkIdleCheck(m_dispatcher->webView());
    }
    if (!s->documentFetchEnabled && s->attached &&
        !s->documentFetchAmbiguousAttachment && connection &&
        s->documentFetchConnection == connection.value() &&
        !cmd.sessionId().empty() && cmd.sessionId() == s->sessionId &&
        m_dispatcher->server()->isConnectionReadyForFetch(connection) &&
        s->documentFetchGeneration < std::numeric_limits<uint64_t>::max()) {
        ++s->documentFetchGeneration;
        s->documentFetchEnabled = true;
    }
    if (s->documentFetchEnabled && s->attached &&
        !s->documentFetchAmbiguousAttachment && connection &&
        s->documentFetchConnection == connection.value() &&
        !cmd.sessionId().empty() && cmd.sessionId() == s->sessionId &&
        m_dispatcher->server()->isConnectionReadyForFetch(connection)) {
        s->documentRequestInlineLimit = documentRequestLimit(
            cmd, "maxPostDataSize", CDPSession::maxDocumentRequestBytes, true);
        s->documentRequestResourceLimit = documentRequestLimit(
            cmd, "maxResourceBufferSize", CDPSession::maxDocumentRequestBytes);
        s->documentRequestTotalLimit =
            documentRequestLimit(cmd, "maxTotalBufferSize",
                                 CDPSession::maxDocumentRequestTotalBytes);
        for (auto& entry : s->documentRequestBodies) {
            auto& body = entry.second;
            if (body.bytes.size() + body.responseBytes >
                s->documentRequestResourceLimit) {
                evictDocumentRequestBody(*s, body);
            }
        }
        makeDocumentRequestRoom(*s, 0);
    }
    if (s->documentFetchEnabled && s->attached &&
        !s->documentFetchAmbiguousAttachment && connection &&
        s->documentFetchConnection == connection.value() &&
        !cmd.sessionId().empty() && cmd.sessionId() == s->sessionId &&
        m_dispatcher->server()->isConnectionReadyForFetch(connection)) {
        s->documentFetchResourceLimit =
            documentRequestLimit(cmd, "maxResourceBufferSize",
                                 CDPSession::maxDocumentFetchBodyBytes);
        s->documentFetchTotalLimit = documentRequestLimit(
            cmd, "maxTotalBufferSize", CDPSession::maxDocumentFetchTotalBytes);
        for (auto& entry : s->documentFetchBodies) {
            if (entry.second.bytes().size() > s->documentFetchResourceLimit) {
                evictDocumentFetchBody(*s, entry.second);
            }
        }
        makeDocumentFetchRoom(*s, 0);
    }
    cmd.sendResultEmpty();
}

bool NetworkDomain::hasDurableAuthority(const CDPSession& session,
                                        CDPCommand& cmd)
{
    auto connection = cmd.connectionId();
    if (session.durableRoot == CDPSession::BrowserRoot::None ||
        !session.attached || session.documentFetchAmbiguousAttachment ||
        cmd.sessionId().empty() || cmd.sessionId() != session.sessionId ||
        !connection || connection.value() != session.documentFetchConnection ||
        !m_dispatcher->server()->isConnectionReadyForFetch(connection, true)) {
        return false;
    }
    auto& initial = *m_dispatcher->initialContext()->session;
    return session.browserContextId == initial.browserContextId ||
           std::find(initial.browserContexts.begin(),
                     initial.browserContexts.end(),
                     session.browserContextId) != initial.browserContexts.end();
}

void NetworkDomain::handleConfigureDurableMessages(CDPCommand& cmd,
                                                   const std::string&)
{
    auto& session = *m_dispatcher->session();
    if (!hasDurableAuthority(session, cmd)) {
        cmd.sendError(-32000,
                      "Durable messages require a browser-root page session");
        return;
    }
    auto* params = cmd.params();
    for (const char* name : { "maxTotalBufferSize", "maxResourceBufferSize" }) {
        if (params && params->HasMember(name) &&
            (!(*params)[name].IsInt() || (*params)[name].GetInt() < 0)) {
            cmd.sendError(-32602, "Buffer sizes must be nonnegative integers");
            return;
        }
    }
    auto total = documentRequestLimit(cmd, "maxTotalBufferSize",
                                      CDPSession::maxDocumentFetchTotalBytes);
    if (!params || !params->HasMember("maxTotalBufferSize") || !total) {
        revokeDurableResponses(session);
    } else {
        ++session.durableGeneration;
        session.durableTotalLimit = total;
        session.durableResourceLimit =
            documentRequestLimit(cmd, "maxResourceBufferSize",
                                 CDPSession::maxDocumentFetchBodyBytes);
    }
    cmd.sendResultEmpty();
}

static bool ownsPageConditions(CDPCommand& cmd, const CDPSession& session,
                               CDPServer* server)
{
    if (session.targetType != "page" ||
        session.documentFetchAmbiguousAttachment ||
        cmd.sessionId() != session.sessionId ||
        !server->isConnectionReadyForFetch(cmd.connectionId())) {
        return false;
    }
    if (!cmd.sessionId().empty()) {
        return session.attached;
    }
    // Browser commands share the initial context, not its page overrides.
    return !server->isConnectionReadyForFetch(cmd.connectionId(), true);
}

void NetworkDomain::handleDisable(CDPCommand& cmd, const std::string&)
{
    CDPSession* s = m_dispatcher->session();
    if (s->networkOfflineConnection &&
        !ownsPageConditions(cmd, *s, m_dispatcher->server())) {
        cmd.sendErrorIfConnection(-32000, "A page session is required");
        return;
    }

    if (hasDurableAuthority(*s, cmd)) {
        revokeDurableResponses(*s);
    }
    s->networkEnabled = false;
    s->networkOfflineConnection = nullptr;
    s->networkConditionRules.clear();
    s->navigationNetworkConnection = nullptr;
    ++s->navigationNetworkGeneration;
    s->documentFetchEnabled = false;
    s->clearDocumentNetworkData();
    cmd.sendResultEmpty();
}

void NetworkDomain::handleSetCookie(CDPCommand& cmd, const std::string&)
{
    const auto* params = cmd.params();
    if (!hasStringParam(cmd, "name") || !hasStringParam(cmd, "value") ||
        (params->HasMember("url") && !hasStringParam(cmd, "url")) ||
        (params->HasMember("domain") && !hasStringParam(cmd, "domain")) ||
        (params->HasMember("path") && !hasStringParam(cmd, "path"))) {
        cmd.sendError(-32602, "Invalid cookie fields");
        return;
    }

    // Preserve embedded NULs until validation, before writing the jar record.
    auto cookieString = [params](const char* key) -> std::string {
        auto it = params->FindMember(key);
        if (it == params->MemberEnd()) {
            return {};
        }
        return { it->value.GetString(), it->value.GetStringLength() };
    };

    CookieEntry e;
    e.domain = cookieString("domain");
    e.path = cookieString("path");
    const auto url = cookieString("url");
    if (url.find('\0') != std::string::npos) {
        cmd.sendError(-32602, "Sanitizing cookie failed");
        return;
    }
    if (!url.empty()) {
        auto* target = new ResourceURL(url.c_str(), url.size());
        if (!target->isValid() || !target->isHTTPFamilyURL()) {
            cmd.sendError(-32602, "URL must have scheme http or https");
            return;
        }
        if (e.domain.empty()) {
            e.domain = target->hostname()->toUTF8NonGCString();
        }
        if (e.path.empty()) {
            e.path = defaultCookiePath(target->pathname()->toUTF8NonGCString());
        }
    } else if (e.domain.empty()) {
        cmd.sendError(
            -32602, "At least one of the url or domain needs to be specified");
        return;
    } else if (e.path.empty()) {
        e.path = "/";
    }

    e.name = cookieString("name");
    e.value = cookieString("value");
    auto hasControl = [](const std::string& field) {
        return std::any_of(field.begin(), field.end(), [](unsigned char c) {
            return c < 0x20 || c == 0x7f;
        });
    };
    if (hasControl(e.name) || hasControl(e.value) || hasControl(e.domain) ||
        hasControl(e.path) || e.name.find_first_of(";=") != std::string::npos ||
        e.value.find(';') != std::string::npos) {
        cmd.sendError(-32602, "Sanitizing cookie failed");
        return;
    }
    e.secure = paramBool(cmd, "secure", false);
    e.httpOnly = paramBool(cmd, "httpOnly", false);
    const double expires = paramNumber(cmd, "expires", 0);
    const bool expireAtEpoch = expires == 0 && hasNumber(cmd, "expires");
    // CDP's explicit epoch is in the past. The jar reserves zero for
    // session cookies, so use a nonzero past timestamp for removal.
    e.expires = expireAtEpoch ? 1 : static_cast<int64_t>(expires);
    // Chrome-specific fields.
    if (hasStringParam(cmd, "priority")) {
        std::string p = (*cmd.params())["priority"].GetString();
        if (p == "VeryLow" || p == "Low" || p == "Medium" || p == "High" ||
            p == "VeryHigh") {
            e.priority = p;
        } else {
            e.priority = "Medium";
        }
    }
    if (params->HasMember("sourceScheme")) {
        const auto& scheme = (*params)["sourceScheme"];
        if (scheme != "Unset" && scheme != "Secure" && scheme != "NonSecure") {
            cmd.sendError(-32602, "Invalid cookie source scheme");
            return;
        }
        e.sourceScheme = scheme.GetString();
    }
    if (params->HasMember("sourcePort")) {
        const auto& port = (*params)["sourcePort"];
        // CDP reserves -1 for an explicitly unspecified port.
        if (!port.IsInt() || (port.GetInt() != -1 &&
                              (port.GetInt() < 1 || port.GetInt() > 65535))) {
            cmd.sendError(-32602, "Invalid source port");
            return;
        }
        e.sourcePort = port.GetInt();
    }
    // The jar cannot address a partitioned cookie. Do not expire its
    // unpartitioned counterpart instead.
    const bool ok = !e.name.empty() && !e.domain.empty() &&
                    !(expireAtEpoch && cmd.params()->HasMember("partitionKey"));
    if (ok) {
        writeCookieLine(e);
    }
    rapidjson::Document doc;
    rapidjson::Value result(rapidjson::kObjectType);
    result.AddMember("success", ok, doc.GetAllocator());
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleSetCookies(CDPCommand& cmd, const std::string&)
{
    WebView* wv = m_dispatcher->webView();
    if (cmd.params() && cmd.params()->HasMember("cookies") &&
        (*cmd.params())["cookies"].IsArray()) {
        rapidjson::Value& cookies = (*cmd.params())["cookies"];
        std::string curHost = urlHost(currentUrl(wv));
        if (!writeCookieArray(cookies, curHost, std::string())) {
            cmd.sendError(-32602, "Invalid cookie fields");
            return;
        }
    }
    cmd.sendResultEmpty();
}

void NetworkDomain::handleGetCookies(CDPCommand& cmd, const std::string& method)
{
    std::vector<CookieEntry> all = readAllCookies();

    // Build the list of (host,path) filters. getAllCookies => none.
    std::vector<std::pair<std::string, std::string>> filters;
    if (method == "getCookies") {
        if (cmd.params() && cmd.params()->HasMember("urls") &&
            (*cmd.params())["urls"].IsArray() &&
            (*cmd.params())["urls"].Size() > 0) {
            rapidjson::Value& urls = (*cmd.params())["urls"];
            for (rapidjson::SizeType i = 0; i < urls.Size(); ++i) {
                if (urls[i].IsString()) {
                    std::string u = urls[i].GetString();
                    filters.push_back({ urlHost(u), urlPath(u) });
                }
            }
        } else {
            std::string u = currentUrl(m_dispatcher->webView());
            filters.push_back({ urlHost(u), urlPath(u) });
        }
    }

    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value arr(rapidjson::kArrayType);
    time_t now = time(nullptr);
    for (const CookieEntry& e : all) {
        if (e.expires != 0 && (int64_t)now > e.expires) {
            continue; // expired
        }
        bool include = filters.empty();
        for (const auto& f : filters) {
            if (cookieDomainMatches(e.domain, f.first) &&
                cookiePathMatches(e.path, f.second)) {
                include = true;
                break;
            }
        }
        if (include) {
            addCookieObject(arr, alloc, e);
        }
    }
    rapidjson::Value result(rapidjson::kObjectType);
    result.AddMember("cookies", arr, alloc);
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleDeleteCookies(CDPCommand& cmd, const std::string&)
{
    WebView* wv = m_dispatcher->webView();
    std::string name = paramString(cmd, "name");
    std::string domain, path;
    resolveTarget(cmd, wv, domain, path);
    std::string explicitDomain = paramString(cmd, "domain");
    bool domainWithoutPath =
        !explicitDomain.empty() && paramString(cmd, "url").empty() &&
        paramString(cmd, "path").empty() &&
        !(cmd.params() && cmd.params()->HasMember("partitionKey"));

    // Match against the jar and overwrite each match with a past expiry so
    // curl drops it. domain/path from resolveTarget pick the deletion key,
    // but the jar may store the domain with a leading '.', so match
    // loosely.
    std::vector<CookieEntry> all = readAllCookies();
    for (CookieEntry e : all) {
        if (e.name != name) {
            continue;
        }
        // CDP requires an exact domain when one is specified. An omitted
        // path imposes no path restriction for a domain-only deletion.
        if (domainWithoutPath ? e.domain != explicitDomain
                              : (!cookieDomainMatches(e.domain, domain) &&
                                 e.domain != domain)) {
            continue;
        }
        std::string cp = e.path.empty() ? "/" : e.path;
        if (!domainWithoutPath && cp != path) {
            continue;
        }
        e.expires = 1; // in the past => removal
        writeCookieLine(e);
    }
    cmd.sendResultEmpty();
}

static Optional<std::string> decodeUTF16Response(const std::string& bytes,
                                                 bool littleEndian)
{
    if (bytes.size() % 2) {
        return {};
    }
    // Reject malformed Unicode rather than losing bytes to replacement
    // characters. Keep both the stored body and decoded output bounded.
    std::u16string units;
    units.reserve(bytes.size() / 2);
    bool highSurrogate = false;
    size_t utf8Size = 0;
    for (size_t i = 0; i < bytes.size(); i += 2) {
        const auto first = static_cast<uint8_t>(bytes[i]);
        const auto second = static_cast<uint8_t>(bytes[i + 1]);
        char16_t unit =
            littleEndian ? (second << 8) | first : (first << 8) | second;
        if (i == 0 && unit == 0xFEFF) {
            continue;
        }
        if (i == 0 && unit == 0xFFFE) {
            return {};
        }
        if (highSurrogate) {
            if (unit < 0xDC00 || unit > 0xDFFF) {
                return {};
            }
            utf8Size += 4;
            highSurrogate = false;
        } else if (unit >= 0xD800 && unit <= 0xDFFF) {
            if (unit > 0xDBFF) {
                return {};
            }
            highSurrogate = true;
        } else {
            utf8Size += unit < 0x80 ? 1 : unit < 0x800 ? 2 : 3;
        }
        if (utf8Size > CDPSession::maxDocumentFetchBodyBytes) {
            return {};
        }
        units.push_back(unit);
    }
    if (highSurrogate) {
        return {};
    }
    return String::fromUTF16(units.data(), units.size())->toUTF8NonGCString();
}

void NetworkDomain::sendFetchBody(CDPCommand& cmd, const std::string& bytes,
                                  CDPResponseBodyEncoding encoding)
{
    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    using Encoding = CDPResponseBodyEncoding;
    Optional<std::string> decoded;
    if (encoding == Encoding::UTF16LE || encoding == Encoding::UTF16BE) {
        decoded = decodeUTF16Response(bytes, encoding == Encoding::UTF16LE);
    }
    const bool base64 = !decoded && encoding != Encoding::UTF8;
    if (decoded) {
        addStringMember(result, "body", decoded.value(), alloc);
    } else if (base64) {
        addStringMember(
            result, "body",
            cdpBase64Encode(reinterpret_cast<const uint8_t*>(bytes.data()),
                            bytes.size()),
            alloc);
    } else {
        addStringMember(result, "body", bytes, alloc);
    }
    result.AddMember("base64Encoded", base64, alloc);
    cmd.sendResultIfConnection(result, doc);
}

void NetworkDomain::handleGetResponseBody(CDPCommand& cmd, const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    std::string requestId = paramString(cmd, "requestId");
    if (requestId.empty()) {
        cmd.sendError(-32000,
                      "No data found for resource with given identifier");
        return;
    }

    if (requestId.compare(0, 4, "REQ-") == 0) {
        const unsigned long number =
            std::strtoul(requestId.c_str() + 4, nullptr, 10);
        if (number <= std::numeric_limits<uint32_t>::max() &&
            requestId == "REQ-" + std::to_string(number)) {
            if (m_durableResponses && s->networkEnabled &&
                hasDurableAuthority(*s, cmd)) {
                const auto& entries = m_durableResponses->entries;
                auto entry = entries.find(number);
                if (entry != entries.end() && entry->second.scope.matches(*s)) {
                    sendFetchBody(cmd, *entry->second.bytes,
                                  entry->second.encoding);
                    return;
                }
            }
            auto body = s->documentFetchBodies.find(number);
            if (body != s->documentFetchBodies.end()) {
                auto connection = cmd.connectionId();
                if (!connection ||
                    s->documentFetchConnection != connection.value() ||
                    !s->documentFetchEnabled || !s->attached ||
                    s->documentFetchAmbiguousAttachment ||
                    cmd.sessionId().empty() ||
                    cmd.sessionId() != s->sessionId ||
                    !m_dispatcher->server()->isConnectionReadyForFetch(
                        connection)) {
                    cmd.sendError(
                        -32000,
                        "No data found for resource with given identifier");
                    return;
                }
                const auto& record = body->second;
                if (record.evicted) {
                    cmd.sendError(
                        -32000,
                        "Request content was evicted from inspector cache");
                    return;
                }
                sendFetchBody(cmd, record.bytes(), record.encoding);
                return;
            }
        }
    }

    // Prefer the real bytes captured by the ResourceLoader hook (document
    // and subresources alike). base64-encode non-text payloads.
    auto bit = s->networkBodies.find(requestId);
    if (bit != s->networkBodies.end()) {
        const std::string& raw = bit->second;
        bool b64 = false;
        auto fit = s->networkBodyBase64.find(requestId);
        if (fit != s->networkBodyBase64.end()) {
            b64 = fit->second;
        }
        std::string body =
            b64 ? cdpBase64Encode(reinterpret_cast<const uint8_t*>(raw.data()),
                                  raw.size())
                : raw;
        rapidjson::Document doc;
        rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
        rapidjson::Value result(rapidjson::kObjectType);
        addStringMember(result, "body", body, alloc);
        result.AddMember("base64Encoded", b64, alloc);
        cmd.sendResult(result, doc);
        return;
    }

    if (requestId.compare(0, 4, "REQ-") == 0) {
        const unsigned long number =
            std::strtoul(requestId.c_str() + 4, nullptr, 10);
        if (number <= std::numeric_limits<uint32_t>::max() &&
            requestId == "REQ-" + std::to_string(number)) {
            cmd.sendError(-32000, "No resource with given identifier found");
            return;
        }
    }

    // Fallback: no captured bytes (e.g. data: navigation, which has no real
    // network request). A provisional or canceled request must never expose
    // the live document under a different ID.
    if (requestId.empty() || requestId != s->loaderId ||
        requestId != s->lastNavigationRequestId) {
        cmd.sendError(-32000,
                      "No data found for resource with given identifier");
        return;
    }
    std::string body;
    WebView* wv = m_dispatcher->webView();
    BrowsingContext* bc = wv ? wv->mainBrowsingContext() : nullptr;
    if (bc && bc->document() && bc->document()->documentElement()) {
        String* html;
        try {
            html = bc->document()->documentElement()->outerHTML();
        } catch (DOMException* e) {
            cmd.sendError(-32000, e->message()->toUTF8NonGCString().c_str());
            return;
        }
        if (html) {
            body = "<!DOCTYPE html>\n" + html->toUTF8NonGCString();
        }
    }
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    addStringMember(result, "body", body, alloc);
    result.AddMember("base64Encoded", false, alloc);
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleSearchInResponseBody(CDPCommand& cmd,
                                               const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    std::string requestId = paramString(cmd, "requestId");
    std::string query = paramString(cmd, "query");
    bool caseSensitive = paramBool(cmd, "caseSensitive", false);
    bool isRegex = paramBool(cmd, "isRegex", false);

    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    rapidjson::Value matches(rapidjson::kArrayType);

    Optional<const std::string*> bodyPtr;
    Optional<std::string> convertedBody;
    if (requestId.compare(0, 4, "REQ-") == 0) {
        const unsigned long number =
            std::strtoul(requestId.c_str() + 4, nullptr, 10);
        if (number <= std::numeric_limits<uint32_t>::max() &&
            requestId == "REQ-" + std::to_string(number)) {
            auto entry = s->documentFetchBodies.find(number);
            if (entry != s->documentFetchBodies.end()) {
                auto connection = cmd.connectionId();
                if (!connection ||
                    s->documentFetchConnection != connection.value() ||
                    !s->documentFetchEnabled || !s->attached ||
                    s->documentFetchAmbiguousAttachment ||
                    cmd.sessionId().empty() ||
                    cmd.sessionId() != s->sessionId ||
                    !m_dispatcher->server()->isConnectionReadyForFetch(
                        connection)) {
                    cmd.sendError(
                        -32000,
                        "No data found for resource with given identifier");
                    return;
                }
                const auto& record = entry->second;
                if (record.evicted) {
                    cmd.sendError(
                        -32000,
                        "Request content was evicted from inspector cache");
                    return;
                }
                using Encoding = CDPResponseBodyEncoding;
                if (record.encoding == Encoding::UTF16LE ||
                    record.encoding == Encoding::UTF16BE) {
                    convertedBody = decodeUTF16Response(
                        record.bytes(), record.encoding == Encoding::UTF16LE);
                }
                if (!convertedBody && record.encoding != Encoding::UTF8) {
                    // Search the same base64 representation returned by
                    // getResponseBody, not the raw bytes as decoded text.
                    convertedBody = cdpBase64Encode(
                        reinterpret_cast<const uint8_t*>(record.bytes().data()),
                        record.bytes().size());
                }
                bodyPtr =
                    convertedBody ? &convertedBody.value() : &record.bytes();
            }
        }
    }
    if (!bodyPtr) {
        auto bit = s->networkBodies.find(requestId);
        if (bit != s->networkBodies.end()) {
            bodyPtr = &bit->second;
        }
    }
    if (bodyPtr && !query.empty()) {
        const std::string& body = *bodyPtr.value();

        // Build the matcher: regex when isRegex, otherwise a literal
        // substring search. caseSensitive=false (default) lowercases both
        // sides / passes std::regex::icase. A malformed regex matches
        // nothing rather than erroring (best-effort, like Chrome's tolerant
        // behavior for clients).
        std::regex re;
        bool reValid = false;
        std::string needleLower = query;
        if (isRegex) {
            try {
                auto flags = std::regex::ECMAScript;
                if (!caseSensitive) {
                    flags |= std::regex::icase;
                }
                re = std::regex(query, flags);
                reValid = true;
            } catch (const std::regex_error&) {
                reValid = false;
            }
        } else if (!caseSensitive) {
            std::transform(needleLower.begin(), needleLower.end(),
                           needleLower.begin(), ::tolower);
        }

        // Walk the body line by line (1-based lineNumber, CDP convention).
        size_t start = 0;
        int lineNumber = 0;
        while (start <= body.size()) {
            size_t nl = body.find('\n', start);
            std::string line = (nl == std::string::npos)
                                   ? body.substr(start)
                                   : body.substr(start, nl - start);
            // Strip a trailing CR (CRLF line endings).
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            bool hit = false;
            if (isRegex) {
                hit = reValid && std::regex_search(line, re);
            } else if (caseSensitive) {
                hit = line.find(query) != std::string::npos;
            } else {
                std::string lineLower = line;
                std::transform(lineLower.begin(), lineLower.end(),
                               lineLower.begin(), ::tolower);
                hit = lineLower.find(needleLower) != std::string::npos;
            }

            if (hit) {
                rapidjson::Value m(rapidjson::kObjectType);
                m.AddMember("lineNumber", lineNumber, alloc);
                addStringMember(m, "lineContent", line, alloc);
                matches.PushBack(m, alloc);
            }

            if (nl == std::string::npos) {
                break;
            }
            start = nl + 1;
            lineNumber++;
        }
    }

    result.AddMember("result", matches, alloc);
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleGetRequestPostData(CDPCommand& cmd,
                                             const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    std::string requestId = paramString(cmd, "requestId");
    const auto connection = cmd.connectionId();
    const bool documentOwner =
        s->networkEnabled && s->documentFetchEnabled && s->attached &&
        !s->documentFetchAmbiguousAttachment && connection &&
        s->documentFetchConnection == connection.value() &&
        !cmd.sessionId().empty() && cmd.sessionId() == s->sessionId &&
        m_dispatcher->server()->isConnectionReadyForFetch(connection);
    if (requestId.compare(0, 4, "REQ-") == 0) {
        auto number = std::strtoul(requestId.c_str() + 4, nullptr, 10);
        if (number <= std::numeric_limits<uint32_t>::max() &&
            requestId == "REQ-" + std::to_string(number)) {
            auto entry = s->documentRequestBodies.find(number);
            if (entry != s->documentRequestBodies.end()) {
                const auto& record = entry->second;
                if (!documentOwner || record.bytes.empty()) {
                    cmd.sendError(-32000,
                                  "No post data available for the request");
                    return;
                }
                rapidjson::Document doc;
                auto& alloc = doc.GetAllocator();
                rapidjson::Value result(rapidjson::kObjectType);
                if (record.isUTF8) {
                    addStringMember(result, "postData", record.bytes, alloc);
                } else {
                    addStringMember(
                        result, "postData",
                        cdpBase64Encode(reinterpret_cast<const uint8_t*>(
                                            record.bytes.data()),
                                        record.bytes.size()),
                        alloc);
                }
                result.AddMember("base64Encoded", !record.isUTF8, alloc);
                cmd.sendResultIfConnection(result, doc);
                return;
            }
        }
    }
    auto it = s->networkRequestPostData.find(requestId);
    if (requestId.empty() || it == s->networkRequestPostData.end()) {
        if (documentOwner && !s->documentRequestBodies.empty()) {
            cmd.sendError(-32000, "No resource with given id was found");
            return;
        }
        // Chrome errors when the request had no body. Mirror that so
        // request.postData()/fetchPostData() behave as expected.
        cmd.sendError(-32000, "No post data available for the request");
        return;
    }
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    addStringMember(result, "postData", it->second, alloc);
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleSetExtraHTTPHeaders(CDPCommand& cmd,
                                              const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    // Store the headers on the session; the ResourceLoader network hook
    // (applyExtraHTTPHeaders) injects them into every real outgoing request
    // for this WebView.
    s->extraHTTPHeaders.clear();
    if (cmd.params() && cmd.params()->HasMember("headers") &&
        (*cmd.params())["headers"].IsObject()) {
        const rapidjson::Value& h = (*cmd.params())["headers"];
        for (auto m = h.MemberBegin(); m != h.MemberEnd(); ++m) {
            if (m->value.IsString()) {
                s->extraHTTPHeaders[m->name.GetString()] = m->value.GetString();
            }
        }
    }
    cmd.sendResultEmpty();
}

void NetworkDomain::handleEmulateNetworkConditions(CDPCommand& cmd,
                                                   const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    if (!ownsPageConditions(cmd, *s, m_dispatcher->server())) {
        cmd.sendErrorIfConnection(-32000, "A page session is required");
        return;
    }
    s->networkOfflineConnection = paramBool(cmd, "offline", false)
                                      ? cmd.connectionId()
                                      : Optional<uint64_t>();
    s->networkLatency = paramNumber(cmd, "latency", 0);
    s->networkDownloadThroughput = paramNumber(cmd, "downloadThroughput", -1);
    s->networkUploadThroughput = paramNumber(cmd, "uploadThroughput", -1);
    cmd.sendResultEmpty();
}

void NetworkDomain::handleEmulateNetworkConditionsByRule(CDPCommand& cmd,
                                                         const std::string&)
{
    CDPSession* s = m_dispatcher->session();
    auto connection = cmd.connectionId();
    // The dispatcher has one session per target. Use the existing unambiguous
    // document Fetch attachment rather than sharing rules between clients.
    if (cmd.sessionId().empty() || cmd.sessionId() != s->sessionId ||
        !s->attached || s->documentFetchAmbiguousAttachment || !connection ||
        s->documentFetchConnection != connection.value() ||
        !m_dispatcher->server()->isConnectionReadyForFetch(connection)) {
        cmd.sendErrorIfConnection(
            -32000, "An explicitly attached page session is required");
        return;
    }

    auto* params = cmd.params();
    if (!params || !params->HasMember("matchedNetworkConditions") ||
        !(*params)["matchedNetworkConditions"].IsArray()) {
        cmd.sendErrorIfConnection(-32602,
                                  "matchedNetworkConditions must be an array");
        return;
    }
    if (params->HasMember("offline") ||
        params->HasMember("emulateOfflineServiceWorker")) {
        cmd.sendErrorIfConnection(
            -32602, "Only offline conditions inside rules are supported");
        return;
    }
    const auto& conditions = (*params)["matchedNetworkConditions"];
    if (conditions.Size() > 64 ||
        conditions.Size() > std::numeric_limits<uint64_t>::max() -
                                s->networkConditionRuleCounter) {
        cmd.sendErrorIfConnection(-32602, "Too many network condition rules");
        return;
    }

    std::vector<NetworkConditionRule> rules;
    rules.reserve(conditions.Size());
    for (auto it = conditions.Begin(); it != conditions.End(); ++it) {
        const auto& condition = *it;
        if (!condition.IsObject() || !condition.HasMember("urlPattern") ||
            !condition["urlPattern"].IsString() ||
            (condition.HasMember("offline") &&
             !condition["offline"].IsBool())) {
            cmd.sendErrorIfConnection(
                -32602,
                "Each rule needs a URL pattern and an optional offline flag");
            return;
        }
        const auto hasNumber = [&condition](const char* name, double value) {
            auto member = condition.FindMember(name);
            return member != condition.MemberEnd() &&
                   member->value.IsNumber() &&
                   member->value.GetDouble() == value;
        };
        if (!hasNumber("latency", 0) || !hasNumber("downloadThroughput", -1) ||
            !hasNumber("uploadThroughput", -1) ||
            condition.MemberCount() !=
                (condition.HasMember("offline") ? 5u : 4u)) {
            cmd.sendErrorIfConnection(
                -32602, "Only offline rules without throttling are supported");
            return;
        }
        const auto& pattern = condition["urlPattern"];
        NetworkConditionRule rule;
        if (pattern.GetStringLength() > 2048 ||
            !parseNetworkConditionPattern(
                std::string(pattern.GetString(), pattern.GetStringLength()),
                rule)) {
            cmd.sendErrorIfConnection(-32602,
                                      "Unsupported HTTP(S) URL pattern");
            return;
        }
        rule.offline =
            condition.HasMember("offline") && condition["offline"].GetBool();
        rules.push_back(std::move(rule));
    }

    // A rejected replacement must leave the previous conditions intact.
    s->networkConditionRules = std::move(rules);
    rapidjson::Document doc;
    auto& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    rapidjson::Value ids(rapidjson::kArrayType);
    const std::string idPrefix = s->sessionId + "-rule-";
    for (size_t i = 0; i < s->networkConditionRules.size(); ++i) {
        const std::string id =
            idPrefix + std::to_string(++s->networkConditionRuleCounter);
        ids.PushBack(rapidjson::Value(id.c_str(), id.size(), alloc), alloc);
    }
    result.AddMember("ruleIds", ids, alloc);
    cmd.sendResultIfConnection(result, doc);
}

void NetworkDomain::handleSetBlockedURLs(CDPCommand& cmd, const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    s->networkBlockedUrls.clear();
    if (cmd.params() && cmd.params()->HasMember("urls") &&
        (*cmd.params())["urls"].IsArray()) {
        const rapidjson::Value& urls = (*cmd.params())["urls"];
        for (rapidjson::SizeType i = 0; i < urls.Size(); ++i) {
            if (urls[i].IsString()) {
                s->networkBlockedUrls.push_back(urls[i].GetString());
            }
        }
    }
    cmd.sendResultEmpty();
}

void NetworkDomain::handleSetCacheDisabled(CDPCommand& cmd, const std::string&)
{
    CDPSession* s = m_dispatcher->session();

    // Toggle the process HTTPCache between LOAD_NO_CACHE (bypass disk
    // cache) and LOAD_DEFAULT. The cache is process-wide, so the effect is
    // global even though the state is tracked per session. If HTTPCache is
    // not built or not available on this thread, fall through to an ack
    // (state stored).
    bool disabled = paramBool(cmd, "cacheDisabled", false);
    s->networkCacheDisabled = disabled;
#if defined(STARFISH_ENABLE_HTTPCACHE)
    WebView* wv = m_dispatcher->webView();
    if (wv) {
        Optional<HTTPCache*> cache = wv->starfish()->httpCache();
        if (cache) {
            cache.getValue()->setCacheMode(disabled ? HTTPCache::LOAD_NO_CACHE
                                                    : HTTPCache::LOAD_DEFAULT);
        }
    }
#endif
    cmd.sendResultEmpty();
}

void NetworkDomain::handleClearBrowserCache(CDPCommand& cmd, const std::string&)
{
    // Drop every cached HTTP response. No-op ack when HTTPCache is absent.
#if defined(STARFISH_ENABLE_HTTPCACHE)
    WebView* wv = m_dispatcher->webView();
    if (wv) {
        Optional<HTTPCache*> cache = wv->starfish()->httpCache();
        if (cache) {
            cache.getValue()->clear();
        }
    }
#endif
    cmd.sendResultEmpty();
}

void NetworkDomain::handleClearBrowserCookies(CDPCommand& cmd,
                                              const std::string&)
{
    // Expire every cookie in the shared curl jar (same backing store as the
    // Network/Storage cookie methods).
    clearAllCookies();
    cmd.sendResultEmpty();
}

void NetworkDomain::handleGetCertificate(CDPCommand& cmd, const std::string&)
{
    // TLS certificate chains are not collected by this engine. Return the
    // empty result shape Chrome uses when no certificate is known.
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    rapidjson::Value result(rapidjson::kObjectType);
    result.AddMember("tableNames", rapidjson::Value(rapidjson::kArrayType),
                     alloc);
    cmd.sendResult(result, doc);
}

void NetworkDomain::handleSetUserAgentOverride(CDPCommand& cmd,
                                               const std::string&)
{
    // Set the per-WebView custom user agent; navigator.userAgent and real
    // outgoing request User-Agent headers read this. Empty userAgent clears
    // the override (falls back to the built-in UA).
    std::string ua = paramString(cmd, "userAgent");
    WebView* wv = m_dispatcher->webView();
    if (wv) {
        wv->setCustomUserAgentString(String::fromUTF8(ua.c_str(), ua.size()));
    }
    cmd.sendResultEmpty();
}

void NetworkDomain::handleReplayXHR(CDPCommand& cmd, const std::string&)
{
    // Re-issuing a captured XHR is not supported; ack without action.
    cmd.sendResultEmpty();
}

void NetworkDomain::processMessage(CDPCommand& cmd, const std::string& method)
{
    static const CDPMethodHandler<NetworkDomain> handlers[] = {
        { "enable", &NetworkDomain::handleEnable },
        { "disable", &NetworkDomain::handleDisable },
        { "configureDurableMessages",
          &NetworkDomain::handleConfigureDurableMessages },
        { "setCookie", &NetworkDomain::handleSetCookie },
        { "setCookies", &NetworkDomain::handleSetCookies },
        { "getCookies", &NetworkDomain::handleGetCookies },
        { "getAllCookies", &NetworkDomain::handleGetCookies },
        { "deleteCookies", &NetworkDomain::handleDeleteCookies },
        { "getResponseBody", &NetworkDomain::handleGetResponseBody },
        { "searchInResponseBody", &NetworkDomain::handleSearchInResponseBody },
        { "getRequestPostData", &NetworkDomain::handleGetRequestPostData },
        { "setExtraHTTPHeaders", &NetworkDomain::handleSetExtraHTTPHeaders },
        { "emulateNetworkConditions",
          &NetworkDomain::handleEmulateNetworkConditions },
        { "emulateNetworkConditionsByRule",
          &NetworkDomain::handleEmulateNetworkConditionsByRule },
        { "setBlockedURLs", &NetworkDomain::handleSetBlockedURLs },
        { "setCacheDisabled", &NetworkDomain::handleSetCacheDisabled },
        { "clearBrowserCache", &NetworkDomain::handleClearBrowserCache },
        { "clearBrowserCookies", &NetworkDomain::handleClearBrowserCookies },
        { "getCertificate", &NetworkDomain::handleGetCertificate },
        { "setUserAgentOverride", &NetworkDomain::handleSetUserAgentOverride },
        { "replayXHR", &NetworkDomain::handleReplayXHR },
    };
    if (CDPHandlerFn<NetworkDomain> handler =
            findCDPMethodHandler(handlers, method)) {
        (this->*handler)(cmd, method);
        return;
    }
    // Any remaining Network.* method (setBypassServiceWorker etc.) is accepted
    // but has no backing implementation in this MVP.
    cmd.sendResultEmpty();
}

void NetworkDomain::emitNavigation(const std::string& sessionId,
                                   const std::string& url)
{
    // Non-intercepted path: request and response phases fire back to back.
    emitNavigationRequest(sessionId, url);
    emitNavigationResponse(sessionId, url);
}

void NetworkDomain::emitNavigationRequest(const std::string& sessionId,
                                          const std::string& url)
{
    CDPSession* s = m_dispatcher->session();
    if (!s->networkEnabled) {
        return;
    }

    // Chrome assigns the top-level document request a requestId equal to the
    // loaderId; puppeteer's isNavigationRequest() (requestId === loaderId &&
    // type === "Document") relies on this to associate the navigation response.
    // Match that so page.goto() resolves a non-null navigation response.
    std::string requestId = s->loaderId;
    // Record this as the latest navigation document request so getResponseBody
    // can serve the live document under it.
    s->lastNavigationRequestId = requestId;
    double ts = (double)longTickCount();

    // Network.requestWillBeSent
    {
        rapidjson::Document doc;
        rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
        rapidjson::Value params(rapidjson::kObjectType);
        addStringMember(params, "requestId", requestId, alloc);
        addStringMember(params, "loaderId", s->loaderId, alloc);
        addStringMember(params, "frameId", s->frameId, alloc);
        addStringMember(params, "documentURL", url, alloc);
        rapidjson::Value request(rapidjson::kObjectType);
        addStringMember(request, "url", url, alloc);
        request.AddMember("method", "GET", alloc);
        request.AddMember("headers", rapidjson::Value(rapidjson::kObjectType),
                          alloc);
        request.AddMember("initialPriority", "VeryHigh", alloc);
        request.AddMember("referrerPolicy", "strict-origin-when-cross-origin",
                          alloc);
        params.AddMember("request", request, alloc);
        rapidjson::Value initiator(rapidjson::kObjectType);
        initiator.AddMember("type", "other", alloc);
        params.AddMember("initiator", initiator, alloc);
        params.AddMember("type", "Document", alloc);
        params.AddMember("timestamp", ts, alloc);
        params.AddMember("wallTime", ts, alloc);
        params.AddMember("redirectHasExtraInfo", false, alloc);
        params.AddMember("hasUserGesture", false, alloc);
        CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
        evt.sendEvent("Network.requestWillBeSent", params, doc);
    }
}

void NetworkDomain::emitNavigationResponse(const std::string& sessionId,
                                           const std::string& url)
{
    CDPSession* s = m_dispatcher->session();
    if (!s->networkEnabled) {
        return;
    }
    std::string requestId = s->lastNavigationRequestId;
    double ts = (double)longTickCount();

    // Network.responseReceived
    {
        rapidjson::Document doc;
        rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
        rapidjson::Value params(rapidjson::kObjectType);
        addStringMember(params, "requestId", requestId, alloc);
        addStringMember(params, "loaderId", s->loaderId, alloc);
        addStringMember(params, "frameId", s->frameId, alloc);
        params.AddMember("timestamp", ts, alloc);
        params.AddMember("type", "Document", alloc);
        rapidjson::Value response(rapidjson::kObjectType);
        addStringMember(response, "url", url, alloc);
        response.AddMember("status", 200, alloc);
        response.AddMember("statusText", "OK", alloc);
        response.AddMember("headers", rapidjson::Value(rapidjson::kObjectType),
                           alloc);
        response.AddMember("mimeType", "text/html", alloc);
        response.AddMember("connectionReused", false, alloc);
        response.AddMember("connectionId", 0, alloc);
        response.AddMember("fromDiskCache", false, alloc);
        response.AddMember("fromServiceWorker", false, alloc);
        response.AddMember("encodedDataLength", 0, alloc);
        response.AddMember("securityState", "secure", alloc);
        params.AddMember("response", response, alloc);
        params.AddMember("hasExtraInfo", false, alloc);
        CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
        evt.sendEvent("Network.responseReceived", params, doc);
    }

    // Network.loadingFinished
    {
        rapidjson::Document doc;
        rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
        rapidjson::Value params(rapidjson::kObjectType);
        addStringMember(params, "requestId", requestId, alloc);
        params.AddMember("timestamp", ts, alloc);
        params.AddMember("encodedDataLength", 0, alloc);
        CDPCommand evt(m_dispatcher, Optional<int64_t>(), sessionId, nullptr);
        evt.sendEvent("Network.loadingFinished", params, doc);
    }
}

// --- Shared cookie-jar helpers (reused by the Storage domain) -----------

void NetworkDomain::appendAllCookies(rapidjson::Value& arr,
                                     rapidjson::Document::AllocatorType& alloc)
{
    std::vector<CookieEntry> all = readAllCookies();
    time_t now = time(nullptr);
    for (const CookieEntry& e : all) {
        if (e.expires != 0 && (int64_t)now > e.expires) {
            continue; // expired
        }
        addCookieObject(arr, alloc, e);
    }
}

bool NetworkDomain::writeCookieArray(const rapidjson::Value& cookies,
                                     const std::string& currentHost,
                                     const std::string& currentPath)
{
    if (!cookies.IsArray()) {
        return true;
    }
    for (rapidjson::SizeType i = 0; i < cookies.Size(); ++i) {
        const rapidjson::Value& cv = cookies[i];
        if (!cv.IsObject()) {
            continue;
        }
        // Validate sourcePort vs URL port: if both are specified they must
        // match (Chromium rejects mismatches with "Invalid cookie fields").
        if (cv.HasMember("sourcePort") && cv["sourcePort"].IsInt() &&
            cv.HasMember("url") && cv["url"].IsString()) {
            int sp = cv["sourcePort"].GetInt();
            std::string u = cv["url"].GetString();
            int urlP = urlPort(u);
            if (urlP != 0 && sp != 0 && sp != urlP) {
                return false;
            }
        }
        CookieEntry e = cookieFromJson(cv, currentHost, currentPath);
        if (!e.name.empty() && !e.domain.empty()) {
            writeCookieLine(e);
        }
    }
    return true;
}

void NetworkDomain::clearAllCookies()
{
    std::vector<CookieEntry> all = readAllCookies();
    for (CookieEntry e : all) {
        e.expires = 1; // in the past => removal
        writeCookieLine(e);
    }
}

void NetworkDomain::clearCookiesForHost(const std::string& host)
{
    if (host.empty()) {
        return;
    }
    std::vector<CookieEntry> all = readAllCookies();
    for (CookieEntry e : all) {
        if (!cookieDomainMatches(e.domain, host)) {
            continue;
        }
        e.expires = 1; // in the past => removal
        writeCookieLine(e);
    }
}

} // namespace Starfish

#endif
