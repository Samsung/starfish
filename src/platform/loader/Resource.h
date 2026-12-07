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

#ifndef __StarfishResource__
#define __StarfishResource__

#include "core/util/URL.h"
#include "platform/loader/ResourceClient.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "platform/network/http/HTTPHeaderMap.h"

namespace Starfish {

class TextResource;
class RawTextResource;
class ImageResource;
class FontResource;
class ResourceLoader;
class ResourceRequest;
class DocumentResource;
class CDPSession;

class Resource : public gc {
    friend class NetworkDomain;
    friend class ResourceLoader;
    friend class ResourceWatcher;
    friend class ResourceLoaderTracer;

public:
    enum State {
        BeforeSend,
        Receiving,
        Finished,
        Failed,
        Canceled,
    };

    enum Type {
        ResourceType,
        ImageResourceType,
        TextResourceType,
        RawTextResourceType,
        FontResourceType,
    };

    Resource(ResourceURL* url, ResourceLoader* loader, bool isDocument = false)
        : m_isIncludedInComputingWindowOnLoadEvent(true)
        , m_isReferencedByAnoterResource(false)
        , m_isCanceledButContinueLoadingDueToCache(false)
        , m_isRequested(false)
        , m_isDocumentResource(isDocument)
        , m_state(BeforeSend)
        , m_url(url)
        , m_loader(loader)
        , m_resourceRequest(nullptr)
        , m_responseMimeType(String::emptyString)
        , m_requestErrorType(RequestErrorType::NoError)
    {
    }

    virtual ~Resource()
    {
    }

    virtual void prepare()
    {
        // FIXME : Move to the appropriate Fetching step.
        // https://fetch.spec.whatwg.org/#fetching
        if (m_resourceRequest != nullptr) {
            m_resourceRequest->setRequestHeader(
                String::createASCIIString(HTTPHeaderMap::kAccept,
                                          strlen(HTTPHeaderMap::kAccept)),
                String::createASCIIString("*/*"));
        }
    }

    virtual bool isTextResource()
    {
        return false;
    }

    virtual bool isRawTextResource()
    {
        return false;
    }

    virtual bool isImageResource()
    {
        return false;
    }

    virtual bool isFontResource()
    {
        return false;
    }

    TextResource* asTextResource()
    {
        STARFISH_ASSERT(isTextResource());
        return (TextResource*)this;
    }

    RawTextResource* asRawTextResource()
    {
        STARFISH_ASSERT(isRawTextResource());
        return (RawTextResource*)this;
    }

    ImageResource* asImageResource()
    {
        STARFISH_ASSERT(isImageResource());
        return (ImageResource*)this;
    }

    FontResource* asFontResource()
    {
        STARFISH_ASSERT(isFontResource());
        return (FontResource*)this;
    }

    void addResourceClient(ResourceClient* rc)
    {
        m_resourceClients.push_back(rc);
    }

    void addResourceClient(const GCVector<ResourceClient*>& rc)
    {
        m_resourceClients.insert(m_resourceClients.end(), rc.begin(), rc.end());
    }

    void removeResourceClient(ResourceClient* rc)
    {
        m_resourceClients.erase(
            std::find(m_resourceClients.begin(), m_resourceClients.end(), rc));
    }

    // Absent before the load is sent, once it has ended, and for a load that
    // never had a request: a resource-cache hit or a fetch refused unsent.
    Optional<ResourceRequest*> resourceRequest()
    {
        return m_resourceRequest;
    }

    ResourceURL* url()
    {
        return m_url;
    }

    String* responseMimeType()
    {
        return m_responseMimeType;
    }

    virtual void request(RequestData* requestData, bool allowCache);
    virtual void cancel();
    virtual void didHeaderReceived(
        const std::unordered_map<std::string, std::string>& headrs);
    virtual void didDataReceived(const char*, size_t length);
    virtual void didLoadFinished();
    virtual void didLoadFailed();
    bool keepsActiveDocument();
#if defined(STARFISH_ENABLE_CDP)
    // Network-layer completion notifications for the CDP Network hook. Called
    // from ResourceNetworkRequestClient at the moment the transport finishes /
    // errors -- independent of any later image-decode outcome, so CDP reports
    // the true network result. No-op unless CDP captured a requestId.
    void cdpNotifyNetworkFinished();
    void cdpNotifyNetworkFailed();
#endif
    virtual void didLoadCanceled();
    virtual void didCacheHit(Resource* cache)
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    virtual size_t contentSize()
    {
        return 0;
    }

    virtual Type type()
    {
        return Type::ResourceType;
    }

    ResourceLoader* loader()
    {
        return m_loader;
    }

    void pushIdlerHandle(size_t handle)
    {
        m_requstedIdlers.push_back(handle);
    }

