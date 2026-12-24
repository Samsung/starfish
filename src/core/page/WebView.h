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

#ifndef __StarfishWebView__
#define __StarfishWebView__

#include "binding/ScriptWrappable.h"
#include "core/page/WebBase.h"
#include "core/page/RenderResult.h"
#include "platform/public/ScreenInfo.h"

namespace LWE {
enum class IdleModeJob;
}

namespace Starfish {

enum StarfishStartUpFlag {
    enableComputedStyleDump = 1 << 1,
    enableFrameTreeDump = 1 << 2,
    enableStackingContextDump = 1 << 3,
    enableHitTestDump = 1 << 4,
    enableDebugGraphicsLayer = 1 << 5,
    enableDebugRepaintRegion = 1 << 6,
    enableRegressionTest = 1 << 7,
};

enum StarfishDeviceKind {
    deviceKindUseMouse = 0,
    deviceKindUseTouchScreen = 1 << 0,
};

class Document;
class BrowsingContext;
class Window;
class StorageNamespace;
class HistoryManager;
class ScriptEngineInstance;
class Resource;
class Blob;
class MediaSource;
class StackingContext;
class CanvasSurface;
class AnimationExecutor;
class Renderer;
class MessageLoop;
class Timer;
class Thread;
class ThreadPool;
class Mutex;
class Inspector;
#if defined(STARFISH_ENABLE_CDP)
class CDPServer;
#endif
class MouseData;
class TouchData;
class PlatformKeyEventData;
class EventTarget;
class Scrolling;
class BufferedNativeImageData;
#if defined(STARFISH_ENABLE_WEBAUDIO)
class AudioDecodeRequest;
#if defined(STARFISH_ENABLE_MULTIMEDIA) && !defined(STARFISH_TIZEN)
class MediaAudioDecodeJob;
#endif
#endif

// Everything that shapes a blurred box-shadow image: the box's border box
// and border widths, the shadow's offsets, blur, spread and colour, the
// border radii, the device pixel ratio and which painting path drew it. Two
// boxes with equal keys paint pixel-identical images, so the image can be
// shared between them and reused frame after frame.
struct BoxShadowImageKey {
    static const size_t maxWords = 32;
    int32_t words[maxWords];

    bool operator==(const BoxShadowImageKey& other) const
    {
        return memcmp(words, other.words, sizeof(words)) == 0;
    }

    struct Hash {
        size_t operator()(const BoxShadowImageKey& key) const
        {
            uint64_t h = 1469598103934665603ull;
            for (size_t i = 0; i < maxWords; i++) {
                h ^= (uint32_t)key.words[i];
                h *= 1099511628211ull;
            }
            return (size_t)h;
        }
    };
};
class FrameRateCounter;
class PaintPassMemos;
class ScriptEntryScope;
struct ScreenMatrixCache;

#if defined(STARFISH_TIZEN_TV) && defined(STARFISH_ENABLE_AVPLAY)
class Avplay;
#endif
#ifdef STARFISH_ENABLE_TTS
class TTS;
#endif
#ifdef STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION
class A11yTouchExploration;
#endif
#ifdef STARFISH_ENABLE_A11Y_ATSPI
class A11yAtspiTreeSource;
#endif
union FontFamilyData;

enum class TouchEventKind;
enum class KeyEventKind;
enum class MouseEventKind;
enum class CompositionEventKind;
enum class HistoryManagerAction;

class NavigationObserver : public gc {
public:
    virtual Optional<String*> loaderId() const = 0;
    virtual bool mayObserve(uint64_t connection) const
    {
        return true;
    }
    virtual bool canCommit()
    {
        return true;
    }
    virtual void willCommit()
    {
    }
    virtual void didCommit() = 0;
    virtual void didLoad()
    {
    }
    virtual void didCancel() = 0;
};

class WebView : public WebBase {
    friend class BrowsingContext;
    friend class StackingContext;
    friend class Renderer;
    friend class Timer;
    friend class ResourceLoader;
    friend class ScriptEntryScope;
    friend class FileURLResourceRequestJobDelegate; // Custom file IO
public:
    static WebView* create(
        Starfish* starfish, const char* locale, const char* timezoneID,
        Renderer* renderer, uint32_t defaultFontSize, String* defaultFontName,
        const ScreenInfo& info,
        String* customUserAgentString = String::emptyString,
        String* builtinPolyfillPathString = String::emptyString);
    void destroy();

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isWebView() const override
    {
        return true;
    }

