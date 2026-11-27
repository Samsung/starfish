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

#include "core/dom/HTMLMetaElement.h"

#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/csp/ContentSecurityPolicy.h"

namespace Starfish {

// The legacy keywords map to policies first.
// https://html.spec.whatwg.org/multipage/semantics.html#meta-referrer
static ReferrerPolicy metaReferrerPolicy(String* content)
{
    if (content->equalsIgnoreCase("never")) {
        return ReferrerPolicy::NoReferrer;
    } else if (content->equalsIgnoreCase("default")) {
        return ReferrerPolicy::StrictOriginWhenCrossOrigin;
    } else if (content->equalsIgnoreCase("always")) {
        return ReferrerPolicy::UnsafeUrl;
    } else if (content->equalsIgnoreCase("origin-when-crossorigin")) {
        return ReferrerPolicy::OriginWhenCrossOrigin;
    }
    return ReferrerURL::policyFromString(content);
}

void* HTMLMetaElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLMetaElement));
    bool& typeInited = GCDescriptorCache<HTMLMetaElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLMetaElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLMetaElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMetaElement, m_name));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMetaElement, m_content));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMetaElement, m_httpEquiv));
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLMetaElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void HTMLMetaElement::didAttributeChanged(QualifiedName name,
                                          Optional<String*> old, String* value,
                                          bool attributeCreated,
                                          bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    if (name == starfish()->staticStrings()->m_name) {
        m_name = value;
        checkPlatformFlags();
    } else if (name == starfish()->staticStrings()->m_content) {
        m_content = value;
        checkPlatformFlags();
    } else if (name == starfish()->staticStrings()->m_httpEquiv) {
        m_httpEquiv = value;
    }

    if (!m_httpEquiv->isEmpty() && !m_content->isEmpty()) {
        if (m_httpEquiv->equalsIgnoreCase("content-language")) {
            document()->setContentLanguage(m_content);
        }
    }

    if (name == starfish()->staticStrings()->m_name ||
        name == starfish()->staticStrings()->m_content) {
        updateReferrerPolicy();
    }
}

// https://html.spec.whatwg.org/multipage/semantics.html#meta-referrer
void HTMLMetaElement::updateReferrerPolicy()
{
    // Steps 1-3: only a meta in the document tree named "referrer" with a
    // non-empty content counts.
    if (!m_name->equalsIgnoreCase("referrer") || m_content->isEmpty() ||
        !getRootNode()->isDocument()) {
        return;
    }
    // Step 6: a value that is not a referrer policy leaves the policy as is.
    ReferrerPolicy policy = metaReferrerPolicy(m_content);
    if (policy != ReferrerPolicy::Empty) {
        document()->setReferrerPolicy(policy);
    }
}

void HTMLMetaElement::didNodeInsertedToDocumentTree()
{
    checkPlatformFlags();
    updateReferrerPolicy();

    if (m_httpEquiv->equalsIgnoreCase("Content-Security-Policy") &&
        !m_content->isEmpty()) {
        Node* parent = parentNode();
        if (parent && parent->isHTMLHeadElement()) {
            document()->contentSecurityPolicy()->didReceiveHeader(
                m_content, ContentSecurityPolicyHeaderType::Enforce,
                ContentSecurityPolicyHeaderSource::Meta);
        }
    }
}

void HTMLMetaElement::didNodeRemovedFromDocumentTree()
{
    checkPlatformFlags();
}

void HTMLMetaElement::checkPlatformFlags()
{
    if (isInDocumentScopeAndDocumentParticipateInRendering()) {
#ifdef STARFISH_ENABLE_TEST
        if (m_name->equalsIgnoreCase("pixel-test")) {
            setenv("PIXEL_TEST", "1", 1);
            document()->setStyle(
                document()->styleResolver().resolveDocumentStyle(document()));
            window()->browsingContext()->setWholeDocumentNeedsStyleRecalc();
        }
#endif
#ifdef STARFISH_TIZEN
        if ((m_name->equalsIgnoreCase("tizen-transparent-background") ||
             m_name->equalsIgnoreCase("tizen-widget-transparent-background")) &&
            m_content->equalsIgnoreCase("yes")) {
            if (!m_tizenWidgetTransparentBackground) {
                document()->m_tizenWidgetTransparentBackground++;
                document()->setNeedsPainting();
            }
            m_tizenWidgetTransparentBackground = true;
        } else {
            if (m_tizenWidgetTransparentBackground) {
                document()->m_tizenWidgetTransparentBackground--;
                document()->setNeedsPainting();
            }
            m_tizenWidgetTransparentBackground = false;
        }
#endif

    } else {
    }
}

void HTMLMetaElement::setDomName(String* name)
{
    m_name = name;
    checkPlatformFlags();
    updateReferrerPolicy();
}

String* HTMLMetaElement::domName()
{
    return m_name;
}

void HTMLMetaElement::setHttpEquiv(String* httpEquiv)
{
    m_httpEquiv = httpEquiv;
    if (!m_httpEquiv->isEmpty() && !m_content->isEmpty()) {
        if (m_httpEquiv->equalsIgnoreCase("content-language")) {
            document()->setContentLanguage(m_content);
        }
    }
}

String* HTMLMetaElement::httpEquiv()
{
    return m_httpEquiv;
}

void HTMLMetaElement::setContent(String* content)
{
    m_content = content;
    checkPlatformFlags();
    if (!m_httpEquiv->isEmpty() && !m_content->isEmpty()) {
        if (m_httpEquiv->equalsIgnoreCase("content-language")) {
            document()->setContentLanguage(m_content);
        }
    }
    updateReferrerPolicy();
}

String* HTMLMetaElement::content()
{
    return m_content;
}
} // namespace Starfish