    void removeIdlerHandle(size_t handle)
    {
        STARFISH_ASSERT(m_requstedIdlers.size());
        STARFISH_ASSERT(std::find(m_requstedIdlers.begin(),
                                  m_requstedIdlers.end(),
                                  handle) != m_requstedIdlers.end());
        m_requstedIdlers.erase(std::find(m_requstedIdlers.begin(),
                                         m_requstedIdlers.end(), handle));
    }

    void markThisResourceIsDoesNotAffectWindowOnLoad()
    {
        m_isIncludedInComputingWindowOnLoadEvent = false;
    }

    bool isThisResourceDoesAffectWindowOnLoad()
    {
        return m_isIncludedInComputingWindowOnLoadEvent;
    }

    bool isFaildToFetchResource()
    {
        return m_state == State::Failed;
    }

    bool isRequested()
    {
        return m_isRequested;
    }

    bool isFinished()
    {
        return m_state == State::Finished;
    }

    bool isReceiving()
    {
        return m_state == State::Receiving;
    }

    State state()
    {
        return m_state;
    }

    RequestErrorType requestErrorType()
    {
        return m_requestErrorType;
    }

protected:
#if defined(STARFISH_ENABLE_CDP)
    // requestId assigned by the CDP Network hook when this resource was
    // requested while CDP Network is enabled. Empty otherwise. Carried across
    // the response/data/finished phases so all events share one id.
    struct NavigationEventOwner {
        CDPSession* session;
        uint64_t connection;
        uint64_t generation;
        uint64_t attachment;
        bool pageOwnsLoader;
    };
    Optional<NavigationEventOwner*> navigationEventOwner();
    std::string m_cdpRequestId;
    bool m_cdpResponseEmitted = false;
#endif
    bool m_isIncludedInComputingWindowOnLoadEvent : 1;
    bool m_isReferencedByAnoterResource : 1;
    bool m_isCanceledButContinueLoadingDueToCache : 1;
    bool m_isRequested : 1;
    bool m_isDocumentResource : 1;

    State m_state;
    ResourceURL* m_url;
    ResourceLoader* m_loader;
    ResourceRequest* m_resourceRequest;
    String* m_responseMimeType;
    RequestErrorType m_requestErrorType;
    GCVector<ResourceClient*> m_resourceClients;
    GCVector<size_t> m_requstedIdlers;
};

class DocumentResource final : public Resource {
    friend class Resource;
    friend class NetworkDomain;

public:
    DocumentResource(ResourceURL* url, ResourceLoader* loader)
        : Resource(url, loader, true)
    {
    }

private:
#if defined(STARFISH_ENABLE_CDP)
    Optional<NavigationEventOwner> m_navigationEventOwner;
#endif
    bool m_keepActiveDocument = false;
};

#if defined(STARFISH_ENABLE_CDP)
inline Optional<Resource::NavigationEventOwner*>
Resource::navigationEventOwner()
{
    if (m_isDocumentResource) {
        auto& owner =
            static_cast<DocumentResource*>(this)->m_navigationEventOwner;
        if (owner) {
            return &owner.value();
        }
    }
    return {};
}
#endif

class ResourceNetworkRequestClient : public ResourceRequestClient {
public:
    ResourceNetworkRequestClient(Resource* resource)
        : m_resource(resource)
    {
    }

    virtual void onReadyStateChange(ResourceRequest* request,
                                    bool isExplicitAction) override
    {
        if (request->readyState() == ReadyState::HeadersReceived) {
            m_resource->didHeaderReceived(request->responseHeaderMap());
        }
    }

    virtual void onProgressEvent(ResourceRequest* request,
                                 bool isExplicitAction) override
    {
        if (request->progressState() == ProgressState::Load) {
            m_resource->didDataReceived(request->response().data(),
                                        request->response().size());
#if defined(STARFISH_ENABLE_CDP)
            // The transport has delivered the full body; report it to CDP now,
            // before didLoadFinished (which for images defers to async decode
            // and may end in didLoadFailed despite a successful HTTP fetch).
            m_resource->cdpNotifyNetworkFinished();
#endif
            m_resource->didLoadFinished();
        } else if (request->progressState() == ProgressState::InError) {
#if defined(STARFISH_ENABLE_CDP)
            m_resource->cdpNotifyNetworkFailed();
#endif
            m_resource->didLoadFailed();
        } else if (request->progressState() == ProgressState::TimeOut) {
#if defined(STARFISH_ENABLE_CDP)
            m_resource->cdpNotifyNetworkFailed();
#endif
            m_resource->didLoadFailed();
        }
    }

protected:
    Resource* m_resource;
};
} // namespace Starfish

#endif
