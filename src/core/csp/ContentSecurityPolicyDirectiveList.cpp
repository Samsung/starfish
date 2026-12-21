/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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
#include "core/csp/ContentSecurityPolicy.h"
#include "core/csp/ContentSecurityPolicyDirectiveList.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/csp/ContentSecurityPolicySourceListDirective.h"
#include "core/dom/ExecutionContext.h"
#include "platform/loader/ResourceURL.h"

namespace Starfish {
ContentSecurityPolicyDirectiveList::ContentSecurityPolicyDirectiveList(
    ContentSecurityPolicy* contentSecurityPolicy, String* policy,
    ContentSecurityPolicyHeaderType type,
    ContentSecurityPolicyHeaderSource source)
    : m_contentSecurityPolicy(contentSecurityPolicy)
    , m_contextURL(contentSecurityPolicy->executionContext()->documentURI())
    , m_header(nullptr)
{
    m_headerType = type;
    m_headerSource = source;
    size_t end = policy->length();
    if (end == 0)
        return;

    m_header = policy;

    size_t current = 0;
    size_t directiveBegin = 0;

    while (current < end) {
        if (policy->charAt(current) == ';' || policy->charAt(current) == ',') {
            if (directiveBegin < current) {
                addDirective(policy->substring(directiveBegin,
                                               current - directiveBegin));
                directiveBegin = current + 1;
            }
        }
        current++;
    }

    if (directiveBegin < current) {
        addDirective(
            policy->substring(directiveBegin, current - directiveBegin));
    }
}

void* ContentSecurityPolicyDirectiveList::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(ContentSecurityPolicyDirectiveList));
    bool& typeInited =
        GCDescriptorCache<ContentSecurityPolicyDirectiveList>::inited;
    GC_descr& descr =
        GCDescriptorCache<ContentSecurityPolicyDirectiveList>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(ContentSecurityPolicyDirectiveList)] = {
            0
        };
        ContentSecurityPolicyDirectiveList::fillGCDescriptor(desc);
        descr = GC_make_descriptor(
            desc, GC_WORD_LEN(ContentSecurityPolicyDirectiveList));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void ContentSecurityPolicyDirectiveList::addDirective(String* value)
{
    GCVector<StringView> tokens;
    StringUtils::wordTokenizer(value, tokens);
    if (tokens.size() == 0) {
        return;
    }
    auto name = tokens[0].substring();
    if (name->equalsIgnoreCase("base-uri")) {
        setDirective(m_baseURI, name, tokens);
    } else if (name->equalsIgnoreCase("connect-src")) {
        setDirective(m_connectSrc, name, tokens);
    } else if (name->equalsIgnoreCase("child-src")) {
        setDirective(m_childSrc, name, tokens);
    } else if (name->equalsIgnoreCase("default-src")) {
        setDirective(m_defaultSrc, name, tokens);
    } else if (name->equalsIgnoreCase("form-action")) {
        setDirective(m_formAction, name, tokens);
    } else if (name->equalsIgnoreCase("frame-ancestors")) {
        setDirective(m_frameAncestors, name, tokens);
    } else if (name->equalsIgnoreCase("frame-src")) {
        setDirective(m_frameSrc, name, tokens);
    } else if (name->equalsIgnoreCase("img-src")) {
        setDirective(m_imgSrc, name, tokens);
    } else if (name->equalsIgnoreCase("media-src")) {
        setDirective(m_mediaSrc, name, tokens);
    } else if (name->equalsIgnoreCase("script-src")) {
        setDirective(m_scriptSrc, name, tokens);
    } else if (name->equalsIgnoreCase("script-src-attr")) {
        setDirective(m_scriptSrcAttr, name, tokens);
    } else if (name->equalsIgnoreCase("style-src")) {
        setDirective(m_styleSrc, name, tokens);
    }
}

void ContentSecurityPolicyDirectiveList::setDirective(
    Optional<ContentSecurityPolicySourceListDirective*>& directive,
    String* name, const GCVector<StringView>& token)
{
    if (directive) {
        m_contentSecurityPolicy->dispatchViolationEvent(name);
        return;
    }
    directive = new ContentSecurityPolicySourceListDirective(this, name, token);
}

