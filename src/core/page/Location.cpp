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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/Location.h"
#if defined(STARFISH_ENABLE_SERVICE_WORKER)
#include "core/modules/serviceworker/RegistrationStore.h"
#include "core/modules/serviceworker/client/RegistrationManager.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif
#include "core/util/URL.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/page/HashChangeEvent.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLFormElement.h"
#include "core/extra/MimeType.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "platform/loader/ResourceURL.h"
#include "platform/loader/ResourceLoader.h"

#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/CDPDispatcher.h"
#include "core/cdp/CDPServer.h"
#endif

namespace Starfish {

Location::Location(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

ScriptBindingInstance* Location::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

ResourceURL* Location::url()
{
    return document()->documentURI();
}

String* Location::href()
{
    return url()->href();
}

String* Location::origin()
{
    return url()->origin();
}

String* Location::host()
{
    String* hostname = url()->hostname();
    String* port = url()->port();
    if (!port->equals(String::emptyString) &&
        !hostname->equals(String::emptyString)) {
        return (hostname->concat(String::fromUTF8(":")))->concat(port);
    } else {
        return hostname;
    }
}

String* Location::hostname()
{
    return url()->hostname();
}

String* Location::port()
{
    return url()->port();
}

String* Location::protocol()
{
    return url()->protocol();
}

String* Location::pathname()
{
    return url()->pathname();
}

String* Location::search()
{
    return url()->search();
}

String* Location::hash()
{
    return url()->hash();
}

// https://html.spec.whatwg.org/multipage/browsing-the-web.html#navigate-fragid
// A URL that has a fragment and is otherwise identical to the current
// document URL is a same-document fragment navigation: update the fragment,
// scroll to the target, and fire hashchange -- never reload. `replace()`
// already special-cases the literal "#..." input for this; this generalizes
// the check to any URL (relative or absolute) that resolves to "same
// document, different fragment" so setHref/assign get the same behavior.
bool Location::tryFragmentNavigate(ResourceURL* url)
{
    if (url->hash()->isEmpty()) {
        return false;
    }
    if (!url->serialize(true)->equals(
            document()->documentURI()->serialize(true))) {
        return false;
    }
    setHash(url->hash());
    return true;
}

void Location::setHref(String* newURL)
{
    ResourceURL* target =
        new ResourceURL(newURL, document()->baseURL()->urlString());
    if (tryFragmentNavigate(target)) {
        return;
    }
    setLocation(newURL, new ReferrerURL(document()->documentURI(),
                                        document()->referrerPolicy()));
}

void Location::setHost(String* newHost)
{
    ResourceURL* newUrl = url()->setHost(newHost);
    assign(newUrl);
}

void Location::setHostname(String* newHostname)
{
    ResourceURL* newUrl = url()->setHostname(newHostname);
    assign(newUrl);
}

void Location::setPort(String* newPort)
{
    ResourceURL* newUrl = url()->setPort(newPort);
    assign(newUrl);
}

void Location::setProtocol(String* newProtocol)
{
    ResourceURL* newUrl = url()->setProtocol(newProtocol);
    assign(newUrl);
}

void Location::setPathname(String* newPath, bool needRemovingDots)
{
    ResourceURL* newUrl = url()->setPathname(newPath, needRemovingDots);
    assign(newUrl);
}

void Location::setSearch(String* search, NavigationSource source)
{
    ResourceURL* newUrl = url()->setSearch(search);
    assign(newUrl, source);
}

void Location::setHash(String* search)
{
    ResourceURL* oldUrl = document()->documentURI();
    ResourceURL* newUrl = url()->setHash(search);
    document()->setDocumentURI(newUrl);
    String* str = newUrl->hash();
    if (str->length() > 1) {
        Element* e =
            document()->getElementById(str->substring(1, str->length() - 1));
        if (e) {
            e->scrollIntoView();
        }
    }

    if (*oldUrl != *newUrl) {
        String* eventName = String::createASCIIStringWithNoCopy("hashchange");
        HashChangeEventInit init;
        init.setOldURL(oldUrl->urlString());
        init.setNewURL(newUrl->urlString());
        HashChangeEvent* e = new HashChangeEvent(document()->executionContext(),
                                                 eventName, init);
        window()->dispatchEventByUA(e);
    }
}

void Location::setLocation(String* url, ReferrerURL* referrerURL,
                           NavigationSource source)
{
    assign(url, referrerURL, source);
}

void Location::assign(String* url)
{
    ResourceURL* r = new ResourceURL(url, document()->baseURL()->urlString());
    if (tryFragmentNavigate(r)) {
        return;
    }
    // Assigning the current URL loads it again.
    assign(r,
           new ReferrerURL(document()->documentURI(),
                           document()->referrerPolicy()),
           true);
}

void Location::assign(String* url, ReferrerURL* referrerURL,
                      NavigationSource source)
{
    ResourceURL* r = new ResourceURL(url, document()->baseURL()->urlString());
    assign(r, referrerURL, false, source);
}

static void navigateImpl(BrowsingContext* ctx, ResourceURL* url,
                         ReferrerURL* referrerURL, HistoryManagerAction action)
{
    if (url->isFileURL() &&
        !ctx->document()->executionContext()->allowLocalFileAccess(url)) {
        return;
    }
    if (ctx->isTopLevelBrowsingContext()) {
        ctx->webView()->navigateAsync(url, action, referrerURL);
    } else {
        struct Param : public gc {
            BrowsingContext* ctx;
            ResourceURL* url;
            ReferrerURL* referrerURL;
            HistoryManagerAction action;
        };
        Param* p = new Param;
        p->ctx = ctx;
        p->url = url;
        p->referrerURL = referrerURL;
        p->action = action;

        ctx->webView()->messageLoop()->addIdler(
            ctx->window(),
            [](size_t handle, void* data) {
                Param* p = (Param*)data;
                p->ctx->sourceElement()->navigate(p->url, p->action,
                                                  p->referrerURL);
            },
            p);
    }
}

void Location::assign(ResourceURL* url, NavigationSource source)
{
    assign(url,
           new ReferrerURL(document()->documentURI(),
                           document()->referrerPolicy()),
           false, source);
}

class HeaderResourceClient : public ResourceClient {
public:
    HeaderResourceClient(Location* location, ResourceURL* url,
                         ReferrerURL* referrerURL, bool force,
                         HistoryManagerAction action, Resource* res,
                         Location::NavigationSource source)
        : ResourceClient(res)
        , m_location(location)
        , m_url(url)
        , m_referrerURL(referrerURL)
        , m_force(force)
        , m_action(action)
        , m_source(source)
    {
    }

    // https://html.spec.whatwg.org/multipage/browsing-the-web.html#process-a-navigate-response
    virtual void didHeaderReceived(
        const std::unordered_map<std::string, std::string>& headers) override
    {
        auto itr = headers.find(HTTPHeaderMap::kContentDispoition);
        if (itr != headers.end()) {
            auto disposition = itr->second.substr(0, itr->second.find(';'));
            StringUtils::trimHTTPWhitespace(disposition);
            if (StringUtils::equalsIgnoreCase(disposition, "attachment")) {
                checkHeader(false, headers);
                return;
            }
        }

        itr = headers.find(HTTPHeaderMap::kContentType);
        if (itr != headers.end()) {
            String* mimetype =
                String::fromUTF8(itr->second.data(), itr->second.size());
            // A JSON response is shown as a text document, not downloaded;
            // https://html.spec.whatwg.org/multipage/browsing-the-web.html#navigate-text
            String* essence =
                MimeType::parseFromString(mimetype).stringWithoutParameter();
            bool isJSON = essence->equalsIgnoreCase("application/json") ||
                          essence->endsWith("+json", false);
            auto length = headers.find(HTTPHeaderMap::kContentLength);
            // Some form endpoints return an empty binary HEAD response even
            // when the GET response is a document. Let the form's GET proceed.
            bool emptyFormProbe =
                m_source == Location::NavigationSource::GetFormSubmission &&
                essence->equalsIgnoreCase("application/octet-stream") &&
                length != headers.end() && length->second == "0";
            if (!isJSON && !emptyFormProbe &&
                mimetype->contains("application", false)) {
                checkHeader(false, headers);
                return;
            }
        }

        checkHeader(true, headers);
    }

private:
    void checkHeader(
        bool isBrowsableContent,
        const std::unordered_map<std::string, std::string>& headers)
    {
        bool canNavigate = isBrowsableContent &&
                           (m_url->protocolKind() != ResourceURL::UNKNOWN);

        if (m_location->webView()->containsPublicWebViewHandler(
                ShouldOverrideUrlLoading)) {
            struct Param : public gc {
                ResourceURL* url;
                ReferrerURL* referrerURL;
                bool canNavigate;
                bool force;
            };
            Param* p = new Param();
            p->url = m_url;
            p->referrerURL = m_referrerURL;
            p->canNavigate = canNavigate;
            p->force = m_force;
            m_location->webView()->callPublicWebViewHandler(
                ShouldOverrideUrlLoading, (void*)p);
        } else {
            if (canNavigate) {
                if (m_force || !m_location->url()->urlString()->equals(
                                   m_url->urlString())) {
                    navigateImpl(m_location->document()->browsingContext(),
                                 m_url, m_referrerURL, m_action);
                }
            }
        }

        if (!isBrowsableContent &&
            m_location->webView()->containsPublicWebViewHandler(
                OnDownloadStart)) {
            struct Param {
                std::string url;
                std::string userAgent;
                std::string contentDisposition;
                std::string mimetype;
                long contentLength;
            };

            Param* p = new Param();
            p->url = m_url->urlString()->toUTF8NonGCString();
            p->userAgent = m_location->document()
                               ->webView()
                               ->userAgent()
                               ->toUTF8NonGCString();

            auto it = headers.find(HTTPHeaderMap::kContentDispoition);
            if (it != headers.end()) {
                p->contentDisposition = it->second;
            } else {
                p->contentDisposition = "";
            }

            it = headers.find(HTTPHeaderMap::kContentType);
            if (it != headers.end()) {
                p->mimetype = it->second;
            } else {
                p->mimetype = "";
            }

            it = headers.find(HTTPHeaderMap::kContentLength);
            if (it != headers.end()) {
                p->contentLength = atol(it->second.c_str());
            } else {
                p->contentLength = -1;
            }
            m_location->document()->webView()->callPublicWebViewHandler(
                OnDownloadStart, (void*)p);
        }
    }

private:
    Location* m_location;
    ResourceURL* m_url;
    ReferrerURL* m_referrerURL;
    bool m_force;
    HistoryManagerAction m_action;
    Location::NavigationSource m_source;
};

void Location::assign(ResourceURL* url, ReferrerURL* referrerURL, bool force,
                      NavigationSource source, HistoryManagerAction action)
{
    if (url->isFileURL() &&
        !document()->executionContext()->allowLocalFileAccess(url)) {
        return;
    }
#if defined(STARFISH_ENABLE_CDP)
    if (source == NavigationSource::AnchorClick) {
        if (auto* server = webView()->cdpServer()) {
            // Report the request during the click, not after the header check
            // decides whether to navigate the document.
            server->dispatcher()->emitAnchorNavigationRequested(
                document()->browsingContext(), url->urlString());
        }
    }
#endif
    // check whether the resource can be displayed
    HeaderResource* resource = document()->resourceLoader().fetchHeader(url);
    auto* client = new HeaderResourceClient(this, url, referrerURL, force,
                                            action, resource, source);
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
    // The service worker answers the navigation, maybe for a URL that the
    // network does not have, so there are no headers to check first.
    if (ServiceWorkerProcessManager::instance()
            ->registrationManager()
            ->matchRegistration(url->urlString())) {
        client->didHeaderReceived({});
        return;
    }
#endif
    resource->addResourceClient(client);

    RequestData* reqData = new RequestData();
    reqData->m_url = url;
    reqData->m_referrer = referrerURL;
    reqData->m_destination = RequestDestination::Document;
    reqData->m_syncLevel = RequestSyncLevel::NeverSync;
    reqData->m_method = String::createASCIIString("HEAD");
    reqData->m_mode = RequestMode::Navigate;
    // Not a request of any spec, so no service worker may see it.
    reqData->m_skipServiceWorker = true;

    resource->request(reqData, true);
}

void Location::replace(String* url)
{
    if (url->startsWith("#")) {
        setHash(url);
        return;
    }
    // A relative URL resolves against the base URL, as in assign().
    ResourceURL* r = new ResourceURL(url, document()->baseURL()->urlString());
    if (r->isValid() && ResourceURL::isValidURL(r->urlString())) {
        navigateImpl(document()->browsingContext(), r,
                     new ReferrerURL(document()->documentURI(),
                                     document()->referrerPolicy()),
                     HistoryManagerAction::Replace);
    }
}

void Location::reload(bool force)
{
    ResourceURL* newUrl = new ResourceURL(*url());
    // https://html.spec.whatwg.org/multipage/browsing-the-web.html#reload
    // It stays at the current session history entry.
    assign(newUrl,
           new ReferrerURL(document()->documentURI(),
                           document()->referrerPolicy()),
           force, NavigationSource::Other, HistoryManagerAction::Reload);
}
} // namespace Starfish
