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

#ifndef __StarfishDocument__
#define __StarfishDocument__

#include "core/dom/Node.h"
#include "core/util/BloomFilter.h"
#include "core/util/WeakPointer.h"
#include "core/style/WebFont.h"
#include "binding/generated/HTMLScriptElementOrSVGScriptElementUnion.h"
#include "binding/WindowProxy.h"
#include "core/dom/Element.h"
#include "core/dom/HTMLElement.h"

// FIXME reduce cache size
// if we optimize gradient painting we can reduce this size as FHD
#define STARFISH_NATIVEGRADIENT_CACHE_SIZE 1920 * 1080 * 4 * 2

namespace Starfish {

enum class HistoryManagerAction;
class Attr;
class CSSStyleSheet;
class CDATASection;
class Comment;
class ProcessingInstruction;
class DocumentType;
class DocumentFragment;
class DocumentBuilder;
class Element;
class HTMLBodyElement;
class HTMLHeadElement;
class HTMLHtmlElement;
class HTMLImageElement;
class HTMLLinkElement;
class HTMLMapElement;
class HTMLMediaElement;
class SVGElement;
class SVGAnimationElement;
class MediaQueryListMatcher;
class NativeGradient;
class NativeImageData;
class Location;
class Resource;
class ResourceRequest;
class StyleSheetList;
class Text;
class Range;
class Selection;
class ResourceURL;
class WebOrigin;
class Window;
class BrowsingContext;
class AnimationExecutor;
class DOMImplementation;
class DeferredScriptDownloadClient;
class DeferredSVGScriptDownloadClient;
class PreloadScanner;
class QueryContainers;
class HTMLAllCollection;
class ContentSecurityPolicy;
class ExecutionContext;
class FontFaceSet;
class IntersectionObserver;
class ResizeObserver;

struct GradientDrawingInfo;
enum class MutationObserverOptionType : uint8_t;

/* VisibilityState */
enum VisibilityState ENSURE_ENUM_UNSIGNED {
    VisibilityStateHidden,
    VisibilityStateVisible,
    VisibilityStatePrerender,
    VisibilityStateUnloaded
};

enum DocumentReadyState ENSURE_ENUM_UNSIGNED {
    DocumentReadyStateLoading,
    DocumentReadyStateInteractive,
    DocumentReadyStateComplete,
};

// Namespaces
#define HTML_NAMESPACE "http://www.w3.org/1999/xhtml"
#define MathML_NAMESPACE "http://www.w3.org/1998/Math/MathML"
#define SVG_NAMESPACE "http://www.w3.org/2000/svg"
#define XML_NAMESPACE "http://www.w3.org/XML/1998/namespace"
#define XMLNS_NAMESPACE "http://www.w3.org/2000/xmlns/"

typedef HTMLScriptElementOrSVGScriptElement HTMLOrSVGScriptElement;

class HTMLSlotElement;

class Document : public Node {
    friend class DOMImplementation;
    friend class Window;
    friend class ActiveResourceRequestTracker;
    friend class HTMLMetaElement;
    friend class DOMParser;
    friend class ResourceLoader;
    friend class BrowsingContext;
    friend class FontSelector;
    friend class StyleResolver;
    friend class DeferredScriptDownloadClient;
    friend class DeferredSVGScriptDownloadClient;
    friend class HTMLResourceClient;

protected:
    Document(Window* window, ScriptBindingInstance* scriptBindingInstance,
             ResourceURL* url, String* charSet, bool doesParticipateInRendering,
             bool deferInitialization = false);

public:
    enum CompatibilityMode ENSURE_ENUM_UNSIGNED {
        QuirksMode,
        LimitedQuirksMode,
        NoQuirksMode,
        NoQuirksModeForce
    };
    void setCompatibilityMode(CompatibilityMode m)
    {
        if (m_compatibilityMode == NoQuirksModeForce && m < NoQuirksMode) {
            return;
        }
        m_compatibilityMode = m;
    }

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(Document);

    CompatibilityMode compatibilityMode() const
    {
        if (m_compatibilityMode == NoQuirksModeForce) {
            return NoQuirksMode;
        }
        return m_compatibilityMode;
    }
    bool inQuirksMode() const
    {
        return m_compatibilityMode == QuirksMode;
    }
    bool inLimitedQuirksMode() const
    {
        return m_compatibilityMode == LimitedQuirksMode;
    }
    bool inNoQuirksMode() const
    {
        return m_compatibilityMode == NoQuirksMode ||
               m_compatibilityMode == NoQuirksModeForce;
    }
    bool doesParticipateInRendering()
    {
        return m_doesParticipateInRendering;
    }

    String* compatMode()
    {
        if (inNoQuirksMode() || inLimitedQuirksMode()) {
            return String::createASCIIString("CSS1Compat");
        } else {
            return String::createASCIIString("BackCompat");
        }
    }

