/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "HTTPHeaderMap.h"
#include "HTTPRequest.h"
#include "HTTPResponse.h"
#include "HTTPTransaction.h"
#include "HTTPUtil.h"
#include "platform/network/curl/NetworkSharedResourceManager.h"
#include "platform/network/http/HTTPHeaderMap.h"
#include "core/modules/threading/Semaphore.h"
#include "core/modules/profiling/Profiling.h"

#include <atomic>

#ifdef STARFISH_WINDOWS
#include "WindowsSystemProxy.h"
#endif

namespace Starfish {

// Process-wide TLS verify override (CDP Security.setIgnoreCertificateErrors).
static std::atomic<bool> s_globalIgnoreSSLVerify(false);

void setGlobalIgnoreSSLVerify(bool b)
{
    s_globalIgnoreSSLVerify.store(b);
}

bool globalIgnoreSSLVerify()
{
    return s_globalIgnoreSSLVerify.load();
}

bool shouldIgnoreSSLVerify()
{
#if defined(STARFISH_IGNORE_SSL_VERIFYPEER) || defined(STARFISH_ENABLE_TEST)
    return true;
#else
    return s_globalIgnoreSSLVerify.load();
#endif
}

// A shipped build connects only through the proxy its embedder configures;
// curl would otherwise also follow http_proxy/https_proxy/no_proxy from the
// process environment. Test builds keep curl's environment handling.
static void applyProxy(CURL* curl, const std::string& proxyURL)
{
#if defined(STARFISH_ENABLE_TEST) || defined(STARFISH_MEDIA_PLAYBACK_TEST)
    if (proxyURL.size()) {
        curl_easy_setopt(curl, CURLOPT_PROXY, proxyURL.data());
    }
#else
    // An empty proxy string turns proxies off, and an explicit (empty)
    // no-proxy list keeps the environment's from applying.
    curl_easy_setopt(curl, CURLOPT_PROXY, proxyURL.data());
    curl_easy_setopt(curl, CURLOPT_NOPROXY, "");
#endif
}

HTTPTransaction::HTTPTransaction(CurlMultiRequestData* curlMultiRequestData)
    : m_httpRequest()
    , m_timeout(0)
    , m_curl(nullptr)
    , m_res(CURLE_OK)
    , m_redirectCount(0)
    , m_headerList(nullptr)
    , m_curlMultiRequestData(curlMultiRequestData)
    , m_procCB(nullptr)
    , m_procData(nullptr)
    , m_writeHeaderCB(nullptr)
    , m_writeHeaderData(nullptr)
    , m_writeCB(nullptr)
    , m_writeData(nullptr)
    , m_uploadBufferDataCB(nullptr)
    , m_uploadData(nullptr)
    , m_injectedCookies(nullptr)
    , m_credentialsExcluded(false)
    , m_inPreflightRequest(false)
    , m_isPreflightReqeustDone(false)
    , m_useHttp2(false)
#ifdef STARFISH_ENABLE_TEST
    , m_enableLog(false)
#endif
    , m_ignoreSSLVerify(shouldIgnoreSSLVerify())
{
}

HTTPTransaction::~HTTPTransaction()
{
}

void HTTPTransaction::preprocess()
{
    m_httpResponse.reset(new HTTPResponse());

    CurlHandleData cd =
        NetworkSharedResourceManager::getInstance()->getCurlHandleData(
            m_httpRequest->baseURL());
    m_curl = cd.curl;

    // curl_easy_reset does not clear the handle's private cookie engine, so a
    // reused cached handle may still hold cookies from an earlier transfer;
    // every transfer starts from a clean private store (credentialed ones are
    // reseeded from the master store in setupPrivateCookieEngine).
    curl_easy_setopt(m_curl, CURLOPT_COOKIELIST, "ALL");

#ifdef STARFISH_ENABLE_TEST
    const char* verbose = getenv("NETWORK_LOG_VERBOSE");
    if (verbose && strlen(verbose)) {
        m_enableLog = true;
    } else {
        m_enableLog = false;
    }
    if (m_enableLog) {
        curl_easy_setopt(m_curl, CURLOPT_VERBOSE, 1L);
    }
#endif

    if (m_ignoreSSLVerify) {
        curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }
#if defined(STARFISH_WINDOWS)
    // Some corporate HTTPS proxies issue certificates without revocation URLs.
    // Allow those connections while preserving chain and hostname verification.
#if defined(CURLSSLOPT_REVOKE_BEST_EFFORT)
    constexpr long sslOptions = CURLSSLOPT_REVOKE_BEST_EFFORT;
#else
    // The DALi SDK ships curl 7.66, which can only disable revocation checks
    // entirely.
    constexpr long sslOptions = CURLSSLOPT_NO_REVOKE;
#endif
    curl_easy_setopt(m_curl, CURLOPT_SSL_OPTIONS, sslOptions);
#endif
#if defined(STARFISH_ANDROID)
    STARFISH_ASSERT(getenv("STARFISH_CURL_CA_BUNDLE"));
    curl_easy_setopt(m_curl, CURLOPT_CAINFO, getenv("STARFISH_CURL_CA_BUNDLE"));
#endif
    if (m_useHttp2) {
        curl_easy_setopt(m_curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_0);
    } else {
        curl_easy_setopt(m_curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    }
    // Keep idle media-streaming connections alive between segment fetches
    // so the kernel doesn't silently lose them behind NATs/firewalls.
    curl_easy_setopt(m_curl, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(m_curl, CURLOPT_TCP_KEEPIDLE, 60L);
    curl_easy_setopt(m_curl, CURLOPT_TCP_KEEPINTVL, 30L);
    curl_easy_setopt(m_curl, CURLOPT_NOSIGNAL, 1L);
    if (m_timeout) {
        curl_easy_setopt(m_curl, CURLOPT_TIMEOUT_MS, m_timeout);
    } else {
        curl_easy_setopt(m_curl, CURLOPT_TIMEOUT_MS,
                         10 * 60 * 1000); // default timeout is 10min
    }

    // Referer is set by the engine per referrer policy, not by curl.
    // https://w3c.github.io/webappsec-referrer-policy/#set-requests-referrer-policy-on-redirect
    curl_easy_setopt(m_curl, CURLOPT_AUTOREFERER, 0L);
    curl_easy_setopt(m_curl, CURLOPT_NOPROGRESS, 0L);

    curl_easy_setopt(m_curl, CURLOPT_BUFFERSIZE, 1024 * 64);
#ifdef CURLOPT_UPLOAD_BUFFERSIZE
    curl_easy_setopt(m_curl, CURLOPT_UPLOAD_BUFFERSIZE, 1024 * 64);
#endif

    applyProxy(m_curl, m_proxyURL);

    // Enable all encoding (zlib, gzip)
    curl_easy_setopt(m_curl, CURLOPT_ACCEPT_ENCODING, "");

    if (m_curlMultiRequestData) {
#ifndef CURLPIPE_MULTIPLEX
/* This little trick will just make sure that we don't enable pipelining for
   libcurls old enough to not have this symbol. It is _not_ defined to zero in
   a recent libcurl header. */
#define CURLPIPE_MULTIPLEX 0
#endif
#if (CURLPIPE_MULTIPLEX > 0)
        /* wait for pipe connection to confirm */
        curl_easy_setopt(m_curl, CURLOPT_PIPEWAIT, 1L);
#endif
    }

    registerCurlHandlers();

    STARFISH_ASSERT(m_curl);
}

void HTTPTransaction::postprocess()
{
    STARFISH_ASSERT(m_curl);

#ifdef STARFISH_ENABLE_TEST
    printCurlRequestDump();
#endif

    // do not cache handle if request failed
    if (m_res != CURLE_OK) {
        curl_easy_cleanup(m_curl);
        m_curl = nullptr;
        return;
    }

    CurlHandleData cd = { m_curl, 0 };
    NetworkSharedResourceManager::getInstance()->cachingCurlHandleData(
        m_httpRequest->baseURL(), cd);

    m_curl = nullptr;
}

void HTTPTransaction::start()
{
    bool includeCredentials = m_httpRequest->includeCredentials();

    preprocess();

    if (m_ignoreSSLVerify) {
        curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(m_curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }
#if defined(STARFISH_ANDROID)
    STARFISH_ASSERT(getenv("STARFISH_CURL_CA_BUNDLE"));
    curl_easy_setopt(m_curl, CURLOPT_CAINFO, getenv("STARFISH_CURL_CA_BUNDLE"));
#endif
    curl_easy_setopt(m_curl, CURLOPT_FOLLOWLOCATION,
                     m_followsRedirects ? 1L : 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAXREDIRS, 128);
    // Fetch only follows redirects to HTTP(S) URLs; anything else is a
    // network error. https://fetch.spec.whatwg.org/#http-redirect-fetch
    // A request that must not be mixed content follows https only.
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(m_curl, CURLOPT_REDIR_PROTOCOLS_STR,
                     m_httpsRedirectsOnly ? "https" : "http,https");
#else
    curl_easy_setopt(m_curl, CURLOPT_REDIR_PROTOCOLS,
                     m_httpsRedirectsOnly ? CURLPROTO_HTTPS
                                          : CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(m_curl, CURLOPT_URL, m_httpRequest->url().data());
    m_credentialsExcluded = false;
    if (includeCredentials) {
        curl_easy_setopt(
            m_curl, CURLOPT_SHARE,
            NetworkSharedResourceManager::getInstance()->curlShareHandle());
        m_injectedCookies = NetworkSharedResourceManager::getInstance()
                                ->setupPrivateCookieEngine(m_curl);
    } else {
        curl_easy_setopt(m_curl, CURLOPT_SHARE,
                         NetworkSharedResourceManager::getInstance()
                             ->curlNonCookieShareHandle());
    }

    m_headerList = m_httpRequest->headers().generateCurlList();
    // Disable Expect: 100-contiune
    // https://gms.tf/when-curl-sends-100-continue.html
    if (m_httpRequest->method().compare("POST") == 0 ||
        m_httpRequest->method().compare("PUT") == 0) {
        if (m_httpRequest->headers().find(HTTPHeaderMap::kExpect) ==
            m_httpRequest->headers().headerMap().end()) {
            m_headerList = curl_slist_append(m_headerList, "Expect:");
        }
    }
    // POSTFIELDS otherwise invents a form content type, including for an
    // empty POST or a BufferSource. Fetch's body extraction selects the type.
    if ((m_httpRequest->method() == "POST" ||
         m_httpRequest->method() == "PATCH") &&
        !m_httpRequest->headers().containsIgnoringCase(
            HTTPHeaderMap::kContentType)) {
        m_headerList = curl_slist_append(m_headerList, "Content-Type:");
    }
    curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, m_headerList);

    if (m_httpRequest->method().compare("POST") == 0) {
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDSIZE,
                         m_httpRequest->entityBody().length());
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS,
                         m_httpRequest->entityBody().data());
    } else if (m_httpRequest->method().compare("GET") == 0) {
        curl_easy_setopt(m_curl, CURLOPT_HTTPGET, 1L);
    } else if (m_httpRequest->method().compare("HEAD") == 0) {
        curl_easy_setopt(m_curl, CURLOPT_NOBODY, 1L);
    } else if (m_httpRequest->method().compare("PUT") == 0) {
        curl_easy_setopt(m_curl, CURLOPT_UPLOAD, 1L);
        curl_easy_setopt(m_curl, CURLOPT_INFILESIZE_LARGE,
                         m_httpRequest->entityBody().length());
    } else if (m_httpRequest->method().compare("PATCH") == 0) {
        curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, "PATCH");
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDSIZE,
                         m_httpRequest->entityBody().length());
        curl_easy_setopt(m_curl, CURLOPT_POSTFIELDS,
                         m_httpRequest->entityBody().data());
    } else {
        curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST,
                         m_httpRequest->method().c_str());
    }
    m_httpRequest->setRequestTime(timestamp() / 1000);

    startRequest();
