/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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

#ifndef __Starfish__
#define __Starfish__

#include "StaticStrings.h"
#include "StoragePathProvider.h"

namespace Starfish {

class Thread;
class NativeImageData;
class LineBreakIteratorPool;
class Mutex;
class WorkerManager;
class Profiler;
class StorageNamespace;
class CounterStyle;
class BroadcastChannelRegistry;

#if defined(STARFISH_ENABLE_HTTPCACHE)
class HTTPCache;
#endif

#ifndef BDWGC_FREE_SPACE_DIVISOR
#define BDWGC_FREE_SPACE_DIVISOR 12
#endif

enum class StarfishRendererType {
    kOpenGL,
    kSoftware,
    kHeadless,
};

struct StarfishConfiguration {
    const char* storageDirectoryPath = nullptr;
    unsigned char gcFrequency = BDWGC_FREE_SPACE_DIVISOR;
    bool isThreadMode = false;
    const char* backend = nullptr;
    StarfishRendererType rendererType = StarfishRendererType::kOpenGL;
};

// ctor of Starfish class is NOT THREAD-SAFE
class Starfish : public gc {
    friend class AtomicString;
    friend class StaticStrings;
    friend class WebView;
    friend class HTMLDocument; // m_caseInsensitiveAttrSet
public:
    Starfish(const StarfishConfiguration& config);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    void destroy();

    // NOTE we can check aliveness with !!m_staticStrings
    // since GC_FREE(<starfish>) clear Starfish instance memory
    bool isAlive() const
    {
        return !!m_staticStrings;
    }

    StaticStrings* staticStrings()
    {
        return m_staticStrings;
    }

    LineBreakIteratorPool* lineBreakIteratorPool()
    {
        return m_lineBreakIteratorPool;
    }

    const StoragePathProvider& storagePathProvider() const
    {
        return m_storagePathProvider;
    }

    String* localStorageFilePath();
    // Every document of this process reaches an origin's localStorage map
    // through this one namespace (Storage "obtain a local storage bottle
    // map"), so writes are seen at once and one writer owns the file.
    StorageNamespace* localStorageNamespace();

    // The counter styles the engine defines, built on first use and shared
    // by every document of this instance.
    GCVector<const CounterStyle*>& counterStyles()
    {
        return m_counterStyles;
    }

#ifdef STARFISH_ENABLE_HTTPCACHE
    Optional<HTTPCache*> httpCache();
#endif

#if defined(STARFISH_WEBWORKER_NOT_HOST)
    // Created by the first BroadcastChannel of a document or its workers.
    BroadcastChannelRegistry* ensureBroadcastChannels();
    Optional<BroadcastChannelRegistry*> broadcastChannels()
    {
        return m_broadcastChannels;
    }
#endif

    size_t webViewInstanceCount()
    {
        return m_webViewInstanceCount;
    }

    unsigned char gcFrequency()
    {
        return m_gcFrequency;
    }

    void setGCFrequency(unsigned char c)
    {
        m_gcFrequency = c;
        GC_set_free_space_divisor(c);
    }

    void version(int* major, int* minor, int* patch);

    std::string backend()
    {
        return m_backend;
    }

    StarfishRendererType rendererType()
    {
        return m_rendererType;
    }

    bool isHeadless()
    {
#if defined(STARFISH_HEADLESS)
        return true;
#else
        return m_rendererType == StarfishRendererType::kHeadless;
#endif
    }

    bool isThreadMode()
    {
        return m_isThreadMode;
    }

    void addPointerInRootSet(void* ptr);
    void removePointerFromRootSet(void* ptr);
#ifndef NDEBUG
    size_t countPointersInRootSet(void* ptr);
#endif

    static void doFullGCWithoutSeeingStack();
    static void printEveryReachableGCObjects();

protected:
    StaticStrings* m_staticStrings = nullptr;
    LineBreakIteratorPool* m_lineBreakIteratorPool = nullptr;
    StoragePathProvider m_storagePathProvider;
    GCUnorderedMap<void*, size_t> m_rootMap;
    AtomicStringMap m_atomicStringMap;
    GCUnorderedMap<String*, size_t> m_caseInsensitiveAttrSet;
    StorageNamespace* m_localStorageNamespace = nullptr;
    GCVector<const CounterStyle*> m_counterStyles;
    Optional<BroadcastChannelRegistry*> m_broadcastChannels;

#ifdef STARFISH_ENABLE_HTTPCACHE
    HTTPCache* m_httpCache = nullptr;
#endif
#if defined(STARFISH_USE_WORKER_PROCESS)
public:
    WorkerManager* workerManager()
    {
        return m_workerManager;
    }

protected:
    WorkerManager* m_workerManager = nullptr;
#endif // STARFISH_ENABLE_SERVICE_WORKER

    size_t m_webViewInstanceCount = 0;
    unsigned char m_gcFrequency = BDWGC_FREE_SPACE_DIVISOR;
    std::string m_backend;
    StarfishRendererType m_rendererType = StarfishRendererType::kOpenGL;
    bool m_isThreadMode;

private:
    void initNetworkSharedResourceManager();
};

#if defined(STARFISH_ENABLE_TEST) || defined(STARFISH_ENABLE_PROFILE)
extern bool g_fireOnloadEvent;
#endif

#ifdef STARFISH_ENABLE_PROFILE
extern Profiler g_profiler;
#endif

} // namespace Starfish

#endif
