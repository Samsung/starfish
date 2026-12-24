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
#include "browser/history/HistoryManager.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/Event.h"
#include "core/util/TextConverter.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "binding/ScriptBindingSecurity.h"

namespace Starfish {

void* HTMLIFrameElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLIFrameElement));
    bool& typeInited = GCDescriptorCache<HTMLIFrameElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLIFrameElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLIFrameElement)] = { 0 };
        HTMLIFrameElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLIFrameElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

HTMLIFrameElement::HTMLIFrameElement(Document* document,
                                     const QualifiedName& qname)
    : HTMLElement(document, qname)
    , m_browsingContext(nullptr)
    , m_contentWindowProxy(nullptr)
    , m_historyManager(nullptr)
    , m_isContentDocumentDisabled(false)
{
    m_tabIndexWasSetExplicitly = true;
}

void HTMLIFrameElement::setSrc(String* src)
{
    setAttribute(starfish()->staticStrings()->m_src, scalarValueString(src));
}

String* HTMLIFrameElement::src()
{
    auto value = getAttribute(starfish()->staticStrings()->m_src);
    if (!value) {
        return String::emptyString;
    }
    String* source = scalarValueString(value.value());
    ResourceURL url(source, document()->baseURL()->urlString(),
                    document()->characterSet());
    return url.isValid() ? url.href() : source;
}

void HTMLIFrameElement::setSrcdoc(String* srcDoc)
{
    setAttribute(starfish()->staticStrings()->m_srcdoc, srcDoc);
}

String* HTMLIFrameElement::srcdoc()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_srcdoc);
}

uint32_t HTMLIFrameElement::frameWidth()
{
    String* v = width();
    if (v->length()) {
        return String::parseInt(v);
    }
    return STARFISH_DEFAULT_IFRAME_WIDTH;
}

uint32_t HTMLIFrameElement::frameHeight()
{
    String* v = height();
    if (v->length()) {
        return String::parseInt(v);
    }
    return STARFISH_DEFAULT_IFRAME_HEIGHT;
}

String* HTMLIFrameElement::width()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_width);
}

void HTMLIFrameElement::setWidth(String* width)
{
    setAttribute(starfish()->staticStrings()->m_width, width);
}

String* HTMLIFrameElement::height()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_height);
}

void HTMLIFrameElement::setHeight(String* height)
{
    setAttribute(starfish()->staticStrings()->m_height, height);
}

String* HTMLIFrameElement::scrolling()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_scrolling);
}

void HTMLIFrameElement::setScrolling(String* scrolling)
{
    setAttribute(starfish()->staticStrings()->m_scrolling, scrolling);
}

void HTMLIFrameElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old,
                                            String* value,
                                            bool attributeCreated,
                                            bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    auto* strings = starfish()->staticStrings();
    if (name == strings->m_srcdoc ||
        (name == strings->m_src &&
         hasAttribute(strings->m_srcdoc) == SIZE_MAX)) {
        if (isConnected() && !inHTMLConstructionSite() &&
            document()->doesParticipateInRendering()) {
            if (name == strings->m_srcdoc && !attributeRemoved) {
                loadSrcDoc();
            } else {
                loadSrc();
            }
        }
    } else if (name == starfish()->staticStrings()->m_width ||
               name == starfish()->staticStrings()->m_height) {
        if (frame()) {
            setNeedsLayout();
        }
    } else if (name == starfish()->staticStrings()->m_tabindex) {
        m_tabIndexWasSetExplicitly = true;
    } else if (name == starfish()->staticStrings()->m_frameborder) {
        setNeedsStyleRecalc(StyleChangeReason::JustNeedsRecalcSelf);
    } else if (name == starfish()->staticStrings()->m_name) {
        if (m_browsingContext) {
            m_browsingContext->setName(value);
        }
    } else if (name == starfish()->staticStrings()->m_marginwidth) {
        // https://html.spec.whatwg.org/multipage/rendering.html#the-page
        if (m_browsingContext && m_browsingContext->document()->body()) {
            m_browsingContext->document()->body()->setNeedsStyleRecalc(
                StyleChangeReason::JustNeedsRecalcSelf);
        }
    } else if (name == starfish()->staticStrings()->m_marginheight) {
        // https://html.spec.whatwg.org/multipage/rendering.html#the-page
        if (m_browsingContext && m_browsingContext->document()->body()) {
            m_browsingContext->document()->body()->setNeedsStyleRecalc(
                StyleChangeReason::JustNeedsRecalcSelf);
        }
    }
}

