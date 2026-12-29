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

#include <SkMatrix.h>
#include <sstream>

#include "StarfishConfig.h"
#include "Starfish.h"

#include "browser/history/HistoryManager.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "core/dom/Attr.h"
#include "core/dom/Attribute.h"
#include "core/dom/BroadcastChannel.h"
#include "core/dom/CDATASection.h"
#include "core/dom/Comment.h"
#include "core/dom/CustomEvent.h"
#include "core/dom/CustomElementRegistry.h"
#include "core/dom/ProcessingInstruction.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#ifdef STARFISH_ENABLE_SERVICE_WORKER
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#endif
#include "core/dom/DocumentFragment.h"
#include "core/dom/DOMException.h"
#include "core/dom/DOMImplementation.h"
#include "core/dom/Event.h"
#include "core/dom/HTMLSlotElement.h"
#include "core/dom/HTMLLinkElement.h"
#include "core/dom/UIEvent.h"
#include "core/dom/MouseEvent.h"
#include "core/dom/PointerEvent.h"
#include "core/dom/FocusEvent.h"
#include "core/dom/KeyboardEvent.h"
#include "core/dom/TouchEvent.h"
#include "core/page/HashChangeEvent.h"
#include "core/storage/StorageEvent.h"
#ifdef STARFISH_ENABLE_A11Y_ATSPI
#include "core/page/A11yAtspiTreeSource.h"
#endif
#if defined(STARFISH_ENABLE_TTS) && \
    defined(STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION)
#include "core/modules/tts/A11yLiveRegion.h"
#endif
#include "core/dom/HTMLBaseElement.h"
#include "core/dom/HTMLBodyElement.h"
#include "core/dom/HTMLCollection.h"
#include "core/dom/HTMLAllCollection.h"
#include "core/dom/HTMLDocument.h"
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/HTMLFormElement.h"
#include "core/dom/HTMLTitleElement.h"
#include "core/dom/HTMLAnchorElement.h"
#include "core/dom/HTMLDialogElement.h"
#include "core/dom/HTMLImageElement.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/HTMLMapElement.h"
#include "core/dom/HTMLScriptElement.h"
#include "core/dom/HTMLTemplateElement.h"
#include "core/dom/HTMLUnknownElement.h"
#ifdef STARFISH_ENABLE_MULTIMEDIA
#include "core/dom/HTMLMediaElement.h"
#endif
#include "core/dom/svg/SVGDocument.h"
#include "core/dom/svg/SVGUseElement.h"
#include "core/dom/Text.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/Traverse.h"
#include "core/dom/builder/html/HTMLDocumentBuilder.h"
#include "core/dom/parser/PreloadScanner.h"
#include "core/dom/parser/HTMLParser.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/Range.h"
#include "core/dom/Selection.h"
#include "core/dom/NodeIterator.h"
#include "core/dom/MutationObserver.h"
#include "core/dom/TreeWalker.h"
#include "core/dom/NamedNodeMap.h"
#include "core/dom/NodeFilter.h"
#include "core/dom/IntersectionObserver.h"
#include "core/dom/DOMRect.h"
#include "core/dom/IntersectionObserverEntry.h"
#include "core/modules/resize_observer/ResizeObserver.h"
#include "core/style/FontFaceSet.h"
#include "core/modules/resize_observer/ResizeObserverEntry.h"
#include "core/extra/Console.h"
#include "core/layout/FrameDocument.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/BrowsingContext.h"
#ifdef STARFISH_ENABLE_OBSOLETE_SPEC
#include "core/page/Screen.h"
#endif
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/MediaQueryListMatcher.h"
#include "core/style/QueryContainers.h"
#include "core/style/StyleSheetList.h"
#include "core/style/AdoptedStyleSheets.h"
#include "core/style/StyleRule.h"
#include "core/style/GradientData.h"
#include "core/animation/AnimationExecutor.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/modules/canvas/NativeGradient.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "platform/loader/ResourceLoader.h"
#include "platform/loader/ImageResource.h"
#include "platform/file/PlatformFile.h"
#include "platform/loader/ImageResource.h"
#include "platform/network/curl/NetworkSharedResourceManager.h"
#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/domains/AXChangeNotifier.h"
#include "core/cdp/domains/TargetDomain.h"
#endif