    /* 4.2.2. Interface NonElementParentNode */
    Element* getElementById(String* id);
    Element* getElementById(AtomicString id);

    /* 4.5. Interface Document */
    DocumentType* doctype()
    {
        Node* node = getDoctypeChild();
        if (node != nullptr) {
            return node->asDocumentType();
        }
        return nullptr;
    }

    DocumentFragment* createDocumentFragment();
    Element* createElement(String* name);
    Element* createElementNS(Optional<String*> namespaceString,
                             String* qualifiedName);
    Text* createTextNode(String* data);
    CDATASection* createCDATASection(String* data);
    Comment* createComment(String* data);
    ProcessingInstruction* createProcessingInstruction(String* target,
                                                       String* data);
    Node* importNode(Node* node, bool deep = false);
    Node* adoptNode(Node* node);

    // Moved to Node as it is common to Document and Element
    // HTMLCollection* getElementsByTagName(String* qualifiedName);
    // HTMLCollection* getElementsByClassName(String* classNames);
    NodeList* getElementsByName(String* elementName);

    HTMLAllCollection* all();
    HTMLCollection* images();
    HTMLCollection* links();
    HTMLCollection* forms();
    HTMLCollection* scripts();
    HTMLCollection* anchors();

    HTMLMapElement* imageMapElement(String* url);

// TODO : Return empty string on getting and do nothing on setting when body is
// HTMLFrameSetElement
#define REFLECT_ATTR_GETTER_FROM_BODY(NAME, ATTR)                       \
    String* NAME()                                                      \
    {                                                                   \
        auto b = body();                                                \
        if (b != nullptr) {                                             \
            auto nullable = b->getAttribute(staticStrings()->m_##ATTR); \
            if (nullable.hasValue()) {                                  \
                return nullable.getValue();                             \
            }                                                           \
        }                                                               \
        return String::emptyString;                                     \
    }

#define REFLECT_ATTR_SETTER_TO_BODY(NAME, ATTR)                \
    void set##NAME(String* value)                              \
    {                                                          \
        auto b = body();                                       \
        if (b != nullptr) {                                    \
            b->setAttribute(staticStrings()->m_##ATTR, value); \
        }                                                      \
    }

    REFLECT_ATTR_GETTER_FROM_BODY(fgColor, text)
    REFLECT_ATTR_SETTER_TO_BODY(FgColor, text)

    REFLECT_ATTR_GETTER_FROM_BODY(linkColor, link)
    REFLECT_ATTR_SETTER_TO_BODY(LinkColor, link)

    REFLECT_ATTR_GETTER_FROM_BODY(vlinkColor, vlink)
    REFLECT_ATTR_SETTER_TO_BODY(VlinkColor, vlink)

    REFLECT_ATTR_GETTER_FROM_BODY(alinkColor, alink)
    REFLECT_ATTR_SETTER_TO_BODY(AlinkColor, alink)

    REFLECT_ATTR_GETTER_FROM_BODY(bgColor, bgcolor)
    REFLECT_ATTR_SETTER_TO_BODY(BgColor, bgcolor)

#undef REFLECT_ATTR_GETTER_FROM_BODY
#undef REFLECT_ATTR_SETTER_TO_BODY

#ifdef STARFISH_ENABLE_OBSOLETE_SPEC
    uint32_t width();
    uint32_t height();
#endif

    Attr* createAttribute(QualifiedName localName);
    Attr* createAttribute(String* name);
    Attr* createAttributeNS(Optional<String*> ns, String* name);
    QualifiedName createAttributeName(String* name);
    QualifiedName createAttributeNameNS(Optional<String*> ns, String* name);

    Range* createRange();
    Optional<Selection*> getSelection();

    DOMImplementation* implementation();

    NodeIterator* createNodeIterator(Node* root, unsigned whatToShow,
                                     ScriptValue filter);
    TreeWalker* createTreeWalker(Node* root, unsigned whatToShow,
                                 ScriptValue filter);

    /* Other methods */
    virtual NodeType nodeType() const override
    {
        return DOCUMENT_NODE;
    }

    virtual String* nodeName() override;
    virtual String* localName() override;

    Element* documentElement();

    virtual Node* clone() override
    {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }

    Window* window() const
    {
        return m_window;
    }

    BrowsingContext* browsingContext() const;

    ExecutionContext* executionContext() const override
    {
        return m_executionContext;
    }

    ResourceLoader& resourceLoader()
    {
        return *m_resourceLoader;
    }

    StyleResolver& styleResolver()
    {
        return *m_styleResolver;
    }

    PreloadScanner* preloadScanner()
    {
        return m_preloadScanner;
    }

    ScriptBindingInstance* scriptBindingInstance() override;

    HTMLHtmlElement* rootElement();
    HTMLHeadElement* head();
    HTMLElement* body();
    HTMLElement* html();
    void setBody(Optional<HTMLElement*> element);

    // https://html.spec.whatwg.org/multipage/dom.html#document.title
    String* title();
    void setTitle(String* title);
    // https://html.spec.whatwg.org/multipage/dom.html#dom-document-dir
    String* dir();
    void setDir(String* dir);

    /* Page Visibility */
    bool hidden() const;
    String* visibilityState()
    {
        String* str = String::emptyString;
        switch (m_pageVisibilityState) {
        case VisibilityState::VisibilityStateHidden:
            str = String::createASCIIString("hidden");
            break;
        case VisibilityState::VisibilityStatePrerender:
            str = String::createASCIIString("prerender");
            break;
        case VisibilityState::VisibilityStateUnloaded:
            str = String::createASCIIString("unloaded");
            break;
        case VisibilityState::VisibilityStateVisible:
            str = String::createASCIIString("visible");
            break;
        }

        return str;
    }

    void setVisibilityState(VisibilityState visibilityState);

    bool isReadyStateComplete()
    {
        return m_readyState == DocumentReadyStateComplete;
    }

    String* readyState()
    {
        String* str = String::emptyString;
        switch (m_readyState) {
        case DocumentReadyStateLoading:
            str = String::createASCIIString("loading");
            break;
        case DocumentReadyStateInteractive:
            str = String::createASCIIString("interactive");
            break;
        case DocumentReadyStateComplete:
            str = String::createASCIIString("complete");
            break;
        }

        return str;
    }

    void setReadyState(DocumentReadyState state);

    Element* scrollingElement();

    void updateDOMVersion();
    size_t domVersion()
    {
        return m_domVersion;
    }

    bool inParsing()
    {
        return m_inParsing;
    }

    void setInParsing(bool b)
    {
        m_inParsing = b;
    }

    String* domain();
    void setDomain(String* domain);

    Document* parentDocument() const;

    ResourceURL* fallbackBaseURL() const;
    ResourceURL* baseURL() const;
    void setBaseURL(ResourceURL* newURL);
    void updateBaseURL();
    void processBaseElement();

    String* origin();

    WebOrigin* webOrigin();
    void setWebOrigin(WebOrigin* webOrigin);

    Location* location();
    String* referrer();

    ReferrerPolicy referrerPolicy();
    void setReferrerPolicy(ReferrerPolicy policy)
    {
        m_referrerPolicy = policy;
    }

    String* cookie();
    void setCookie(String* cookie);
    bool isCookieAverse() const;

    void init(HistoryManagerAction type, ReferrerURL* referrerURL,
              Optional<String*> srcdocSource = {},
              bool pendingNavigation = false);
    void activatePendingNavigation(Resource* resource);
    void dispose();
    void onIdle();

    Document* open(Document* responsibleDoc, String* type, String* replace);
    WindowProxy* open(String* url, String* name, String* features);
    bool openFunctionExplicitCalled()
    {
        return m_openFunctionExplicitCalled;
    }
    void close();
    void unload();
    void write(Document* responsibleDoc, const GCVector<String*>& str);
    void writeln(Document* responsibleDoc, const GCVector<String*>& str);

    // method for script element
    void resumeDocumentParsing();
    void endDocumentParsing();
    void notifyDomContentLoaded();

    DocumentBuilder* documentBuilder()
    {
        return m_documentBuilder;
    }

    virtual void didNodeInserted(Node* parent, Node* newChild) override;
    virtual void didNodeRemoved(Node* parent, Node* oldChild) override;

    ScriptWrappable* defaultNamedGetter(String* name);
    HTMLCollection* namedAccess(String* name);
    void invalidNamedAccessCacheIfNeeded(String* name, bool isNameAppeared,
                                         bool isNameDisappared);
    void invalidFocusRingCacheIfNeeded();

    const GCAtomicVector<Element*>& focusRing();

    bool isInertNode(Node* node);
    void clearDialogsInShowModalCache();

    Element* elementFromPoint(float x, float y);
    GCVector<Element*> elementsFromPoint(float x, float y);

    StyleSheetList* styleSheets();

    // CSSOM `adoptedStyleSheets` observable array. Binding + data model only:
    // the backing list is stored and validated for element type, but not yet
    // applied to the style cascade. See AdoptedStyleSheets.{h,cpp}.
    ScriptProxyObject adoptedStyleSheetsObservableArray(
        Escargot::ExecutionStateRef* state);
    void setAdoptedStyleSheetsFromObservableArray(
        Escargot::ExecutionStateRef* state, Escargot::ValueRef* value);
    GCVector<CSSStyleSheet*>& adoptedStyleSheetsBackingList()
    {
        return m_adoptedStyleSheets;
    }
    ScriptProxyObject& adoptedStyleSheetsProxySlot()
    {
        return m_adoptedStyleSheetsProxy;
    }

    const GCVector<FontResource*>& loadedWebFontList()
    {
        return m_loadedWebFontList;
    }

    GCVector<WebFont>& webFontList()
    {
        return m_webFontList;
    }

    NativeImageData* brokenImage();
    // Whether imageData is the placeholder a failed load leaves, without
    // loading the placeholder.
    bool isBrokenImage(NativeImageData* imageData)
    {
        return m_didLoadBrokenImage && imageData == m_brokenImage;
    }
    // decode() promises of this document's images that wait on a fetch;
    // HTMLImageElement settles them when the request ends or is replaced.
    GCTightVector<std::pair<HTMLImageElement*, Promise*>>& pendingImageDecodes()
    {
        return m_pendingImageDecodes;
    }
    AnimationExecutor* animationExecutor()
    {
        return m_animationExecutor;
    }

    FontSelector* fontSelector()
    {
        return m_fontSelector;
    }

    FontFaceSet* fonts();
    // Web font loading only notifies a FontFaceSet script has asked for.
    Optional<FontFaceSet*> fontsIfCreated() const
    {
        return m_fonts;
    }

    // Absent if the document never had one.
    Optional<QueryContainers*> queryContainers() const
    {
        return m_queryContainers;
    }
    QueryContainers* ensureQueryContainers();

    bool domContentLoadedFired() const
    {
        return m_domContentLoadedFired;
    }

    String* characterSet();
    // only used in html document builder
    void setCharacterSet(String* s);

    String* contentType()
    {
        return m_contentType;
    }

    // https://dom.spec.whatwg.org/#concept-document-type
    // A document's type is "xml" or "html"; the spec's "XML document" and
    // "HTML document" refer to this type, not to the interface the object
    // implements. The window's document stays an HTMLDocument object even
    // when the navigated response has an XML MIME type
    // (https://html.spec.whatwg.org/multipage/document-lifecycle.html#read-xml),
    // so rules phrased "if this is an HTML document" must check this type
    // rather than isHTMLDocument() / isXMLDocument().
    bool typeIsXML() const
    {
        return m_typeIsXML;
    }
    void setTypeIsXML(bool typeIsXML)
    {
        m_typeIsXML = typeIsXML;
    }

    void setContentType(String* c)
    {
        m_contentType = c;
    }
#ifdef STARFISH_TIZEN
    size_t tizenWidgetTransparentBackground()
    {
        return m_tizenWidgetTransparentBackground;
    }
#endif

    Event* createEvent(String* type);

    /* Document-level focus APIs */
    Element* activeElement();
    bool hasFocus() const;

    /* Fullscreen API (https://fullscreen.spec.whatwg.org/) */
    Element* fullscreenElement()
    {
        return m_fullscreenElement;
    }
    bool fullscreenEnabled()
    {
        return allowedToUseSelfFeature(true);
    }
    // HTML "allowed to use" for a policy-controlled feature whose default
    // allowlist is 'self'; allowfullscreen says whether the iframe attribute
    // of that name enables the feature, as it does for "fullscreen".
    bool allowedToUseSelfFeature(bool allowfullscreen);
    // Enter: make element the fullscreen element. Called by
    // Element::requestFullscreen().
    void enterFullscreen(Element* element);
    void exitFullscreen();

    String* designMode();
    void setDesignMode(String* value);

    bool inDesignMode()
    {
        return m_designMode;
    }

    QualifiedName validateAndExtractQualifiedName(Optional<String*> ns,
                                                  String* qualifiedName);

    Optional<HTMLOrSVGScriptElement> currentScript();

    // if you want to modify current script, use this.
    class CurrentScriptManager {
    public:
        CurrentScriptManager(Document* doc, Element* e)
        {
            STARFISH_ASSERT(e->isHTMLScriptElement() ||
                            e->isSVGScriptElement());
            m_document = doc;
            m_document->appendCurrentScript(e);
        }
        ~CurrentScriptManager()
        {
            m_document->popCurrentScript();
        }

    protected:
        Document* m_document;
    };

    // https://html.spec.whatwg.org/multipage/scripting.html#execute-the-script-element
    // Raises the ignore-destructive-writes counter while a script from an
    // external file or a module script runs, so its document.write() cannot
    // implicitly open (and clear) the document.
    class IgnoreDestructiveWritesScope {
    public:
        explicit IgnoreDestructiveWritesScope(Document* doc)
            : m_document(doc)
        {
            m_document->m_ignoreDestructiveWritesCounter++;
        }
        ~IgnoreDestructiveWritesScope()
        {
            m_document->m_ignoreDestructiveWritesCounter--;
        }

    private:
        Document* m_document;
    };

    struct ScriptModuleData : public gc {
        Optional<ScriptModule> module;
        Optional<ScriptValue> parseError;
        Optional<ResourceURL*> url;
        GCVector<Promise*> promiseForDynamicLoadedModule;
        GCVector<HTMLLinkElement*> preloadingLinks;
        uint32_t inlineLineOffset;
        bool hasLoadingError;
        bool hasFetchError;

        ScriptModuleData(Optional<ScriptModule> module,
                         Optional<ResourceURL*> url)
            : module(module)
            , parseError(nullptr)
            , url(url)
            , inlineLineOffset(0)
            , hasLoadingError(false)
            , hasFetchError(false)
        {
        }
    };
    GCVector<ScriptModuleData*>& moduleScripts()
    {
        return m_moduleScripts;
    }

    void scheduleModuleScripts();
    void enqueueModuleScript(HTMLScriptElement* script, ScriptModuleData* data,
                             bool fromParser);

    struct ImportMapData : public gc {
        String* scope;
        String* specifier;
        Optional<ResourceURL*> url;

        ImportMapData(String* scope, String* specifier,
                      Optional<ResourceURL*> url)
            : scope(scope)
            , specifier(specifier)
            , url(url)
        {
        }
    };

    void addModuleMapping(String* scope, String* specifier,
                          Optional<ResourceURL*> url);

    void addModuleIntegrity(ResourceURL* url, String* metadata);
    String* moduleIntegrity(ResourceURL* url);

    Optional<ResourceURL*> resolveModuleSpecifier(String* specifier,
                                                  String* referrer);

    void attachNodeIterator(NodeIterator* ni);
    void willNodeBeRemoved(Node* parent, Node* oldChild);

    // https://dom.spec.whatwg.org/#live-range
    void attachRange(Range* range);
    bool hasLiveRanges() const
    {
        return !m_liveRanges.empty();
    }
    void detachRange(Range* range);
    void updateRangesForInsertedChild(Node* parent, Node* child);
    void updateRangesForReplacedData(Node* node, unsigned offset,
                                     unsigned count, unsigned dataLength);
    void updateRangesForSplitText(Node* node, unsigned offset, Node* newNode);
    void updateRangesForMergedText(Node* node, Node* mergedNode,
                                   unsigned length);

    bool onLoadFired() const
    {
        return m_onLoadFired;
    }

    // https://html.spec.whatwg.org/multipage/document-lifecycle.html#page-showing
    bool pageShowing() const
    {
        return m_pageShowing;
    }
    void setPageShowing(bool pageShowing)
    {
        m_pageShowing = pageShowing;
    }

    String* contentLanguage()
    {
        return m_contentLanguage;
    }

    void setContentLanguage(String* value);

    void loadBuiltinPolyfill(String* localpath);

    void notifyCountingOutdated();

    void notifyQuoteOutdated();

    MediaQueryListMatcher* mediaQueryListMatcher();
    void evalMediaQueryLists();

    ContentSecurityPolicy* contentSecurityPolicy();

    Event* createSimulatedMouseClickEvent();
    bool isElementInClickProgress(const Element* element) const;
    void markElementInClickProgress(Element* element);
    void unmarkElementInClickProgress(Element* element);

    // TODO : Extract these method to new Class.
    // Gradient cache
    NativeGradient* findInNativeGradientCache(GradientDrawingInfo* key);
    // Adopts `value` into the cache only if it can make room for it (see
    // pruneNativeGradientCacheIfNeeds); otherwise `value` is left untouched
    // so the caller keeps owning it.
    void cacheNativeGradient(GradientDrawingInfo* key,
                             std::unique_ptr<NativeGradient>& value);
    bool pruneNativeGradientCacheIfNeeds(size_t reserve);
    void clearNativeGradientCacheIfNeeds();

    void setReferrer(ResourceURL* m_referrer);

    void setDocumentURI(ResourceURL* newURL);
    ResourceURL* documentURI() const;
    String* urlString();

    uint64_t createdTick();

    void updateCanvasWebFontState()
    {
        m_webFontResolveVersionForCanvas++;
    }
    size_t canvasWebFontState()
    {
        return m_webFontResolveVersionForCanvas;
    }

    void addIntersectionObserver(IntersectionObserver* observer);
    void removeIntersectionObserver(IntersectionObserver* observer);
    bool hasIntersectionObserver(IntersectionObserver* observer) const;

    void addResizeObserver(ResizeObserver* observer);
    void removeResizeObserver(ResizeObserver* observer);
    bool hasResizeObserver(ResizeObserver* observer) const;

    void addMutationObserverTypes(MutationObserverOptionType type);
    bool hasMutationObserversOfType(MutationObserverOptionType type) const;
    bool hasMutationObservers() const;
    void enqueueMutationObserverMicroTask(MutationObserver* observer);
    void signalSlotChange(HTMLSlotElement* slot);
    // Schedules the shared microtask that notifies mutation observers and then
    // fires queued slotchange events. Idempotent (coalesced via a flag).
    void ensureMutationAndSlotMicrotaskQueued();

    void updateObservation();
    void updateIntersectionObservation();
    void updateResizeObservation();

    void finalizeObservation(Node* node);

    bool isFullyActive();
    bool isSecureContext();

    void registerSVGPaintClientElements(const AtomicString& id,
                                        SVGElement* client);
    void notifyNeedsLayoutOrPaintingToSVGPaintClientElements(
        const AtomicString& id, bool alsoNeedsLayout);
    void removeSVGPaintClientElement(SVGElement* client);

    void registerSVGAnimateElementsNeedExecuteAnimation(
        SVGAnimationElement* element)
    {
        m_svgAnimateElementsNeedExecuteAnimation.push_back(element);
        setNeedsStyleRecalc();
    }
#define VIRTUAL
#define OVERRIDE
    // https://html.spec.whatwg.org/multipage/webappapis.html#globaleventhandlers
    DECLARE_EVENT_LISTENER(abort);
    // DECLARE_EVENT_LISTENER(auxclick);
    DECLARE_EVENT_LISTENER(blur);
    // DECLARE_EVENT_LISTENER(cancel);
    DECLARE_EVENT_LISTENER(change);
    DECLARE_EVENT_LISTENER(click);
    // DECLARE_EVENT_LISTENER(close);
    // DECLARE_EVENT_LISTENER(contextmenu);
    // DECLARE_EVENT_LISTENER(cuechange);
    // DECLARE_EVENT_LISTENER(dblclick);
    // DECLARE_EVENT_LISTENER(drag);
    // DECLARE_EVENT_LISTENER(dragend);
    // DECLARE_EVENT_LISTENER(dragenter);
    // DECLARE_EVENT_LISTENER(dragexit);
    // DECLARE_EVENT_LISTENER(dragleave);
    // DECLARE_EVENT_LISTENER(dragover);
    // DECLARE_EVENT_LISTENER(dragstart);
    // DECLARE_EVENT_LISTENER(drop);
    DECLARE_EVENT_LISTENER(error);
    DECLARE_EVENT_LISTENER(focus);
    DECLARE_EVENT_LISTENER(scroll);
    DECLARE_EVENT_LISTENER(input);
    DECLARE_EVENT_LISTENER(invalid);
    DECLARE_EVENT_LISTENER(keydown);
    DECLARE_EVENT_LISTENER(keypress);
    DECLARE_EVENT_LISTENER(keyup);
    DECLARE_EVENT_LISTENER(load);
    // DECLARE_EVENT_LISTENER(loadend);
    DECLARE_EVENT_LISTENER(loadstart);
    DECLARE_EVENT_LISTENER(mousedown);
    DECLARE_EVENT_LISTENER(mouseenter);
    DECLARE_EVENT_LISTENER(mouseleave);
    DECLARE_EVENT_LISTENER(mousemove);
    DECLARE_EVENT_LISTENER(mouseout);
    DECLARE_EVENT_LISTENER(mouseover);
    DECLARE_EVENT_LISTENER(mouseup);
    DECLARE_EVENT_LISTENER(wheel);
    DECLARE_EVENT_LISTENER(progress);
    // DECLARE_EVENT_LISTENER(reset);
    DECLARE_EVENT_LISTENER(resize);
    // DECLARE_EVENT_LISTENER(scroll);
    DECLARE_EVENT_LISTENER(select);
    // DECLARE_EVENT_LISTENER(show);
    DECLARE_EVENT_LISTENER(submit);
    DECLARE_EVENT_LISTENER(toggle);
    DECLARE_EVENT_LISTENER(readystatechange);
#ifdef STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS
    DECLARE_EVENT_LISTENER(touchstart);
    DECLARE_EVENT_LISTENER(touchend);
    DECLARE_EVENT_LISTENER(touchmove);
    DECLARE_EVENT_LISTENER(touchcancel);
#endif
    DECLARE_EVENT_LISTENER(pointerdown);
    DECLARE_EVENT_LISTENER(pointerup);
    DECLARE_EVENT_LISTENER(pointermove);
#ifdef STARFISH_ENABLE_MULTIMEDIA
    void deferMediaElementLoad(HTMLMediaElement* element)
    {
        m_mediaElementsDeferringLoad.push_back(element);
    }
    DECLARE_EVENT_LISTENER(suspend);
    DECLARE_EVENT_LISTENER(emptied);
    DECLARE_EVENT_LISTENER(stalled);
    DECLARE_EVENT_LISTENER(loadedmetadata);
    DECLARE_EVENT_LISTENER(loadeddata);
    DECLARE_EVENT_LISTENER(canplay);
    DECLARE_EVENT_LISTENER(canplaythrough);
    DECLARE_EVENT_LISTENER(playing);
    DECLARE_EVENT_LISTENER(waiting);
    DECLARE_EVENT_LISTENER(seeking);
    DECLARE_EVENT_LISTENER(seeked);
    DECLARE_EVENT_LISTENER(ended);
    DECLARE_EVENT_LISTENER(durationchange);
    DECLARE_EVENT_LISTENER(timeupdate);
    DECLARE_EVENT_LISTENER(play);
    DECLARE_EVENT_LISTENER(pause);
    DECLARE_EVENT_LISTENER(ratechange);
    DECLARE_EVENT_LISTENER(volumechange);
#endif
#undef VIRTUAL
#undef OVERRIDE

    // Must do nothing.
    void clear()
    {
    }
    void captureEvents()
    {
    }
    void releaseEvents()
    {
    }

protected:
    void appendCurrentScript(Element* element)
    {
        m_currentScripts.push_back(element);
    }
    void popCurrentScript()
    {
        if (m_currentScripts.size() > 0) {
            m_currentScripts.pop_back();
        }
    }
    Element* nextBaseElement(Node* node, Node* root);

    static inline void fillGCDescriptor(GC_word* desc)
    {
        Node::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_all));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_window));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_fullscreenElement));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_executionContext));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_baseElementURL));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_srcdocBaseURL));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_baseTarget));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_contentType));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_resourceLoader));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_fontSelector));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_fonts));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_queryContainers));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_preloadScanner));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_webFontList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_loadedWebFontList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_styleResolver));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_documentBuilder));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_styleSheetList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_adoptedStyleSheets));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_adoptedStyleSheetsProxy));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_brokenImage));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_animationExecutor));
        GC_set_bit(desc, GC_WORD_OFFSET(Document,
                                        m_namedAccessActiveHTMLCollectionList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_implementation));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_currentScripts));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_focusRingCache));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_dialogsInShowModal));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_nodeIterators));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_liveRanges));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_contentLanguage));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_mediaQueryListMatcher));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_body));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_selection));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_deferredSVGScriptElements));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_pendingImageDecodes));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_moduleScripts));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_parserModuleScripts));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_dynamicModuleScripts));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_importMap));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_moduleIntegrity));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_resolvedModuleSpecifiers));

        GC_set_bit(desc,
                   GC_WORD_OFFSET(Document, m_elementInClickProgressList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_nativeGradientCache));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(Document, m_nativeGradientCacheLRUList));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_intersectionObservers));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_resizeObservers));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_activeMuationObservers));
        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_signalSlots));
