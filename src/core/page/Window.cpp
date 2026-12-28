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

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/page/Window.h"
#include "core/page/WindowPostMessageOptions.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "binding/ScriptBindingWindowInstance.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/dom/CustomElementRegistry.h"
#include "core/dom/DOMException.h"
#include "core/dom/ErrorEvent.h"
#include "core/dom/PromiseRejectionEvent.h"
#include "core/dom/HTMLAnchorElement.h"
#include "core/dom/HTMLDocument.h"
#include "core/dom/FocusEvent.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLCollection.h"
#include "core/dom/KeyboardEvent.h"
#include "core/dom/MessageEvent.h"
#include "core/dom/MouseEvent.h"
#include "core/dom/NodeList.h"
#include "core/dom/Traverse.h"
#include "core/dom/TouchEvent.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/Scrolling.h"
#include "core/extra/Console.h"
#include "core/extra/Performance.h"
#include "core/layout/FrameDocument.h"
#include "core/layout/StackingContext.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/message_loop/Timer.h"
#include "core/page/BrowsingContext.h"
#include "core/page/History.h"
#include "core/page/Navigator.h"
#include "core/page/PageTransitionEvent.h"
#include "core/page/Location.h"
#include "core/page/Screen.h"
#include "core/page/BarProp.h"
#include "core/page/WebView.h"
#include "core/page/GlobalScope.h"
#include <algorithm>
#if defined(STARFISH_ENABLE_WEBAUDIO)
#include "core/modules/webaudio/AudioContext.h"
#endif
#if defined(STARFISH_ENABLE_TEST) && defined(STARFISH_ENABLE_TTS)
#include "core/modules/tts/TTS.h"
#endif
#if defined(STARFISH_ENABLE_TEST) && \
    defined(STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION)
#include "core/page/A11yTouchExploration.h"
#endif
#ifdef STARFISH_ENABLE_A11Y_ATSPI
#include "core/page/A11yAtspiTreeSource.h"
#endif
#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/CDPServer.h"
#include "core/cdp/CDPDispatcher.h"
#include "core/cdp/domains/RuntimeDomain.h"
#endif
#include "core/serialize/Serializer.h"
#include "core/storage/Storage.h"
#include "core/storage/StorageNamespace.h"
#include "core/style/CSSParser.h"
#include "core/style/MediaQueryList.h"
#include "core/style/MediaQueryListMatcher.h"
#include "core/modules/renderer/Renderer.h"
#include "platform/event/PlatformKeyEventData.h"
#include "core/modules/crypto/Crypto.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "core/modules/indexeddb/IDBFactory.h"
#include "binding/ScriptBindingSecurity.h"
#include "core/dom/StructuredSerializeOptions.h"

#ifdef STARFISH_ENABLE_SERVICE_WORKER
#include "platform/process/base/ProcessType.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif

#ifdef STARFISH_ENABLE_TEST
#include <sys/ioctl.h>
#include <net/if.h>
#endif