namespace Starfish {
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
extern uint64_t g_profilingBaseTime;
#endif
Document::Document(Window* window, ScriptBindingInstance* scriptBindingInstance,
                   ResourceURL* uri, String* charSet,
                   bool doesParticipateInRendering, bool deferInitialization)
    : Node(this)
    , m_inParsing(false)
    , m_didLoadBrokenImage(false)
    , m_typeIsXML(true)
    , m_doesParticipateInRendering(doesParticipateInRendering)
    , m_designMode(false)
    , m_compatibilityMode(Document::NoQuirksMode)
    , m_pageVisibilityState(VisibilityStateVisible)
    , m_readyState(DocumentReadyStateLoading)
    , m_throwOnDynamicMarkupInsertion(false)
    , m_ignoreOpensDuringUnloadCounter(false)
    , m_salvageable(true)
    , m_domContentLoadedFired(false)
    , m_onLoadFired(false)
    , m_pageShowing(false)
    , m_isFocusRingCacheValid(false)
    , m_isDialogsInShowModalCacheValid(false)
    , m_isMutationObserverMicroTaskQueued(false)
    , m_executionContext(new ExecutionContext(window, scriptBindingInstance,
                                              uri, charSet, this, true))
    , m_window(window)
    , m_baseElementURL(nullptr)
    , m_baseTarget(String::emptyString)
    , m_contentType(String::createASCIIString("application/xml"))
    , m_resourceLoader(new ResourceLoader(this))
    , m_fontSelector(FontSelector::create(this,
                                          webView()->platformFontSelector(),
                                          webView()->platformFontCache()))
    , m_fonts(nullptr)
    , m_preloadScanner(nullptr)
    , m_styleResolver(new StyleResolver(this))
    , m_documentBuilder(nullptr)
    , m_styleSheetList(nullptr)
    , m_adoptedStyleSheetsProxy(nullptr)
    , m_brokenImage(nullptr)
    , m_animationExecutor(new AnimationExecutor())
    , m_domVersion(0)
    , m_implementation(nullptr)
    , m_pendingDocumentParsingIdlerHandle(MessageLoopInvalidID)
    , m_contentLanguage(String::emptyString)
    , m_mediaQueryListMatcher(nullptr)
    , m_resolvedModuleSpecifiers(nullptr)
    , m_referrerPolicy(ReferrerPolicy::Empty)
#ifdef STARFISH_TIZEN
    , m_tizenWidgetTransparentBackground(0)
#endif
    , m_nativeGradientCache(nullptr)
    , m_nativeGradientCacheTotalSize(0)
    , m_webFontResolveVersionForCanvas(0)
    , m_mutationTypes(MutationObserverOptionType::kNone)
{
    setBaseURL(fallbackBaseURL());
    if (Optional<BrowsingContext*> parent =
            browsingContext()->parentBrowsingContext()) {
        executionContext()->setSecureContext(
            parent->document()->executionContext()->isSecureContext());
    }

    // TODO https://html.spec.whatwg.org/multipage/origin.html#concept-origin
    // For Document objects
    // If the Document's active sandboxing flag set has its sandboxed origin
    // browsing context flag set
    // If the Document was generated from a data: URL
    // A unique opaque origin assigned when the Document is created.

    // If the Document's URL's scheme is a network scheme
    // A copy of the Document's URL's origin assigned when the Document is
    // created.

    // The document.open() method can change the Document's URL to
    // "about:blank". Therefore the origin is assigned when the Document is
    // created.

    // If the Document is the initial "about:blank" document
    // The one it was assigned when its browsing context was created.
    // A javascript: document is not given the parent's origin: a frame of
    // any origin can navigate itself to javascript:, and its script would
    // then run as the parent. HTML derives that origin from the navigation's
    // initiator and the replaced document, which this constructor cannot see
    // (https://html.spec.whatwg.org/multipage/browsing-the-web.html#evaluate-a-javascript:-url).
    if (uri->urlString()->equals("about:blank") &&
        browsingContext()->parentBrowsingContext()) {
        setWebOrigin(browsingContext()
                         ->parentBrowsingContext()
                         ->document()
                         ->webOrigin());
    }
    // If the Document is a non-initial "about:blank" document
    // The origin of the incumbent settings object when the navigate algorithm
    // was invoked, or, if no script was involved, the origin of the node
    // document of the element that initiated the navigation to that URL.

    // If the Document was created as part of the processing for javascript:
    // URLs
    // The origin of the active document of the browsing context being navigated
    // when the navigate algorithm was invoked.

    // If the Document is an iframe srcdoc document
    // The origin of the Document's browsing context's browsing context
    // container's node document.

    // If the Document was obtained in some other manner (e.g. a Document
    // created using the createDocument() API, etc)
    // The default behavior as defined in the WHATWG DOM standard applies.
    // [DOM].

    // The origin is a unique opaque origin assigned when the Document is
    // created.

    setStyle(m_styleResolver->resolveDocumentStyle(this));
    StaticStrings* sstrs = m_window->starfish()->staticStrings();

    const char ua[] =
#include "core/style/UserAgentStyleSheet.css"
        ;
    // we assume that there is no important rule in ua-sheet
    STARFISH_ASSERT(strstr(ua, "important") == 0);
    CSSStyleSheet* userAgentStyleSheet =
        new CSSStyleSheet(this, String::createASCIIStringWithNoCopy(ua));
    userAgentStyleSheet->parseSheetIfneeds();
    GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>> webFonts;
    userAgentStyleSheet->collectRulesOfSheet(
        userAgentStyleSheet, webFonts,
        new StyleRuleContext(userAgentStyleSheet->url(), new CascadeLayer()),
        styleResolver());

    size_t rules = userAgentStyleSheet->styleRules().size();
    for (size_t j = 0; j < rules; j++) {
        userAgentStyleSheet->styleRules()[j].first->setIsUARule(true);
    }

    m_styleResolver->addSheet(userAgentStyleSheet);

    auto df = new FrameDocument(this);
    setFrame(df);
    if (!deferInitialization) {
        loadBuiltinPolyfill(webView()->builtinPolyfillPathString());
    }

    m_isConnected = true;
    m_nativeGradientCache =
        new GCUnorderedMap<GradientDrawingInfo*, NativeGradient*,
                           std::hash<GradientDrawingInfo*>,
                           std::equal_to<GradientDrawingInfo*>>();
}

NodeIterator* Document::createNodeIterator(Node* root, unsigned whatToShow,
                                           ScriptValue filter)
{
    return new NodeIterator(this, root, whatToShow, filter);
}

TreeWalker* Document::createTreeWalker(Node* root, unsigned whatToShow,
                                       ScriptValue filter)
{
    return new TreeWalker(this, root, whatToShow, filter);
}

BrowsingContext* Document::browsingContext() const
{
    return window()->browsingContext();
}

ScriptBindingInstance* Document::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

Location* Document::location()
{
    if (window()->document() != this) {
        return nullptr;
    }
    return window()->location();
}

String* Document::referrer()
{
    return executionContext()->referrer();
}

ReferrerPolicy Document::referrerPolicy()
{
    // https://www.w3.org/TR/referrer-policy/#referrer-policy-delivery
    if (webOrigin()->isOpaque()) {
        return ReferrerPolicy::NoReferrer;
    }

    if (browsingContext()->isTopLevelBrowsingContext()) {
        return m_referrerPolicy;
    }

    if (m_referrerPolicy != ReferrerPolicy::Empty) {
        return m_referrerPolicy;
    } else {
        return browsingContext()
            ->parentBrowsingContext()
            ->document()
            ->referrerPolicy();
    }
}

bool Document::isCookieAverse() const
{
    // https://html.spec.whatwg.org/multipage/dom.html#cookie-averse-document-object
    // The spec defines two conditions; only the "no browsing context" one is
    // handled here. The "URL's scheme is not a network scheme" condition is
    // intentionally left to the existing getter/setter handling (file: routes
    // through the cookie store, opaque non-file origins throw SecurityError) so
    // this change does not alter that behavior.
    //
    // A document's browsing context is non-null only while it is the active
    // document of its window's browsing context, so a document created outside
    // any browsing context (e.g. via DOMImplementation.createHTMLDocument() or
    // DOMParser) is detected here. Note browsingContext() cannot be used: such
    // a document shares its creator's window, so it would report the creator's
    // (non-null) browsing context.
    return window()->document() != this;
}

String* Document::cookie()
{
    // TODO : Throw a "SecurityError" DOMException on getting and setting.
    // * If the contents are sandboxed into a unique origin (e.g. in an iframe
    //   with the sandbox attribute)

    if (isCookieAverse()) {
        return String::emptyString;
    }

    if ((!documentURI()->isFileURL()) && webOrigin()->isOpaque()) {
        throw new DOMException(
            executionContext(), DOMException::Code::SECURITY_ERR,
            "Access is denied for this document, origin is opaque");
    }

    String* ret =
        NetworkSharedResourceManager::getInstance()->cookies(documentURI());
    return ret;
}

void Document::setCookie(String* cookie)
{
    if (isCookieAverse()) {
        return;
    }

    if ((!documentURI()->isFileURL()) && webOrigin()->isOpaque()) {
        throw new DOMException(
            executionContext(), DOMException::Code::SECURITY_ERR,
            "Access is denied for this document, origin is opaque");
    }
    NetworkSharedResourceManager::getInstance()->setCookies(
        executionContext(), documentURI(), cookie);
}

void Document::activatePendingNavigation(Resource* resource)
{
    m_doesParticipateInRendering = true;
    loadBuiltinPolyfill(webView()->builtinPolyfillPathString());
    m_resourceLoader->markDocumentOpenState();
    m_resourceLoader->trackDocumentResource(resource);
}

void Document::init(HistoryManagerAction type, ReferrerURL* referrerURL,
                    Optional<String*> srcdocSource, bool pendingNavigation)
{
    if (!pendingNavigation) {
        m_resourceLoader->markDocumentOpenState();
    }

    auto* builder = new HTMLDocumentBuilder(this);
    m_documentBuilder = builder;
    if (srcdocSource) {
        // The container supplies the HTML and its about base URL at navigation.
        // A URL navigation to the same spelling has no inline response.
        // https://html.spec.whatwg.org/multipage/iframe-embed-object.html#process-the-iframe-attributes
        auto* container = browsingContext()->sourceElement()->document();
        m_srcdocBaseURL = container->baseURL();
        updateBaseURL();
        setCompatibilityMode(CompatibilityMode::NoQuirksModeForce);
        setReferrer(referrerURL);
        setContentType(String::createASCIIString("text/html"));
        setTypeIsXML(false);
        window()->webView()->messageLoop()->addIdler(
            window(),
            [](size_t, void* data, void* source) {
                auto* builder = static_cast<HTMLDocumentBuilder*>(data);
                auto* document = builder->document();
                if (document->documentBuilder() == builder) {
                    MicroTaskExecutionManager microtasks(
                        document->scriptBindingInstance()->engineInstance());
                    auto* html = static_cast<String*>(source);
                    document->m_preloadScanner =
                        new PreloadScanner(document, html);
                    builder->parseSource(html);
                }
            },
            builder, srcdocSource.value());
        return;
    }
    builder->build(documentURI(), referrerURL, type);
}

WindowProxy* Document::open(String* url, String* name, String* features)
{
    // TODO If this Document object is not an active document, then throw an
    // "InvalidStateError" DOMException exception.
    STARFISH_UNSUPPORTED_METHOD();
    return nullptr;
}

Document* Document::open(Document* responsibleDoc, String*, String*)
{
    // https://html.spec.whatwg.org/multipage/dynamic-markup-insertion.html#opening-the-input-stream

    // If document is an XML document, then throw an "InvalidStateError"
    // DOMException exception.
    if (typeIsXML()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    STARFISH_ASSERT(isHTMLDocument());
    // If document's throw-on-dynamic-markup-insertion counter is greater than
    // 0, then throw an "InvalidStateError" DOMException.
    if (m_throwOnDynamicMarkupInsertion) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    // TODO (implement WindowProxy) If document is not an active document, then
    // return document.
    // TODO (implement WindowProxy) If document's origin is not same origin to
    // the origin of the responsible document specified by the entry settings
    // object, then throw a "SecurityError" DOMException.
    if (!responsibleDoc->webOrigin()->isSameOrigin(webOrigin())) {
        throw new DOMException(responsibleDoc->executionContext(),
                               DOMException::Code::SECURITY_ERR);
    }
    // If document has an active parser whose script nesting level is greater
    // than 0, then return document.
    if (m_documentBuilder && currentScript().hasValue()) {
        return this;
    }

    // Similarly, if document's ignore-opens-during-unload counter is greater
    // than 0, then return document.
    if (m_ignoreOpensDuringUnloadCounter) {
        return this;
    }

    // The one- and two-argument open() overload ignores both legacy
    // arguments and opens an HTML input stream.
    // Set document's salvageable state to false.
    m_salvageable = false;
    // TODO Prompt to unload document. If the user refused to allow the document
    // to be unloaded, then return document.
    // Unload document,
    // TODO with the recycle parameter set to true.
    // Abort document.
    // Erase all event listeners from the shadow-including inclusive
    // descendants.
    GCVector<Node*> roots;
    roots.push_back(this);
    for (size_t i = 0; i < roots.size(); ++i) {
        Node* root = roots[i];
        for (Node* node = root; node; node = Traverse::next(node, root)) {
            node->clearEventListeners();
            if (node->isElement()) {
                if (auto shadowRoot = node->asElement()->internalShadowRoot()) {
                    roots.push_back(shadowRoot.value());
                }
            }
        }
    }
    if (window()->document() == this) {
        window()->clearEventListeners();
    }
    // Remove any tasks associated with document in any task source.
    dispose();

    // Remove all child nodes of document, without firing any mutation events.
    while (firstChild()) {
        removeChild(firstChild());
    }
    // TODO Call the JavaScript InitializeHostDefinedRealm() abstract operation
    // with the following customizations:
    // TODO For the global object, create a new Window object window.
    // TODO For the global this value, use document's browsing context's
    // associated WindowProxy.
    // TODO Let realm execution context be the created JavaScript execution
    // context.
    // TODO Set up a window environment settings object with realm execution
    // context.
    // TODO Set the active document of document's browsing context to document
    // with window.
    // TODO Replace document's singleton objects with new instances of those
    // objects, created in window's Realm. (This includes in particular the
    // History, ApplicationCache, and Navigator, objects, the various BarProp
    // objects, the two Storage objects, the various HTMLCollection objects, and
    // objects defined by other specifications, like Selection. It also includes
    // all the Web IDL prototypes in the JavaScript binding, including
    // document's prototype.)
    // Change document's character encoding to UTF-8.
    setCharacterSet(String::fromUTF8("UTF-8"));

    // TODO If document is ready for post-load tasks, then set document's reload
    // override flag and set document's reload override buffer to the empty
    // string.
    // Set document's salvageable state back to true.
    m_salvageable = true;

    if (isFullyActive() && responsibleDoc != this) {
        // Opening another document adopts the entry document's URL without
        // its fragment, while retaining the current history entry and state.
        auto* url = responsibleDoc->documentURI()->setHash(String::emptyString);
        setDocumentURI(url);
        if (auto entry = browsingContext()->historyManager()->currentEntry()) {
            entry->init(entry->state(), entry->title(), url);
        }
    }
    // TODO If document's iframe load in progress flag is set, then set
    // document's mute iframe load flag.

    invalidNamedAccessCacheIfNeeded(String::emptyString, false, false);
    // Create a new HTML parser and associate it with document. This is a
    // script-created parser
    // (meaning that it can be closed by the document.open() and
    // document.close() methods,
    // and that the tokenizer will wait for an explicit call to document.close()
    // before emitting an end-of-file token). The encoding confidence is
    // irrelevant.
    m_resourceLoader->markDocumentOpenState();
    m_documentBuilder = new HTMLDocumentBuilder(this);
    m_documentBuilder->asHTMLDocumentBuilder()->openFunctionExplicitCalled();
    m_openFunctionExplicitCalled = true;
    m_domContentLoadedFired = false;
    m_onLoadFired = false;

    setReadyState(DocumentReadyStateLoading);
    return this;
}

void Document::close()
{
    // If the Document object is an XML document, then throw an
    // "InvalidStateError" DOMException and abort these steps.
    if (typeIsXML()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    // If the Document object's throw-on-dynamic-markup-insertion counter is
    // greater than zero, then throw an "InvalidStateError" DOMException and
    // abort these steps.
    if (m_throwOnDynamicMarkupInsertion) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }

    // If there is no script-created parser associated with the document, then
    // abort these steps.
    if (!m_openFunctionExplicitCalled || !m_documentBuilder) {
        return;
    }

    // Insert an explicit "EOF" character at the end of the parser's input
    // stream.
    m_documentBuilder->asHTMLDocumentBuilder()
        ->parser()
        ->input()
        ->markEndOfFile();
    // If there is a pending parsing-blocking script, then abort these steps.
    if (currentScript().hasValue()) {
        return;
    }
    // Run the tokenizer, processing resulting tokens as they are emitted, and
    // stopping when the tokenizer reaches the explicit "EOF" character or spins
    // the event loop.
    m_documentBuilder->asHTMLDocumentBuilder()->parser()->parseStep();
}

void Document::write(Document* responsibleDoc, const GCVector<String*>& str)
{
    // https://html.spec.whatwg.org/multipage/dynamic-markup-insertion.html#dom-document-write
    // If document is an XML document, then throw an "InvalidStateError"
    // DOMException.
    if (typeIsXML()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    // If document's throw-on-dynamic-markup-insertion counter is greater than
    // 0, then throw an "InvalidStateError" DOMException.
    if (m_throwOnDynamicMarkupInsertion) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }
    // TODO(implement WindowProxy) If document is not an active document, then
    // return.

    // If the insertion point is undefined, then:
    if (!m_documentBuilder ||
        !m_documentBuilder->asHTMLDocumentBuilder()->parser()) {
        // If document's ignore-opens-during-unload counter is greater than 0 or
        // document's ignore-destructive-writes counter is greater than 0, then
        // return.
        if (m_ignoreOpensDuringUnloadCounter ||
            m_ignoreDestructiveWritesCounter) {
            return;
        }
        // Run the document open steps with document, "text/html", and the empty
        // string.
        // TODO If the user refused to allow the document to be unloaded, then
        // abort these steps.
        // Otherwise, the insertion point will point at just before the end of
        // the (empty) input stream.
        open(responsibleDoc, String::createASCIIString("text/html"),
             String::emptyString);
    }

    // Insert input into the input stream just before the insertion point.
    auto* parser = m_documentBuilder->asHTMLDocumentBuilder()->parser();
    for (auto* part : str) {
        parser->input()->insertAtCurrentInsertionPoint(SegmentedString(part));
    }

    // If document's reload override flag is set, then append input to
    // document's reload override buffer.
    // If there is no pending parsing-blocking script, have the HTML parser
    // process input, one code point at a time,
    // processing resulting tokens as they are emitted, and stopping when the
    // tokenizer reaches the insertion point or
    // when the processing of the tokenizer is aborted by the tree construction
    // stage (this can happen if a script end tag token is emitted by the
    // tokenizer).
    parser->parseStep(false);
}

void Document::writeln(Document* responsibleDoc, const GCVector<String*>& str)
{
    GCVector<String*> newStr = str;
    newStr.push_back(String::createASCIIString('\n'));
    write(responsibleDoc, newStr);
}

void Document::resumeDocumentParsing()
{
    STARFISH_ASSERT(m_pendingDocumentParsingIdlerHandle ==
                    MessageLoopInvalidID);
    m_pendingDocumentParsingIdlerHandle =
        window()->webView()->messageLoop()->addIdler(
            window(),
            [](size_t handle, void* data) {
                Document* document = (Document*)data;
                MicroTaskExecutionManager m(
                    document->scriptBindingInstance()->engineInstance());
                STARFISH_ASSERT(document->m_documentBuilder);
                document->m_pendingDocumentParsingIdlerHandle =
                    MessageLoopInvalidID;
                document->m_documentBuilder->resume();
            },
            this);
}

void Document::endDocumentParsing()
{
    if (browsingContext()->isTopLevelBrowsingContext()) {
        m_resourceLoader->setLoadProgressState(
            ResourceLoader::LoadProgressState::ParsingEnd);
    }
    if (m_pendingDocumentParsingIdlerHandle != MessageLoopInvalidID) {
        window()->webView()->messageLoop()->removeIdler(
            m_pendingDocumentParsingIdlerHandle);
        m_pendingDocumentParsingIdlerHandle = MessageLoopInvalidID;
    }
    m_documentBuilder = nullptr;
}

// A failed fetch makes the module graph null. Parsing and linking errors
// instead reach the exception reporting steps when the module runs.
// https://html.spec.whatwg.org/#fetch-the-descendants-of-and-link-a-module-script
static Optional<Document::ScriptModuleData*> moduleGraphError(
    Document* document, ScriptModule root, bool& pending)
{
    auto& entries = document->moduleScripts();
    Optional<Document::ScriptModuleData*> parseFailure;
    GCVector<ScriptModule> visited;
    GCVector<Document::ScriptModuleData*> work;
    Optional<ScriptModule> module = root;
    for (;;) {
        if (std::find(visited.begin(), visited.end(), module.value()) ==
            visited.end()) {
            visited.push_back(module.value());
            auto* base = moduleSourceURL(module.value());
            auto requests = moduleRequests(module.value());
            for (size_t i = requests.size(); i > 0; --i) {
                auto url =
                    document->resolveModuleSpecifier(requests[i - 1], base);
                if (!url) {
                    continue;
                }
                auto entry =
                    std::find_if(entries.begin(), entries.end(),
                                 [&](Document::ScriptModuleData* entry) {
                                     return entry->url &&
                                            *entry->url.value() == *url.value();
                                 });
                if (entry != entries.end()) {
                    work.push_back(*entry);
                }
            }
        }

        do {
            if (work.empty()) {
                return parseFailure;
            }
            auto* entry = work.back();
            work.pop_back();
            if (entry->hasFetchError) {
                return entry;
            }
            if (entry->parseError && !parseFailure) {
                parseFailure = entry;
            }
            if (!entry->module && !entry->hasLoadingError) {
                pending = true;
            }
            module = entry->module;
        } while (!module);
    }
}

void Document::enqueueModuleScript(HTMLScriptElement* element,
                                   ScriptModuleData* data, bool fromParser)
{
    const bool unordered = element->async();
    auto& queue = fromParser && !unordered ? m_parserModuleScripts
                                           : m_dynamicModuleScripts;
    m_resourceLoader->increasePendingResourceCountWhileDocumentOpening();
    queue.push_back({ element, data, nullptr, unordered });
    scheduleModuleScripts();
}

void Document::scheduleModuleScripts()
{
    window()->webView()->messageLoop()->addIdler(
        window(),
        [](size_t, void* data) {
            static_cast<Document*>(data)->notifyDomContentLoaded();
        },
        this);
}

static Optional<Document::ScriptModuleData*> moduleFailure(
    Document* document, Document::ScriptModuleData* data, bool& pending)
{
    pending = !data->module && !data->hasLoadingError;
    auto dependency =
        data->module ? moduleGraphError(document, data->module.value(), pending)
                     : nullptr;
    if (dependency && dependency->hasFetchError) {
        return dependency;
    }
    return data->hasLoadingError ? Optional<Document::ScriptModuleData*>(data)
                                 : dependency;
}

void Document::executeScriptElements(ScriptElementQueue& queue, bool ordered)
{
    auto* instance = scriptBindingInstance();
    bool orderedScriptPending = false;
    size_t remaining = queue.size();
    for (size_t index = 0; index < remaining && index < queue.size();) {
        const auto task = queue[index];
        auto* element = task.element;
        if (!ordered && orderedScriptPending && !task.unordered) {
            ++index;
            continue;
        }
        if (task.classic) {
            if (!isDeferredClassicScriptReady(task.classic.value())) {
                if (ordered) {
                    break;
                }
                orderedScriptPending = true;
                ++index;
                continue;
            }
            queue.erase(queue.begin() + index);
            --remaining;
            executeDeferredClassicScript(task.classic.value());
            continue;
        }
        auto* data = task.module.value();
        bool pending;
        auto failure = moduleFailure(this, data, pending);
        if (pending && !(failure && failure->hasFetchError)) {
            if (ordered) {
                break;
            }
            orderedScriptPending |= !task.unordered;
            ++index;
            continue;
        }
        queue.erase(queue.begin() + index);
        --remaining;
        bool failedFetch = failure && failure->hasFetchError;
        if (failure && failure->parseError) {
            auto* url =
                failure->url ? failure->url.value()->urlString() : urlString();
            reportModuleException(instance, failure->parseError.value(), url);
        } else if (!failure && data->module) {
            auto module = data->module.value();
            if (isExecutableModule(module)) {
                IgnoreDestructiveWritesScope scope(this);
                executeModule(instance, module, data->inlineLineOffset);
            } else {
                auto error = moduleEvaluationError(module);
                if (error) {
                    reportModuleException(instance, error.value(),
                                          moduleSourceURL(module));
                }
            }
        }

        if (data->url || failedFetch) {
            auto* strings = starfish()->staticStrings();
            auto* type = failedFetch ? strings->m_error.localName()
                                     : strings->m_load.localName();
            element->dispatchEventByUA(
                element,
                new Event(executionContext(), type, EventInit(false, false)),
                true);
        }
        m_resourceLoader->decreasePendingResourceCountWhileDocumentOpening();
    }
}

static void completeModuleRequests(Document* document)
{
    auto& entries = document->moduleScripts();
    auto* instance = document->scriptBindingInstance();
    for (size_t i = 0, count = entries.size(); i < count; ++i) {
        auto* data = entries[i];
        if (data->preloadingLinks.empty() &&
            data->promiseForDynamicLoadedModule.empty()) {
            continue;
        }
        bool pending;
        auto failure = moduleFailure(document, data, pending);
        if (pending && !(failure && failure->hasFetchError)) {
            continue;
        }
        for (auto* link : data->preloadingLinks) {
            link->didFinishModulePreload(data->url.value(),
                                         !failure && data->module);
        }
        data->preloadingLinks.clear();
        GCVector<Promise*> promises;
        promises.swap(data->promiseForDynamicLoadedModule);
        for (auto* promise : promises) {
            if (failure) {
                notifyDynamicLoadedModuleError(instance, promise,
                                               failure->parseError);
            } else {
                notifyDynamicLoadedModuleResult(instance, data->module.value(),
                                                promise);
            }
        }
    }
}

void Document::notifyDomContentLoaded()
{
    auto* engine = scriptBindingInstance()->engineInstance();
    // Run queued scripts from a task that can checkpoint while the
    // classic script is still document.currentScript.
    if (engine->macroTaskCounter() &&
        (!m_dynamicModuleScripts.empty() || !m_parserModuleScripts.empty())) {
        scheduleModuleScripts();
        return;
    }
    MicroTaskExecutionManager m(engine);

    executeScriptElements(m_dynamicModuleScripts, false);
    completeModuleRequests(this);

    if (documentBuilder() || !m_deferredSVGScriptElements.empty()) {
        return;
    }

    executeScriptElements(m_parserModuleScripts, true);
    if (!m_parserModuleScripts.empty()) {
        return;
    }

    if (!m_domContentLoadedFired) {
        m_preloadScanner = nullptr;
        m_resourceLoader->notifyEndParseDocument();
        m_domContentLoadedFired = true;

        if (m_fonts) {
            m_fonts->didChangeFontLoadingState();
        }

        String* eventType = window()
                                ->starfish()
                                ->staticStrings()
                                ->m_DOMContentLoaded.localName();
        Event* e =
            new Event(executionContext(), eventType, EventInit(true, true));

        if (window()->document() == this) {
            window()->performance()->timing()->m_domContentLoadedEventStart =
                timestamp();

            EventTarget::dispatchEventByUA(e);

#ifdef STARFISH_ENABLE_MULTIMEDIA
            // Trigger HTMLMediaElement's preload
            GCVector<Element*> mediaElements;
            Traverse::collectDescendants(
                mediaElements, this,
                [&](Element* element) { return element->isHTMLMediaElement(); },
                false);
            for (size_t i = 0; i < mediaElements.size(); i++) {
                HTMLMediaElement* target =
                    mediaElements[i]->asHTMLMediaElement();
                target->onDOMContentLoaded();
            }
            // Setting src loads the media whether or not the element is
            // connected (HTML media element load algorithm). This reaches the
            // elements the traversal above does not: detached ones and those in
            // shadow trees. An element that is already loading is left alone.
            GCVector<HTMLMediaElement*> deferred;
            deferred.swap(m_mediaElementsDeferringLoad);
            for (size_t i = 0; i < deferred.size(); i++) {
                deferred[i]->didDeferredLoad();
                if (deferred[i]->document()->inParsing()) {
                    // Adopted by a document that is still parsing.
                    deferred[i]->deferLoad();
                    continue;
                }
                Node* root = deferred[i]->getRootNode();
                if (root->nodeType() != Node::DOCUMENT_FRAGMENT_NODE ||
                    !((DocumentFragment*)root)->isTemplateContents()) {
                    deferred[i]->onDOMContentLoaded();
                }
            }
#endif

            window()->performance()->timing()->m_domContentLoadedEventEnd =
                timestamp();
            STARFISH_LOG_INFO("Document::notifyDomContentLoaded");
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
            if (browsingContext()->isTopLevelBrowsingContext()) {
                STARFISH_LOG_INFO(
                    "[NETWORK_PROFILING] Document::notifyDomContentLoaded at "
                    "%dms",
                    (int)(timestamp() - g_profilingBaseTime));
            }
#endif

            if (m_compatibilityMode != NoQuirksMode) {
                std::string s;
                if (documentURI()->urlString()->length() > 128) {
                    s = documentURI()
                            ->urlString()
                            ->substring(0, 128)
                            ->toUTF8NonGCString();
                    s += "...";
                } else {
                    s = documentURI()->urlString()->toUTF8NonGCString();
                }

                STARFISH_LOG_INFO(
                    "No doctype is found or quirks mode is given in "
                    "%s",
                    s.data());
                STARFISH_LOG_INFO(
                    "Please make sure the document starts with "
                    "\"<!DOCTYPE html>\"");
                STARFISH_LOG_INFO("Quirks mode is not supported.");
                STARFISH_LOG_INFO("Processing the document in no-quirks mode.");
            }
        } else {
            // In case of DOMParser,
            // window.document != this
            EventTarget::dispatchEventByUA(this, e, true);
        }

        // if there is a fragment identifier, set cssTarget.
        String* fragment = documentURI()->hash();
        if (!fragment->equals(String::emptyString)) {
            window()->processUrlFragment(
                fragment->substring(1, fragment->length() - 1));
        }

        if (browsingContext()->isTopLevelBrowsingContext()) {
            m_resourceLoader->setLoadProgressState(
                ResourceLoader::LoadProgressState::DomContentLoaded);
            struct Param : public gc {
                String* url;
            };
            Param* p = new Param;
            p->url = this->urlString();
            webView()->callPublicWebViewHandler(OnPageParsed, p);
        }
    }
}

void Document::dispose()
{
    if (!m_onLoadFired) {
        m_resourceLoader->decreasePendingResourceCountWhileDocumentOpening();
    }

    HTMLElement* body = this->body();
    if (body) {
        String* eventType =
            window()->starfish()->staticStrings()->m_unload.localName();
        Event* e = new Event(executionContext(), eventType);
        EventTarget::dispatchEventByUA(body, e);
    }
    if (auto* context = browsingContext()) {
        context->didFireUnload();
    }

    size_t discardedScripts =
        m_parserModuleScripts.size() + m_dynamicModuleScripts.size();
    m_parserModuleScripts.clear();
    m_dynamicModuleScripts.clear();
    m_moduleScripts.clear();
    while (discardedScripts--) {
        m_resourceLoader->decreasePendingResourceCountWhileDocumentOpening();
    }

    resourceLoader().clear();

#if defined(STARFISH_ENABLE_WORKER) && !defined(STARFISH_WEBWORKER_HOST)
    executionContext()->disposeActiveWorkers();
#endif
    if (auto channels = starfish()->broadcastChannels()) {
        channels.value()->removeAll(executionContext());
    }
    executionContext()->disposeActiveResourceRequests();
#ifdef STARFISH_ENABLE_WEBSOCKET
    executionContext()->disposeActiveWebSockets();
#endif
#if defined(STARFISH_ENABLE_IDB)
    // The IDB thread must not reach a context that is gone; its queued and
    // running requests for this context are dropped before the roots go.
    IDBStorageManager::instance().cancelTasks(executionContext());
#endif
    executionContext()->clearPointerRootMap();

    m_fontSelector->clearWholeCache();

    clearNativeGradientCacheIfNeeds();

    if (m_animationExecutor != nullptr) {
        auto& v = window()->webView()->activeAnimationExecutor();
        for (size_t i = 0; i < v.size(); i++) {
            if (v[i] == m_animationExecutor) {
                v[i]->dispose();
                v.erase(i);
            }
        }
        // Executors that outlive this document (e.g. an ancestor document's
        // executor animating elements inside this document) must not keep
        // entries for the discarded elements; a retained handler would pin
        // this document's whole script realm.
        for (size_t i = 0; i < v.size(); i++) {
            v[i]->removeEntriesOfDocument(this);
        }
    }

    if (m_intersectionObservers.size()) {
        GCVector<IntersectionObserver*> observers = m_intersectionObservers;
        for (auto* observer : observers) {
            observer->disconnect();
        }
    }

    if (m_resizeObservers.size()) {
        GCVector<ResizeObserver*> observers = m_resizeObservers;
        for (auto* observer : observers) {
            observer->disconnect();
        }
    }

    m_isMutationObserverMicroTaskQueued = false;
    GCVector<MutationObserver*>().swap(m_activeMuationObservers);
    GCVector<HTMLSlotElement*>().swap(m_signalSlots);
}

void Document::onIdle()
{
    const auto& v = loadedWebFontList();
    for (size_t i = 0; i < v.size(); i++) {
        v[i]->clearGlyphCaches();
    }
    // Faces script added to document.fonts are not in that list.
    for (auto& font : m_webFontList) {
        if (!font.fromLocal()) {
            font.fontResource()->clearGlyphCaches();
        }
    }

    clearNativeGradientCacheIfNeeds();
    m_svgPaintClientElements.clear();
}

String* Document::characterSet()
{
    return executionContext()->characterSet();
}

void Document::setCharacterSet(String* s)
{
    executionContext()->setCharacterSet(s);
}

String* Document::nodeName()
{
    return window()->starfish()->staticStrings()->m_documentLocalName.string();
}

String* Document::localName()
{
    return window()->starfish()->staticStrings()->m_documentLocalName.string();
}

Element* Document::getElementById(String* id)
{
    if (id->length() == 0) {
        return nullptr;
    }

    return getElementById(AtomicString::createAtomicString(starfish(), id));
}

Element* Document::getElementById(AtomicString id)
{
    return (Element*)Traverse::findDescendant(this, [&](Node* child) {
        if (child->isElement() && child->asElement()->atomicId() == id) {
            return true;
        } else {
            return false;
        }
    });
}

HTMLMapElement* Document::imageMapElement(String* url)
{
    if (url->isEmpty()) {
        return nullptr;
    }

    size_t hashPos = url->find("#");
    if (hashPos == SIZE_MAX) {
        return nullptr;
    }

    String* usemap = url->substring(hashPos + 1, url->length() - 1);
    NodeList* maps =
        querySelectorAll(starfish()->staticStrings()->m_mapTagName.localName());
    for (size_t i = 0; auto node = maps->item(i); ++i) {
        HTMLMapElement* map = node->asHTMLMapElement();
        String* name = map->nameAttr();
        if (!name->isEmpty() && name->equals(usemap)) {
            return map;
        }
    }

    return nullptr;
}

NodeList* Document::getElementsByName(String* elementName)
{
    return ensureRareMembers()->ensureQueryInActiveNodeListVectorForName(
        this, elementName);
}

HTMLAllCollection* Document::all()
{
    if (!m_all) {
        m_all = new HTMLAllCollection(this);
    }
    return m_all.value();
}

HTMLCollection* Document::images()
{
    return getElementsByTagName(starfish()->staticStrings()->m_imgTagName);
}

HTMLCollection* Document::links()
{
    return getElementsByTagName(starfish()->staticStrings()->m_linkTagName);
}

HTMLCollection* Document::forms()
{
    return getElementsByTagName(starfish()->staticStrings()->m_formTagName);
}

HTMLCollection* Document::scripts()
{
    return getElementsByTagName(starfish()->staticStrings()->m_scriptTagName);
}

HTMLCollection* Document::anchors()
{
    return getElementsByTagName(starfish()->staticStrings()->m_aTagName);
}

DocumentFragment* Document::createDocumentFragment()
{
    return new DocumentFragment(this);
}

Element* Document::createElement(String* localName)
{
    if (!QualifiedName::checkNameProductionRule(localName)) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR,
                               nullptr);
    }