    Renderer* renderer()
    {
        return m_renderer;
    }

    BrowsingContext* mainBrowsingContext()
    {
        return m_topLevelBrowsingContext;
    }

#if defined(STARFISH_ENABLE_CDP)
    // CDP Emulation.setScriptExecutionDisabled. BrowsingContext::isScripting
    // Enabled reads this live, so the override applies to the current document
    // and survives navigation until cleared.
    void setScriptExecutionDisabledByCDP(bool disabled);
    bool scriptExecutionDisabledByCDP()
    {
        return m_scriptExecutionDisabledByCDP;
    }
#endif

    StorageNamespace* localStorageNamespace()
    {
        return m_localStorageNamespace;
    }

    StorageNamespace* sessionStorageNamespace()
    {
        return m_sessionStorageNamespace;
    }

    HistoryManager* historyManager()
    {
        return m_historyManager;
    }

    void loadHTMLDocument(String* filePath, bool allowPending = true);
    void navigate(ResourceURL* url, HistoryManagerAction type,
                  ReferrerURL* referrerURL,
                  Optional<NavigationObserver*> observer = {});
    void navigateAsync(ResourceURL* url, HistoryManagerAction type,
                       ReferrerURL* referrerURL,
                       Optional<NavigationObserver*> observer = {});

    bool canStageNavigation(ResourceURL* url);
    bool isPendingNavigation(BrowsingContext* context) const;
    Optional<NavigationObserver*> pendingNavigationObserver() const;
    bool commitPendingNavigation(Resource* resource);
    void discardFinishedNavigation(BrowsingContext* context);
    void cancelPendingNavigation();

    ScriptEngineInstance* scriptEngineInstance()
    {
        return m_scriptEngineInstance;
    }

    void ensureScriptEngineInstance();
    void removeScriptEngineInstance();

    void addJavaScriptNativeInterface(
        String* exposedObjectName, String* jsFunctionName, void* scriptObject,
        Escargot::ScriptNativeFunctionPointer scriptNativeFunctionPointer);
    void removeJavaScriptNativeInterface(String* exposedObjectName,
                                         String* jsFunctionName);
    void applyJavaScriptNativeInterface(ScriptBindingInstance* instance);

    BlobURLStore addMediaSourceInBlobURLStore(MediaSource* ptr, String* origin);
    void removeMediaSourceFromBlobURLStore(MediaSource* ptr);
    // On success, fills store.m_blob with the MediaSource the URL refers to.
    bool isValidMediaSourceBlobURL(BlobURLStore& store);
    bool isValidMediaSourceBlobURL(MediaSource* ptr);
    Optional<BlobURLStore> findMediaSourceBlobURL(MediaSource* ptr);
    void clearMediaSourceBlobURLStore();

    void layoutIfNeeded(bool shouldCareStackingContextNow = true);
    void updateObservation();
    void clearStackingContext();
    StackingContext* rootStackingContext()
    {
        return m_rootStackingContext;
    }
    bool didCompositeBefore()
    {
        return m_didCompositeBefore;
    }

    bool hasFocus();
    Node* focusedNode();
    BrowsingContext* focusedBrowsingContext();
    void focus();
    void blur();
    void pause();
    void resume();
    void resize(uint32_t w, uint32_t h);
    void setDevicePixelRatio(float dpr);

    bool isActive()
    {
        return m_isActive;
    }

    void setNeedsComputeStackingContextProperties()
    {
        if (!m_needsComputeStackingContextProperties) {
            m_needsComputeStackingContextProperties = true;
            setNeedsRendering();
        }
    }

    void setNeedsEstablishesStackingContext()
    {
        if (!m_needsEstablishesStackingContext) {
            m_needsEstablishesStackingContext = true;
            setNeedsRendering();
        }
    }