void HTMLIFrameElement::didNodeInsertedToDocumentTree()
{
    HTMLElement::didNodeInsertedToDocumentTree();
    if (document()->doesParticipateInRendering()) {
        if (hasAttribute(starfish()->staticStrings()->m_srcdoc) == SIZE_MAX) {
            loadSrc();
        } else {
            loadSrcDoc();
        }
    } else {
        unloadSrc();
    }
}

void HTMLIFrameElement::didNodeRemovedFromDocumentTree()
{
    HTMLElement::didNodeRemovedFromDocumentTree();
    unloadSrc();
    // The browsing context is discarded with the element's removal, so
    // contentWindow is null from here on (a re-inserted iframe gets a new
    // browsing context and a new WindowProxy). Keeping the proxy would keep
    // the old Window and its document reachable through this element.
    m_contentWindowProxy = nullptr;
    if (m_historyManager) {
        m_historyManager->clear();
    }
}

void HTMLIFrameElement::loadSrc()
{
    // HTML processes an empty src as about:blank, even though the reflected
    // URL resolves an explicitly empty attribute against the document base.
    // https://html.spec.whatwg.org/multipage/iframe-embed-object.html#the-iframe-element
    String* s = getAttributeOrEmpty(starfish()->staticStrings()->m_src);
    // A frame that has loaded gets a new entry in its own history, unless it
    // navigates to its current URL. Accounting for new steps in the parent's
    // joint session history is separate.
    // https://html.spec.whatwg.org/multipage/iframe-embed-object.html#navigate-an-iframe-or-frame
    auto historyAction = [this](ResourceURL* url) {
        if (!m_browsingContext) {
            return HistoryManagerAction::Replace;
        }
        auto* current = m_browsingContext->document();
        return current->isReadyStateComplete() &&
                       !current->documentURI()->urlString()->equals(
                           url->urlString())
                   ? HistoryManagerAction::Add
                   : HistoryManagerAction::Replace;
    };
    GET_EFFECTIVE_REFERRERPOLICY();
    if (s->length()) {
        ResourceURL* url = new ResourceURL(scalarValueString(s),
                                           document()->baseURL()->urlString(),
                                           document()->characterSet());
        navigate(url, historyAction(url),
                 new ReferrerURL(document()->documentURI(), policy));
        // Only the container's document can set src, so it initiated this
        // javascript: navigation and the script runs with its origin.
        // https://html.spec.whatwg.org/multipage/browsing-the-web.html#evaluate-a-javascript:-url
        if (url->isJavascriptURL() && m_browsingContext) {
            m_browsingContext->document()->setWebOrigin(
                document()->webOrigin());
        }
    } else {
        auto* url = new ResourceURL(String::createASCIIString("about:blank"));
        navigate(url, historyAction(url),
                 new ReferrerURL(document()->documentURI(), policy));
    }
}

void HTMLIFrameElement::unloadSrc()
{
    if (m_browsingContext) {
        if (document()->doesParticipateInRendering() &&
            m_browsingContext->document()->doesParticipateInRendering()) {
            // we need to rebuild StackingContext tree for removing rendered
            // result
            webView()->setNeedsEstablishesStackingContext();
        }
        m_browsingContext->dispose();
        m_browsingContext = nullptr;
    }
}

void HTMLIFrameElement::loadSrcDoc()
{
    navigate(new ResourceURL(String::createASCIIString("about:srcdoc")),
             HistoryManagerAction::Replace,
             new ReferrerURL(document()->documentURI(), ReferrerPolicy::Empty),
             CustomHTMLIFrameElementType::NotCustomHTMLIFrameElement, srcdoc());
}

int HTMLIFrameElement::tabIndex()
{
    Optional<String*> result =
        getAttribute(starfish()->staticStrings()->m_tabindex);
    if (result.hasValue()) {
        return String::parseInt(result.getValue());
    }
    return 0;
}

Document* HTMLIFrameElement::contentDocument()
{
    if (m_browsingContext && !m_isContentDocumentDisabled) {
        return m_browsingContext->document();
    }
    return nullptr;
}

// https://html.spec.whatwg.org/multipage/iframe-embed-object.html#dom-iframe-contentdocument
Document* HTMLIFrameElement::contentDocumentForBindings()
{
    Document* doc = contentDocument();
    if (doc && !ScriptBindingSecurity::canAccess(document(), doc)) {
        return nullptr;
    }
    return doc;
}