Optional<ContentSecurityPolicySourceListDirective*>
ContentSecurityPolicyDirectiveList::getSourceList(CSPDirectives directive)
{
    switch (directive) {
    case CSPDirectives::BaseURI:
        return m_baseURI;
    case CSPDirectives::ChildSrc:
        return m_childSrc;
    case CSPDirectives::ConnectSrc:
        return m_connectSrc;
    case CSPDirectives::DefaultSrc:
        return m_defaultSrc;
    case CSPDirectives::FormAction:
        return m_formAction;
    case CSPDirectives::FrameAncestors:
        return m_frameAncestors;
    case CSPDirectives::FrameSrc:
        return m_frameSrc;
    case CSPDirectives::ImgSrc:
        return m_imgSrc;
    case CSPDirectives::MediaSrc:
        return m_mediaSrc;
    case CSPDirectives::ScriptSrc:
        return m_scriptSrc;
    case CSPDirectives::ScriptSrcAttr:
        return m_scriptSrcAttr;
    case CSPDirectives::StyleSrc:
        return m_styleSrc;
    default:
        break;
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return nullptr;
}

static bool isAllowedCascadigDefault(CSPDirectives directive)
{
    switch (directive) {
    case CSPDirectives::ChildSrc:
    case CSPDirectives::ConnectSrc:
    case CSPDirectives::ImgSrc:
    case CSPDirectives::MediaSrc:
    case CSPDirectives::ScriptSrc:
    case CSPDirectives::StyleSrc:
        return true;
    default:
        return false;
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return false;
}

bool ContentSecurityPolicyDirectiveList::allowSource(CSPDirectives directive,
                                                     ResourceURL* resUrl,
                                                     bool redirected)
{
    if (resUrl->isAboutURL()) {
        return true;
    }

    auto sourceListDirective = getSourceList(directive);
    if (!sourceListDirective) {
        // CSP 3's frame-src fallback list is frame-src, child-src, default-src.
        // https://www.w3.org/TR/CSP3/#directive-fallback-list
        if (directive == CSPDirectives::FrameSrc) {
            return allowSource(CSPDirectives::ChildSrc, resUrl);
        }
        if (m_defaultSrc && isAllowedCascadigDefault(directive)) {
            return allowSource(CSPDirectives::DefaultSrc, resUrl, redirected);
        }
        return true;
    } else if (isMatchingStar(sourceListDirective.value(), resUrl) ||
               isMatchingSelf(sourceListDirective.value(), resUrl) ||
               sourceListDirective->allowScheme(resUrl) ||
               sourceListDirective->allowHost(resUrl, redirected)) {
        return true;
    }
    return false;
}

bool ContentSecurityPolicyDirectiveList::isMatchingStar(
    ContentSecurityPolicySourceListDirective* directive, ResourceURL* resUrl)
{
    // 4.2.2.2 https://www.w3.org/TR/CSP2/#match-source-expression
    // If the source expression a consists of a single (*) character and url’s
    // scheme is not one of blob, data, filesystem, then return does match.
    if (resUrl->isDataURL() || resUrl->isBlobURL() || resUrl->isFileURL()) {
        return false;
    }

    STARFISH_ASSERT(directive);
    return directive->allowStar();
}

// 'self' also matches the secure and WebSocket forms of its own scheme;
// https://w3c.github.io/webappsec-csp/#match-url-to-source-expression
static bool isSelfSchemeMatch(String* selfScheme, String* scheme)
{
    if (selfScheme->equalsIgnoreCase(scheme)) {
        return true;
    }
    if (selfScheme->equalsIgnoreCase("http:")) {
        return scheme->equalsIgnoreCase("https:") ||
               scheme->equalsIgnoreCase("ws:") ||
               scheme->equalsIgnoreCase("wss:");
    }
    return selfScheme->equalsIgnoreCase("https:") &&
           scheme->equalsIgnoreCase("wss:");
}

bool ContentSecurityPolicyDirectiveList::isMatchingSelf(
    ContentSecurityPolicySourceListDirective* directive, ResourceURL* resUrl)
{
    STARFISH_ASSERT(directive);
    if (directive->allowSelf()) {
        if (m_contextURL->origin()->equalsIgnoreCase(resUrl->origin())) {
            return true;
        } else if (isSelfSchemeMatch(m_contextURL->protocol(),
                                     resUrl->protocol()) &&
                   m_contextURL->host()->equalsIgnoreCase(resUrl->host())) {
            return ContentSecurityPolicySourceListDirective::matchePort(
                m_contextURL->port(), m_contextURL->protocol(), resUrl);
        }
    }
    return false;
}

bool ContentSecurityPolicyDirectiveList::allowNonceOrSource(
    CSPDirectives directive, String* nonce, ResourceURL* resUrl)
{
    auto sourceListDirective = getSourceList(directive);
    if (!sourceListDirective) {
        if (m_defaultSrc) {
            return allowNonceOrSource(CSPDirectives::DefaultSrc, nonce, resUrl);
        }
        return true;
    } else if (sourceListDirective->allowNonce(nonce) ||
               allowSource(directive, resUrl)) {
        return true;
    }
    return false;
}

bool ContentSecurityPolicyDirectiveList::allowInline(CSPDirectives directive,
                                                     String* scriptContent,
                                                     String* nonce)
{
    const bool scriptAttribute = directive == CSPDirectives::ScriptSrcAttr;
    auto sourceList = getSourceList(directive);
    if (!sourceList && scriptAttribute) {
        sourceList = m_scriptSrc;
    }
    if (!sourceList) {
        sourceList = m_defaultSrc;
    }
    if (!sourceList ||
        (!sourceList->hasNonceOrHash() && sourceList->allowInline())) {
        return true;
    }
    // CSP permits attribute hashes only when the policy opts in.
    // https://w3c.github.io/webappsec-csp/#match-element-to-source-list
    if (scriptAttribute) {
        return sourceList->allowHashedAttribute(scriptContent);
    }
    return sourceList->allowNonce(nonce) ||
           sourceList->allowContent(scriptContent);
}

bool ContentSecurityPolicyDirectiveList::allowEval(CSPDirectives directive)
{
    auto sourceListDirective = getSourceList(directive);
    if (!sourceListDirective) {
        if (m_defaultSrc) {
            return allowEval(CSPDirectives::DefaultSrc);
        }
        return true;
    } else if (sourceListDirective->allowEval()) {
        return true;
    }
    return false;
}

bool ContentSecurityPolicyDirectiveList::allowAncestors(
    const GCVector<ResourceURL*>& ancestorURLs)
{
    // frame-ancestors is not a fetch directive: no default-src fallback.
    if (!m_frameAncestors) {
        return true;
    }
    for (size_t i = 0; i < ancestorURLs.size(); i++) {
        ResourceURL* url = ancestorURLs[i];
        if (!isMatchingStar(m_frameAncestors.value(), url) &&
            !isMatchingSelf(m_frameAncestors.value(), url) &&
            !m_frameAncestors->allowScheme(url) &&
            !m_frameAncestors->allowHost(url)) {
            return false;
        }
    }
    return true;
}
} // namespace Starfish