namespace Starfish {

Window* Window::create(BrowsingContext* browsingContext, ResourceURL* url,
                       uint32_t initialWidth, uint32_t initialHeight,
                       Optional<ScriptEngineInstance*> pendingEngine)
{
    return new Window(browsingContext, url, initialWidth, initialHeight,
                      pendingEngine);
}

Window::Window(BrowsingContext* browsingContext, ResourceURL* url,
               uint32_t initialWidth, uint32_t initialHeight,
               Optional<ScriptEngineInstance*> pendingEngine)
    : EventTarget()
    , GlobalScope(browsingContext->webView())
    , m_browsingContext(browsingContext)
    , m_proxy(nullptr)
    , m_document(nullptr)
    , m_history(nullptr)
    , m_navigator(nullptr)
    , m_location(nullptr)
    , m_scrolling(new Scrolling(this))
    , m_width(initialWidth)
    , m_height(initialHeight)
#ifdef STARFISH_ENABLE_OBSOLETE_SPEC
    , m_currentDispatchingEvent(nullptr)
#endif
{
    /*
        GC_REGISTER_FINALIZER_NO_ORDER(
            this,
            [](void* obj, void* cd) { STARFISH_LOG_INFO("Window::~Window"); },
            NULL, NULL, NULL);
    */
    m_scriptBindingInstance = new ScriptBindingWindowInstance(
        pendingEngine ? pendingEngine.value()
                      : browsingContext->webView()->scriptEngineInstance(),
        this);

    if (!browsingContext->isTopLevelBrowsingContext()) {
        // if there is already created window proxy..
        if (browsingContext->sourceElement()->contentWindow()) {
            m_proxy = browsingContext->sourceElement()->contentWindow();
            m_proxy->updateSource(this);
        } else {
            m_proxy = new WindowProxy(this);
        }
    } else {
        m_proxy = new WindowProxy(this);
    }

    // TODO: use location to open a new document
    m_document = new HTMLDocument(this, m_scriptBindingInstance, url,
                                  String::createASCIIString("UTF-8"),
                                  !pendingEngine, pendingEngine.hasValue());
    if (!pendingEngine) {
        initializeForActiveDocument(url);
    }
#ifdef STARFISH_ENABLE_SERVICE_WORKER
    else {
        ServiceWorkerProcessManager::instance()->reserveClient(this);
    }
#endif
}

void Window::activatePendingNavigation(ResourceURL* url)
{
    initializeForActiveDocument(url);
}

void Window::discardPendingNavigation()
{
#ifdef STARFISH_ENABLE_SERVICE_WORKER
    ServiceWorkerProcessManager::instance()->discardReservedClient(this);
#endif
    webView()->messageLoop()->clearPendingIdlers(this);
    executionContext()->clearPointerRootMap();
    m_scriptBindingInstance->destroy();
}

void Window::initializeForActiveDocument(ResourceURL* url)
{
    webView()->localStorageNamespace()->addWindow(this);
    webView()->sessionStorageNamespace()->addWindow(this);
    m_history = new History(m_document);
    m_navigator = new Navigator(m_document);
    m_location = new Location(m_document);
    // Device APIs (tizen, webapis, xwalk) belong to locally installed app
    // content. Remote pages feature-detect the platform from these globals,
    // so exposing them to http(s) content misidentifies the device.
    m_scriptBindingInstance->initBinding(url->isFileURL());

#if defined(STARFISH_ENABLE_TTS)
    m_speechSynthesis = new SpeechSynthesis(m_document);
#endif

#ifdef STARFISH_ENABLE_SERVICE_WORKER
    ServiceWorkerProcessManager::instance()->registerActiveGlobalScope(uid(),
                                                                       this);
#endif
}

Starfish* Window::starfish() const
{
    return browsingContext()->webView()->starfish();
}

StaticStrings* Window::staticStrings() const
{
    return starfish()->staticStrings();
}

WebView* Window::webView() const
{
    return browsingContext()->webView();
}

void Window::registerDisposer(void* object, Disposer function)
{
    STARFISH_ASSERT(GC_base(object) != 0);
    STARFISH_ASSERT(function != nullptr);

    // link is a weak pointer to the given object. *link will be nullptr when
    // the object is inaccessible.
    void** link = reinterpret_cast<void**>(GC_MALLOC_ATOMIC(sizeof(void*)));
    *link = reinterpret_cast<void*>(GC_HIDE_POINTER(object));
    int result = GC_GENERAL_REGISTER_DISAPPEARING_LINK(link, object);

    STARFISH_ASSERT(result == 0);

    // Sweep weak entries when the table fills. A live channel can create
    // many ports without a GC, so reserve headroom for the next registrations.
    if (m_disposers.size() + 1 >
        m_disposers.bucket_count() * m_disposers.max_load_factor()) {
        for (auto iter = m_disposers.begin(); iter != m_disposers.end();) {
            if (*iter->first) {
                ++iter;
            } else {
                iter = m_disposers.erase(iter);
            }
        }
        m_disposers.reserve(m_disposers.size() + m_disposers.size() / 2 + 1);
    }
    m_disposers[link] = function;
}

#if defined(STARFISH_ENABLE_WEBAUDIO)
void Window::registerAudioContext(AudioContext* context)
{
    m_activeAudioContexts.push_back(context);
}

void Window::unregisterAudioContext(AudioContext* context)
{
    auto it = std::find(m_activeAudioContexts.begin(),
                        m_activeAudioContexts.end(), context);
    if (it != m_activeAudioContexts.end()) {
        m_activeAudioContexts.erase(it);
    }
}

#endif

void Window::dispose()
{
    // https://html.spec.whatwg.org/multipage/document-lifecycle.html#unload-a-document
    // pagehide goes first, while the window's listeners are still attached.
    if (m_document->pageShowing()) {
        m_document->setPageShowing(false);
        dispatchEventByUA(new PageTransitionEvent(
            m_document->executionContext(),
            starfish()->staticStrings()->m_pagehide.localName(),
            PageTransitionEventInit(true, true)));
    }

    webView()->localStorageNamespace()->removeWindow(this);
    webView()->sessionStorageNamespace()->removeWindow(this);
#if defined(STARFISH_ENABLE_CDP)
    // A CDP command that waits on a Promise of this window can never finish.
    // Fail it now, while the realm is still alive.
    WebView* cdpWebView = webView();
    if (m_scriptBindingInstance && cdpWebView && cdpWebView->cdpServer() &&
        cdpWebView->cdpServer()->dispatcher()) {
        cdpWebView->cdpServer()
            ->dispatcher()
            ->runtime()
            ->cancelPendingEvaluations(m_scriptBindingInstance);
    }
#endif
    bool deferScriptBindingDestroy = false;
#if defined(STARFISH_ENABLE_WEBAUDIO)
    // https://webaudio.github.io/web-audio-api/#unloading-a-document
    // Unloading rejects pending context and decode promises. Run their
    // reactions before ScriptBindingInstance::destroy() clears jobs for this
    // Window's realm.
    bool rejectedAudioPromises = false;
    for (AudioContext* context : m_activeAudioContexts) {
        rejectedAudioPromises |= context->shutdownForNavigation();
    }
    m_activeAudioContexts.clear();
    rejectedAudioPromises |= webView()->cancelAudioDecodesForWindow(this);
    if (rejectedAudioPromises && m_scriptBindingInstance) {
        MicroTaskExecutionManager microtasks(
            m_scriptBindingInstance->engineInstance());
        microtasks.forceInvokeDrainMicroTaskQueue();
        deferScriptBindingDestroy =
            m_scriptBindingInstance->engineInstance()->inDrainMicroTaskQueue();
    }
#endif
    GCVector<Element*> iframeCollection;
    Traverse::collectDescendants(
        iframeCollection, document(),
        [&](Element* element) { return element->isHTMLIFrameElement(); },
        false);

    for (size_t i = 0; i < iframeCollection.size(); i++) {
        iframeCollection[i]->asHTMLIFrameElement()->unloadSrc();
    }

    for (const auto& pair : m_disposers) {
        void** link = pair.first;
        Disposer disposer = pair.second;
        if (*link) {
            disposer(
                GC_REVEAL_POINTER(reinterpret_cast<GC_hidden_pointer>(*link)));
        }
    }
    m_disposers.clear();

    clearEventListeners();

    ResourceURL* url = m_document->documentURI();
    m_location->dispose();
    m_navigator->dispose();
    m_document->dispose();
#if defined(STARFISH_ENABLE_TTS)
    m_speechSynthesis->dispose();
#endif

    if (m_scriptBindingInstance) {
        ScriptBindingInstance* binding = m_scriptBindingInstance;
        if (deferScriptBindingDestroy) {
            // A Promise reaction may unload its own document. Clearing that
            // realm's queued jobs before the current checkpoint finishes
            // would discard the pending decode rejection reactions.
            webView()->messageLoop()->addIdler(
                nullptr,
                [](size_t, void* data) {
                    static_cast<ScriptBindingInstance*>(data)->destroy();
                },
                binding);
        } else {
            binding->destroy();
        }
    }
#ifdef STARFISH_ENABLE_SERVICE_WORKER
    ServiceWorkerProcessManager::instance()->deregisterActiveGlobalScope(uid());
#endif
}

ExecutionContext* Window::executionContext() const
{
    return document()->executionContext();
}

// https://html.spec.whatwg.org/multipage/browsers.html#dom-parent
WindowProxy* Window::parent()
{
    if (browsingContext()->isTopLevelBrowsingContext()) {
        return window();
    }

    if (browsingContext()->parentBrowsingContext()) {
        return browsingContext()->parentBrowsingContext()->window()->window();
    }

    return nullptr;
}

WindowProxy* Window::top()
{
    if (browsingContext()->isTopLevelBrowsingContext()) {
        return window();
    }

    Window* current = this;
    while (current != nullptr &&
           !current->browsingContext()->isTopLevelBrowsingContext()) {
        current = current->parent()->window();
    }
    return current->window();
}

// https://w3c.github.io/html/browsers.html#dom-window-frameelement
Element* Window::frameElement()
{
    if (browsingContext()->isTopLevelBrowsingContext()) {
        return nullptr;
    }

    Document* source = document();
    Document* target = browsingContext()->sourceElement()->document();
    if (source && target && ScriptBindingSecurity::canAccess(source, target)) {
        return browsingContext()->sourceElement();
    }
    return nullptr;
}

// https://html.spec.whatwg.org/multipage/webstorage.html#dom-localstorage
// "obtain a storage key" fails for an opaque origin, whose serialization
// "null" would otherwise make every such document share one bucket. Local
// documents (WebOrigin::isLocal) share one origin and keep their bucket.
static void checkStorageOrigin(Document* document)
{
    WebOrigin* origin = document->webOrigin();
    if (origin->isOpaque() && !origin->isLocal()) {
        throw new DOMException(document->executionContext(),
                               DOMException::Code::SECURITY_ERR,
                               "Access is denied for this document.");
    }
}

Storage* Window::localStorage()
{
    checkStorageOrigin(m_document);
    if (!m_localStorage) {
        auto* area = webView()->localStorageNamespace()->storageInternal(
            m_document->webOrigin());
        m_localStorage = new Storage(this, area);
    }
    return m_localStorage.value();
}

Storage* Window::sessionStorage()
{
    checkStorageOrigin(m_document);
    if (!m_sessionStorage) {
        auto* area = webView()->sessionStorageNamespace()->storageInternal(
            m_document->webOrigin());
        m_sessionStorage = new Storage(this, area);
    }
    return m_sessionStorage.value();
}

void Window::postMessage(Window* source, ScriptValue message,
                         const WindowPostMessageOptions& options)
{
    String* targetOrigin = options.targetOrigin();
    bool isFileTarget = false;
    if (targetOrigin->equals("/") || targetOrigin->equals("*")) {
    } else if (!ResourceURL::isValidURL(targetOrigin)) {
        COMPOSE_MESSAGE(reason, INVALID_TARGET_ORIGIN,
                        targetOrigin->toUTF8NonGCString().data(),
                        "postMessage");
        COMPOSE_MESSAGE(msg, FAILED_TO_EXECUTE, "postMessage", "Window",
                        reason);
        throw new DOMException(document()->executionContext(),
                               DOMException::SYNTAX_ERR, msg);
    } else {
        ResourceURL* url = new ResourceURL(targetOrigin);
        isFileTarget = url->isFileURL();
        targetOrigin = url->origin()->toASCIILower();
    }
    SerializeWithTransferResult* serializedRecord =
        new (GC) SerializeWithTransferResult();
    try {
        Serializer::serializeWithTransfer(document()->executionContext(),
                                          message, options.transfer(),
                                          *serializedRecord);
    } catch (DOMException* e) {
        COMPOSE_MESSAGE(msg, FAILED_TO_EXECUTE, "postMessage", "Window",
                        e->message()->toUTF8NonGCString().data());
        STARFISH_ASSERT(msg != nullptr);
        e->setMessage(String::fromUTF8(msg, msgsiz));
        throw e;
    }

    // NOTE addIder would hold serializedRecord
    if (browsingContext()) {
        // Drop the message unless targetOrigin is "*" or same origin with the
        // recipient's document ("/" meaning the source's origin).
        // https://html.spec.whatwg.org/multipage/web-messaging.html#window-post-message-steps
        // A file: document's origin is opaque, yet Location.origin and
        // MessageEvent.origin give "file://" for it, so a targetOrigin that
        // is a file: URL has to match it: a page that replies to the origin
        // of a message it received must reach the sender.
        WebOrigin* recipientOrigin =
            browsingContext()->window()->document()->webOrigin();
        bool isSameOrigin;
        if (targetOrigin->equals("*")) {
            isSameOrigin = true;
        } else if (targetOrigin->equals("/")) {
            WebOrigin* sourceOrigin = source->document()->webOrigin();
            if (sourceOrigin == recipientOrigin) {
                isSameOrigin = true;
            } else if (sourceOrigin->isOpaque()) {
                isSameOrigin = sourceOrigin->isFileOrigin() &&
                               recipientOrigin->isFileOrigin();
            } else {
                isSameOrigin = sourceOrigin->isSameOrigin(recipientOrigin);
            }
        } else if (recipientOrigin->isOpaque()) {
            isSameOrigin = isFileTarget && recipientOrigin->isFileOrigin();
        } else {
            isSameOrigin = recipientOrigin->serialize()->toASCIILower()->equals(
                targetOrigin);
        }
        if (!isSameOrigin) {
            delete serializedRecord;
            return;
        }
        webView()->messageLoop()->addIdler(
            browsingContext()->window(),
            [](size_t handle, void* data, void* data1, void* data2) {
                Window* window = (Window*)data;
                SerializeWithTransferResult* serializedRecord =
                    (SerializeWithTransferResult*)data1;

                MessageEvent* event = new MessageEvent(
                    window->document()->executionContext(), serializedRecord);

                Window* source = (Window*)data2;

                event->setSource(MessageEventSource::createWindow(source));
                // The origin is the sender's, which an about:blank or srcdoc
                // document inherits instead of taking it from its own URL.
                // It reads as the Location.origin of the document it came
                // from, so a reply to it reaches the sender.
                // https://html.spec.whatwg.org/multipage/web-messaging.html#window-post-message-steps
                event->setOrigin(
                    source->document()->webOrigin()->url()->origin());
                window->dispatchEventByUA(event);
                delete serializedRecord;
            },
            this, serializedRecord, source);
    }
}

Screen* Window::screen()
{
    if (!m_screen) {
        m_screen = new Screen(m_document);
    }
    return m_screen.value();
}

// Each bar is its own BarProp object.
// https://html.spec.whatwg.org/multipage/nav-history-apis.html#browser-interface-elements
BarProp* Window::barProp(size_t index)
{
    if (m_barProps.empty()) {
        for (size_t i = 0; i < 6; i++) {
            m_barProps.push_back(new BarProp(m_document));
        }
    }
    return m_barProps[index];
}

bool Window::isSecureContext()
{
    return m_document->isSecureContext();
}

int32_t Window::innerWidth()
{
    return m_width;
}

int32_t Window::innerHeight()
{
    return m_height;
}

bool Window::isInnerSizeEmpty()
{
    return m_width == 0 || m_height == 0;
}

static void checkVwVh(Node* nd)
{
    if (nd->isElement()) {
        if (nd->style() && nd->style()->seenViewPortUnitInStyle()) {
            nd->setNeedsStyleRecalc();
        }
    }

    RenderingSiblingIterator iter(nd->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (child->isElement()) {
            checkVwVh(child.value());
        }
    }
}

void Window::resize(uint32_t w, uint32_t h)
{
    // Viewport media features read innerWidth()/innerHeight(), so the new size
    // has to be in place before the media queries are re-evaluated against it.
    bool sizeChanged = m_width != w || m_height != h;
    m_width = w;
    m_height = h;

    // A staged document only needs its initial viewport. It has no active
    // layout and must not receive resize events before commit.
    if (webView()->isPendingNavigation(browsingContext())) {
        return;
    }

    bool mediaQueryAffectedByViewportChange =
        document()->styleResolver().mediaQueryAffectedByViewportChange();
    if (mediaQueryAffectedByViewportChange) {
        document()->styleResolver().setNeedsRecalcRuleSet();
    }
    Traverse::traverseIncludingShadowDOM(document(), [&](Node* nd) {
        if (nd->isShadowRoot()) {
            bool b = nd->styleResolver().mediaQueryAffectedByViewportChange();
            mediaQueryAffectedByViewportChange |= b;
            if (b) {
                nd->styleResolver().setNeedsRecalcRuleSet();
            }
        }
    });

    if (mediaQueryAffectedByViewportChange) {
        browsingContext()
            ->setNeedsStyleSheetsRecalcAndWholeDocumentNeedsStyleRecalc();
    } else {
        checkVwVh(document());
    }

    if (sizeChanged) {
        document()->setNeedsLayout();

        String* eventType = staticStrings()->m_resize.localName();
        UIEvent* e = new UIEvent(document()->executionContext(), eventType);
        e->setView(this);
        if (browsingContext()->isTopLevelBrowsingContext()) {
            dispatchEventByUA(e);
        } else {
            dispatchEventIdleTimeByUA(e);
        }
    }

    // Change event will be fired at the MediaQueryList when the matches state
    // changes.
    document()->evalMediaQueryLists();
}

// The browsing context whose document or an element in it has the focus. The
// iframes that lead to it are the focused nodes of their documents.
static BrowsingContext* focusedBrowsingContext(BrowsingContext* topLevel)
{
    BrowsingContext* context = topLevel;
    while (context->focusedNode() &&
           context->focusedNode()->isHTMLIFrameElement() &&
           context->focusedNode()->asHTMLIFrameElement()->browsingContext()) {
        context =
            context->focusedNode()->asHTMLIFrameElement()->browsingContext();
    }
    return context;
}

// https://html.spec.whatwg.org/multipage/interaction.html#dom-window-focus
void Window::focus()
{
    auto context = browsingContext();
    if (!context || !document()->browsingContext()) {
        return;
    }
    auto topLevel = webView()->mainBrowsingContext();
    auto previous = focusedBrowsingContext(topLevel);
    if (previous == context) {
        return;
    }
    Window* previousWindow = previous->window();
    context->releaseFocusedNode(nullptr);
    if (!context->isTopLevelBrowsingContext()) {
        context->parentBrowsingContext()->setFocusedNode(
            context->sourceElement(), false);
    }
    if (focusedBrowsingContext(topLevel) != context) {
        return;
    }
    // The focus update steps fire at the window of a document that loses or
    // gains the focus.
    auto fire = [](Window* window, const QualifiedName& type) {
        window->dispatchEventByUA(
            new FocusEvent(window->executionContext(), type.localName(),
                           FocusEventInit(false, false, nullptr)));
    };
    fire(previousWindow, starfish()->staticStrings()->m_blur);
    fire(this, starfish()->staticStrings()->m_focus);
#ifdef STARFISH_ENABLE_SERVICE_WORKER
    ServiceWorkerProcessManager::instance()->notifyFocus(uid());
#endif
}

void Window::blur()
{
    STARFISH_UNSUPPORTED("Window function: blur");
}

float Window::devicePixelRatio()
{
    return screen()->devicePixelRatio();
}

double Window::scrollX(bool canLeadLayoutThrashing)
{
    if (canLeadLayoutThrashing &&
        !browsingContext()->webView()->inRendering()) {
        browsingContext()->webView()->layoutIfNeeded(false);
    }
    if (document()->frame()) {
        return document()->frame()->asFrameDocument()->scrollLeft();
    }
    return 0;
}

double Window::scrollY(bool canLeadLayoutThrashing)
{
    if (canLeadLayoutThrashing &&
        !browsingContext()->webView()->inRendering()) {
        browsingContext()->webView()->layoutIfNeeded(false);
    }
    if (document()->frame()) {
        return document()->frame()->asFrameDocument()->scrollTop();
    }
    return 0;
}

double Window::pageXOffset()
{
    return scrollX();
}

double Window::pageYOffset()
{
    return scrollY();
}

LayoutUnit Window::scrollWidth(bool canLeadLayoutThrashing)
{
    if (canLeadLayoutThrashing &&
        !browsingContext()->webView()->inRendering()) {
        browsingContext()->webView()->layoutIfNeeded(false);
    }

    if (document()->frame()) {
        return document()->frame()->asFrameDocument()->scrollWidth();
    }
    return 0;
}

LayoutUnit Window::scrollHeight(bool canLeadLayoutThrashing)
{
    if (canLeadLayoutThrashing &&
        !browsingContext()->webView()->inRendering()) {
        browsingContext()->webView()->layoutIfNeeded(false);
    }

    if (document()->frame()) {
        return document()->frame()->asFrameDocument()->scrollHeight();
    }
    return 0;
}

bool Window::scrollToWithoutLayout(double x, double y)
{
    if (document()->frame()) {
        if (document()->frame()->asFrameBlockBox()->asFrameDocument()->scrollTo(
                x, y)) {
            m_scrolling->markAsActive();
            m_scrolling->giveDamageToTarget();

            // CSSOM-View: scroll events fire asynchronously, not inline with
            // each offset change; a synchronous dispatch runs the page's
            // scroll JS inside the scroll/render frame and eats the frame
            // budget during a fling. Queue on the WebView instead and let
            // WebView::rendering() fire it once per rendering pass,
            // coalescing to at most one pending event per target ("pending
            // scroll event targets"), and skip the queue entirely when
            // nothing listens.
            String* eventType = staticStrings()->m_scroll.localName();
            if (!m_scrolling->hasPendingScrollEvent() &&
                document()->hasListenerForTypeOnPath(eventType)) {
                m_scrolling->setPendingScrollEvent(true);
                webView()->pendingScrollEventSet().insert(m_scrolling);
            }

#ifdef STARFISH_ENABLE_A11Y_ATSPI
            // Scrolling moves every exposed rect; the bridge repositions
            // its focus ring (and re-checks bounds) on this ping.
            A11yAtspiTreeSource::notifyPageChanged(document());
#endif
            return true;
        }
    }
    return false;
}

bool Window::scrollTo(ScrollToOptions options)
{
    LayoutUnit x;
    LayoutUnit y;

    if (options.hasLeft()) {
        x = options.left();
    } else {
        x = scrollX();
    }

    if (options.hasTop()) {
        y = options.top();
    } else {
        y = scrollY();
    }

    browsingContext()->webView()->layoutIfNeeded(false);
    return scrollToWithoutLayout(x.toDouble(), y.toDouble());
}

bool Window::scrollBy(ScrollToOptions options)
{
    return scrollTo(options.left() + scrollX(), options.top() + scrollY());
}

bool Window::scrollBy(double x, double y)
{
    return scrollTo(x + scrollX(), y + scrollY());
}

bool Window::handleDefaultEvent(Event* event)
{
    if (EventTarget::handleDefaultEvent(event)) {
        return true;
    }

    if (document() && document()->frame()) {
        if (m_scrolling->handleDefaultEvent(
                event, this, document()->frame()->asFrameBlockBox(),
                OverflowValue::AutoOverflow, OverflowValue::AutoOverflow)) {
            return true;
        }
    }
    return false;
}

void Window::onGlobalPointingEvent(float x, float y, DOMTimeStamp timeStamp,
                                   GlobalPointingEventKind kind)
{
    m_scrolling->onGlobalPointingEvent(x, y, timeStamp, kind);
}

#ifdef STARFISH_ENABLE_TEST
void Window::setNetworkState(bool state)
{
    int sockfd;
    struct ifreq ifr;
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    if (sockfd < 0) {
        return;
    }

    memset(&ifr, 0, sizeof ifr);
    strncpy(ifr.ifr_name, "eth0", IFNAMSIZ);

    if (state) {
        ifr.ifr_flags |= IFF_UP | IFF_RUNNING;
    } else {
        ifr.ifr_flags |= ~IFF_RUNNING;
        // ifr.ifr_flags |= ~IFF_UP;
    }

    ioctl(sockfd, SIOCSIFFLAGS, &ifr);
}

void Window::forceDisableOnloadCapture()
{
    setenv("SCREEN_SHOT", "", 1);
}

void Window::simulateClick(float x, float y)
{
    TouchData data(x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventStart,
                                              &data, 1);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventEnd,
                                              &data, 1);
}