    // https://dom.spec.whatwg.org/#dom-document-createelement
    AtomicString localNameAtomic;
    if (!typeIsXML()) {
        // If this is an HTML document, then set localName to localName in
        // ASCII lowercase.
        AtomicString namespaceURI = AtomicString::createAtomicString(
            window()->starfish(), HTML_NAMESPACE);
        localNameAtomic = AtomicString::createAttrAtomicString(
            window()->starfish(), localName);
        return HTMLDocument::createHTMLElement(
            this, QualifiedName(namespaceURI, localNameAtomic));
    } else {
        localNameAtomic =
            AtomicString::createAtomicString(window()->starfish(), localName);
        // If this is an HTML document or this's content type is
        // "application/xhtml+xml", then set namespace to the HTML namespace.
        if (contentType()->equals("application/xhtml+xml")) {
            AtomicString namespaceURI = AtomicString::createAtomicString(
                window()->starfish(), HTML_NAMESPACE);
            return HTMLDocument::createHTMLElement(
                this, QualifiedName(namespaceURI, localNameAtomic));
        }
    }
    return new NamedElement(this, QualifiedName(localNameAtomic));
}

// https://dom.spec.whatwg.org/#validate-and-extract
QualifiedName Document::validateAndExtractQualifiedName(Optional<String*> ns,
                                                        String* qualifiedName)
{
    // If namespace is the empty string, set it to null.
    if (ns.hasValue() && !ns.getValue()->length()) {
        ns = Optional<String*>();
    }
    // Validate qualifiedName.
    if (!QualifiedName::validateQualifiedName(qualifiedName)) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR);
    }
    // Let prefix be null.
    Optional<AtomicString> prefix;
    AtomicString localName;
    // If qualifiedName contains a ":" (U+003E), then split the string on it and
    // set prefix to the part before and localName to the part after.
    // + It is not valid if qualifiedName has multiple ":" characters.
    // + It is not valid if it has 0-length prefix or localName part.
    GCVector<StringView> tokens;
    StringUtils::tokenize(qualifiedName, ":", 1, tokens);
    if (tokens.size() > 2) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR);
    } else if (tokens.size() == 2) {
        if (tokens[0].length() == 0 || tokens[1].length() == 0) {
            throw new DOMException(executionContext(),
                                   DOMException::Code::INVALID_CHARACTER_ERR);
        }
        prefix = AtomicString::createAtomicString(starfish(), tokens[0]);
        localName = AtomicString::createAtomicString(starfish(), tokens[1]);
    } else {
        localName = AtomicString::createAtomicString(starfish(), qualifiedName);
    }

    // If prefix is non-null and namespace is null, then throw a NamespaceError.
    if (prefix.hasValue() && !ns.hasValue()) {
        throw new DOMException(executionContext(), DOMException::NAMESPACE_ERR,
                               "Provided namespace is wrong");
    }

    AtomicString nsURI;
    ;
    if (ns.hasValue()) {
        nsURI = AtomicString::createAtomicString(starfish(), ns.getValue());
    }
    StaticStrings* strs = starfish()->staticStrings();
    // If prefix is "xml" and namespace is not the XML namespace, then throw a
    // NamespaceError.
    if (prefix.hasValue() && prefix.getValue() == strs->m_xml &&
        nsURI != strs->m_xmlNamespaceURI) {
        throw new DOMException(executionContext(), DOMException::NAMESPACE_ERR,
                               "Provided namespace is wrong");
    }

    // If either qualifiedName or prefix is "xmlns" and namespace is not the
    // XMLNS namespace, then throw a NamespaceError.
    // If namespace is the XMLNS namespace and neither qualifiedName nor prefix
    // is "xmlns", then throw a NamespaceError.
    bool qnameXmlns = !prefix.hasValue() && (localName == strs->m_xmlns);
    bool prefixXmlns =
        prefix.hasValue() && (prefix.getValue() == strs->m_xmlns);
    bool nsXmlns = (nsURI == strs->m_xmlnsNamespaceURI);
    if ((qnameXmlns || prefixXmlns) ^ nsXmlns) {
        throw new DOMException(executionContext(), DOMException::NAMESPACE_ERR,
                               "Provided namespace is wrong");
    }

    if (prefix.hasValue()) {
        return QualifiedName(prefix.getValue(), nsURI, localName);
    } else if (ns.hasValue()) {
        return QualifiedName(nsURI, localName);
    } else {
        return QualifiedName(localName);
    }
}