    void markNeedsPaintingConsiderInRendering()
    {
        if (!m_needsPainting) {
            m_needsPainting = true;
        }
        if (!m_inRendering) {
            setNeedsRendering();
        }
    }

    void markNeedsCompositeConsiderInRendering()
    {
        if (!m_needsComposite) {
            m_needsComposite = true;
        }
        if (!m_inRendering) {
            setNeedsRendering();
        }
    }

    void setNeedsFullRepainting();
    void invalidateRenderCachesForDevicePixelRatioChange();

    bool inRendering()
    {
        return m_inRendering;
    }

    void onIdle();
    void clearDrawnBuffers();

    bool hasActiveAnimationExecutor()
    {
        return m_activeAnimationExecutor.size();
    }

    bool hasActiveAnimationExecutor(Element* e);

    GCVector<AnimationExecutor*>& activeAnimationExecutor()
    {
        return m_activeAnimationExecutor;
    }

    void updateActiveAnimationExecutorRegistration(
        AnimationExecutor* animationExecutor);

    bool needsComposite()
    {
        return m_needsComposite;
    }

    bool needsRendering()
    {
        return m_needsRendering;
    }

    bool needsContinuousRendering()
    {
        return m_needsContinuousRendering;
    }

    PrevStackingContextVisibleRectMap& prevStackingContextVisibleRects()
    {
        return m_prevStackingContextVisibleRects;
    }

    PrevDrawnStackingContextInfoMap& prevDrawnStackingContextInfo()
    {
        return m_prevDrawnStackingContextInfo;
    }

    StarfishStartUpFlag startUpFlag()
    {
        return (StarfishStartUpFlag)m_startUpFlag;
    }

    StarfishDeviceKind deviceKind()
    {
        return m_deviceKind;
    }

    uint32_t defaultFontSize() const
    {
        return m_defaultFontSize;
    }
    void setDefaultFontSize(uint32_t size);

    const ScreenInfo& screenInfo() const
    {
        return m_screenInfo;
    }

    ScreenInfo& mutableScreenInfo()
    {
        return m_screenInfo;
    }

    String* builtinPolyfillPathString()
    {
        return m_builtinPolyfillPathString;
    }

#if defined(STARFISH_ENABLE_INSPECTOR)
    Inspector* inspector() const override
    {
        return m_inspector;
    }

    void setupInspector(uint32_t portNumber = 23888);
#endif

#if defined(STARFISH_ENABLE_CDP)
    CDPServer* cdpServer() const
    {
        return m_cdpServer;
    }

    // Spawned tabs (Target.createTarget) do not start their own CDP server;
    // they reference the initial WebView's server so console output can reach
    // the shared dispatcher. The referenced server is owned by the initial
    // WebView.
    void setSharedCDPServer(CDPServer* server)
    {
        m_cdpServer = server;
    }

    void setupCDPServer(uint16_t portNumber = 9222);
#endif

    GCVector<Thread*>& parallelJobExecutorThreadPool()
    {
        return m_parallelJobExecutorThreadPool;
    }

    String* evaluateJavaScript(String* s);
    void evaluateJavaScript(String* s, std::function<void(std::string)> cb);

    std::unordered_map<std::string, void*>& publicLayerUserDataMap()
    {
        return m_publicLayerUserDataMap;
    }

#if defined(STARFISH_TIZEN_TV) && defined(STARFISH_ENABLE_AVPLAY)
    Avplay* avplay()
    {
        return m_avplay;
    }
#endif
#ifdef STARFISH_ENABLE_TTS
    TTS* tts() const
    {
        return m_tts;
    }
#endif
#ifdef STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION
    A11yTouchExploration* a11yTouchExploration() const
    {
        return m_a11yTouchExploration;
    }
#endif
    PlatformFontSelector* platformFontSelector()
    {
        return m_platformFontSelector;
    }

    PlatformFontCache* platformFontCache()
    {
        return m_platformFontCache;
    }

