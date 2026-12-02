/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_WORKER)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "platform/loader/ResourceURL.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/WebOrigin.h"
#include "core/page/WebBase.h"
#include "PlatformIntegrationData.h"

#include "core/modules/worker/AbstractWorker.h"

namespace Starfish {

AbstractWorker::AbstractWorker(ExecutionContext* executionContext,
                               String* scriptURL)
    : m_executionContext(executionContext)
    , m_scriptURL(resolveURL(scriptURL))
{
}

AbstractWorker::AbstractWorker(ExecutionContext* executionContext,
                               String* scriptURL, const WorkerOptions& options)
    : m_executionContext(executionContext)
    , m_scriptURL(resolveURL(scriptURL))
    , m_options(options)
{
}

ResourceURL* AbstractWorker::resolveURL(String* scriptURL)
{
    // baseURI(), as elsewhere: a data: document has no base to resolve
    // against.
    String* baseURL = m_executionContext->baseURL()->baseURI();
    ResourceURL* url = new ResourceURL(scriptURL, baseURL);
    if (!url->isValid()) {
        throw new DOMException(m_executionContext,
                               DOMException::Code::SYNTAX_ERR, "Invalid URL");
    }

    // The worker script must be same origin with its creator (data: URLs
    // run with an opaque origin), otherwise the worker would run with the
    // script's origin. HTML now reports this as a failed same-origin fetch
    // (an error event); Starfish has no worker load-error event, so reject
    // up front with the older spec's SecurityError, as Chromium does.
    // https://html.spec.whatwg.org/multipage/workers.html#dom-worker
    // A blob: URL's origin is that of the environment that created it,
    // which its "null" text cannot name for an opaque origin.
    // https://url.spec.whatwg.org/#concept-url-origin
    WebOrigin* scriptOrigin = nullptr;
    BlobURLStore store;
    if (url->isBlobURL() &&
        WebBase::stringToBlobURLString(url->urlString(), store) &&
        m_executionContext->webBase()->isValidBlobURL(store)) {
        scriptOrigin = store.m_environmentOrigin;
    } else {
        scriptOrigin = WebOrigin::createDocumentOrigin(url);
    }
    if (!url->isDataURL() &&
        m_executionContext->webBase()->getWebSecurityMode() !=
            LWE::WebSecurityMode::Disable &&
        !m_executionContext->webOrigin()->isSameOrigin(scriptOrigin)) {
        throw new DOMException(m_executionContext,
                               DOMException::Code::SECURITY_ERR,
                               "Script URL is not same origin with the "
                               "worker's creator");
    }

    return url;
}

DEFINE_EVENT_LISTENER(AbstractWorker, error);

} // namespace Starfish
#endif