void Window::simulateMouseDown(float x, float y)
{
    MouseData data(MouseButtonValue::LeftButton,
                   MouseButtonsValue::LeftButtonDown,
                   x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio, 0);
    webView()->renderer()->dispatchMouseEvent(MouseEventKind::MouseEventDown,
                                              data, true);
}

void Window::simulateMouseUp(float x, float y)
{
    MouseData data(MouseButtonValue::NoButton, MouseButtonsValue::NoButtonDown,
                   x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio, 0);
    webView()->renderer()->dispatchMouseEvent(MouseEventKind::MouseEventUp,
                                              data, true);
}

void Window::simulateMouseMove(float x, float y)
{
    MouseData data(MouseButtonValue::NoButton, MouseButtonsValue::NoButtonDown,
                   x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio, 0);
    webView()->renderer()->dispatchMouseEvent(MouseEventKind::MouseEventMove,
                                              data, true);
}

void Window::simulateTouchStart(float x, float y)
{
    TouchData data(x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventStart,
                                              &data, 1);
}

void Window::simulateTouchMove(float x, float y)
{
    TouchData data(x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventMove,
                                              &data, 1);
}

void Window::simulateTouchEnd(float x, float y)
{
    TouchData data(x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventEnd,
                                              &data, 1);
}