    FontFamilyData* initialFontFamilyDatas()
    {
        return m_initialFontFamilyDatas;
    }

    uint64_t lastRenderingTick() override
    {
        return m_lastRenderingTick;
    }

    const RepaintRegion& repaintRegionInRendering()
    {
        return m_repaintRegionInRendering;
    }

    GCUnorderedSet<Scrolling*>& activeScrollingSet()
    {
        return m_activeScrollingSet;
    }

    // CSSOM-View: scroll events fire once per "update the rendering" pass
    // rather than inline with each offset change (see WebView::rendering()),
    // so a fling still queues only one event per target. Element/Window
    // insert their Scrolling here instead of dispatching immediately.
    GCUnorderedSet<Scrolling*>& pendingScrollEventSet()
    {
        return m_pendingScrollEventSet;
    }

    bool scrollOccurredDuringGesture() const
    {
        return m_scrollOccurredDuringGesture;
    }
    void setScrollOccurredDuringGesture(bool v)
    {
        m_scrollOccurredDuringGesture = v;
    }

    void dispatchTouchEvent(TouchEventKind kind, TouchData* touches,
                            size_t touchCount);
    void dispatchMouseEvent(MouseEventKind kind, MouseData data);
    void dispatchMouseWheelEvent(
        float screenX, float screenY, int z,
        bool isVerticalWheelEvent); // z : -1(up, left) or 1(down, right)
    void dispatchKeyEvent(KeyEventKind kind, PlatformKeyEventData data);
    // Whether the latest user input came from a pointing device, which
    // decides whether a newly focused element matches :focus-visible.
    bool lastInputWasPointer() const
    {
        return m_lastInputWasPointer;
    }
    void dispatchCompositionEvent(CompositionEventKind kind, String* data,
                                  Optional<Node*> node);
    // starting global pointing Intercept must use default event.
    void addGlobalPointingEventInterceptListener(EventTarget* node);
    void removeGlobalPointingEventInterceptListener(EventTarget* node);

    void setBaseBackgroundColor(Unit::Color color)
    {
        m_baseBackgroundColor = color;
    }

    Unit::Color baseBackgroundColor()
    {
        return m_baseBackgroundColor;
    }

    void setNeedsDownloadWebFontsEarly(bool b)
    {
        m_needsDownloadWebFontsEarly = b;
    }

    bool needsDownloadWebFontsEarly()
    {
        return m_needsDownloadWebFontsEarly;
    }

    void setNeedsDownScaleImageResourceLargerThan(uint32_t demention)
    {
        m_needsDownScaleImageResourceLargerThan = demention;
    }

    uint32_t needsDownScaleImageResourceLargerThan()
    {
        return m_needsDownScaleImageResourceLargerThan;
    }

    // Largest coded video frame a media player may decode (embedder
    // setting "maxVideoDecodeSize"). A stream beyond it is unsupported:
    // MediaCapabilities reports it so and the element fails the resource,
    // which keeps decoder and frame memory bounded per device.
    void setMaxVideoDecodeSize(uint32_t width, uint32_t height)
    {
        m_maxVideoDecodeWidth = width;
        m_maxVideoDecodeHeight = height;
    }

    uint32_t maxVideoDecodeWidth()
    {
        return m_maxVideoDecodeWidth;
    }

    uint32_t maxVideoDecodeHeight()
    {
        return m_maxVideoDecodeHeight;
    }

    void setGLCompositorScale(float glCompositorScale)
    {
        m_glCompositorScale = glCompositorScale;
    }

    float glCompositorScale()
    {
        return m_glCompositorScale;
    }

    void setScrollbarVisible(bool visible)
    {
        m_scrollbarVisible = visible;
    }

    // Tap-sound (link effect) feedback on interactive targets, parity with
    // the Tizen reference webview's ewk_settings_link_effect_enabled.
    void setLinkEffectEnabled(bool enabled)
    {
        m_linkEffectEnabled = enabled;
    }

    bool linkEffectEnabled() const
    {
        return m_linkEffectEnabled;
    }

    bool scrollbarVisible()
    {
        return m_scrollbarVisible;
    }