WindowProxy* HTMLIFrameElement::contentWindow()
{
    if (m_browsingContext) {
        return m_contentWindowProxy;
    }
    return nullptr;
}

String* HTMLIFrameElement::referrerPolicy()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_referrerpolicy);
}

void HTMLIFrameElement::setReferrerPolicy(String* policy)
{
    if (ReferrerURL::isValidPolicy(policy)) {
        setAttribute(starfish()->staticStrings()->m_referrerpolicy, policy);
    }
}

void HTMLIFrameElement::navigate(ResourceURL* url, HistoryManagerAction type,
                                 ReferrerURL* referrerURL,
                                 CustomHTMLIFrameElementType elementType,
                                 Optional<String*> srcdocSource)
{
    // Check the initiator before creating a document with the target's
    // origin; otherwise a file: target would authorize its own load.
    if (url->isFileURL() &&
        !document()->executionContext()->allowLocalFileAccess(url)) {
        url = ResourceURL::aboutBlankURL();
    }
    // An SVG document used as an image runs no script and loads nothing
    // external (SVG Integration, secure animated and static modes), so an
    // iframe in it gets no browsing context; only a nested SVG image renders
    // through one of its own.
    if (elementType != CustomHTMLIFrameElementType::SVG &&
        document()->browsingContext()->isInSVGImage()) {
        return;
    }
    if (ResourceURL::isValidURL(url->urlString())) {
        String* name = nameAttr();
        if (m_browsingContext) {
            name = m_browsingContext->name();
        }
        unloadSrc();
        unmarkContentDocumentDisabled();

        CSPDirectives directiveType;
        bool allowScripting =
            elementType ==
            CustomHTMLIFrameElementType::NotCustomHTMLIFrameElement;
        if (elementType == CustomHTMLIFrameElementType::SVG) {
            directiveType = CSPDirectives::ImgSrc;
        } else {
            directiveType = CSPDirectives::FrameSrc;
        }

        if (!document()->contentSecurityPolicy()->allowSource(directiveType,
                                                              url)) {
            /*
            NOTE: IFrames blocked by CSP should generate a 'load', not 'error'
            event, regardless of blocked state. This means they appear to be
            normal cross-origin loads, thereby not leaking URL information
            directly to JS. We solve that through replacing the requested url
            with blankurl.
            */
            url = ResourceURL::aboutBlankURL();
            srcdocSource = nullptr;
        }

        if (!m_historyManager) {
            m_historyManager = HistoryManager::create(this);
        }

        if (m_browsingContext) {
            m_browsingContext->dispose();
        }

        m_browsingContext = BrowsingContext::create(this, allowScripting);
        m_browsingContext->m_isSVGImage =
            elementType == CustomHTMLIFrameElementType::SVG;
        m_browsingContext->setName(name);
        m_browsingContext->open(url, type, referrerURL, srcdocSource);

        if (!m_contentWindowProxy) {
            m_contentWindowProxy = m_browsingContext->window()->window();
        }
    }
}

void HTMLIFrameElement::childBrowsingContextLoaded()
{
    String* eventType = starfish()->staticStrings()->m_load.localName();
    Event* e =
        new Event(executionContext(), eventType, EventInit(false, false));
    dispatchEventByUA(this, e, true);
}

void HTMLIFrameElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    HTMLElement::styleForPresentationAttribute(cssValues, matchedRules,
                                               cssCustomValues);
    size_t idx = hasAttribute(starfish()->staticStrings()->m_frameborder);
    if (idx != SIZE_MAX) {
        String* val = getAssuredAttribute(idx);
        if (val->equals("0") || val->equalsIgnoreCase("none")) {
            CSSStyleValuePair pair;
            pair.setLengthValue(CSSLength(0));
            pair.setKeyKind(CSSStyleValuePair::BorderTopWidth);
            cssValues.push_back(pair);

            pair.setKeyKind(CSSStyleValuePair::BorderRightWidth);
            cssValues.push_back(pair);

            pair.setKeyKind(CSSStyleValuePair::BorderBottomWidth);
            cssValues.push_back(pair);

            pair.setKeyKind(CSSStyleValuePair::BorderLeftWidth);
            cssValues.push_back(pair);
        }
    }
}

String* HTMLIFrameElement::nameAttr()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_name);
}

void HTMLIFrameElement::setNameAttr(String* name)
{
    setAttribute(starfish()->staticStrings()->m_name, name);
}
} // namespace Starfish