void Window::simulateTouchCancel(float x, float y)
{
    TouchData data(x * webView()->screenInfo().devicePixelRatio,
                   y * webView()->screenInfo().devicePixelRatio);
    webView()->renderer()->dispatchTouchEvent(TouchEventKind::TouchEventCancel,
                                              &data, 1);
}

bool Window::simulateKeyDown(const std::string& key)
{
    KeyValue keyValue;
    if (!keyToKeyValue(key, keyValue)) {
        return false;
    }
    PlatformKeyEventData data(keyValue);
    webView()->renderer()->dispatchKeyEvent(KeyEventKind::KeyEventDown, data);
    if (keyValue == KeyValue::EnterKey) {
        webView()->renderer()->dispatchKeyEvent(KeyEventKind::KeyEventPress,
                                                data);
    }
    return true;
}

bool Window::simulateKeyUp(const std::string& key)
{
    KeyValue keyValue;
    if (!keyToKeyValue(key, keyValue)) {
        return false;
    }
    PlatformKeyEventData data(keyValue);
    webView()->renderer()->dispatchKeyEvent(KeyEventKind::KeyEventUp, data);
    return true;
}

void Window::simulateVisibilitychange(bool show)
{
    if (show) {
        webView()->renderer()->resume();
    } else {
        webView()->renderer()->pause();
    }
}