    void setUseExternalPopup(bool useExternalPopup)
    {
        m_useExternalPopup = useExternalPopup;
    }

    bool useExternalPopup()
    {
        return m_useExternalPopup;
    }

    void setUseSpatialNavigation(bool useSpatialNavigation)
    {
        m_useSpatialNavigation = useSpatialNavigation;
    }

    bool useSpatialNavigation()
    {
        return m_useSpatialNavigation;
    }

    void setBaseForegroundColor(Unit::Color color)
    {
        m_baseForegroundColor = color;
    }

    Unit::Color baseForegroundColor()
    {
        return m_baseForegroundColor;
    }

    void setIdleModeJob(LWE::IdleModeJob job)
    {
        m_idleModeJob = job;
    }

    LWE::IdleModeJob idleModeJob()
    {
        return m_idleModeJob;
    }

    void setIdleModeCheckIntervalInMS(uint32_t i);
    uint32_t idleModeCheckIntervalInMS()
    {
        return m_idleModeCheckIntervalInMS;
    }

    void setShowFps(bool showFps)
    {
        m_showFps = showFps;
    }

    void setShowLoadFailMsg(bool showLoadFailMsg)
    {
        m_showLoadFailMsg = showLoadFailMsg;
    }

    bool showLoadFailMsg()
    {
        return m_showLoadFailMsg;
    }

    bool didFirstRenderingAfterWakeup()
    {
        return m_didFirstRenderingAfterWakeup;
    }
#if defined(STARFISH_ENABLE_MULTI_THREAD_IMAGE_DECODING)
    ThreadPool* imageDecodeThreadPool()
    {
        return m_imageDecodeThreadPool;
    }
#endif
#if defined(STARFISH_ENABLE_WEBAUDIO)
    ThreadPool* audioDecodeThreadPool();
    void registerAudioDecodeRequest(AudioDecodeRequest* request);
    void unregisterAudioDecodeRequest(AudioDecodeRequest* request);
    bool cancelAudioDecodesForWindow(Window* window);
#if defined(STARFISH_ENABLE_MULTIMEDIA) && !defined(STARFISH_TIZEN)
    void registerMediaAudioDecodeJob(MediaAudioDecodeJob* job);
    void unregisterMediaAudioDecodeJob(MediaAudioDecodeJob* job);
#endif
#endif
    // active image URLs functions
    // active image URLs are updated while painting(in rendering)
    void clearActiveImageURLsInRenderingSet();
    void putURLIntoActiveImageURLsInRenderingSet(const std::string& url);
    bool isThereURLInActiveImageURLsInRenderingSet(const std::string& url);
    bool areThereMoreThanThreeImageURLsInRenderingSet();

    void accessActiveImageURLsInRenderingSet(
        void (*callback)(const std::string& url, NULLABLE void* data),
        NULLABLE void* data);

    // Blurred box-shadow images, kept across frames and shared by every
    // box whose shadow is shaped identically. A lookup miss paints and blurs
    // the image, then hands it to storeBoxShadowImage, which owns it from
    // then on (it is deleted on eviction or right away if it cannot fit).
    NULLABLE BufferedNativeImageData* lookupBoxShadowImage(
        const BoxShadowImageKey& key);
    void storeBoxShadowImage(const BoxShadowImageKey& key,
                             BufferedNativeImageData* image);
    void clearBoxShadowImageCache();

    // Memo tables for the paint pass currently running, or the ones the next
    // pass will use. Threaded into the paint code by the painting context
    // objects; see PaintPassMemo.h.
    PaintPassMemos* paintPassMemos()
    {
        return m_paintPassMemos;
    }

    // Memoized ancestor walks of computeBoxMatrix, owned by the innermost
    // live ScreenMatrixCacheScope (see FrameBox.h). Null outside a scope,
    // which makes the walks recompute as they always did.
    ScreenMatrixCache* screenMatrixCache()
    {
        return m_screenMatrixCache;
    }