#ifdef STARFISH_ENABLE_MULTIMEDIA
        GC_set_bit(desc,
                   GC_WORD_OFFSET(Document, m_mediaElementsDeferringLoad));
#endif

        GC_set_bit(desc, GC_WORD_OFFSET(Document, m_svgPaintClientElements));

        GC_set_bit(
            desc,
            GC_WORD_OFFSET(Document, m_svgAnimateElementsNeedExecuteAnimation));
    }

    bool m_inParsing : 1;
    bool m_didLoadBrokenImage : 1;
    bool m_typeIsXML : 1;
    bool m_doesParticipateInRendering : 1;
    bool m_designMode : 1;

    CompatibilityMode m_compatibilityMode : 2;
    VisibilityState m_pageVisibilityState : 2;
    DocumentReadyState m_readyState : 2;

    bool m_throwOnDynamicMarkupInsertion : 1;
    bool m_ignoreOpensDuringUnloadCounter : 1;
    bool m_salvageable : 1;
    bool m_openFunctionExplicitCalled : 1;
    bool m_domContentLoadedFired : 1;
    bool m_onLoadFired : 1;
    bool m_pageShowing : 1;
    bool m_isFocusRingCacheValid : 1;
    bool m_isDialogsInShowModalCacheValid : 1;
    bool m_isMutationObserverMicroTaskQueued : 1;
    uint16_t m_ignoreDestructiveWritesCounter{ 0 };

    ExecutionContext* m_executionContext;
    Optional<HTMLAllCollection*> m_all;
    Window* m_window;
    Element* m_fullscreenElement = nullptr;
    ResourceURL* m_baseElementURL;
    Optional<ResourceURL*> m_srcdocBaseURL;
    String* m_baseTarget;
    String* m_contentType;
    ResourceLoader* m_resourceLoader;
    FontSelector* m_fontSelector;
    FontFaceSet* m_fonts;
    Optional<QueryContainers*> m_queryContainers;
    GCVector<WebFont> m_webFontList;
    GCVector<FontResource*> m_loadedWebFontList;
    PreloadScanner* m_preloadScanner;
    StyleResolver* m_styleResolver;
    DocumentBuilder* m_documentBuilder;
    StyleSheetList* m_styleSheetList;
    GCVector<CSSStyleSheet*> m_adoptedStyleSheets;
    ScriptProxyObject m_adoptedStyleSheetsProxy;
    NativeImageData* m_brokenImage;
    AnimationExecutor* m_animationExecutor;
    size_t m_domVersion;
    ActiveHTMLCollectionList m_namedAccessActiveHTMLCollectionList;
    DOMImplementation* m_implementation;
    GCVector<Element*> m_currentScripts;
    GCAtomicVector<Element*>
        m_focusRingCache; // using atomic vector is not accident
    GCVector<Element*> m_dialogsInShowModal;
    GCVector<NodeIterator*> m_nodeIterators;
    GCVector<WeakPointer<Range>> m_liveRanges;
    template <typename F>
    void forEachLiveRange(F f);
    // each element has strong reference by DOM tree already
    size_t m_pendingDocumentParsingIdlerHandle;
    String* m_contentLanguage;
    MediaQueryListMatcher* m_mediaQueryListMatcher;
    Optional<Node*> m_body;
    Optional<Selection*> m_selection;
    GCVector<std::pair<SVGScriptElement*, DeferredSVGScriptDownloadClient*>>
        m_deferredSVGScriptElements;
    GCTightVector<std::pair<HTMLImageElement*, Promise*>> m_pendingImageDecodes;
    GCVector<ScriptModuleData*> m_moduleScripts;
    struct ScriptElementTask {
        HTMLScriptElement* element;
        Optional<ScriptModuleData*> module;
        Optional<DeferredScriptDownloadClient*> classic;
        bool unordered;
    };
    using ScriptElementQueue = GCVector<ScriptElementTask>;
    ScriptElementQueue m_parserModuleScripts;
    ScriptElementQueue m_dynamicModuleScripts;
    void executeScriptElements(ScriptElementQueue& queue, bool ordered);
    static bool isDeferredClassicScriptReady(
        DeferredScriptDownloadClient* client);
    static void executeDeferredClassicScript(
        DeferredScriptDownloadClient* client);
    GCVector<ImportMapData*> m_importMap;
    GCVector<std::pair<ResourceURL*, String*>> m_moduleIntegrity;
    using ResolvedModuleSpecifiers =
        GCUnorderedMap<String*, GCUnorderedSet<String*>*>;
    Optional<ResolvedModuleSpecifiers*> m_resolvedModuleSpecifiers;

    BloomFilter<12> m_nameIdFilter;
    ReferrerPolicy m_referrerPolicy;
