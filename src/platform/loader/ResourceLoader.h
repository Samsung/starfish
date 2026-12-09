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

#ifndef __StarfishResourceLoader__
#define __StarfishResourceLoader__

#include "binding/DocumentHoldable.h"
#include "platform/loader/Resource.h"
#include "platform/loader/TextResource.h"
#include "platform/loader/RawTextResource.h"
#include "platform/loader/ImageResource.h"
#include "platform/loader/FontResource.h"
#include "platform/loader/HeaderResource.h"
#include "core/modules/profiling/Profiling.h"

namespace Starfish {

#if defined(STARFISH_ENABLE_CDP)
class NavigationObserver;
#endif

class ResourceCacheData : public gc {
public:
    friend class ResourceLoader;
    Resource* m_resource;
    uint64_t m_lastUsedTime; // stores tick count
};

class ResourceLoader : public gc, public DocumentHoldable {
    friend class Resource;
    friend class ImageResource;
    friend class DocumentOnLoadChecker;
    friend class ResourceAliveChecker;
    friend class ResourceLoaderTracer;

public:
    enum LoadProgressState { Normal, ParsingEnd, DomContentLoaded };
    ResourceLoader(Document* doc);

    Resource* fetch(ResourceURL* url);
    TextResource* fetchText(ResourceURL* url,
                            String* preferredEncoding = String::emptyString);
    RawTextResource* fetchClassicScript(ResourceURL* url, String* charset);
    RawTextResource* fetchModuleScript(ResourceURL* url);
    ImageResource* fetchImage(ResourceURL* url);
    FontResource* fetchFont(ResourceURL* url);
    HeaderResource* fetchHeader(ResourceURL* url);

#if defined(STARFISH_ENABLE_CDP)
    void observeDocumentLoad(NavigationObserver* observer)
    {
        m_cdpLoadObserver = observer;
    }
#endif

    void markDocumentOpenState();
    void trackDocumentResource(Resource* resource);
    void notifyEndParseDocument()
    {
        decreasePendingResourceCountWhileDocumentOpening();
    }

    void clear()
    {
        cancelAllOfPendingRequests();
        m_imageResourceCache.clear();
        m_imageResourceCacheLRUList.clear();
        m_isDocumentInOpenState = false;
    }

    // Unlike clear(), leaves in-flight requests alone: evicts only the
    // URL -> decoded-ImageResource lookup table so a subsequent fetch of
    // the same URL decodes fresh instead of reusing the cache-hit path
    // (see requestResourcePreprocess/cacheHit), which otherwise copies the
    // old resource's devicePixelRatio-pinned decode into the new one.
    void clearImageResourceCache()
    {
        m_imageResourceCache.clear();
        m_imageResourceCacheLRUList.clear();
    }

    void cachePruning(); // this function uses iterateChildFrameBox. only call
                         // after rendering!
    void notifyImageResourceActiveState(ImageResource* res);

    bool isDocumentInOpenState()
    {
        return m_isDocumentInOpenState;
    }

    uint64_t documentOpenTime()
    {
        return m_documentOpenTime;
    }

    void updateDocumentOpenTime()
    {
        m_documentOpenTime = timestamp();
    }

    void increasePendingResourceCountWhileDocumentOpening();
    void decreasePendingResourceCountWhileDocumentOpening();
    void decreasePendingResourceCountFromDescendant();

    void resetLoadProgress();
    void startLoadProgressTracking();
    void setLoadProgressState(LoadProgressState state);
    void updateLoadProgress();

private:
    void cancelAllOfPendingRequests();
    void cacheHit(Resource* org, Resource* now, RequestSyncLevel syncLevel);
    // return value means cache hit
    bool requestResourcePreprocess(Resource* res, RequestSyncLevel syncLevel);
    void fireDocumentOnLoadEventIfNeeded();
#if defined(STARFISH_ENABLE_CDP)
    Optional<NavigationObserver*> m_cdpLoadObserver;
#endif
    bool m_isDocumentInOpenState;
    uint64_t m_documentOpenTime;
    size_t m_pendingResourceCountWhileDocumentOpening;
    GCVector<Resource*> m_currentLoadingResources;
    GCUnorderedMap<UTF8String, ResourceCacheData> m_fontResourceCache;
    GCUnorderedMap<UTF8String, ResourceCacheData> m_imageResourceCache;
    GCVector<Resource*> m_imageResourceCacheLRUList;
    size_t m_resourceCacheSize;
    uint64_t m_downloadedResourceContentSize; // This variable actually contains
                                              // content size of Resource.
    size_t m_loadProgress;
    LoadProgressState m_loadProgressState;
};
} // namespace Starfish

#endif