void Window::testStart()
{
    invokeTestStartFunction(scriptBindingInstance());
}

String* Window::getLastTTSText()
{
#ifdef STARFISH_ENABLE_TTS
    String* t = TTS::lastSpeechTextForTest();
    return t ? t : String::emptyString;
#else
    return String::emptyString;
#endif
}

void Window::setTTSAccessibilityMode(bool value)
{
#ifdef STARFISH_ENABLE_TTS
    webView()->tts()->setAccessibilityMode(value);
#endif
}

String* Window::getA11yFocusedElementId()
{
#ifdef STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION
    Element* el = webView()->a11yTouchExploration()->focusedElementForTest();
    if (el) {
        return el->getAttributeOrEmpty(staticStrings()->m_id);
    }
#endif
    return String::emptyString;
}
#endif

uint32_t Window::setTimeout(TimerHandler handler, int32_t delay, void* data)
{
    Timer* timer = webView()->timer();
    if (!document()->isFullyActive()) {
        return ++timer->m_timeoutCounter;
    }
    return timer->addTimer(std::max(0, delay), this, handler, data, false);
}

void Window::clearTimeout(int32_t id)
{
    webView()->timer()->removeTimer(id);
}

uint32_t Window::setInterval(TimerHandler handler, int32_t delay, void* data)
{
    Timer* timer = webView()->timer();
    if (!document()->isFullyActive()) {
        return ++timer->m_timeoutCounter;
    }
    return timer->addTimer(std::max(0, delay), this, handler, data, true);
}

void Window::clearInterval(int32_t id)
{
    webView()->timer()->removeTimer(id);
}

String* Window::btoa(ExecutionContext* executionContext, String* data)
{
    return WindowOrWorkerGlobalScope::btoa(executionContext, data);
}