#ifdef STARFISH_TIZEN
    size_t m_tizenWidgetTransparentBackground;
#endif
    GCVector<Element*> m_elementInClickProgressList;
    // The cache is the sole owner of the cached NativeGradient instances
    // (each is explicitly deleted on overwrite/eviction/clear below).
    // The value is kept as a raw pointer rather than std::unique_ptr because
    // the underlying robin_map cannot be instantiated with a move-only value
    // type.
    GCUnorderedMap<GradientDrawingInfo*, NativeGradient*,
                   std::hash<GradientDrawingInfo*>,
                   std::equal_to<GradientDrawingInfo*>>* m_nativeGradientCache;
    GCVector<GradientDrawingInfo*> m_nativeGradientCacheLRUList;
    size_t m_nativeGradientCacheTotalSize;
    size_t m_webFontResolveVersionForCanvas;
    GCVector<IntersectionObserver*> m_intersectionObservers;
    GCVector<ResizeObserver*> m_resizeObservers;
    MutationObserverOptionType m_mutationTypes;
    GCVector<MutationObserver*> m_activeMuationObservers;
    // Slots queued for a slotchange event, fired from the mutation-observer
    // microtask checkpoint after observers are notified (WHATWG DOM). Ordered +
    // deduped because the spec's "signal slots" is an ordered set and the
    // slotchange dispatch order is observable (nested slots).
    GCVector<HTMLSlotElement*> m_signalSlots;

#ifdef STARFISH_ENABLE_MULTIMEDIA
    // Media elements whose src was set while parsing: their load waits for
    // DOMContentLoaded, which reaches those outside the document tree through
    // this list.
    GCVector<HTMLMediaElement*> m_mediaElementsDeferringLoad;
#endif

    GCVector<std::pair<AtomicString, GCVector<SVGElement*>>>
        m_svgPaintClientElements;

    GCVector<SVGAnimationElement*> m_svgAnimateElementsNeedExecuteAnimation;
};
} // namespace Starfish

#endif
