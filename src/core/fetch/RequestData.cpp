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

#include "StarfishConfig.h"
#include "core/fetch/RequestData.h"

namespace Starfish {

RequestData::RequestData()
    : m_method(String::createASCIIString("GET"))
    , m_referrer(new ReferrerURL(String::createASCIIString("about:client"),
                                 ReferrerPolicy::Empty))
    , m_mode(RequestMode::NoCORS)
    , m_credentials(RequestCredentials::SameOrigin)
    , m_cache(RequestCache::Default)
    , m_redirect(RequestRedirect::Follow)
    , m_destination(RequestDestination::Empty)
    , m_syncLevel(RequestSyncLevel::NeverSync)
    , m_useCorsPreflightFlag(false)
    , m_unsafeRequestFlag(false)
    , m_skipServiceWorker(false)
    , m_responseTainting(ResponseTainting::Basic)
    , m_integrity(String::emptyString)
    , m_keepalive(false)
    , m_reloadNavigation(false)
    , m_historyNavigation(false)
#if defined(STARFISH_ENABLE_CDP)
    , m_cdpClonedBody(false)
#endif
    , m_url(nullptr)
{
}

// https://fetch.spec.whatwg.org/#subresource-request
bool RequestData::isSubresourceRequest()
{
    // https://fetch.spec.whatwg.org/#subresource-request
    // The empty string is one of them: fetch(), XMLHttpRequest and so on.
    switch (m_destination) {
    case RequestDestination::Empty:
    case RequestDestination::Audio:
    case RequestDestination::AudioWorkLet:
    case RequestDestination::Font:
    case RequestDestination::Image:
    case RequestDestination::Manifest:
    case RequestDestination::PaintWorkLet:
    case RequestDestination::Script:
    case RequestDestination::Style:
    case RequestDestination::Track:
    case RequestDestination::Video:
    case RequestDestination::Xslt:
        return true;
        break;
    default:
        return false;
        break;
    }
}

MethodType RequestData::methodTypeFromString(String* input)
{
    String* upper = input->toASCIIUpper();
    if (upper->equals("GET")) {
        return MethodType::GET;
    } else if (upper->equals("HEAD")) {
        return MethodType::HEAD;
    } else if (upper->equals("POST")) {
        return MethodType::POST;
    } else if (upper->equals("PUT")) {
        return MethodType::PUT;
    } else if (upper->equals("DELETE")) {
        return MethodType::DELETE_METHOD;
    } else if (upper->equals("CONNECT")) {
        return MethodType::CONNECT;
    } else if (upper->equals("OPTIONS")) {
        return MethodType::OPTIONS;
    } else if (upper->equals("TRACE")) {
        return MethodType::TRACE;
    } else if (upper->equals("PATCH")) {
        return MethodType::PATCH;
    } else if (upper->equals("TRACK")) {
        return MethodType::TRACK;
    }
    return MethodType::UNKNOWN;
}

String* RequestData::methodTypeString(MethodType method)
{
    switch (method) {
    case MethodType::GET:
        return String::createASCIIString("GET");
    case MethodType::HEAD:
        return String::createASCIIString("HEAD");
    case MethodType::POST:
        return String::createASCIIString("POST");
    case MethodType::PUT:
        return String::createASCIIString("PUT");
    case MethodType::DELETE_METHOD:
        return String::createASCIIString("DELETE");
    case MethodType::CONNECT:
        return String::createASCIIString("CONNECT");
    case MethodType::OPTIONS:
        return String::createASCIIString("OPTIONS");
    case MethodType::TRACE:
        return String::createASCIIString("TRACE");
    case MethodType::PATCH:
        return String::createASCIIString("PATCH");
    case MethodType::TRACK:
        return String::createASCIIString("TRACK");
    default:
        return String::emptyString;
    }
}

RequestMode RequestData::requestModeFromString(String* inputString)
{
    if (inputString->equalsIgnoreCase("navigate")) {
        return RequestMode::Navigate;
    } else if (inputString->equalsIgnoreCase("same-origin")) {
        return RequestMode::SameOrigin;
    } else if (inputString->equalsIgnoreCase("no-cors")) {
        return RequestMode::NoCORS;
    } else if (inputString->equalsIgnoreCase("cors")) {
        return RequestMode::CORS;
    }
    return RequestMode::NoCORS;
}

RequestCredentials RequestData::requestCredentialsFromString(
    String* inputString)
{
    if (inputString->equalsIgnoreCase("omit")) {
        return RequestCredentials::Omit;
    } else if (inputString->equalsIgnoreCase("same-origin")) {
        return RequestCredentials::SameOrigin;
    } else if (inputString->equalsIgnoreCase("include")) {
        return RequestCredentials::Include;
    }
    return RequestCredentials::Omit;
}

String* RequestData::requestCredentialsString(RequestCredentials credentials)
{
    switch (credentials) {
    case RequestCredentials::Omit:
        return String::createASCIIString("omit");
    case RequestCredentials::SameOrigin:
        return String::createASCIIString("same-origin");
    case RequestCredentials::Include:
        return String::createASCIIString("include");
    default:
        return String::emptyString;
    }
}

RequestCache RequestData::requestCacheFromString(String* inputString)
{
    if (inputString->equalsIgnoreCase("default")) {
        return RequestCache::Default;
    } else if (inputString->equalsIgnoreCase("no-store")) {
        return RequestCache::NoStore;
    } else if (inputString->equalsIgnoreCase("reload")) {
        return RequestCache::Reload;
    } else if (inputString->equalsIgnoreCase("no-cache")) {
        return RequestCache::NoCache;
    } else if (inputString->equalsIgnoreCase("force-cache")) {
        return RequestCache::ForceCache;
    } else if (inputString->equalsIgnoreCase("only-if-cached")) {
        return RequestCache::OnlyIfCached;
    }
    return RequestCache::Default;
}

RequestRedirect RequestData::requestRedirectFromString(String* inputString)
{
    if (inputString->equalsIgnoreCase("follow")) {
        return RequestRedirect::Follow;
    } else if (inputString->equalsIgnoreCase("error")) {
        return RequestRedirect::Error;
    } else if (inputString->equalsIgnoreCase("manual")) {
        return RequestRedirect::Manual;
    }
    return RequestRedirect::Follow;
}

RequestDestination RequestData::requestDestinationFromString(
    String* inputString)
{
    if (inputString->equalsIgnoreCase("")) {
        return RequestDestination::Empty;
    } else if (inputString->equalsIgnoreCase("audio")) {
        return RequestDestination::Audio;
    } else if (inputString->equalsIgnoreCase("audioworklet")) {
        return RequestDestination::AudioWorkLet;
    } else if (inputString->equalsIgnoreCase("document")) {
        return RequestDestination::Document;
    } else if (inputString->equalsIgnoreCase("embed")) {
        return RequestDestination::Embed;
    } else if (inputString->equalsIgnoreCase("font")) {
        return RequestDestination::Font;
    } else if (inputString->equalsIgnoreCase("image")) {
        return RequestDestination::Image;
    } else if (inputString->equalsIgnoreCase("manifest")) {
        return RequestDestination::Manifest;
    } else if (inputString->equalsIgnoreCase("object")) {
        return RequestDestination::Object;
    } else if (inputString->equalsIgnoreCase("paintworklet")) {
        return RequestDestination::PaintWorkLet;
    } else if (inputString->equalsIgnoreCase("report")) {
        return RequestDestination::Report;
    } else if (inputString->equalsIgnoreCase("script")) {
        return RequestDestination::Script;
    } else if (inputString->equalsIgnoreCase("serviceworker")) {
        return RequestDestination::ServiceWorker;
    } else if (inputString->equalsIgnoreCase("sharedworker")) {
        return RequestDestination::SharedWorker;
    } else if (inputString->equalsIgnoreCase("style")) {
        return RequestDestination::Style;
    } else if (inputString->equalsIgnoreCase("track")) {
        return RequestDestination::Track;
    } else if (inputString->equalsIgnoreCase("video")) {
        return RequestDestination::Video;
    } else if (inputString->equalsIgnoreCase("worker")) {
        return RequestDestination::Worker;
    } else if (inputString->equalsIgnoreCase("xslt")) {
        return RequestDestination::Xslt;
    }
    return RequestDestination::Empty;
}

String* RequestData::requestDestinationString(RequestDestination destination)
{
    // https://fetch.spec.whatwg.org/#requestdestination
    switch (destination) {
    case RequestDestination::Empty:
        return String::emptyString;
    case RequestDestination::Audio:
        return String::createASCIIString("audio");
    case RequestDestination::AudioWorkLet:
        return String::createASCIIString("audioworklet");
    case RequestDestination::Document:
        return String::createASCIIString("document");
    case RequestDestination::Embed:
        return String::createASCIIString("embed");
    case RequestDestination::Font:
        return String::createASCIIString("font");
    case RequestDestination::Image:
        return String::createASCIIString("image");
    case RequestDestination::Manifest:
        return String::createASCIIString("manifest");
    case RequestDestination::Object:
        return String::createASCIIString("object");
    case RequestDestination::PaintWorkLet:
        return String::createASCIIString("paintworklet");
    case RequestDestination::Report:
        return String::createASCIIString("report");
    case RequestDestination::Script:
        return String::createASCIIString("script");
    case RequestDestination::ServiceWorker:
        return String::createASCIIString("serviceworker");
    case RequestDestination::SharedWorker:
        return String::createASCIIString("sharedworker");
    case RequestDestination::Style:
        return String::createASCIIString("style");
    case RequestDestination::Track:
        return String::createASCIIString("track");
    case RequestDestination::Video:
        return String::createASCIIString("video");
    case RequestDestination::Worker:
        return String::createASCIIString("worker");
    case RequestDestination::Xslt:
        return String::createASCIIString("xslt");
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return String::emptyString;
}
} // namespace Starfish