String* Window::atob(ExecutionContext* executionContext, String* data)
{
    return WindowOrWorkerGlobalScope::atob(executionContext, data);
}

void Window::queueMicrotask(ExecutionContext* executionContext,
                            ScriptObject callback)
{
    WindowOrWorkerGlobalScope::queueMicrotask(executionContext, callback);
}

ScriptValue Window::structuredClone(ExecutionContext* executionContext,
                                    ScriptValue value)
{
    return structuredClone(executionContext, value,
                           StructuredSerializeOptions());
}

ScriptValue Window::structuredClone(ExecutionContext* executionContext,
                                    ScriptValue value,
                                    StructuredSerializeOptions options)
{
    return WindowOrWorkerGlobalScope::structuredClone(
        executionContext, this->executionContext(), value, options);
}

#ifdef STARFISH_ENABLE_CANVAS
Promise* Window::createImageBitmap(ExecutionContext* executionContext,
                                   ImageBitmapSource image,
                                   ImageBitmapOptions options)
{
    return WindowOrWorkerGlobalScope::createImageBitmap(executionContext, image,
                                                        options);
}

Promise* Window::createImageBitmap(ExecutionContext* executionContext,
                                   ImageBitmapSource image, int32_t sx,
                                   int32_t sy, int32_t sw, int32_t sh,
                                   ImageBitmapOptions options)
{
    return WindowOrWorkerGlobalScope::createImageBitmap(
        executionContext, image, sx, sy, sw, sh, options);
}
#endif
void Window::alert()
{
    alert(String::emptyString);
}

#if defined(STARFISH_ENABLE_CDP)
void Window::emitCDPDialog(const char* type, String* message,
                           String* defaultPrompt)
{
    WebView* wv = webView();
    if (!wv || !wv->cdpServer() || !wv->cdpServer()->dispatcher()) {
        return;
    }
    String* urlStr = document()->urlString();
    std::string url = urlStr ? urlStr->toUTF8NonGCString() : std::string();
    std::string msg = message->toUTF8NonGCString();
    std::string def =
        defaultPrompt ? defaultPrompt->toUTF8NonGCString() : std::string();
    wv->cdpServer()->dispatcher()->emitJavaScriptDialogOpening(wv, url, msg,
                                                               type, def);
}
#endif

void Window::alert(String* message)
{
#if defined(STARFISH_ENABLE_CDP)
    emitCDPDialog("alert", message, nullptr);
#endif
    // calls the platform's alert UI
    struct Param {
        std::string title;
        std::string message;
    };

    Param* p = new Param();
    p->title =
        document()->location()->url()->origin()->toUTF8NonGCString().data();
    p->message = message->toUTF8NonGCString().data();
    webView()->renderer()->callHandler(WindowHandlerShowAlert, (void*)p);
}

bool Window::confirm(String* message)
{
    // Single-thread CDP MVP: alert/confirm/prompt cannot block the engine
    // waiting for an async Page.handleJavaScriptDialog response, so the dialog
    // is announced and the call proceeds immediately with the dismiss-default.
    // confirm() defaults to false (dismiss).
#if defined(STARFISH_ENABLE_CDP)
    emitCDPDialog("confirm", message, nullptr);
#endif
    return false;
}

Optional<String*> Window::prompt(String* message, String* defaultValue)
{
    // See confirm(): proceeds with the dismiss-default (null) immediately.
#if defined(STARFISH_ENABLE_CDP)
    emitCDPDialog("prompt", message, defaultValue);
#endif
    return Optional<String*>();
}

void Window::processUrlFragment(String* name)
{
    Node* n = document()->getElementById(name);
    if (n) {
        setCSSTarget(n);
        return;
    }

    Node* anchor = Traverse::findDescendant(document(), [&](Node* child) {
        if (child->isHTMLAnchorElement() &&
            child->asHTMLAnchorElement()->name().localName()->equals(name)) {
            return true;
        } else {
            return false;
        }
    });

    if (anchor) {
        setCSSTarget(anchor);
    }
}

void Window::setCSSTarget(Node* n)
{
    releaseCSSTarget();

    m_cssTarget = n;
    if (m_cssTarget) {
        m_cssTarget->setState(Node::NodeStateTarget, true);
    }
}

void Window::releaseCSSTarget()
{
    if (m_cssTarget) {
        m_cssTarget->setState(Node::NodeStateTarget, false);
    }
}

bool Window::dispatchErrorEvent(ErrorEventInit& errorInfo)
{
    // HTML reports an uncaught exception with a cancelable error event.
    // https://html.spec.whatwg.org/multipage/webappapis.html#report-an-exception
    errorInfo.setCancelable(true);
    Event* errorEvent =
        new ErrorEvent(document()->executionContext(),
                       staticStrings()->m_error.localName(), errorInfo);
    return dispatchEventByUA(errorEvent);
}

bool Window::checkSecurityPolicy()
{
    return document()->contentSecurityPolicy()->allowEval(
        CSPDirectives::ScriptSrc);
}

Promise* Window::fetch(RequestInfo& input)
{
    return Fetch::fetch(executionContext(), input);
}

Promise* Window::fetch(RequestInfo& input, RequestInit& init)
{
    return Fetch::fetch(executionContext(), input, init);
}

Performance* Window::performance()
{
    if (!m_performance) {
        m_performance = Performance::create(executionContext());
    }
    return m_performance.value();
}

Crypto* Window::crypto()
{
    if (!m_crypto) {
        m_crypto = Crypto::create(executionContext());
    }
    return m_crypto.value();
}

CustomElementRegistry* Window::customElements()
{
    if (!m_customElementRegistry) {
        m_customElementRegistry = new CustomElementRegistry(executionContext());
    }
    return m_customElementRegistry.value();
}