Element* Document::createElementNS(Optional<String*> namespaceString,
                                   String* qualifiedName)
{
    QualifiedName name =
        validateAndExtractQualifiedName(namespaceString, qualifiedName);
    if (name.namespaceURI().hasValue()) {
        if (name.namespaceURI().getValue().string()->equals(HTML_NAMESPACE)) {
            return HTMLDocument::createHTMLElement(this, name);
        }

        if (name.namespaceURI().getValue().string()->equals(SVG_NAMESPACE)) {
            return SVGDocument::createSVGElement(this, name);
        }
    }
    return new NamedElement(this, name);
}

Text* Document::createTextNode(String* data)
{
    return new Text(this, data);
}

CDATASection* Document::createCDATASection(String* data)
{
    // If this is an HTML document, then throw a "NotSupportedError"
    // DOMException.
    if (!typeIsXML()) {
        throw new DOMException(
            executionContext(), DOMException::Code::NOT_SUPPORTED_ERR,
            "This operation is not supported for HTML documents.");
    }
    if (data->contains("]]>")) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR,
                               "String cannot contain ']]>' since that is the "
                               "end delimiter of a CData section.");
    }
    return new CDATASection(this, data);
}

Comment* Document::createComment(String* data)
{
    return new Comment(this, data);
}

ProcessingInstruction* Document::createProcessingInstruction(String* target,
                                                             String* data)
{
    // If target does not match the Name production, then throw an
    // InvalidCharacterError.
    if (!QualifiedName::checkNameProductionRule(target)) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR);
    }
    // If data contains the string "?>", then throw an InvalidCharacterError.
    if (data->contains("?>")) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR);
    }
    // Return a new ProcessingInstruction node, with target set to target, data
    // set to data, and node document set to the context object.
    return new ProcessingInstruction(this, data, target);
}

Node* Document::importNode(Node* node, bool deep)
{
    // If node is a document or a shadow root,
    // throws a "NotSupportedError" DOMException.
    // TODO: check shadow root node
    if (node->isDocument()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::NOT_SUPPORTED_ERR, nullptr);
    }

    Node* newNode = node->clone();
    STARFISH_ASSERT(newNode);
    newNode->setDocument(this);

    if (deep) {
        for (Node* child = node->firstChild(); child;
             child = child->nextSibling()) {
            Node* newChild = importNode(child, true);
            STARFISH_ASSERT(newChild);
            newChild->setDocument(this);
            newNode->appendChild(newChild);
        }
        // A <template>'s children live in its content fragment, not in the
        // node's own child list, so the loop above does not reach them. Per
        // the HTML "cloning steps for template", import the content children
        // only when the deep flag is set (mirrors Node::cloneNode).
        if (node->isHTMLTemplateElement()) {
            DocumentFragment* srcContent =
                node->asHTMLTemplateElement()->content();
            DocumentFragment* dstContent =
                newNode->asHTMLTemplateElement()->content();
            for (Node* c = srcContent->firstChild(); c != nullptr;
                 c = c->nextSibling()) {
                Node* newChild = importNode(c, true);
                STARFISH_ASSERT(newChild);
                newChild->setDocument(this);
                dstContent->appendChild(newChild);
            }
        }
    }
    return newNode;
}

Node* Document::adoptNode(Node* node)
{
    // If node is a document, then throw a "NotSupportedError" DOMException.
    // TODO check shadow root node
    if (node->isDocument()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::NOT_SUPPORTED_ERR, nullptr);
    }

    Document* oldDocument = node->document();
    if (node->parentNode()) {
        node->remove();
    }

    if (this != oldDocument) {
        node->setDocument(this);
        Node* next = node->firstChild();
        while (next) {
            next->setDocument(this);
            if (next->isElement()) {
                NamedNodeMap* map = next->asElement()->attributes();
                for (unsigned i = 0; i < map->length(); i++) {
                    Attr* attr = map->item(i);
                    attr->setDocument(this);
                }
            }
            next = Traverse::next(next, node);
        }
        // DOM "adopt": once every node document is set, run the adopting
        // steps for each inclusive descendant in tree order.
        for (Node* n = node; n; n = Traverse::next(n, node)) {
            n->didNodeAdopted(oldDocument);
        }
    }

    return node;
}

#ifdef STARFISH_ENABLE_OBSOLETE_SPEC
uint32_t Document::width()
{
    return window()->screen()->width();
}

uint32_t Document::height()
{
    return window()->screen()->height();
}
#endif

Attr* Document::createAttribute(String* name)
{
    return createAttribute(createAttributeName(name));
}

Attr* Document::createAttribute(QualifiedName localName)
{
    if (!QualifiedName::checkNameProductionRule(localName.localName())) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_CHARACTER_ERR,
                               nullptr);
    }

    return new Attr(this, localName);
}

Attr* Document::createAttributeNS(Optional<String*> ns, String* name)
{
    QualifiedName qName = validateAndExtractQualifiedName(ns, name);
    return new Attr(this, qName);
}

HTMLHtmlElement* Document::rootElement()
{
    // root element of html document is HTMLHtmlElement
    // https://www.w3.org/TR/html-markup/html.html
    Node* n = firstChild();
    while (n) {
        if (n->isHTMLHtmlElement()) {
            return n->asHTMLHtmlElement();
        }
        n = n->nextSibling();
    }
    return nullptr;
}

Element* Document::documentElement()
{
    if (isXMLDocument()) {
        Node* n = firstChild();
        while (n) {
            if (n && n->isElement() && !n->isComment()) {
                return n->asElement();
            }
            n = n->nextSibling();
        }
    }
    return rootElement();
}

HTMLHeadElement* Document::head()
{
    Node* head = childMatchedBy(this, [](Node* nd) -> bool {
        if (nd->isHTMLHeadElement()) {
            return true;
        }
        return false;
    });
    if (head) {
        return head->asHTMLHeadElement();
    }
    return nullptr;
}

HTMLElement* Document::body()
{
    if (m_body) {
        return m_body->asHTMLElement();
    }
    return nullptr;
}

HTMLElement* Document::html()
{
    Node* body = childMatchedBy(
        this, [](Node* nd) -> bool { return nd->isHTMLHtmlElement(); });
    if (body) {
        return body->asHTMLElement();
    }
    return nullptr;
}

void Document::setBody(Optional<HTMLElement*> element)
{
    if (!(element && element->isHTMLBodyElement())) {
        COMPOSE_MESSAGE(reason, ARG_TYPE_MISMATCH_2, "1", "body",
                        "HTMLBodyElement", "HTMLFrameSetElement");
        COMPOSE_MESSAGE(msg, FAILED_TO_SET_PROPERTY, "body", "Document",
                        reason);
        throw new DOMException(executionContext(),
                               DOMException::HIERARCHY_REQUEST_ERR, msg);
    }

    HTMLElement* body = this->body();
    HTMLHtmlElement* html = rootElement();
    HTMLBodyElement* newBody = element->asHTMLBodyElement();

    if (body) {
        html->removeChild(body);
    }
    html->appendChild(newBody);
}

String* Document::title()
{
    // The title element of a document is the first title element in the
    // document (in tree order), if there is one, or null otherwise.
    Node* title = childMatchedBy(
        this, [](Node* nd) -> bool { return nd->isHTMLTitleElement(); });
    if (!title) {
        return String::emptyString;
    }

    // TODO If the document element is an SVG svg element, then let value be the
    // child text content of the first SVG title element that is a child of the
    // document element.
    // Otherwise, let value be the child text content of the title element, or
    // the empty string if the title element is null.
    Optional<String*> value = title->textContent();
    if (!value.hasValue())
        return String::emptyString;
    // Strip and collapse ASCII whitespace in value.
    String* v = value.getValue();
    return v->stripAndCollapseASCIIwhitespace();
}

void Document::setTitle(String* titleString)
{
    // TODO If the document element is an SVG svg element
    // TODO If there is an SVG title element that is a child of the document
    // element, let element be the first such element.
    // TODO Otherwise:
    // TODO Let element be the result of creating an element given the document
    // element's node document, title, and the SVG namespace.
    // TODO Insert element as the first child of the document element.
    // TODO Act as if the textContent IDL attribute of element was set to the
    // new value being assigned.
    // If the document element is in the HTML namespace
    if (documentElement() && isHTMLDocument()) {
        Node* head = childMatchedBy(
            this, [](Node* nd) -> bool { return nd->isHTMLHeadElement(); });
        Node* title = childMatchedBy(
            this, [](Node* nd) -> bool { return nd->isHTMLTitleElement(); });
        // If the title element is null and the head element is null, then abort
        // these steps.
        if (!title && !head) {
            return;
        }
        // If the title element is non-null, let element be the title element.
        Element* element;
        if (title) {
            element = title->asElement();
        } else {
            // Otherwise:
            // Let element be the result of creating an element given the
            // document element's node document, title, and the HTML namespace.
            element = new HTMLTitleElement(
                document(), starfish()->staticStrings()->m_titleTagName);
        }
        // Append element to the head element.
        head->appendChild(element);
        // Act as if the textContent IDL attribute of element was set to the new
        // value being assigned.
        element->setTextContent(titleString);
    } else {
        // Otherwise
        // Do nothing.
    }
}

// https://html.spec.whatwg.org/multipage/dom.html#dom-document-dir
// The dir IDL attribute on Document objects must reflect the dir content
// attribute of the html element,
// if any, limited to only known values. If there is no such element, then the
// attribute must return the empty string and do nothing on setting.
String* Document::dir()
{
    Optional<Element*> root = documentElement();
    return root && root->isHTMLHtmlElement() ? root->asHTMLElement()->dir()
                                             : String::emptyString;
}

// https://html.spec.whatwg.org/multipage/dom.html#dom-document-dir
void Document::setDir(String* dir)
{
    Optional<Element*> root = documentElement();
    if (root && root->isHTMLHtmlElement()) {
        root->asHTMLElement()->setDir(dir);
    }
}

bool Document::hidden() const
{
    return m_pageVisibilityState == VisibilityState::VisibilityStateHidden;
}

void Document::setVisibilityState(VisibilityState visibilityState)
{
    if (m_pageVisibilityState != visibilityState) {
        m_pageVisibilityState = visibilityState;
#ifdef STARFISH_ENABLE_SERVICE_WORKER
        ServiceWorkerProcessManager::instance()->registerClient(window());
#endif
        String* eventType =
            starfish()->staticStrings()->m_visibilitychange.localName();
        Event* e = new Event(executionContext(), eventType, EventInit(true));
        EventTarget::dispatchEventByUA(this->asNode(), e);
    }
}

void Document::setReadyState(DocumentReadyState newState)
{
    DocumentReadyState old = m_readyState;
    m_readyState = newState;
    if (old != newState) {
        String* eventType =
            starfish()->staticStrings()->m_readystatechange.localName();
        Event* e =
            new Event(executionContext(), eventType, EventInit(false, false));
        dispatchEventByUA(e);
    }
}

Element* Document::scrollingElement()
{
    // https://drafts.csswg.org/cssom-view/#dom-document-scrollingelement
    if (inQuirksMode()) {
        if (body() && body()->frame() &&
            body()->asHTMLBodyElement()->isPotentiallyScrollable()) {
            return body();
        }
        return nullptr;
    }
    return documentElement();
}

ResourceURL* Document::documentURI() const
{
    return executionContext()->documentURI();
}

Document* Document::parentDocument() const
{
    BrowsingContext* parent = browsingContext()->parentBrowsingContext();
    if (!parent) {
        return nullptr;
    }
    return parent->document();
}

ResourceURL* Document::fallbackBaseURL() const
{
    // A srcdoc document keeps the about base URL supplied at navigation,
    // including after its iframe is removed from the document.
    // https://html.spec.whatwg.org/multipage/urls-and-fetching.html#fallback-base-url
    if (documentURI()->isAboutURL()) {
        if (m_srcdocBaseURL && (documentURI()->pathname()->equals("srcdoc") ||
                                documentURI()->pathname()->equals("blank"))) {
            return m_srcdocBaseURL.value();
        }
        if (Document* parent = parentDocument()) {
            return parent->baseURL();
        }
    }
    return documentURI();
}

void Document::updateBaseURL()
{
    // If there are the HTML BASE elements in the tree, then the base URI is
    // computed using the value of the href attribute of the first BASE element,
    // otherwise the value of the documentURI attribute is used.
    if (m_baseElementURL) {
        setBaseURL(m_baseElementURL);
    } else {
        setBaseURL(fallbackBaseURL());
    }

    if (!executionContext()->baseURL()->isValid()) {
        setBaseURL(ResourceURL::aboutBlankURL());
    }
}

void Document::setBaseURL(ResourceURL* newURL)
{
    executionContext()->setBaseURL(newURL);
}

ResourceURL* Document::baseURL() const
{
    return executionContext()->baseURL();
}

Element* Document::nextBaseElement(Node* node, Node* root)
{
    for (Element* e = Traverse::nextElement(node, root); e;
         e = Traverse::nextElement(e, root)) {
        if (e->isHTMLBaseElement()) {
            return e;
        }
    }
    return nullptr;
}

void Document::processBaseElement()
{
    // Find the first href attribute and the first target attribute in base
    // elements
    Element* baseElement = nextBaseElement(this, this);
    String* href = nullptr;
    String* target = nullptr;
    while (baseElement && (!href || (target && target->isEmpty()))) {
        if (!href && baseElement->hasAttribute(
                         starfish()->staticStrings()->m_href) != SIZE_MAX) {
            href = baseElement->getAttributeOrEmpty(
                starfish()->staticStrings()->m_href);
        }
        if (!target && baseElement->hasAttribute(
                           starfish()->staticStrings()->m_target) != SIZE_MAX) {
            target = baseElement->getAttributeOrEmpty(
                starfish()->staticStrings()->m_target);
        }
        baseElement = nextBaseElement(baseElement, this);
    }

    ResourceURL* baseElementURL = nullptr;
    if (href) {
        baseElementURL = new ResourceURL(href, fallbackBaseURL()->urlString());
        if (!contentSecurityPolicy()->allowSource(CSPDirectives::BaseURI,
                                                  baseElementURL)) {
            baseElementURL = nullptr;
        }
    }
    if (baseElementURL) {
        if (baseElementURL->isDataURL()) {
            webView()->console()->error(String::createASCIIString(
                "'data:' URLs may not be used as base URLs for a document."));
        }
    }

    bool isSameURL = false;
    if (!baseElementURL && !m_baseElementURL) {
        isSameURL = true;
    } else if (!baseElementURL || !m_baseElementURL) {
        isSameURL = false;
    } else {
        isSameURL = (*baseElementURL == *m_baseElementURL);
    }

    if (!isSameURL) {
        m_baseElementURL = baseElementURL;
        updateBaseURL();
    }

    if (!target) {
        m_baseTarget = target;
    } else {
        m_baseTarget = String::emptyString;
    }
}