#if defined(STARFISH_ENABLE_CDP)
    if (m_measureEncodedResponseBody && m_res == CURLE_OK) {
        long version = 0;
        curl_off_t bytes = 0;
        // For HTTP/1, curl counts the final transfer's body after removing
        // chunk framing and before decoding its content encoding.
        if (curl_easy_getinfo(m_curl, CURLINFO_HTTP_VERSION, &version) ==
                CURLE_OK &&
            (version == CURL_HTTP_VERSION_1_0 ||
             version == CURL_HTTP_VERSION_1_1) &&
            curl_easy_getinfo(m_curl, CURLINFO_SIZE_DOWNLOAD_T, &bytes) ==
                CURLE_OK &&
            bytes >= 0) {
            m_encodedResponseBodyBytes = static_cast<uint64_t>(bytes);
        }
    }
#endif

    if (m_ignoreSSLVerify) {
        if (m_res == CURLE_RECV_ERROR) {
            // when gives CURLOPT_SSL_VERIFYHOST to curl,
            // we got CURLE_RECV_ERROR but connection was successful
            m_res = CURLE_OK;
        }
    }
    m_httpResponse->setResponseTime(timestamp() / 1000);

    updateTransactionStatus();
    if (includeCredentials && !m_credentialsExcluded) {
        // Publish Set-Cookie results (and server-side deletions) from this
        // transfer's private cookie engine into the master store.
        NetworkSharedResourceManager::getInstance()->mergeTransferCookies(
            m_curl, m_injectedCookies);
        m_injectedCookies = nullptr;
    }
    curl_slist_free_all(m_headerList);
    m_headerList = nullptr;
    postprocess();
}