DEFINE_EVENT_LISTENER(Window, abort);
DEFINE_EVENT_LISTENER(Window, blur);
DEFINE_EVENT_LISTENER(Window, click);
DEFINE_EVENT_LISTENER(Window, change);
DEFINE_EVENT_LISTENER(Window, error);
DEFINE_EVENT_LISTENER(Window, focus);
DEFINE_EVENT_LISTENER(Window, input);
DEFINE_EVENT_LISTENER(Window, invalid);
DEFINE_EVENT_LISTENER(Window, keydown);
DEFINE_EVENT_LISTENER(Window, keypress);
DEFINE_EVENT_LISTENER(Window, keyup);
DEFINE_EVENT_LISTENER(Window, load);
DEFINE_EVENT_LISTENER(Window, loadstart);
DEFINE_EVENT_LISTENER(Window, mousedown);
DEFINE_EVENT_LISTENER(Window, mousemove);
DEFINE_EVENT_LISTENER(Window, mouseover);
DEFINE_EVENT_LISTENER(Window, mouseout);
DEFINE_EVENT_LISTENER(Window, mouseenter);
DEFINE_EVENT_LISTENER(Window, mouseleave);
DEFINE_EVENT_LISTENER(Window, mouseup);
DEFINE_EVENT_LISTENER(Window, progress);
DEFINE_EVENT_LISTENER(Window, resize);
DEFINE_EVENT_LISTENER(Window, submit);
DEFINE_EVENT_LISTENER(Window, select);
DEFINE_EVENT_LISTENER(Window, toggle);
DEFINE_EVENT_LISTENER(Window, securitypolicyviolation);
DEFINE_EVENT_LISTENER(Window, storage);
DEFINE_EVENT_LISTENER(Window, message);
DEFINE_EVENT_LISTENER(Window, messageerror);
DEFINE_EVENT_LISTENER(Window, rejectionhandled);
DEFINE_EVENT_LISTENER(Window, unhandledrejection);
DEFINE_EVENT_LISTENER(Window, unload);
DEFINE_EVENT_LISTENER(Window, pageshow);
DEFINE_EVENT_LISTENER(Window, pagehide);
DEFINE_EVENT_LISTENER(Window, scroll);
DEFINE_EVENT_LISTENER(Window, wheel);
DEFINE_EVENT_LISTENER(Window, ttsstart);
DEFINE_EVENT_LISTENER(Window, ttsend);
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
DEFINE_EVENT_LISTENER(Window, touchstart);
DEFINE_EVENT_LISTENER(Window, touchend);
DEFINE_EVENT_LISTENER(Window, touchmove);
DEFINE_EVENT_LISTENER(Window, touchcancel);
#endif
DEFINE_EVENT_LISTENER(Window, pointerdown);
DEFINE_EVENT_LISTENER(Window, pointerup);
DEFINE_EVENT_LISTENER(Window, pointermove);
#ifdef STARFISH_ENABLE_MULTIMEDIA
DEFINE_EVENT_LISTENER(Window, suspend);
DEFINE_EVENT_LISTENER(Window, emptied);
DEFINE_EVENT_LISTENER(Window, stalled);
DEFINE_EVENT_LISTENER(Window, loadedmetadata);
DEFINE_EVENT_LISTENER(Window, loadeddata);
DEFINE_EVENT_LISTENER(Window, canplay);
DEFINE_EVENT_LISTENER(Window, canplaythrough);
DEFINE_EVENT_LISTENER(Window, playing);
DEFINE_EVENT_LISTENER(Window, waiting);
DEFINE_EVENT_LISTENER(Window, seeking);
DEFINE_EVENT_LISTENER(Window, seeked);
DEFINE_EVENT_LISTENER(Window, ended);
DEFINE_EVENT_LISTENER(Window, durationchange);
DEFINE_EVENT_LISTENER(Window, timeupdate);
DEFINE_EVENT_LISTENER(Window, play);
DEFINE_EVENT_LISTENER(Window, pause);
DEFINE_EVENT_LISTENER(Window, ratechange);
DEFINE_EVENT_LISTENER(Window, volumechange);
#endif
#if defined(STARFISH_WEBWORKER_NOT_HOST)
DEFINE_EVENT_LISTENER(Window, hashchange);
#endif

Optional<Selection*> Window::getSelection()
{
    return document()->getSelection();
}

CSSStyleDeclaration* Window::getComputedStyle(Element* element)
{
    return element->getComputedStyle();
}

CSSStyleDeclaration* Window::getComputedStyle(Element* element,
                                              Optional<String*> pseudoElt)
{
    return element->getComputedStyle();
}

MediaQueryList* Window::matchMedia(String* query)
{
    if (!document()) {
        return nullptr;
    }

    return document()->mediaQueryListMatcher()->matchMedia(query);
}

// https://html.spec.whatwg.org/multipage/browsers.html#named-access-on-the-window-object
Optional<WindowProxy*> Window::namedChildWindow(String* name)
{
    if (!document() || !name->length()) {
        return {};
    }
    auto* frames = ensureFrames();
    for (uint32_t i = 0, length = frames->length(); i < length; ++i) {
        auto node = frames->item(i);
        if (!node->isHTMLIFrameElement()) {
            continue;
        }
        auto* frame = node->asHTMLIFrameElement();
        auto* context = frame->browsingContext();
        if (!context || !context->name()->equals(name)) {
            continue;
        }
        // HTML selects the first child with this target name in tree order.
        // Chromium and Firefox also expose a cross-origin child when its
        // name still matches the embedding element's name attribute. Widget
        // siblings use this to address postMessage to the intended window.
        // An independently renamed cross-origin child is never exposed.
        // https://github.com/whatwg/html/issues/12663
        if (frame->nameAttr()->equals(name) ||
            document()->webOrigin()->isSameOrigin(
                context->document()->webOrigin())) {
            return frame->contentWindow();
        }
        break;
    }
    return {};
}

Optional<ScriptObject> Window::defaultNamedGetter(String* name)
{
    if (auto child = namedChildWindow(name)) {
        return child.value()->scriptObject();
    }
    if (document()) {
        HTMLCollection* coll = document()->namedAccess(name);
        if (coll) {
            if (coll->length() > 1) {
                return coll->scriptObject();
            } else if (coll->length() == 1) {
                return coll->item(0)->scriptObject();
            }
        }
    }

    return Optional<ScriptObject>();
}

Window* Window::defaultIndexedGetter(uint32_t idx)
{
    auto item = ensureFrames()->item(idx);
    if (item) {
        if (item->isHTMLIFrameElement()) {
            STARFISH_ASSERT(item->asHTMLIFrameElement()->contentWindow());
            return item->asHTMLIFrameElement()->contentWindow()->window();
        } else {
            STARFISH_ASSERT_NOT_REACHED();
        }
        // TODO Handle HTMLFrameElement
        // else if (item->isHTMLFrameElement()) {}
    }
    return nullptr;
}

uint32_t Window::length()
{
    return ensureFrames()->length();
}

void Window::invalidateFramesIfNeeded()
{
    if (m_frames) {
        m_frames->getNodeListImpl().invalidateCache();
    }
}

static bool gatherFrames(Node* node, void* data, GCVector<Node*>* collection)
{
    StaticStrings* strings = (StaticStrings*)data;
    if (node->isElement()) {
        if (node->asElement()->name().localNameAtomic() ==
                strings->m_frameTagName.localNameAtomic() ||
            node->asElement()->name().localNameAtomic() ==
                strings->m_iframeTagName.localNameAtomic()) {
            return true;
        }
    }
    return false;
};