void Document::updateDOMVersion()
{
    m_domVersion++;
#ifdef STARFISH_ENABLE_A11Y_ATSPI
    // Chromium-style event-driven a11y: node inserts/removes funnel through
    // here, so the AT-SPI tree source re-diffs instead of polling.
    A11yAtspiTreeSource::notifyPageChanged(this);
#endif
    invalidFocusRingCacheIfNeeded();
    clearDialogsInShowModalCache();
    window()->invalidateFramesIfNeeded();
}

void Document::attachNodeIterator(NodeIterator* ni)
{
    m_nodeIterators.push_back(ni);
}

template <typename F>
void Document::forEachLiveRange(F f)
{
    size_t alive = 0;
    for (size_t i = 0; i < m_liveRanges.size(); i++) {
        auto range = m_liveRanges[i].get();
        if (!range) {
            continue;
        }
        m_liveRanges[alive++] = m_liveRanges[i];
        f(range.value());
    }
    m_liveRanges.resize(alive);
}

void Document::willNodeBeRemoved(Node* parent, Node* oldChild)
{
    if (m_nodeIterators.size()) {
        for (NodeIterator* ni : m_nodeIterators) {
            ni->willNodeBeRemoved(oldChild);
        }
    }
    forEachLiveRange(
        [&](Range* range) { range->willRemoveChild(parent, oldChild); });
}

void Document::attachRange(Range* range)
{
    if (m_liveRanges.size() == m_liveRanges.capacity()) {
        // Drop collected ranges before growing, so a page that keeps
        // creating ranges without mutating the DOM does not grow this.
        forEachLiveRange([](Range*) {});
    }
    m_liveRanges.push_back(WeakPointer<Range>(range));
}

void Document::detachRange(Range* range)
{
    for (size_t i = 0; i < m_liveRanges.size(); i++) {
        if (m_liveRanges[i].get().valueOrNull() == range) {
            m_liveRanges.erase(m_liveRanges.begin() + i);
            return;
        }
    }
}

void Document::updateRangesForInsertedChild(Node* parent, Node* child)
{
    forEachLiveRange(
        [&](Range* range) { range->didInsertChild(parent, child); });
}

void Document::updateRangesForReplacedData(Node* node, unsigned offset,
                                           unsigned count, unsigned dataLength)
{
    forEachLiveRange([&](Range* range) {
        range->didReplaceData(node, offset, count, dataLength);
    });
}

void Document::updateRangesForSplitText(Node* node, unsigned offset,
                                        Node* newNode)
{
    forEachLiveRange(
        [&](Range* range) { range->didSplitText(node, offset, newNode); });
}

void Document::updateRangesForMergedText(Node* node, Node* mergedNode,
                                         unsigned length)
{
    forEachLiveRange(
        [&](Range* range) { range->didMergeText(node, mergedNode, length); });
}

void Document::didNodeInserted(Node* parent, Node* newChild)
{
    Node::didNodeInserted(parent, newChild);

#if defined(STARFISH_ENABLE_TTS) && \
    defined(STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION)
    A11yLiveRegion::nodeInserted(this, newChild);
#endif

    if (UNLIKELY(newChild->isHTMLBaseElement())) {
        processBaseElement();
    } else if (UNLIKELY(newChild->isHTMLUnknownElement())) {
        if (window()->hasCustomElements()) {
            window()->customElements()->upgrade(newChild, true);
        }
    } else if (UNLIKELY(newChild->isSVGElement())) {
        if (newChild->asSVGElement()->isPaintServerLikeElement()) {
            if (newChild->asElement()->atomicId().string()->length()) {
                notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
                    newChild->asElement()->atomicId(), true);
            }
        }
    } else if (UNLIKELY(newChild->isHTMLBodyElement())) {
        m_body = childMatchedBy(
            this, [](Node* nd) -> bool { return nd->isHTMLBodyElement(); });
    }

#if defined(STARFISH_ENABLE_CDP)
    // The change is to the parent's child list, so the parent is the node
    // whose accessibility data moved.
    notifyAXNodeChangedIfObserved(parent);
#endif

    updateDOMVersion();
}

void Document::didNodeRemoved(Node* parent, Node* oldChild)
{
    Node::didNodeRemoved(parent, oldChild);

    if (UNLIKELY(oldChild->isHTMLBaseElement())) {
        processBaseElement();
    } else if (UNLIKELY(oldChild->isHTMLBodyElement())) {
        m_body = childMatchedBy(
            this, [](Node* nd) -> bool { return nd->isHTMLBodyElement(); });
    }

#if defined(STARFISH_ENABLE_CDP)
    notifyAXNodeChangedIfObserved(parent);
#endif

    updateDOMVersion();
}

HTMLCollection* Document::namedAccess(String* name)
{
    if (!m_nameIdFilter.mayContain(name)) {
        return nullptr;
    }

    for (size_t i = 0; i < m_namedAccessActiveHTMLCollectionList.size(); i++) {
        if (m_namedAccessActiveHTMLCollectionList[i].first->equals(name)) {
            return m_namedAccessActiveHTMLCollectionList[i].second;
        }
    }

    // TODO
    // now, we always create html collection for every query
    // but, if len(result) == 0:
    // we should not need to make HTMLCollection
    // just return nullptr;
    QualifiedName* ptr =
        new QualifiedName(AtomicString::emptyAtomicString(),
                          AtomicString::createAtomicString(starfish(), name));
    auto list = new HTMLCollection(document(), NodeListImpl::NamedAccessFilter,
                                   (void*)ptr, true);
    m_namedAccessActiveHTMLCollectionList.push_back(std::make_pair(name, list));

    return list;
}

ScriptWrappable* Document::defaultNamedGetter(String* name)
{
    HTMLCollection* list = namedAccess(name);

    if (list) {
        size_t len = list->length();
        if (len == 1) {
            return list->item(0).value();
        } else if (len > 1) {
            return list;
        }
    }

    return nullptr;
}

void Document::invalidFocusRingCacheIfNeeded()
{
    m_focusRingCache.clear();
    m_isFocusRingCacheValid = false;
}

const GCAtomicVector<Element*>& Document::focusRing()
{
    webView()->layoutIfNeeded(false);

    if (!m_isFocusRingCacheValid) {
        m_focusRingCache.clear();
        size_t nodeIndex = 0;

        class FocusRingItem {
        public:
            size_t m_nodeIndex;
            int m_tabIndex;
            Element* m_element;
            FocusRingItem(size_t nodeIndex = 0, int tabIndex = 0,
                          Element* element = nullptr)
                : m_nodeIndex(nodeIndex)
                , m_tabIndex(tabIndex)
                , m_element(element)
            {
            }

            bool operator<(const FocusRingItem& o) const
            {
                size_t a = m_tabIndex;
                size_t b = o.m_tabIndex;

                if (a == 0) {
                    a = std::numeric_limits<size_t>::max();
                }

                if (b == 0) {
                    b = std::numeric_limits<size_t>::max();
                }

                if (a < b) {
                    return true;
                } else if (a > b) {
                    return false;
                } else {
                    if (m_nodeIndex < o.m_nodeIndex) {
                        return true;
                    } else {
                        STARFISH_ASSERT(m_nodeIndex >= o.m_nodeIndex);
                        return false;
                    }
                }
            }
        };

        std::vector<FocusRingItem> coll; // nodeindex, tabindex, element*

        // there is no meaning `passing m_focusRingCache`
        // just for compile!
        Traverse::collectDescendants(
            m_focusRingCache, this,
            [&](Element* e) -> bool {
                if (e->isHTMLElement() && e->frame() && e->supportsFocus() &&
                    e->tabIndex() >= 0 && !e->isDisabledFormControl() &&
                    !e->asHTMLElement()->disabled()) {
                    if (e->style()->visibility() !=
                        VisibilityValue::VisibleVisibilityValue) {
                        return false;
                    }
                    if (e->isHTMLAnchorElement()) {
                        if (!e->asHTMLAnchorElement()->href()->length()) {
                            return false;
                        }
                    }
                    if (e->document()->isInertNode(e)) {
                        return false;
                    }

                    coll.push_back(
                        FocusRingItem(nodeIndex++, e->tabIndex(), e));
                    return false;
                }
                return false;
            },
            false);

        std::sort(coll.begin(), coll.end());

        m_focusRingCache.reserve(coll.size() + 1);
        m_focusRingCache.push_back(nullptr); // for focusing body
        for (size_t i = 0; i < coll.size(); i++) {
            m_focusRingCache.push_back(coll[i].m_element);
        }
        m_isFocusRingCacheValid = true;
    }

    return m_focusRingCache;
}

void Document::clearDialogsInShowModalCache()
{
    m_dialogsInShowModal.clear();
    m_isDialogsInShowModalCacheValid = false;
}

// https://html.spec.whatwg.org/multipage/interaction.html#inert
bool Document::isInertNode(Node* node)
{
    // An element with the inert attribute makes its whole subtree inert.
    const QualifiedName& inertName = starfish()->staticStrings()->m_inert;
    for (Node* n = node; n; n = n->parentNode()) {
        if (n->isElement() &&
            n->asElement()->hasAttribute(inertName) != SIZE_MAX) {
            return true;
        }
    }

    if (!m_isDialogsInShowModalCacheValid) {
        m_dialogsInShowModal.clear();
        GCVector<Element*> dialogsInShowModal;
        Traverse::collectDescendants(
            dialogsInShowModal, document()->rootElement(),
            [](Element* e) -> bool {
                if (e->isHTMLDialogElement() &&
                    e->asHTMLDialogElement()->isInShowModal()) {
                    return true;
                }
                return false;
            },
            false);
        m_dialogsInShowModal.insert(m_dialogsInShowModal.end(),
                                    dialogsInShowModal.begin(),
                                    dialogsInShowModal.end());
        m_isDialogsInShowModalCacheValid = true;
    }

    if (m_dialogsInShowModal.size() > 0) {
        for (auto dialog : m_dialogsInShowModal) {
            if (node == dialog || node->isDescendantOf(dialog)) {
                return false;
            }
        }
        return true;
    }

    return false;
}

void Document::invalidNamedAccessCacheIfNeeded(String* name,
                                               bool isNameAppeared,
                                               bool isNameDisappared)
{
    if (isNameAppeared) {
        m_nameIdFilter.add(name);
    }

    if (isNameDisappared) {
        m_nameIdFilter.remove(name);
    }

    for (size_t i = 0; i < m_namedAccessActiveHTMLCollectionList.size(); i++) {
        m_namedAccessActiveHTMLCollectionList[i]
            .second->getNodeListImpl()
            .invalidateCache();
    }
}

Element* Document::elementFromPoint(float x, float y)
{
    Node* node = window()->browsingContext()->hitTest(x, y);
    while (node) {
        if (node->isElement()) {
            return node->asElement();
        }
        node = node->renderingParentNode();
    }

    return rootElement();
}

GCVector<Element*> Document::elementsFromPoint(float x, float y)
{
    GCVector<Element*> result;
    // https://drafts.csswg.org/cssom-view/#dom-document-elementsfrompoint
    if (!browsingContext() || browsingContext()->document() != this || x < 0 ||
        y < 0 || x > window()->innerWidth() || y > window()->innerHeight()) {
        return result;
    }
    browsingContext()->webView()->layoutIfNeeded();
    if (!frame()) {
        return result;
    }

    // Each test reports the topmost box not yet reported; a box's descendants
    // paint above it, so they have all been reported by the time it is skipped.
    GCVector<Frame*> skipped;
    FrameBox::s_hitTestSkipped = &skipped;
    while (true) {
        Frame* hit = frame()->hitTest(x, y, HitTestStageEnd);
        if (!hit || hit == frame() ||
            std::find(skipped.begin(), skipped.end(), hit) != skipped.end()) {
            break;
        }
        skipped.push_back(hit);

        while (hit->isAnonymous()) {
            hit = hit->parent();
        }
        Node* node = hit->node();
        // A generated box belongs to the element it was generated for.
        while (node && (!node->isElement() || node->isPseudoElement())) {
            node = node->renderingParentNode();
        }
        // An element is listed once for a run of its boxes (line fragments).
        if (node && (result.empty() || result.back() != node->asElement())) {
            result.push_back(node->asElement());
        }
    }
    FrameBox::s_hitTestSkipped = nullptr;

    Element* root = rootElement();
    if (root && (result.empty() || result.back() != root)) {
        result.push_back(root);
    }
    return result;
}

StyleSheetList* Document::styleSheets()
{
    if (!m_styleSheetList) {
        m_styleSheetList = new StyleSheetList(this);
    }
    return m_styleSheetList;
}

ScriptProxyObject Document::adoptedStyleSheetsObservableArray(
    Escargot::ExecutionStateRef* state)
{
    return AdoptedStyleSheets::observableArray(state, this);
}

void Document::setAdoptedStyleSheetsFromObservableArray(
    Escargot::ExecutionStateRef* state, Escargot::ValueRef* value)
{
    AdoptedStyleSheets::setFromObservableArray(state, this, value);
}

NativeImageData* Document::brokenImage()
{
    if (m_didLoadBrokenImage) {
        return m_brokenImage;
    } else {
        String* brokenImg = String::fromUTF8(
            "data:image/"
            "png;base64,"
            "iVBORw0KGgoAAAANSUhEUgAAABQAAAAUCAYAAACNiR0NAAAABmJLR0QA/wD/"
            "AP+"
            "gvaeTAAAACXBIWXMAAAsTAAALEwEAmpwYAAAAB3RJTUUH4AYQCBEZPGjJdQAAABl0R"
            "Vh0Q29tbWVudABDcmVhdGVkIHdpdGggR0lNUFeBDhcAAAAVSURBVDjLY2AYBaNgFIy"
            "CUTAKqAMABlQAAUOHH5wAAAAASUVORK5CYII=");
        ImageResource* res = resourceLoader().fetchImage(
            new ResourceURL(brokenImg, String::emptyString));
        RequestData* reqData = new RequestData();
        reqData->m_url = res->url();
        reqData->m_referrer = new ReferrerURL(String::emptyString);
        reqData->m_syncLevel = RequestSyncLevel::AlwaysSync;
        reqData->m_destination = RequestDestination::Image;

        res->request(reqData, false);

        m_brokenImage = res->imageData();
        m_didLoadBrokenImage = true;
        return m_brokenImage;
    }
}