    void setScreenMatrixCache(ScreenMatrixCache* cache)
    {
        m_screenMatrixCache = cache;
    }

private:
    WebView(Starfish* starfish, const char* locale, const char* timezoneID,
            Renderer* renderer, uint32_t defaultFontSize,
            String* defaultFontName, const ScreenInfo& info,
            String* customUserAgentString, String* builtinPolyfillPathString);

    void initRenderingFlags();
    void enterIdleMode();
    void dispatchWindowFocusEvent(bool focused);

    RenderResult rendering(
        bool force = false); // returns did painting | did compositing
    void setNeedsRendering() override;
    void setNeedsPainting()
    {
        if (!m_needsPainting) {
            m_needsPainting = true;
            setNeedsRendering();
        }
    }

    void setNeedsComposite()
    {
        if (!m_needsComposite) {
            m_needsComposite = true;
            setNeedsRendering();
        }
    }

    void computeLayoutPaintingDirty();

    void initStorage();

    struct PendingNavigation;
    void navigateCrossDocument(ResourceURL* url, HistoryManagerAction type,
                               ReferrerURL* referrerURL,
                               Optional<NavigationObserver*> observer);
    void replaceDocument(ResourceURL* url, HistoryManagerAction type,
                         ReferrerURL* referrerURL,
                         Optional<PendingNavigation*> pending = {},
                         Optional<Resource*> resource = {});
    ScriptEngineInstance* createScriptEngineInstance();

    void navigateSameDocument(ResourceURL* url, HistoryManagerAction type,
                              ReferrerURL* referrerURL);

    Renderer* m_renderer;
    BrowsingContext* m_topLevelBrowsingContext;

    ScriptEngineInstance* m_scriptEngineInstance;
    Optional<PendingNavigation*> m_pendingNavigation;

    StorageNamespace* m_localStorageNamespace;
    StorageNamespace* m_sessionStorageNamespace;

    HistoryManager* m_historyManager;

    GCUnorderedSet<BlobURLStore> m_urlMediaSourceBlobStore;

    PrevDrawnStackingContextInfoMap m_prevDrawnStackingContextInfo;
    PrevStackingContextVisibleRectMap m_prevStackingContextVisibleRects;
    GCVector<StackingContext*> m_stackingContextsNeedsGraphicsBuffer;

    uint64_t m_lastRenderingTick;
    uint64_t m_navigateStartingTime;
    uint32_t m_currentActiveAnimatorCount;
    RepaintRegionTrackerContext m_repaintRegionTrackerContext;
    RepaintRegion m_repaintRegionInRendering;
    bool m_inRendering;
    bool m_needsRendering;
    bool m_needsEstablishesStackingContext;
    bool m_needsComputeStackingContextProperties;
    // How the last stacking context properties pass ended; see
    // StackingContext::computeStackingContextProperties().
    bool m_fixedStackingContextNeededGraphicsBuffer;
    bool m_needsPainting;
    bool m_needsComposite;
    bool m_needsContinuousRendering;
    bool m_needsFullPainting;
    bool m_didCompositeBefore; // last state of enabling composite
    bool m_lastInputWasPointer;
    enum class SystemFocus : uint8_t { Implicit, Focused, Blurred };
    SystemFocus m_systemFocus;
    bool m_isActive; // false means that is paused, then rendering callbacks
                     // will be skipped.
    bool m_inIdleMode;
    bool m_didFirstRenderingAfterWakeup;
#if defined(STARFISH_ENABLE_CDP)
    // CDP Emulation.setScriptExecutionDisabled: when true, page scripts are
    // blocked on the current and subsequently navigated documents.
    bool m_scriptExecutionDisabledByCDP = false;
#endif

    GCVector<BrowsingContext*> m_browsingContextsNeedsLayout;
    GCVector<BrowsingContext*> m_browsingContextsDidLayout;
    StackingContext* m_rootStackingContext;
    GCVector<AnimationExecutor*> m_activeAnimationExecutor;