NodeList* Window::ensureFrames()
{
    if (!m_frames) {
        m_frames =
            new NodeList(document(), gatherFrames, staticStrings(), true);
    }
    return m_frames.value();
}

#ifdef STARFISH_ENABLE_TEST
void Window::screenShot(std::string filePath, void (*callback)(void*),
                        void* data)
{
    browsingContext()->webView()->renderer()->screenShot(filePath, callback,
                                                         data);
}
#endif

uint32_t Window::requestAnimationFrame(TimerHandler handler, void* data)
{
    Timer* timer = webView()->timer();
    if (!document()->isFullyActive()) {
        return ++timer->m_requestAnimationFrameCounter;
    }
    return timer->requestAnimationFrame(this, handler, data);
}

void Window::cancelAnimationFrame(int32_t reqID)
{
    webView()->timer()->cancelAnimationFrame(reqID);
}

String* Window::name()
{
    return m_browsingContext->name();
}

void Window::setName(String* name)
{
    m_browsingContext->setName(name);
}

#ifdef STARFISH_ENABLE_OBSOLETE_SPEC
Event* Window::event()
{
    return m_currentDispatchingEvent;
}

void Window::setEvent(Event* e)
{
    m_currentDispatchingEvent = e;
}
#endif

#if defined(STARFISH_ENABLE_IDB)
IDBFactory* Window::indexedDB()
{
    if (!m_idbFactory) {
        IDBStorageManager::instance().start();
        m_idbFactory = new IDBFactory(executionContext());
    }

    return m_idbFactory;
}
#endif

void Window::addAboutToBeNotifiedRejectedPromise(
    Escargot::PromiseObjectRef* promise)
{
    m_aboutToBeNotifiedRejectedPromises.push_back(promise);
    schedulePromiseRejectionNotification();
}

void Window::handlePromiseHandlerAddedAfterReject(
    Escargot::PromiseObjectRef* promise)
{
    for (size_t i = 0; i < m_aboutToBeNotifiedRejectedPromises.size(); i++) {
        if (m_aboutToBeNotifiedRejectedPromises[i] == promise) {
            m_aboutToBeNotifiedRejectedPromises.erase(
                m_aboutToBeNotifiedRejectedPromises.begin() + i);
            return;
        }
    }

    // Escargot has no [[PromiseIsHandled]] query, so a handler attached while
    // unhandledrejection is being dispatched is recorded here instead.
    for (size_t i = 0; i < m_notifyingRejectedPromises.size(); i++) {
        if (m_notifyingRejectedPromises[i] == promise) {
            m_notifyingRejectedPromises[i] = nullptr;
            return;
        }
    }

    for (size_t i = 0; i < m_outstandingRejectedPromises.size(); i++) {
        void** link = m_outstandingRejectedPromises[i];
        if (!*link || GC_REVEAL_POINTER(reinterpret_cast<GC_hidden_pointer>(
                          *link)) != promise) {
            continue;
        }
        GC_unregister_disappearing_link(link);
        m_outstandingRejectedPromises.erase(
            m_outstandingRejectedPromises.begin() + i);

        // The spec fires rejectionhandled from a queued task, not from within
        // the then() call that attached the handler.
        webView()->messageLoop()->addIdler(
            this,
            [](size_t handle, void* data, void* data1) {
                Window* window = static_cast<Window*>(data);
                window->dispatchPromiseRejectionEvent(
                    window->staticStrings()->m_rejectionhandled.localName(),
                    static_cast<Escargot::PromiseObjectRef*>(data1), false);
            },
            this, promise);
        return;
    }
}

void Window::schedulePromiseRejectionNotification()
{
    if (m_hasScheduledPromiseRejectionCheck) {
        return;
    }
    m_hasScheduledPromiseRejectionCheck = true;
    webView()->messageLoop()->addIdler(
        this,
        [](size_t handle, void* data) {
            static_cast<Window*>(data)->notifyAboutRejectedPromises();
        },
        this);
}

bool Window::dispatchPromiseRejectionEvent(String* type,
                                           Escargot::PromiseObjectRef* promise,
                                           bool cancelable)
{
    PromiseRejectionEventInit init;
    init.setPromise(promise);
    init.setReason(promise->promiseResult());
    init.setCancelable(cancelable);
    return dispatchEvent(
        new PromiseRejectionEvent(executionContext(), type, init));
}

// https://html.spec.whatwg.org/multipage/webappapis.html#notify-about-rejected-promises
void Window::notifyAboutRejectedPromises()
{
    m_hasScheduledPromiseRejectionCheck = false;
    if (m_aboutToBeNotifiedRejectedPromises.empty()) {
        return;
    }

    STARFISH_ASSERT(m_notifyingRejectedPromises.empty());
    m_notifyingRejectedPromises.swap(m_aboutToBeNotifiedRejectedPromises);

    for (size_t i = 0; i < m_notifyingRejectedPromises.size(); i++) {
        Escargot::PromiseObjectRef* promise = m_notifyingRejectedPromises[i];
        if (!promise) {
            continue;
        }
        bool notCanceled = dispatchPromiseRejectionEvent(
            staticStrings()->m_unhandledrejection.localName(), promise, true);
        if (notCanceled) {
            String* logMsg =
                String::fromUTF8("Uncaught (in promise) ")
                    ->concat(toBrowserString(scriptBindingInstance(),
                                             promise->promiseResult()));
            STARFISH_LOG_ERROR("%s", logMsg->toUTF8NonGCString().data());
            if (webBase() && webBase()->console()) {
                webBase()->console()->reportUnhandledRejection(logMsg);
            }
        }
        if (!m_notifyingRejectedPromises[i]) {
            continue;
        }

        STARFISH_ASSERT(GC_base(promise) != 0);
        void** link = reinterpret_cast<void**>(GC_MALLOC_ATOMIC(sizeof(void*)));
        *link = reinterpret_cast<void*>(GC_HIDE_POINTER(promise));
        GC_GENERAL_REGISTER_DISAPPEARING_LINK(link, promise);
        m_outstandingRejectedPromises.push_back(link);
    }
    m_notifyingRejectedPromises.clear();

    // Drop the links whose promise has been collected.
    size_t alive = 0;
    for (size_t i = 0; i < m_outstandingRejectedPromises.size(); i++) {
        if (*m_outstandingRejectedPromises[i]) {
            m_outstandingRejectedPromises[alive++] =
                m_outstandingRejectedPromises[i];
        }
    }
    m_outstandingRejectedPromises.resize(alive);
}

} // namespace Starfish
