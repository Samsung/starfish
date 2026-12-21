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

#include <EscargotPublic.h>
using namespace Escargot;

#include "StarfishConfig.h"
#include "Starfish.h"
#include "PlatformIntegrationData.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/ExecutionContext.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/csp/ContentSecurityPolicyDirectiveList.h"
#include "core/csp/ContentSecurityPolicySourceListDirective.h"
#include "core/csp/SecurityPolicyViolationEvent.h"
#include "core/util/Cryptographic.h"
#include "core/page/WebBase.h"

namespace Starfish {

bool ContentSecurityPolicy::s_bypass = false;

ContentSecurityPolicy::ContentSecurityPolicy(ExecutionContext* executionContext)
    : m_executionContext(executionContext)
{
    executionContext->scriptBindingInstance()
        ->scriptContext()
        ->setSecurityPolicyCheckCallback(
            ContentSecurityPolicy::checkUnsafeEvalCallback);
}

void ContentSecurityPolicy::copyFrom(ContentSecurityPolicy* source)
{
    for (auto& policy : source->m_policies) {
        // A policy parsed from a blank header holds no directives and leaves
        // its header null; there is nothing to inherit, and re-parsing a null
        // header would crash. Skip it.
        if (policy->header() == nullptr) {
            continue;
        }
        didReceiveHeader(const_cast<String*>(policy->header()),
                         policy->headerType(),
                         ContentSecurityPolicyHeaderSource::Inherited);
    }
}

void ContentSecurityPolicy::didReceiveHeader(
    String* header, ContentSecurityPolicyHeaderType type,
    ContentSecurityPolicyHeaderSource source)
{
    if (executionContext()->webBase()->getWebSecurityMode() ==
        LWE::WebSecurityMode::Disable) {
        return;
    }

    ContentSecurityPolicyDirectiveList* policy =
        new ContentSecurityPolicyDirectiveList(this, header, type, source);

    m_policies.push_back(policy);
}

static String* getDirectiveName(CSPDirectives directive)
{
    switch (directive) {
    case CSPDirectives::BaseURI:
        return String::createASCIIString("base-uri");
    case CSPDirectives::ConnectSrc:
        return String::createASCIIString("connect-src");
    case CSPDirectives::DefaultSrc:
        return String::createASCIIString("default-src");
    case CSPDirectives::FormAction:
        return String::createASCIIString("form-action");
    case CSPDirectives::FrameAncestors:
        return String::createASCIIString("frame-ancestors");
    case CSPDirectives::ChildSrc:
        return String::createASCIIString("child-src");
    case CSPDirectives::FrameSrc:
        return String::createASCIIString("frame-src");
    case CSPDirectives::ImgSrc:
        return String::createASCIIString("img-src");
    case CSPDirectives::MediaSrc:
        return String::createASCIIString("media-src");
    case CSPDirectives::ScriptSrc:
        return String::createASCIIString("script-src");
    case CSPDirectives::ScriptSrcAttr:
        return String::createASCIIString("script-src-attr");
    case CSPDirectives::StyleSrc:
        return String::createASCIIString("style-src");
    default:
        break;
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    return String::emptyString;
}

bool ContentSecurityPolicy::allowInlineEventHandler(String* source)
{
    return allowInline(CSPDirectives::ScriptSrcAttr, source);
}

// https://w3c.github.io/webappsec-csp/#strip-url-for-use-in-reports
static String* blockedURIForReport(ResourceURL* url)
{
    if (!url->isHTTPFamilyURL() && !url->isWSURL() && !url->isWSSURL()) {
        String* protocol = url->protocol();
        return protocol->substring(0, protocol->length() - 1);
    }
    // serialize() leaves out the username and password.
    return url->serialize(true);
}

bool ContentSecurityPolicy::allowSource(
    CSPDirectives directive, ResourceURL* url, ResourceURL* reportedURL,
    bool redirected, SecurityPolicyViolationEventDelegator eventDelegator)
{
    if (s_bypass) {
        return true;
    }
    bool isAllowed = true;
    for (auto policy : m_policies) {
        if (!policy->allowSource(directive, url, redirected)) {
            dispatchViolationEvent(getDirectiveName(directive),
                                   blockedURIForReport(reportedURL),
                                   eventDelegator);
            STARFISH_LOG_WARN(
                "Refused to use '%s' as a source of '%s' because it violates "
                "the Content Security Policy",
                CSTR(url->urlString()), CSTR(getDirectiveName(directive)));
            isAllowed = false;
        }
    }
    return isAllowed;
}

bool ContentSecurityPolicy::allowSource(
    CSPDirectives directive, ResourceURL* resUrl,
    SecurityPolicyViolationEventDelegator eventDelegator)
{
    return allowSource(directive, resUrl, resUrl, false, eventDelegator);
}

// A redirect target is matched without source-expression paths, and the
// violation names the URL that was requested, so neither reveals the path
// the redirect led to.
// https://w3c.github.io/webappsec-csp/#match-url-to-source-expression
// https://w3c.github.io/webappsec-csp/#create-violation-for-request
bool ContentSecurityPolicy::allowRedirectedSource(CSPDirectives directive,
                                                  ResourceURL* requestURL,
                                                  ResourceURL* url)
{
    return allowSource(directive, url, requestURL, true, nullptr);
}

bool ContentSecurityPolicy::allowInline(CSPDirectives directive,
                                        String* scriptContent, String* nonce)
{
    if (s_bypass) {
        return true;
    }
    bool isAllowed = true;
    for (auto policy : m_policies) {
        if (!policy->allowInline(directive, scriptContent, nonce)) {
            dispatchViolationEvent(getDirectiveName(directive),
                                   String::createASCIIString("inline"));
            STARFISH_LOG_WARN(
                "Refused to execute contents as an inline-source of '%s' "
                "because it violates the Content Security Policy",
                CSTR(getDirectiveName(directive)));
            isAllowed = false;
        }
    }
    return isAllowed;
}

bool ContentSecurityPolicy::allowNonceOrSource(CSPDirectives directive,
                                               String* nonce,
                                               ResourceURL* resUrl)
{
    if (s_bypass) {
        return true;
    }
    bool isAllowed = true;
    for (auto policy : m_policies) {
        if (!policy->allowNonceOrSource(directive, nonce, resUrl)) {
            dispatchViolationEvent(getDirectiveName(directive));
            STARFISH_LOG_WARN(
                "Refused to use '%s' as a source of '%s' because it violates "
                "the Content Security Policy",
                CSTR(resUrl->urlString()), CSTR(getDirectiveName(directive)));
            isAllowed = false;
        }
    }
    return isAllowed;
}

bool ContentSecurityPolicy::allowEval(CSPDirectives directive)
{
    if (s_bypass) {
        return true;
    }
    bool isAllowed = true;
    for (auto policy : m_policies) {
        if (!policy->allowEval(directive)) {
            dispatchViolationEvent(getDirectiveName(directive));
            STARFISH_LOG_WARN(
                "Refused to execute a string as JavaScript' "
                "because it violates the Content Security Policy");
            isAllowed = false;
        }
    }
    return isAllowed;
}

bool ContentSecurityPolicy::hasFrameAncestorsDirective()
{
    for (auto policy : m_policies) {
        if (!policy->isFrameAncestorsEnforceable()) {
            continue;
        }
        if (policy->hasFrameAncestors()) {
            return true;
        }
    }
    return false;
}

bool ContentSecurityPolicy::allowAncestors(
    const GCVector<ResourceURL*>& ancestorURLs)
{
    if (s_bypass) {
        return true;
    }
    for (auto policy : m_policies) {
        if (!policy->isFrameAncestorsEnforceable()) {
            continue;
        }
        if (!policy->allowAncestors(ancestorURLs)) {
            return false;
        }
    }
    return true;
}

void ContentSecurityPolicy::dispatchViolationEvent(
    String* name, String* blockedURI,
    SecurityPolicyViolationEventDelegator eventDelegator)
{
    String* eventType = executionContext()
                            ->starfish()
                            ->staticStrings()
                            ->m_securitypolicyviolation.localName();
    auto event =
        new SecurityPolicyViolationEvent(executionContext(), eventType);
    event->setViolatedDirective(name);
    event->setBlockedURI(blockedURI);

    if (eventDelegator) {
        eventDelegator(event, executionContext());
    } else {
        executionContext()->dispatchEventIdleTimeByUA(event);
    }
}

ScriptOptionalValue ContentSecurityPolicy::checkUnsafeEvalCallback(
    ScriptExecutionState state, bool isEval)
{
    ExecutionContext* executionContext =
        fetchExecutionContext(state->context());
    ContentSecurityPolicy* csp = executionContext->contentSecurityPolicy();
    if (!csp->allowEval(CSPDirectives::ScriptSrc)) {
        if (isEval) {
            return StringRef::createFromASCII("Exception EvalError");
        }
        return StringRef::createFromASCII("Exception function EvalError");
    }

    return ScriptOptionalValue();
}
} // namespace Starfish