// A CORS-preflight request carries no credentials, so curl must not send
// the URL's username and password either.
// https://fetch.spec.whatwg.org/#cors-preflight-fetch
static void setURLWithoutCredentials(CURL* curl, const std::string& url)
{
#if LIBCURL_VERSION_NUM >= 0x073E00
    if (url.find('@') != std::string::npos) {
        CURLU* parsed = curl_url();
        char* stripped = nullptr;
        bool ok =
            parsed &&
            curl_url_set(parsed, CURLUPART_URL, url.c_str(), 0) == CURLUE_OK &&
            curl_url_set(parsed, CURLUPART_USER, nullptr, 0) == CURLUE_OK &&
            curl_url_set(parsed, CURLUPART_PASSWORD, nullptr, 0) == CURLUE_OK &&
            curl_url_get(parsed, CURLUPART_URL, &stripped, 0) == CURLUE_OK;
        // An unparsable URL fails the request; curl copies the string.
        curl_easy_setopt(curl, CURLOPT_URL, ok ? stripped : "");
        curl_free(stripped);
        curl_url_cleanup(parsed);
        return;
    }
#endif
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
}

void HTTPTransaction::startPreFlightRequest()
{
    preprocess();

    curl_easy_setopt(m_curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(m_curl, CURLOPT_MAXREDIRS, 0);
    curl_easy_setopt(m_curl, CURLOPT_CUSTOMREQUEST, "OPTIONS");
    setURLWithoutCredentials(m_curl, m_httpRequest->url());
    curl_easy_setopt(m_curl, CURLOPT_SHARE,
                     NetworkSharedResourceManager::getInstance()
                         ->curlNonCookieShareHandle());
    curl_easy_setopt(m_curl, CURLOPT_COOKIEJAR, "");
    curl_easy_setopt(m_curl, CURLOPT_COOKIEFILE, "");

    curl_slist* list =
        m_httpRequest->headers().generateCurlListToPreflightRequest();

    std::string accessControlRequestMethod(
        HTTPHeaderMap::kAccessControlRequestMethod);
    accessControlRequestMethod.append(": ");
    accessControlRequestMethod.append(m_httpRequest->method());
    list = curl_slist_append(list, accessControlRequestMethod.data());

    auto accessControlRequestHeaders =
        m_httpRequest->headers().generateAccessControlRequestHeaders();
    list = curl_slist_append(list, accessControlRequestHeaders.data());

    curl_easy_setopt(m_curl, CURLOPT_HTTPHEADER, list);

    m_inPreflightRequest = true;

    startRequest();

    m_inPreflightRequest = false;
    m_isPreflightReqeustDone = true;

    updateTransactionStatus();

    curl_slist_free_all(list);
    list = nullptr;

    postprocess();
}

void HTTPTransaction::didReceiveHeader(const std::string& header)
{
    size_t pos = header.find(":");
    if (pos != std::string::npos) {
        std::string key = header.substr(0, pos);
        std::string value = header.substr(pos + 1);

        // Field values keep U+000B/U+000C as content, so trim only HTTP
        // whitespace (the X-Frame-Options check depends on this); see spec.
        StringUtils::trim(key);
        StringUtils::trimHTTPWhitespace(value);

        std::string converted = HTTPUtil::tryToConvertToHeaderMapString(key);
        m_httpResponse->headers().append(converted, value);
    }
}

void HTTPTransaction::updateTransactionStatus()
{
    if (m_curl) {
        long responseCode;
        curl_easy_getinfo(m_curl, CURLINFO_RESPONSE_CODE, &responseCode);
        m_httpResponse->setResponseCode(responseCode);
        curl_easy_getinfo(m_curl, CURLINFO_REDIRECT_COUNT, &m_redirectCount);
    }
}

void HTTPTransaction::updateLastLocationIfNeeds(const std::string& header)
{
    size_t pos = header.find(":");
    if (pos != std::string::npos) {
        std::string key = header.substr(0, pos);
        std::string value = header.substr(pos + 1);

        StringUtils::trim(key);
        StringUtils::trim(value);

        std::string converted = HTTPUtil::tryToConvertToHeaderMapString(key);
        if (converted == HTTPHeaderMap::kLocation) {
            m_httpResponse->setLastLocation(value);
            reduceRefererForRedirect(value);
        }
    }
}

#if LIBCURL_VERSION_NUM >= 0x073E00
static std::string curlURLPart(CURLU* url, CURLUPart part)
{
    std::string result;
    char* value = nullptr;
    if (curl_url_get(url, part, &value, CURLU_DEFAULT_PORT) == CURLUE_OK) {
        result = value;
        curl_free(value);
    }
    return result;
}
#endif

// curl re-sends our Referer on every redirect hop. Reduce it as the default
// strict-origin-when-cross-origin policy does for the new URL: the origin
// only when cross-origin, nothing on an https -> http downgrade. A
// "same-origin" policy sends nothing cross-origin.
// https://w3c.github.io/webappsec-referrer-policy/#set-requests-referrer-policy-on-redirect
// shortcut: stricter than unsafe-url, no-referrer-when-downgrade and
// origin-when-cross-origin ask for, and a Referer once dropped stays dropped
// when the chain returns to the origin; apply the request's own policy to
// each hop once the engine follows redirects.
void HTTPTransaction::reduceRefererForRedirect(const std::string& location)
{
    static const char kPrefix[] = "Referer:";
    for (curl_slist* item = m_headerList; item; item = item->next) {
        if (strncmp(item->data, kPrefix, sizeof(kPrefix) - 1)) {
            continue;
        }
        std::string referer(item->data + sizeof(kPrefix) - 1);
        StringUtils::trim(referer);
        if (referer.empty()) {
            return;
        }
        // An empty "Referer:" makes curl send no Referer at all; that is
        // also the answer when the URLs cannot be compared.
        std::string reduced = kPrefix;
#if LIBCURL_VERSION_NUM >= 0x073E00
        CURLU* from = curl_url();
        CURLU* to = curl_url();
        char* current = effectiveURL();
        // Setting a relative Location on a handle holding the current URL
        // resolves it against that URL.
        if (current &&
            curl_url_set(from, CURLUPART_URL, referer.c_str(), 0) ==
                CURLUE_OK &&
            curl_url_set(to, CURLUPART_URL, current, 0) == CURLUE_OK &&
            curl_url_set(to, CURLUPART_URL, location.c_str(), 0) == CURLUE_OK) {
            std::string fromScheme = curlURLPart(from, CURLUPART_SCHEME);
            std::string toScheme = curlURLPart(to, CURLUPART_SCHEME);
            bool sameOrigin = fromScheme == toScheme &&
                              curlURLPart(from, CURLUPART_HOST) ==
                                  curlURLPart(to, CURLUPART_HOST) &&
                              curlURLPart(from, CURLUPART_PORT) ==
                                  curlURLPart(to, CURLUPART_PORT);
            if (sameOrigin) {
                reduced.clear();
            } else if (!m_sameOriginReferrerPolicy &&
                       !(fromScheme == "https" && toScheme == "http")) {
                curl_url_set(from, CURLUPART_PATH, "/", 0);
                curl_url_set(from, CURLUPART_QUERY, nullptr, 0);
                curl_url_set(from, CURLUPART_FRAGMENT, nullptr, 0);
                curl_url_set(from, CURLUPART_USER, nullptr, 0);
                curl_url_set(from, CURLUPART_PASSWORD, nullptr, 0);
                char* origin = nullptr;
                if (curl_url_get(from, CURLUPART_URL, &origin, 0) ==
                    CURLUE_OK) {
                    reduced += " ";
                    reduced += origin;
                    curl_free(origin);
                }
            }
        }
        curl_url_cleanup(from);
        curl_url_cleanup(to);
#endif
        // curl reads the list again for each request. Rewrite in place; an
        // origin that would not fit leaves no Referer instead.
        if (!reduced.empty()) {
            if (reduced.size() > strlen(item->data)) {
                reduced.resize(sizeof(kPrefix) - 1);
            }
            memcpy(item->data, reduced.c_str(), reduced.size() + 1);
        }
        return;
    }
}

// A stored response's validators are those of its own URL; the request a
// redirect leads to is a fetch of another URL.
// https://www.rfc-editor.org/rfc/rfc9111#section-4.3.1
void HTTPTransaction::excludeValidatorsFromRemainingRedirects()
{
    for (curl_slist* item = m_headerList; item; item = item->next) {
        for (const char* name :
             { HTTPHeaderMap::kIfNoneMatch, HTTPHeaderMap::kIfModifiedSince }) {
            size_t length = strlen(name);
            if (!strncmp(item->data, name, length) &&
                item->data[length] == ':') {
                // curl sends no custom header without a value; the list is
                // read again for each request.
                item->data[length + 1] = '\0';
            }
        }
    }
}

// A tainted request origin serializes as "null".
// https://fetch.spec.whatwg.org/#serializing-a-request-origin
void HTTPTransaction::taintOriginForRemainingRedirects()
{
    m_httpRequest->headers().headerMap()[HTTPHeaderMap::kOrigin] = "null";
    static const char kTainted[] = "Origin: null";
    for (curl_slist* item = m_headerList; item; item = item->next) {
        size_t length = strlen(HTTPHeaderMap::kOrigin);
        // curl reads the list again for each request; a serialized origin
        // is never shorter than "null", so it is rewritten in place.
        if (!strncasecmp(item->data, HTTPHeaderMap::kOrigin, length) &&
            item->data[length] == ':' &&
            strlen(item->data) >= sizeof(kTainted) - 1) {
            memcpy(item->data, kTainted, sizeof(kTainted));
        }
    }
}

void HTTPTransaction::excludeCredentialsFromRemainingRedirects()
{
    if (!m_httpRequest->includeCredentials() || m_credentialsExcluded) {
        return;
    }
    m_credentialsExcluded = true;
    // The hops so far were credentialed, so their Set-Cookie results are
    // kept. Emptying the private store then leaves later hops without
    // cookies, and what they set is discarded with the store.
    NetworkSharedResourceManager::getInstance()->mergeTransferCookies(
        m_curl, m_injectedCookies);
    m_injectedCookies = nullptr;
    curl_easy_setopt(m_curl, CURLOPT_COOKIELIST, "ALL");
}

char* HTTPTransaction::effectiveURL()
{
    char* effectiveURL = nullptr;
    if (m_curl) {
        curl_easy_getinfo(m_curl, CURLINFO_EFFECTIVE_URL, &effectiveURL);
    }
    return effectiveURL;
}

void HTTPTransaction::registerCurlHandlers()
{
    applyProxy(m_curl, m_proxyURL);

    if (m_procCB) {
        curl_easy_setopt(m_curl, CURLOPT_XFERINFOFUNCTION, m_procCB);
    }

    if (m_procData) {
        curl_easy_setopt(m_curl, CURLOPT_XFERINFODATA, m_procData);
    }

    if (m_writeHeaderCB) {
        curl_easy_setopt(m_curl, CURLOPT_HEADERFUNCTION, m_writeHeaderCB);
    }

    if (m_writeHeaderData) {
        curl_easy_setopt(m_curl, CURLOPT_HEADERDATA, m_writeHeaderData);
    }

    if (m_writeCB) {
        curl_easy_setopt(m_curl, CURLOPT_WRITEFUNCTION, m_writeCB);
    }

    if (m_writeData) {
        curl_easy_setopt(m_curl, CURLOPT_WRITEDATA, m_writeData);
    }

    if (m_uploadBufferDataCB) {
        curl_easy_setopt(m_curl, CURLOPT_READFUNCTION, m_uploadBufferDataCB);
    }

    if (m_uploadData) {
        curl_easy_setopt(m_curl, CURLOPT_READDATA, m_uploadData);
    }
}

#ifdef STARFISH_WINDOWS
static bool resolveSystemProxyForURL(const char* url, const char* base,
                                     std::string& proxy)
{
    CURLU* parsed = curl_url();
    if (!parsed) {
        return false;
    }
    char* cleanURL = nullptr;
    const bool resolved =
        (!base || curl_url_set(parsed, CURLUPART_URL, base, 0) == CURLUE_OK) &&
        curl_url_set(parsed, CURLUPART_URL, url, 0) == CURLUE_OK &&
        curl_url_set(parsed, CURLUPART_USER, nullptr, 0) == CURLUE_OK &&
        curl_url_set(parsed, CURLUPART_PASSWORD, nullptr, 0) == CURLUE_OK &&
        curl_url_set(parsed, CURLUPART_FRAGMENT, nullptr, 0) == CURLUE_OK &&
        curl_url_get(parsed, CURLUPART_URL, &cleanURL, 0) == CURLUE_OK &&
        resolveWindowsSystemProxy(cleanURL, proxy);
    curl_free(cleanURL);
    curl_url_cleanup(parsed);
    return resolved;
}

bool HTTPTransaction::redirectKeepsSystemProxy(const std::string& location)
{
    if (!m_useSystemProxy) {
        return true;
    }
    // libcurl owns redirect replay and cannot safely change proxy mid-transfer.
    // Reject a hop that would send the request through the wrong route.
    std::string proxy;
    return resolveSystemProxyForURL(location.c_str(), effectiveURL(), proxy) &&
           proxy == m_proxyURL;
}
#endif

void HTTPTransaction::startRequest()
{
#ifdef STARFISH_WINDOWS
    if (m_useSystemProxy) {
        if (!resolveSystemProxyForURL(m_httpRequest->url().c_str(), nullptr,
                                      m_proxyURL)) {
            m_res = CURLE_COULDNT_RESOLVE_PROXY;
            return;
        }
        curl_easy_setopt(m_curl, CURLOPT_PROXY, m_proxyURL.c_str());
        curl_easy_setopt(m_curl, CURLOPT_NOPROXY, "");
    }
#endif
    if (m_curlMultiRequestData) {
        m_curlMultiRequestData->m_curl = m_curl;

        NetworkSharedResourceManager::getInstance()->appendPendingMultiRequest(
            httpRequest().baseURL(), m_curlMultiRequestData);

        // wait until end
        m_curlMultiRequestData->m_done->lock();
        m_res = m_curlMultiRequestData->m_result;
    } else {
        m_res = curl_easy_perform(m_curl);
    }
}

#ifdef STARFISH_ENABLE_TEST
void HTTPTransaction::printCurlRequestDump()
{
    if (m_enableLog) {
        STARFISH_LOG_INFO("==============Dump Request info==============");
        STARFISH_LOG_INFO("[Request url : %s]", m_httpRequest->url().data());
        double val = 0.0;
        CURLcode res;
        res = curl_easy_getinfo(m_curl, CURLINFO_SIZE_DOWNLOAD, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Data downloaded: %.0fbytes]", val);
        }

        res = curl_easy_getinfo(m_curl, CURLINFO_SIZE_UPLOAD, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Data uploaded: %.0fbytes]", val);
        }

        res = curl_easy_getinfo(m_curl, CURLINFO_TOTAL_TIME, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Total download time: %.5f sec]", val);
        }

        res = curl_easy_getinfo(m_curl, CURLINFO_SPEED_DOWNLOAD, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Average download speed: %.0f kbyte/sec]",
                              val / 1024);
        }

        res = curl_easy_getinfo(m_curl, CURLINFO_NAMELOOKUP_TIME, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Name lookup time: %.5f sec]", val);
        }

        res = curl_easy_getinfo(m_curl, CURLINFO_CONNECT_TIME, &val);
        if ((CURLE_OK == res) && (val > 0)) {
            STARFISH_LOG_INFO("[Connect time: %.5f sec]", val);
        }
        STARFISH_LOG_INFO("=============================================");
    }
}
#endif
} // namespace Starfish