QualifiedName Document::createAttributeName(String* name)
{
    if (typeIsXML()) {
        return QualifiedName(
            AtomicString::createAtomicString(window()->starfish(), name));
    } else {
        return QualifiedName(
            AtomicString::createAttrAtomicString(window()->starfish(), name));
    }
}

QualifiedName Document::createAttributeNameNS(Optional<String*> ns,
                                              String* localName)
{
    // Case sensitive
    const AtomicString& localNameAtomic =
        AtomicString::createAtomicString(starfish(), localName);
    if (ns.hasValue()) {
        const AtomicString& nsAtomic =
            AtomicString::createAtomicString(starfish(), ns.getValue());
        return QualifiedName(nsAtomic, localNameAtomic);
    }
    return QualifiedName(localNameAtomic);
}

Range* Document::createRange()
{
    return Range::create(this);
}

Optional<Selection*> Document::getSelection()
{
    // https://w3c.github.io/selection-api/#dom-document-getselection
    if (!browsingContext()) {
        return NullOption;
    }
    if (!m_selection) {
        m_selection = new Selection(this);
    }
    return m_selection;
}

DOMImplementation* Document::implementation()
{
    if (m_implementation == nullptr) {
        m_implementation = new DOMImplementation(this);
    }
    return m_implementation;
}

Element* Document::activeElement()
{
    if (!browsingContext()->activeElement()) {
        return body() ? body()->asElement() : nullptr;
    }
    return browsingContext()->activeElement();
}

bool Document::hasFocus() const
{
    auto* context = browsingContext();
    if (!context || !context->webView()->hasFocus()) {
        return false;
    }

    // https://html.spec.whatwg.org/multipage/interaction.html#has-focus-steps
    // Only documents on the focused navigable chain have focus.
    for (auto* candidate = context->webView()->focusedBrowsingContext();
         candidate; candidate = candidate->parentBrowsingContext()) {
        if (candidate->document() == this) {
            return true;
        }
    }
    return false;
}

// https://fullscreen.spec.whatwg.org/
// Minimal fullscreen support: track the fullscreen element, force a style
// recalc so the :fullscreen pseudo-class re-matches (the page CSS typically
// grows the element to fill the viewport), and fire fullscreenchange.
static void dispatchFullscreenChange(Document* document)
{
    StaticStrings* ss = document->starfish()->staticStrings();
    String* t1 = ss->m_fullscreenchange.localName();
    document->dispatchEventByUA(
        new Event(document->executionContext(), t1, EventInit(true, false)));
    String* t2 = ss->m_webkitfullscreenchange.localName();
    document->dispatchEventByUA(
        new Event(document->executionContext(), t2, EventInit(true, false)));
}

// Fullscreen spec: when the requesting element lives in a nested browsing
// context, every ancestor document up the chain also gets a fullscreen
// element -- the <iframe> that embeds the child. Without this only the
// iframe's own internal layout grows; the parent page's <iframe> box keeps
// its original (small) size, so an in-frame fullscreen request (e.g. the
// YouTube native control-bar fullscreen button) only fills the embed
// rectangle instead of the screen.
static Element* ownerIFrameOf(Document* document)
{
    BrowsingContext* bc = document->browsingContext();
    if (!bc || bc->isTopLevelBrowsingContext()) {
        return nullptr;
    }
    return bc->sourceElement();
}

// https://w3c.github.io/webappsec-permissions-policy/#declared-origin
// 'src' names the origin of the iframe's src URL, not of whatever document
// the frame has navigated to since; srcdoc and a missing or unparsable src
// declare the container document's origin.
static bool isDeclaredOrigin(Element* container, Document* document)
{
    Document* parent = container->document();
    Optional<String*> src =
        container->getAttribute(container->staticStrings()->m_src);
    if (container->hasAttribute(container->staticStrings()->m_srcdoc) !=
            SIZE_MAX ||
        !src) {
        return document->webOrigin()->isSameOrigin(parent->webOrigin());
    }
    ResourceURL* url =
        new ResourceURL(src.value(), parent->baseURL()->baseURI());
    if (!ResourceURL::isValidURL(url->urlString())) {
        return document->webOrigin()->isSameOrigin(parent->webOrigin());
    }
    return document->webOrigin()->isSameOrigin(
        WebOrigin::createDocumentOrigin(url));
}

// https://w3c.github.io/webappsec-permissions-policy/#iframe-allow-attribute
// shortcut: only a "fullscreen" directive whose allowlist is absent ('src'),
// * or 'src' is read; other features and origin allowlists are ignored.
static bool allowAttributeAllowsFullscreen(Element* container,
                                           Document* document)
{
    Optional<String*> allow =
        container->getAttribute(container->staticStrings()->m_allow);
    if (!allow) {
        return false;
    }
    std::string policy = allow.value()->toUTF8NonGCString().data();
    size_t start = 0;
    while (start <= policy.size()) {
        size_t end = std::min(policy.find(';', start), policy.size());
        std::istringstream directive(policy.substr(start, end - start));
        std::string feature;
        if (directive >> feature && feature == "fullscreen") {
            std::string origin;
            if (!(directive >> origin)) {
                return isDeclaredOrigin(container, document);
            }
            do {
                if (origin == "*") {
                    return true;
                }
                if (origin == "'src'" &&
                    isDeclaredOrigin(container, document)) {
                    return true;
                }
            } while (directive >> origin);
            return false;
        }
        start = end + 1;
    }
    return false;
}

// https://html.spec.whatwg.org/multipage/iframe-embed-object.html#allowed-to-use
// Permissions-Policy headers are not supported, so the inherited policy of a
// 'self' feature reduces to: a nested document may use it when its
// container's document may and they are same origin, or when allowfullscreen
// counts and the iframe has it (which allows every origin, Fullscreen
// "Permissions Policy integration") or allows fullscreen in its allow
// attribute.
// shortcut: the attributes are read now rather than when the nested
// document was created; snapshot them at navigation if that ever matters.
bool Document::allowedToUseSelfFeature(bool allowfullscreen)
{
    if (!isFullyActive()) {
        return false;
    }
    // The embedder's web-security opt-out lifts the policy too; web content
    // cannot turn it off.
    if (webView()->getWebSecurityMode() == LWE::WebSecurityMode::Disable) {
        return true;
    }
    Document* document = this;
    while (!document->browsingContext()->isTopLevelBrowsingContext()) {
        Element* container = document->browsingContext()->sourceElement();
        Document* parent = container->document();
        bool allowedByAttribute =
            allowfullscreen &&
            (container->hasAttribute(
                 starfish()->staticStrings()->m_allowfullscreen) != SIZE_MAX ||
             allowAttributeAllowsFullscreen(container, document));
        if (!allowedByAttribute &&
            !document->webOrigin()->isSameOrigin(parent->webOrigin())) {
            return false;
        }
        document = parent;
    }
    return true;
}

void Document::enterFullscreen(Element* element)
{
    if (m_fullscreenElement == element) {
        return;
    }
    Element* previous = m_fullscreenElement;
    m_fullscreenElement = element;
    if (previous) {
        previous->setNeedsStyleRecalc();
    }
    if (element) {
        element->setNeedsStyleRecalc();
    }
    // Propagate up the iframe chain so each containing <iframe> becomes the
    // fullscreen element of its own document and is grown to fill the screen.
    if (Element* owner = ownerIFrameOf(this)) {
        owner->document()->enterFullscreen(owner);
    }
    dispatchFullscreenChange(this);
}

void Document::exitFullscreen()
{
    if (!m_fullscreenElement) {
        return;
    }
    Element* previous = m_fullscreenElement;
    m_fullscreenElement = nullptr;
    previous->setNeedsStyleRecalc();
    // Clear the same iframe chain that enterFullscreen() set.
    if (Element* owner = ownerIFrameOf(this)) {
        owner->document()->exitFullscreen();
    }
    dispatchFullscreenChange(this);
}

// https://html.spec.whatwg.org/multipage/interaction.html#designMode
String* Document::designMode()
{
    if (m_designMode) {
        return String::createASCIIString("on");
    }
    return String::createASCIIString("off");
}

void Document::setDesignMode(String* value)
{
    bool newValue = m_designMode;

    if (value->equalsIgnoreCase("on")) {
        newValue = true;
    } else if (value->equalsIgnoreCase("off")) {
        newValue = false;
    }

    if (newValue == m_designMode) {
        return;
    }

    m_designMode = newValue;
    if (m_designMode) {
        // TODO : immediately reset the document's active range's start and end
        // boundary points to be at the start of the Document
        browsingContext()->setFocusedNode(this, false);
    }
}

void Document::setContentLanguage(String* value)
{
    if (m_contentLanguage == value) {
        return;
    }
    m_contentLanguage = value;
    browsingContext()->setNeedsStyleRecalc();
}

String* Document::origin()
{
    STARFISH_ASSERT(webOrigin() != nullptr);
    return webOrigin()->serialize();
}

WebOrigin* Document::webOrigin()
{
    return executionContext()->webOrigin();
}

void Document::setWebOrigin(WebOrigin* webOrigin)
{
    executionContext()->setWebOrigin(webOrigin);
}

// https://html.spec.whatwg.org/multipage/origin.html#dom-document-domain
String* Document::domain()
{
    STARFISH_ASSERT(webOrigin() != nullptr);
    if (!browsingContext()) {
        return String::emptyString;
    }

    Optional<String*> effectiveDomain = webOrigin()->domain();
    if (effectiveDomain.hasValue()) {
        return effectiveDomain.getValue();
    }
    return String::emptyString;
}

void Document::setDomain(String* domain)
{
    STARFISH_UNSUPPORTED_METHOD();
}

Optional<HTMLOrSVGScriptElement> Document::currentScript()
{
    if (m_currentScripts.size() == 0) {
        return Optional<HTMLOrSVGScriptElement>();
    }
    STARFISH_ASSERT(m_currentScripts.back());
    STARFISH_ASSERT(m_currentScripts.back()->isHTMLScriptElement() ||
                    m_currentScripts.back()->isSVGScriptElement());
    if (m_currentScripts.back()->isHTMLScriptElement()) {
        return HTMLOrSVGScriptElement::createHTMLScriptElement(
            m_currentScripts.back()->asHTMLScriptElement());
    }
    return HTMLOrSVGScriptElement::createSVGScriptElement(
        m_currentScripts.back()->asSVGScriptElement());
}

void Document::loadBuiltinPolyfill(String* localPath)
{
    if (!localPath->length()) {
        return;
    }
    STARFISH_LOG_INFO("Load built-in javascript polyfill");
    auto in = PlatformFile::open(localPath, PlatformFile::FileMode::Read);
    if (!in) {
        STARFISH_LOG_INFO("Invalid built-in polyfill path.");
        return;
    }
    Optional<String*> data = in->readAll();
    in.reset();
    if (!data.hasValue()) {
        STARFISH_LOG_INFO("Invalid built-in polyfill content.");
        return;
    }
    evaluateString(window()->scriptBindingInstance(), data.getValue());
    STARFISH_LOG_INFO("Built-in polyfill evaluated.");
}

