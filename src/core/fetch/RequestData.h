/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishRequestData__
#define __StarfishRequestData__

namespace Starfish {

// NOTE: consider extracting enums from ResourceRequest

class Request;
class ResourceURL;

enum class MethodType {
    UNKNOWN,
    GET,
    HEAD,
    POST,
    PUT,
    DELETE_METHOD,
    CONNECT,
    OPTIONS,
    TRACE,
    PATCH,
    TRACK
};

// https://fetch.spec.whatwg.org/#concept-request-mode
// A request has an associated mode, which is "same-origin", "cors", "no-cors",
// "navigate", or "websocket". Unless stated otherwise, it is "no-cors".
enum class RequestMode {
    SameOrigin,
    CORS,
    NoCORS,
    Navigate,
    Websocket,
};

enum class RequestCredentials {
    Omit,
    SameOrigin,
    Include,
};

enum class RequestCache {
    Default,
    NoStore,
    Reload,
    NoCache,
    ForceCache,
    OnlyIfCached,
};

enum class RequestRedirect {
    Follow,
    Error,
    Manual,
};

enum class RequestDestination {
    Empty,
    Audio,
    AudioWorkLet,
    Document,
    Embed,
    Font,
    Image,
    Manifest,
    Object,
    PaintWorkLet,
    Report,
    Script,
    ServiceWorker,
    SharedWorker,
    Style,
    Track,
    Video,
    Worker,
    Xslt,
};

// RequestSyncLevel is used as the synchronous-flag
enum class RequestSyncLevel {
    SyncIfAlreadyLoaded,
    NeverSync,
    AlwaysSync,
};

// https://fetch.spec.whatwg.org/#concept-request-response-tainting
enum class ResponseTainting {
    Basic,
    Cors,
    Opaque,
};

class RequestData : public gc {
    // TODO: encapsulate class members
public:
    RequestData();

    String* m_method;
    ReferrerURL* m_referrer;
    RequestMode m_mode;
    RequestCredentials m_credentials;
    RequestCache m_cache;
    RequestRedirect m_redirect;
    RequestDestination m_destination;
    RequestSyncLevel m_syncLevel;

    // https://fetch.spec.whatwg.org/#use-cors-preflight-flag
    bool m_useCorsPreflightFlag;
    // https://fetch.spec.whatwg.org/#unsafe-request-flag
    bool m_unsafeRequestFlag;
    // https://fetch.spec.whatwg.org/#request-service-workers-mode
    // True for "none": the request never reaches a service worker.
    bool m_skipServiceWorker;

    ResponseTainting m_responseTainting;

    String* m_integrity;
    bool m_keepalive;
    // https://fetch.spec.whatwg.org/#concept-request-reload-navigation-flag
    bool m_reloadNavigation;
    // https://fetch.spec.whatwg.org/#concept-request-history-navigation-flag
    bool m_historyNavigation;
#if defined(STARFISH_ENABLE_CDP)
    bool m_cdpClonedBody;
#endif
    ResourceURL* m_url;

    bool isSubresourceRequest();

    static MethodType methodTypeFromString(String* inputString);
    static String* methodTypeString(MethodType method);
    static RequestMode requestModeFromString(String* inputString);
    static RequestCredentials requestCredentialsFromString(String* inputString);
    static RequestCache requestCacheFromString(String* inputString);
    static String* requestCredentialsString(RequestCredentials credentials);
    static RequestRedirect requestRedirectFromString(String* inputString);
    static RequestDestination requestDestinationFromString(String* inputString);
    static String* requestDestinationString(RequestDestination destination);
};
} // namespace Starfish

#endif