    GCVector<Thread*> m_parallelJobExecutorThreadPool;

#ifdef STARFISH_ENABLE_TTS
    TTS* m_tts;
#endif
#ifdef STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION
    A11yTouchExploration* m_a11yTouchExploration;
#endif
#ifdef STARFISH_ENABLE_A11Y_ATSPI
    // GC anchor only (reached via A11yAtspiTreeSource::current()). WebView
    // uses a precise GC descriptor, so every GC-pointer member must also be
    // registered with GC_set_bit in WebView::operator new.
    A11yAtspiTreeSource* m_a11yAtspiTreeSource;
#endif
#if defined(STARFISH_TIZEN_TV) && defined(STARFISH_ENABLE_AVPLAY)
    Avplay* m_avplay;
#endif
#if defined(STARFISH_ENABLE_INSPECTOR)
    Inspector* m_inspector;
#endif
#if defined(STARFISH_ENABLE_CDP)
    CDPServer* m_cdpServer = nullptr; // GC: not inherited -> plain pointer
#endif
    PlatformFontSelector* m_platformFontSelector;
    PlatformFontCache* m_platformFontCache;
    FontFamilyData* m_initialFontFamilyDatas;
    FrameRateCounter* m_frameRateCounter;

    struct BoxShadowImageCacheEntry {
        BufferedNativeImageData* image;
        size_t bytes;
        uint64_t lastUse;
    };
    GCUnorderedMap<BoxShadowImageKey, BoxShadowImageCacheEntry,
                   BoxShadowImageKey::Hash>
        m_boxShadowImageCache;
    size_t m_boxShadowImageCacheBytes;
    uint64_t m_boxShadowImageCacheTick;

    PaintPassMemos* m_paintPassMemos;
    ScreenMatrixCache* m_screenMatrixCache;
    Optional<ScriptEntryScope*> m_scriptEntryScope;

    GCVector<EventTarget*> m_globalPointingEventListener;
    GCUnorderedSet<Scrolling*> m_activeScrollingSet;
    GCUnorderedSet<Scrolling*> m_pendingScrollEventSet;
    Unit::Location m_lastMouseMovePoint;

#if defined(STARFISH_ENABLE_MULTI_THREAD_IMAGE_DECODING)
    ThreadPool* m_imageDecodeThreadPool;
#endif
#if defined(STARFISH_ENABLE_WEBAUDIO)
    Optional<ThreadPool*> m_audioDecodeThreadPool;
    GCVector<AudioDecodeRequest*> m_pendingAudioDecodes;
#if defined(STARFISH_ENABLE_MULTIMEDIA) && !defined(STARFISH_TIZEN)
    GCVector<MediaAudioDecodeJob*> m_pendingMediaAudioDecodes;
#endif
#endif
    std::unordered_set<std::string> m_activeImageURLsInRendering;
    Mutex* m_activeImageURLsInRenderingMutex;

    // options
    uint32_t m_defaultFontSize;
    ScreenInfo m_screenInfo;
    String* m_builtinPolyfillPathString;
    unsigned int m_startUpFlag;
    StarfishDeviceKind m_deviceKind;

    std::unordered_map<std::string, void*> m_publicLayerUserDataMap;

    GCVector<std::tuple<String*, String*, void*,
                        Escargot::ScriptNativeFunctionPointer>>
        m_jsInterfaceList;

    Unit::Color m_baseBackgroundColor;
    Unit::Color m_baseForegroundColor;
    LWE::IdleModeJob
        m_idleModeJob; // default value is IdleModeJob::IdleModeFull
    uint32_t m_idleModeCheckIntervalInMS; // default value is 3000(ms)
    size_t m_idleCheckTimerID;
    bool m_needsDownloadWebFontsEarly;
    bool m_scrollbarVisible;
    bool m_linkEffectEnabled;
    bool m_scrollOccurredDuringGesture;
    bool m_useExternalPopup;
    bool m_useSpatialNavigation;
    uint32_t m_needsDownScaleImageResourceLargerThan;
    uint32_t m_maxVideoDecodeWidth;
    uint32_t m_maxVideoDecodeHeight;
    float m_glCompositorScale;
    bool m_showFps;
    bool m_showLoadFailMsg;

    static size_t g_fillingGraphicsBufferTileFrameTimeLimitInMS;
};
} // namespace Starfish

#endif