// https://dom.spec.whatwg.org/#dom-document-createevent
Event* Document::createEvent(String* type)
{
    type = type->toASCIILower();
    size_t len = type->length();
    Event* e = nullptr;

    switch (len) {
    case 5:
        if (type->equals("event")) {
            e = new Event(executionContext());
        }
        break;
    case 6:
        if (type->equals("events")) {
            e = new Event(executionContext());
        }
        break;
    case 7:
        if (type->equals("uievent")) {
            e = new UIEvent(executionContext());
        }
        break;
    case 8:
        if (type->equals("uievents")) {
            e = new UIEvent(executionContext());
        }
        break;
    case 9:
        if (type->equals("dragevent")) {
            STARFISH_UNSUPPORTED("DragEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("svgevents")) {
            STARFISH_UNSUPPORTED("SVGEvents is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("textevent")) {
            STARFISH_UNSUPPORTED("TextEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 10:
        switch (type->charAt(0)) {
        case 'c':
            if (type->equals("closeevent")) {
                STARFISH_UNSUPPORTED("CloseEvent is unsupported(%s)",
                                     __PRETTY_FUNCTION__);
                e = new Event(executionContext());
            }
            break;
        case 'e':
            if (type->equals("errorevent")) {
                STARFISH_UNSUPPORTED("ErrorEvent is unsupported(%s)",
                                     __PRETTY_FUNCTION__);
                e = new Event(executionContext());
            }
            break;
        case 'f':
            if (type->equals("focusevent")) {
                e = new FocusEvent(executionContext());
            }
            break;
        case 'h':
            if (type->equals("htmlevents")) {
                STARFISH_UNSUPPORTED("HTMLEvents is unsupported(%s)",
                                     __PRETTY_FUNCTION__);
                e = new Event(executionContext());
            }
            break;
        case 'm':
            if (type->equals("mouseevent")) {
                e = new MouseEvent(executionContext());
            }
            break;
        case 't':
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
            // https://dom.spec.whatwg.org/#dom-document-createevent
            if (type->equals("touchevent")) {
                e = new TouchEvent(this);
                break;
            }
#endif
            if (type->equals("trackevent")) {
                STARFISH_UNSUPPORTED("TrackEvent is unsupported(%s)",
                                     __PRETTY_FUNCTION__);
                e = new Event(executionContext());
            }
            break;
        case 'w':
            if (type->equals("wheelevent")) {
                STARFISH_UNSUPPORTED("WheelEvent is unsupported(%s)",
                                     __PRETTY_FUNCTION__);
                e = new Event(executionContext());
            }
            break;
        default:
            break;
        }
        break;
    case 11:
        if (type->equals("customevent")) {
            e = new CustomEvent(executionContext());
        } else if (type->equals("mouseevents")) {
            e = new MouseEvent(executionContext());
        }
        break;
    case 12:
        if (type->equals("messageevent")) {
            STARFISH_UNSUPPORTED("MessageEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("storageevent")) {
            e = new StorageEvent(executionContext());
        }
        break;
    case 13:
        if (type->equals("keyboardevent")) {
            e = new KeyboardEvent(executionContext());
        } else if (type->equals("popstateevent")) {
            STARFISH_UNSUPPORTED("PopStateEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("mutationevent")) {
            STARFISH_UNSUPPORTED("MutationEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 14:
        if (type->equals("animationevent")) {
            STARFISH_UNSUPPORTED("AnimationEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("mutationevents")) {
            STARFISH_UNSUPPORTED("MutationEvents is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 15:
        if (type->equals("hashchangeevent")) {
            e = new HashChangeEvent(executionContext());
        } else if (type->equals("transitionevent")) {
            STARFISH_UNSUPPORTED("TransitionEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 17:
        if (type->equals("beforeunloadevent")) {
            STARFISH_UNSUPPORTED("BeforeUnloadEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("devicemotionevent")) {
            STARFISH_UNSUPPORTED("DeviceMotionEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        } else if (type->equals("webglcontextevent")) {
            STARFISH_UNSUPPORTED("WebGLContextEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 19:
        if (type->equals("pagetransitionevent")) {
            STARFISH_UNSUPPORTED("PageTransitionEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 21:
        if (type->equals("idbversionchangeevent")) {
            STARFISH_UNSUPPORTED("IDBVersionChangeEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    case 22:
        if (type->equals("deviceorientationevent")) {
            STARFISH_UNSUPPORTED("DeviceOrientationEvent is unsupported(%s)",
                                 __PRETTY_FUNCTION__);
            e = new Event(executionContext());
        }
        break;
    default:
        break;
    }

    if (e) {
        // TODO: set timeStamp
        e->setIsTrusted(false);
        return e;
    }

    throw new DOMException(executionContext(),
                           DOMException::Code::NOT_SUPPORTED_ERR, nullptr);
}

void Document::notifyCountingOutdated()
{
    browsingContext()->setNeedsFrameTreeBuild();
    STARFISH_ASSERT(frame());
    frame()->asFrameDocument()->setCountingOutdatedFlag();
}

void Document::notifyQuoteOutdated()
{
    browsingContext()->setNeedsFrameTreeBuild();
    STARFISH_ASSERT(frame());
    frame()->asFrameDocument()->setQuoteOutdatedFlag();
}

MediaQueryListMatcher* Document::mediaQueryListMatcher()
{
    if (!m_mediaQueryListMatcher) {
        MediaQueryEvaluator* evaluator = const_cast<MediaQueryEvaluator*>(
            &styleResolver().mediaQueryEvaluator());
        m_mediaQueryListMatcher = new MediaQueryListMatcher(this, evaluator);
    }
    return m_mediaQueryListMatcher;
}

void Document::evalMediaQueryLists()
{
    if (m_mediaQueryListMatcher) {
        m_mediaQueryListMatcher->mediaFeaturesChanged();
    }
}

Event* Document::createSimulatedMouseClickEvent()
{
    // NOTE: we may consider creating an event dispatcher separated
    // if more events are needed.
    auto eventType = starfish()->staticStrings()->m_click.localName();
    MouseData clickData(MouseButtonValue::LeftButton,
                        MouseButtonsValue::LeftButtonDown, 0, 0, 1,
                        timestamp());
    MouseEvent* event =
        new MouseEvent(executionContext(), eventType, clickData);
    event->setBubbles(true);
    event->setCancelable(true);
    // UI Events: a UA-activation click must cross shadow boundaries so
    // listeners on the host (and beyond) observe it.
    event->setComposed(true);
    event->setView(this->window());
    return event;
}

bool Document::isElementInClickProgress(const Element* element) const
{
    return std::find(m_elementInClickProgressList.begin(),
                     m_elementInClickProgressList.end(), element);
}

void Document::markElementInClickProgress(Element* element)
{
    m_elementInClickProgressList.push_back(element);
}

void Document::unmarkElementInClickProgress(Element* element)
{
    m_elementInClickProgressList.erase(
        std::remove(m_elementInClickProgressList.begin(),
                    m_elementInClickProgressList.end(), element),
        m_elementInClickProgressList.end());
}

NativeGradient* Document::findInNativeGradientCache(GradientDrawingInfo* key)
{
    auto iter = m_nativeGradientCache->find(key);
    if (iter != m_nativeGradientCache->end()) {
        auto hash = key->hashValue();
        auto iter2 = std::find_if(m_nativeGradientCacheLRUList.begin(),
                                  m_nativeGradientCacheLRUList.end(),
                                  [hash](const GradientDrawingInfo* key) {
                                      return key->hashValue() == hash;
                                  });

        if (iter2 != m_nativeGradientCacheLRUList.end()) {
            m_nativeGradientCacheLRUList.erase(iter2);
        }
        m_nativeGradientCacheLRUList.push_back(iter->first);
        return iter->second;
    }
    return nullptr;
}

void Document::cacheNativeGradient(GradientDrawingInfo* key,
                                   std::unique_ptr<NativeGradient>& value)
{
    STARFISH_ASSERT(key);
    STARFISH_ASSERT(value);
    STARFISH_ASSERT(value->gradientImageDataCached());

    size_t bufferSize = value->gradientImageDataCached()->bufferSize();
    if (pruneNativeGradientCacheIfNeeds(bufferSize)) {
        // The cache takes exclusive ownership of `value` from here on;
        // it is the only place that deletes a cached NativeGradient
        // (here on overwrite, or in pruneNativeGradientCacheIfNeeds /
        // clearNativeGradientCacheIfNeeds on eviction). If we couldn't
        // make room for it above, `value` is left untouched and the
        // caller keeps owning it.
        NativeGradient* owned = value.release();
        auto iter = m_nativeGradientCache->find(key);
        if (iter == m_nativeGradientCache->end()) {
            m_nativeGradientCache->insert(std::make_pair(key, owned));
        } else {
            m_nativeGradientCacheTotalSize -=
                iter->second->gradientImageDataCached()->bufferSize();
            delete iter->second;
            iter.value() = owned;
        }
        m_nativeGradientCacheLRUList.push_back(key);
        m_nativeGradientCacheTotalSize += bufferSize;
    }

    STARFISH_LOG_INFO(
        "NativeGradient cache size : %d KB / %d KB",
        static_cast<int>(m_nativeGradientCacheTotalSize / 1024),
        static_cast<int>(STARFISH_NATIVEGRADIENT_CACHE_SIZE / 1024));
}

bool Document::pruneNativeGradientCacheIfNeeds(size_t reserve)
{
    STARFISH_ASSERT(m_nativeGradientCache->size() ==
                    m_nativeGradientCacheLRUList.size());
    if (reserve > STARFISH_NATIVEGRADIENT_CACHE_SIZE) {
        STARFISH_LOG_INFO("Failed to reserve[%d KB] cache space",
                          static_cast<int>(reserve / 1024));
        return false;
    }
    size_t removedSize = 0;
    if (m_nativeGradientCacheTotalSize + reserve >
        STARFISH_NATIVEGRADIENT_CACHE_SIZE) {
        auto iter = m_nativeGradientCacheLRUList.begin();
        while (iter != m_nativeGradientCacheLRUList.end() &&
               removedSize < reserve) {
            auto iter2 = m_nativeGradientCache->find(*iter);
            if (iter2 != m_nativeGradientCache->end()) {
                removedSize +=
                    iter2->second->gradientImageDataCached()->bufferSize();
                delete iter2->second;
                m_nativeGradientCache->erase(iter2);
                iter = m_nativeGradientCacheLRUList.erase(iter);
            }
        }
        m_nativeGradientCacheTotalSize -= removedSize;
    }
    return true;
}

void Document::clearNativeGradientCacheIfNeeds()
{
    if (m_nativeGradientCache) {
        for (auto& it : *m_nativeGradientCache) {
            delete it.second;
        }
        m_nativeGradientCache->clear();
        m_nativeGradientCacheLRUList.clear();
        m_nativeGradientCacheTotalSize = 0;
    }
}

void Document::setReferrer(ResourceURL* referrer)
{
    executionContext()->setReferrer(referrer);
}

void Document::setDocumentURI(ResourceURL* newURL)
{
    executionContext()->setDocumentURI(newURL);
    // The fallback base URL follows the document URL, so a same-document
    // navigation (pushState, hash change) moves the base too;
    // https://html.spec.whatwg.org/multipage/urls-and-fetching.html#fallback-base-url
    updateBaseURL();
#if defined(STARFISH_ENABLE_CDP)
    notifyTargetInfoChanged(this);
#endif
}

String* Document::urlString()
{
    return executionContext()->urlString();
}

uint64_t Document::createdTick()
{
    return executionContext()->createdTick();
}

void Document::addIntersectionObserver(IntersectionObserver* observer)
{
    m_intersectionObservers.emplace_back(observer);
}

void Document::removeIntersectionObserver(IntersectionObserver* observer)
{
    if (m_intersectionObservers.size()) {
        m_intersectionObservers.erase(
            std::remove_if(m_intersectionObservers.begin(),
                           m_intersectionObservers.end(),
                           [observer](const IntersectionObserver* item) {
                               return item == observer;
                           }),
            m_intersectionObservers.end());
    }
}

bool Document::hasIntersectionObserver(IntersectionObserver* observer) const
{
    for (const auto* intersectionObserver : m_intersectionObservers) {
        if (intersectionObserver == observer) {
            return true;
        }
    }

    return false;
}

void Document::addResizeObserver(ResizeObserver* observer)
{
    m_resizeObservers.emplace_back(observer);
}

void Document::removeResizeObserver(ResizeObserver* observer)
{
    if (m_resizeObservers.size()) {
        m_resizeObservers.erase(
            std::remove_if(m_resizeObservers.begin(), m_resizeObservers.end(),
                           [observer](const ResizeObserver* item) {
                               return item == observer;
                           }),
            m_resizeObservers.end());
    }
}

bool Document::hasResizeObserver(ResizeObserver* observer) const
{
    for (const auto* resizeObserver : m_resizeObservers) {
        if (resizeObserver == observer) {
            return true;
        }
    }

    return false;
}

void Document::addMutationObserverTypes(MutationObserverOptionType types)
{
    m_mutationTypes |= types;
}

bool Document::hasMutationObserversOfType(MutationObserverOptionType type) const
{
    return !!(m_mutationTypes & type);
}

bool Document::hasMutationObservers() const
{
    return !!m_mutationTypes;
}

void Document::enqueueMutationObserverMicroTask(MutationObserver* observer)
{
    // WHATWG DOM "notify mutation observers" iterates observers in registration
    // / queueing order rather than hash-table order.
    if (std::find(m_activeMuationObservers.begin(),
                  m_activeMuationObservers.end(),
                  observer) == m_activeMuationObservers.end()) {
        m_activeMuationObservers.push_back(observer);
    }
    ensureMutationAndSlotMicrotaskQueued();
}

void Document::signalSlotChange(HTMLSlotElement* slot)
{
    slot->invalidateAutoDirectionality();
    // A user-agent shadow tree (HTML rendering: details has one with two
    // slots) is an implementation detail, so it must not leak into what
    // authors can observe. slotchange is not composed and the root is closed,
    // so the event itself is invisible; but the signal would also queue the
    // "notify mutation observers" microtask, reordering queueMicrotask()
    // callbacks against observer notifications. Blink skips the signal for
    // user-agent roots for the same reason. It also could not be queued when
    // the assignment changes outside a task, e.g. while style resolution
    // clones a <details> into an SVG <use> shadow tree.
    if (slot->parentShadowRoot()->isUserAgent()) {
        return;
    }
    // WHATWG DOM "signal a slot change": append the slot to the signal slots
    // (ordered + deduped) and schedule the microtask. It fires from the same
    // checkpoint, after mutation observers are notified; order matters because
    // slotchange dispatch order is observable for nested slots.
    if (std::find(m_signalSlots.begin(), m_signalSlots.end(), slot) ==
        m_signalSlots.end()) {
        m_signalSlots.push_back(slot);
    }
    ensureMutationAndSlotMicrotaskQueued();
}

void Document::ensureMutationAndSlotMicrotaskQueued()
{
    if (m_isMutationObserverMicroTaskQueued) {
        return;
    }
    m_isMutationObserverMicroTaskQueued = true;

    enqueueMicrotask(
        scriptBindingInstance(),
        [](void* data) {
            auto* self = static_cast<Document*>(data);
            self->m_isMutationObserverMicroTaskQueued = false;
            GCVector<MutationObserver*> notifyList;
            notifyList.swap(self->m_activeMuationObservers);
            // Capture (and empty) the signal-slots set up front, before
            // delivering mutation records. Per WHATWG DOM "notify mutation
            // observers", signalSet is cloned at the start, so slot changes
            // made during MO callbacks defer to a fresh microtask instead of
            // coalescing into this one.
            GCVector<HTMLSlotElement*> slotSet;
            slotSet.swap(self->m_signalSlots);
            for (auto* observer : notifyList) {
                observer->notify();
            }
            // Fire slotchange after mutation observers are notified, within the
            // same microtask checkpoint (WHATWG DOM "signal a slot change").
            for (auto* slot : slotSet) {
                Event* e =
                    new Event(self->executionContext(),
                              self->staticStrings()->m_slotchange.localName(),
                              EventInit(true, false));
                slot->dispatchEventByUA(e);
            }
        },
        this);
}

void Document::updateObservation()
{
    updateIntersectionObservation();
    updateResizeObservation();
}

void Document::updateResizeObservation()
{
    if (!frame()) {
        return;
    }

    double time = timestamp();
    GCVector<ResizeObserver*> observersToNotify;
    for (auto* observer : m_resizeObservers) {
        for (auto* target : observer->targets()) {
            LayoutSize currentSize;
            if (target->frame() && target->frame()->isFrameBox()) {
                currentSize =
                    LayoutSize(target->frame()->asFrameBox()->contentWidth(),
                               target->frame()->asFrameBox()->contentHeight());
            }
            ResizeObserverRegistration* registration =
                target->findResizeObserverRegistration(observer);

            bool isResizeRectChanged =
                registration->previousSize != currentSize;
            if (isResizeRectChanged) {
                DOMRect* targetBoundingClientRect =
                    target->getBoundingClientRect();
                ResizeObserverEntry* entry = new ResizeObserverEntry(
                    executionContext(),
                    new DOMRectReadOnly(executionContext(), 0, 0,
                                        currentSize.width().toFloat(),
                                        currentSize.height().toFloat()),
                    target);
                observer->queueResizeObserverEntry(entry);
            }
            registration->previousSize = currentSize;
        }

        if (observer->hasRecords()) {
            observersToNotify.emplace_back(observer);
        }
    }
    for (auto* observer : observersToNotify) {
        observer->notify();
    }
}

void Document::updateIntersectionObservation()
{
    if (!frame()) {
        return;
    }

    double time = timestamp();
    GCVector<IntersectionObserver*> observersToNotify;
    for (auto* observer : m_intersectionObservers) {
        for (auto* target : observer->targets()) {
            DOMRect* rootBoundingClientRect =
                observer->rootBoundingClientRect();

            IntersectionObserverEntryInit init;
            Unit::Rect rootRect;
            Optional<DOMRectInit> rootBounds;
            if (rootBoundingClientRect) {
                rootRect = Unit::Rect(rootBoundingClientRect->x(),
                                      rootBoundingClientRect->y(),
                                      rootBoundingClientRect->width(),
                                      rootBoundingClientRect->height());
                rootBounds =
                    DOMRectInit({ rootRect.x(), rootRect.y(), rootRect.width(),
                                  rootRect.height() });
                init.setRootBounds(rootBounds);
            }

            int32_t thresholdIndex = 0;
            Unit::Rect targetRect = { 0, 0, 0, 0 };
            Unit::Rect intersectRect = { 0, 0, 0, 0 };
            bool isIntersecting = false;
            double intersectionRatio = 0;
            bool foundThresholdIndex = false;
            if (observer->isValidTarget(target)) {
                DOMRect* targetBoundingClientRect =
                    target->getBoundingClientRect();
                targetRect = Unit::Rect(targetBoundingClientRect->x(),
                                        targetBoundingClientRect->y(),
                                        targetBoundingClientRect->width(),
                                        targetBoundingClientRect->height());

                // TODO: Implement Compute the intersection.
                // (https://w3c.github.io/IntersectionObserver/#compute-the-intersection)
                intersectRect = targetRect;
                if (rootBoundingClientRect) {
                    // TODO: apply rootMargin.
                    intersectRect.edgeInclusiveIntersect(rootRect);
                }

                isIntersecting =
                    intersectRect.width() || intersectRect.height();
                double targetArea = targetRect.width() * targetRect.height();
                double intersectionArea =
                    intersectRect.width() * intersectRect.height();
                if (targetArea) {
                    intersectionRatio = intersectionArea / targetArea;
                } else {
                    intersectionRatio = isIntersecting ? 1 : 0;
                }

                GCAtomicVector<double> thresholds = observer->thresholds();
                size_t thresholdsSize = thresholds.size();
                for (size_t i = 0; i < thresholdsSize; i++) {
                    if (thresholds[i] > intersectionRatio) {
                        thresholdIndex = i;
                        foundThresholdIndex = true;
                        break;
                    }
                }

                if (!foundThresholdIndex && thresholdsSize &&
                    intersectionRatio >= thresholds[thresholdsSize - 1]) {
                    thresholdIndex = thresholdsSize - 1;
                }
            }

            init.setTarget(target);
            init.setTime(time);
            init.setBoundingClientRect({ targetRect.x(), targetRect.y(),
                                         targetRect.width(),
                                         targetRect.height() });
            init.setIntersectionRect({ intersectRect.x(), intersectRect.y(),
                                       intersectRect.width(),
                                       intersectRect.height() });
            init.setIsIntersecting(isIntersecting);
            init.setIntersectionRatio(intersectionRatio);

            IntersectionObserverRegistration* registration =
                target->findIntersectionObserverRegistration(observer);

            // REMOVEME(isIntersectionRectChanged): The entry should be queued
            // properly even without this condition. it's probably a problem
            // related to Compute the intersection or root bound calculation.
            // Releated issue: the energy plugin
            // (https://github.sec.samsung.net/lws/lwe_rel/issues/926),
            // all charts in the Energy plugin must be shown properly without
            // this condition.
            bool isIntersectionRectChanged =
                registration->previousIntersectRect != intersectRect;
            if (isIntersectionRectChanged ||
                registration->previousThresholdIndex == -1 ||
                (thresholdIndex != registration->previousThresholdIndex) ||
                (isIntersecting != registration->previousIsIntersecting)) {
                IntersectionObserverEntry* entry =
                    new IntersectionObserverEntry(executionContext(), init);
                observer->queueIntersectionObserverEntry(entry);
            }

            registration->previousThresholdIndex = thresholdIndex;
            registration->previousIsIntersecting = isIntersecting;
            registration->previousIntersectRect = intersectRect;
        }

        if (observer->hasRecords()) {
            observersToNotify.emplace_back(observer);
        }
    }
    for (auto* observer : observersToNotify) {
        observer->notify();
    }
}

static bool compare(Optional<ElementOrDocument> o, Node* nd)
{
    if (o) {
        if (o.value().isDocumentValue() && o.value().getDocumentValue() == nd) {
            return true;
        } else if (o.value().isElementValue() &&
                   o.value().getElementValue() == nd) {
            return true;
        }
    }
    return false;
}

void Document::finalizeObservation(Node* node)
{
    for (size_t i = 0; i < m_intersectionObservers.size();) {
        auto* ob = m_intersectionObservers[i];
        if (compare(ob->root(), node)) {
            ob->disconnect();
            m_intersectionObservers.erase(i);
            continue;
        } else if (node->isElement()) {
            ob->unobserve(node->asElement());
        }
        i++;
    }

    for (size_t i = 0; i < m_resizeObservers.size();) {
        auto* ob = m_resizeObservers[i];
        if (compare(ob->root(), node)) {
            ob->disconnect();
            m_resizeObservers.erase(i);
            continue;
        } else if (node->isElement()) {
            ob->unobserve(node->asElement());
        }
        i++;
    }
}

ContentSecurityPolicy* Document::contentSecurityPolicy()
{
    return executionContext()->contentSecurityPolicy();
}

// https://html.spec.whatwg.org/multipage/browsers.html#fully-active
// https://w3c.github.io/webappsec-secure-contexts/#is-url-trustworthy
// shortcut: of 127.0.0.0/8 only 127.0.0.1 counts, and a blob: URL is not
// trusted through its origin; widen if pages need them.
static bool isPotentiallyTrustworthy(ResourceURL* url)
{
    if (url->isAboutURL() || url->isDataURL() || url->isFileURL() ||
        url->isWSSURL() ||
        url->protocolKind() == ResourceURL::Protocol::HTTPS_PROTOCOL) {
        return true;
    }
    if (!url->isHTTPFamilyURL() && !url->isWSURL()) {
        return false;
    }
    String* host = url->hostname();
    return host->equals("localhost") || host->endsWith(".localhost") ||
           host->equals("127.0.0.1") || host->equals("[::1]");
}

// HTML "secure context": the environment of a document is secure when its
// top-level creation URL, the top-level document's URL, is potentially
// trustworthy. The embedder's web-security opt-out lifts the requirement;
// web content cannot turn it off.
bool Document::isSecureContext()
{
    WebView* webView = this->webView();
    return webView->getWebSecurityMode() == LWE::WebSecurityMode::Disable ||
           isPotentiallyTrustworthy(
               webView->mainBrowsingContext()->document()->documentURI());
}

bool Document::isFullyActive()
{
    auto* context = browsingContext();
    if (!context || context->isDisposed() || context->document() != this) {
        return false;
    }
    return context->isTopLevelBrowsingContext() ||
           context->sourceElement()->document()->isFullyActive();
}

void Document::registerSVGPaintClientElements(const AtomicString& id,
                                              SVGElement* client)
{
    for (auto& pair : m_svgPaintClientElements) {
        if (pair.first == id) {
            for (auto* e : pair.second) {
                if (e == client) {
                    return;
                }
            }
            pair.second.push_back(client);
            return;
        }
    }

    GCVector<SVGElement*> v;
    v.push_back(client);
    m_svgPaintClientElements.push_back(std::make_pair(id, std::move(v)));
}

void Document::notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
    const AtomicString& id, bool needsLayoutAlso)
{
    for (auto& pair : m_svgPaintClientElements) {
        if (pair.first == id) {
            for (auto* e : pair.second) {
                if (needsLayoutAlso) {
                    e->setNeedsLayout();
                }
                e->setNeedsPainting();
            }
            return;
        }
    }
}

void Document::removeSVGPaintClientElement(SVGElement* client)
{
    for (auto& pair : m_svgPaintClientElements) {
        auto iter = pair.second.begin();
        while (iter != pair.second.end()) {
            if (*iter == client) {
                pair.second.erase(iter);
                break;
            }
            iter++;
        }
    }
}

static bool matchesImportMapScope(String* scope, String* referrer)
{
    return scope->isEmpty() || scope->equals(referrer) ||
           (scope->endsWith("/") && referrer->startsWith(scope));
}

static bool allowsImportMapPrefix(Optional<ResourceURL*> url)
{
    return !url || url->isHTTPFamilyURL() || url->isFileURL() ||
           url->isWSURL() || url->isWSSURL() || url->protocol()->equals("ftp:");
}

void Document::addModuleMapping(String* scope, String* specifier,
                                Optional<ResourceURL*> url)
{
    // https://html.spec.whatwg.org/#merge-existing-and-new-import-maps
    for (auto* entry : m_importMap) {
        if (entry->scope->equals(scope) &&
            entry->specifier->equals(specifier)) {
            return;
        }
    }
    if (m_resolvedModuleSpecifiers) {
        for (const auto& record : *m_resolvedModuleSpecifiers.value()) {
            if (!matchesImportMapScope(scope, record.first)) {
                continue;
            }
            if (record.second->find(specifier) != record.second->end()) {
                return;
            }
            if (specifier->endsWith("/")) {
                for (auto* resolved : *record.second) {
                    if (resolved->startsWith(specifier) &&
                        allowsImportMapPrefix(ResourceURL::parseModuleSpecifier(
                            resolved, record.first))) {
                        return;
                    }
                }
            }
        }
    }
    m_importMap.push_back(new ImportMapData(scope, specifier, url));
}

void Document::addModuleIntegrity(ResourceURL* url, String* metadata)
{
    // https://html.spec.whatwg.org/#merge-existing-and-new-import-maps
    for (const auto& entry : m_moduleIntegrity) {
        if (*entry.first == *url) {
            return;
        }
    }
    m_moduleIntegrity.emplace_back(url, metadata);
}

String* Document::moduleIntegrity(ResourceURL* url)
{
    for (const auto& entry : m_moduleIntegrity) {
        if (*entry.first == *url) {
            return entry.second;
        }
    }
    return String::emptyString;
}

Optional<ResourceURL*> Document::resolveModuleSpecifier(String* specifier,
                                                        String* referrer)
{
    // https://html.spec.whatwg.org/#resolve-a-module-specifier
    auto parsed = ResourceURL::parseModuleSpecifier(specifier, referrer);
    auto* normalized = parsed ? parsed.value()->urlString() : specifier;
    Optional<ImportMapData*> bestMatch;
    const bool canMatchPrefix = allowsImportMapPrefix(parsed);
    for (auto* entry : m_importMap) {
        if (!matchesImportMapScope(entry->scope, referrer)) {
            continue;
        }
        if (!entry->specifier->equals(normalized) &&
            !(canMatchPrefix && entry->specifier->endsWith("/") &&
              normalized->startsWith(entry->specifier))) {
            continue;
        }
        if (!bestMatch ||
            entry->scope->length() > bestMatch.value()->scope->length() ||
            (entry->scope->length() == bestMatch.value()->scope->length() &&
             entry->specifier->length() >
                 bestMatch.value()->specifier->length())) {
            bestMatch = entry;
        }
    }
    auto result = parsed;
    if (bestMatch) {
        auto* match = bestMatch.value();
        result = match->url;
        if (result && !match->specifier->equals(normalized)) {
            auto* prefix = result.value()->urlString();
            auto* suffix = normalized->substring(
                match->specifier->length(),
                normalized->length() - match->specifier->length());
            auto* url = new ResourceURL(suffix, prefix);
            // Prefix mappings cannot escape the mapped URL prefix.
            if (!url->isValid() || !url->urlString()->startsWith(prefix)) {
                return nullptr;
            }
            result = url;
        }
    }
    if (result) {
        if (!m_resolvedModuleSpecifiers) {
            m_resolvedModuleSpecifiers = new ResolvedModuleSpecifiers;
        }
        auto& bases = *m_resolvedModuleSpecifiers.value();
        auto entry = bases.find(referrer);
        if (entry == bases.end()) {
            entry = bases.emplace(referrer, new GCUnorderedSet<String*>).first;
        }
        entry->second->insert(normalized);
    }
    return result;
}

DEFINE_EVENT_LISTENER(Document, abort);
DEFINE_EVENT_LISTENER(Document, blur);
DEFINE_EVENT_LISTENER(Document, click);
DEFINE_EVENT_LISTENER(Document, change);
DEFINE_EVENT_LISTENER(Document, error);
DEFINE_EVENT_LISTENER(Document, focus);
DEFINE_EVENT_LISTENER(Document, scroll);
DEFINE_EVENT_LISTENER(Document, wheel);
DEFINE_EVENT_LISTENER(Document, input);
DEFINE_EVENT_LISTENER(Document, invalid);
DEFINE_EVENT_LISTENER(Document, keydown);
DEFINE_EVENT_LISTENER(Document, keypress);
DEFINE_EVENT_LISTENER(Document, keyup);
DEFINE_EVENT_LISTENER(Document, load);
DEFINE_EVENT_LISTENER(Document, loadstart);
DEFINE_EVENT_LISTENER(Document, mousedown);
DEFINE_EVENT_LISTENER(Document, mousemove);
DEFINE_EVENT_LISTENER(Document, mouseover);
DEFINE_EVENT_LISTENER(Document, mouseout);
DEFINE_EVENT_LISTENER(Document, mouseup);
DEFINE_EVENT_LISTENER(Document, mouseenter);
DEFINE_EVENT_LISTENER(Document, mouseleave);
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
DEFINE_EVENT_LISTENER(Document, touchstart);
DEFINE_EVENT_LISTENER(Document, touchend);
DEFINE_EVENT_LISTENER(Document, touchmove);
DEFINE_EVENT_LISTENER(Document, touchcancel);
#endif
DEFINE_EVENT_LISTENER(Document, pointerdown);
DEFINE_EVENT_LISTENER(Document, pointerup);
DEFINE_EVENT_LISTENER(Document, pointermove);
DEFINE_EVENT_LISTENER(Document, progress);
DEFINE_EVENT_LISTENER(Document, resize);
DEFINE_EVENT_LISTENER(Document, submit);
DEFINE_EVENT_LISTENER(Document, select);
DEFINE_EVENT_LISTENER(Document, toggle);
DEFINE_EVENT_LISTENER(Document, readystatechange);
#ifdef STARFISH_ENABLE_MULTIMEDIA
DEFINE_EVENT_LISTENER(Document, suspend);
DEFINE_EVENT_LISTENER(Document, emptied);
DEFINE_EVENT_LISTENER(Document, stalled);
DEFINE_EVENT_LISTENER(Document, loadedmetadata);
DEFINE_EVENT_LISTENER(Document, loadeddata);
DEFINE_EVENT_LISTENER(Document, canplay);
DEFINE_EVENT_LISTENER(Document, canplaythrough);
DEFINE_EVENT_LISTENER(Document, playing);
DEFINE_EVENT_LISTENER(Document, waiting);
DEFINE_EVENT_LISTENER(Document, seeking);
DEFINE_EVENT_LISTENER(Document, seeked);
DEFINE_EVENT_LISTENER(Document, ended);
DEFINE_EVENT_LISTENER(Document, durationchange);
DEFINE_EVENT_LISTENER(Document, timeupdate);
DEFINE_EVENT_LISTENER(Document, play);
DEFINE_EVENT_LISTENER(Document, pause);
DEFINE_EVENT_LISTENER(Document, ratechange);
DEFINE_EVENT_LISTENER(Document, volumechange);
#endif

FontFaceSet* Document::fonts()
{
    if (!m_fonts) {
        m_fonts = new FontFaceSet(this);
    }
    return m_fonts;
}

QueryContainers* Document::ensureQueryContainers()
{
    if (!m_queryContainers) {
        m_queryContainers = new QueryContainers(this);
    }
    return m_queryContainers.value();
}

} // namespace Starfish
