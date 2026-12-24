/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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
#include "binding/ScriptWrappable.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/dom/DOMException.h"
#include "core/dom/WebOrigin.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/Fetch.h"
#include "core/fetch/HeadersData.h"
#include "core/fetch/Request.h"
#include "core/fetch/Response.h"
#include "core/fetch/stream/ReadableStream.h"
#include "platform/network/http/HTTPStatus.h"
#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/CDPDispatcher.h"
#include "core/cdp/domains/NetworkDomain.h"
#endif

namespace Starfish {

class FetchResourceRequestClient : public ResourceRequestClient {
public:
    FetchResourceRequestClient(Fetch* fetch)
        : m_fetch(fetch)
    {
    }

    void onReadyStateChange(ResourceRequest* request, bool fromExplicit)
    {
#if defined(STARFISH_ENABLE_CDP)
        if (request->readyState() == ReadyState::Done) {
            m_fetch->finishCDPRequest(request);
        }
#endif
        if (fromExplicit) {
            // shortcut: only a response that a service worker is still
            // producing is given to script before its end. Do the same for one
            // from the network once Body can consume a native stream that is
            // still open.
            if (request->isResponseStreaming() &&
                request->redirectAllowedByConnectSrc() &&
                (request->readyState() == ReadyState::HeadersReceived ||
                 request->readyState() == ReadyState::Loading)) {
                m_fetch->stream(request);
            }
            if (request->readyState() == ReadyState::Done) {
                // Checked first so that a blocked redirect is reported even
                // when the request failed in another way too.
                bool allowed = request->redirectAllowedByConnectSrc();
                if (request->isError() || !allowed) {
                    m_fetch->fail();
                } else {
                    m_fetch->success(request);
                    request->response().clear();
                    request->response().shrink_to_fit();
                }
            }
        }
    }

private:
    Fetch* m_fetch;
};

Fetch::Fetch(ExecutionContext* executionContext, Request* request,
             Promise* promise)
    : m_executionContext(executionContext)
    , m_request(request)
    , m_response(nullptr)
    , m_resourceRequest(new ResourceRequest(executionContext))
    , m_promise(promise)
    , m_isFinished(false)
{
    m_resourceRequest->addResourceRequestClient(
        new FetchResourceRequestClient(this));
}

class Fetch::Abort final : public AbortAlgorithm {
public:
    explicit Abort(Fetch* fetch)
        : m_fetch(fetch)
    {
    }

    void run(ScriptValue reason) override
    {
        m_fetch->abort(reason);
    }

private:
    Fetch* m_fetch;
};

void* Fetch::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(Fetch));
    bool& typeInited = GCDescriptorCache<Fetch>::inited;
    GC_descr& descr = GCDescriptorCache<Fetch>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(Fetch)] = { 0 };
        Fetch::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(Fetch));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

static RequestData* requestDataWithReferrer(ExecutionContext* executionContext,
                                            RequestData* original)
{
    ReferrerURL* referrer = original->m_referrer;
    ReferrerPolicy policy = referrer->policy();
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    if (policy == ReferrerPolicy::Empty && executionContext->hasDocument()) {
        policy = executionContext->document()->referrerPolicy();
    }
#endif
    bool isClient = referrer->urlString()->equals("about:client");
    if (!isClient && policy == referrer->policy()) {
        return original;
    }
    RequestData* data = new RequestData(*original);
    if (isClient) {
        data->m_referrer =
            new ReferrerURL(executionContext->documentURI(), policy);
    } else {
        data->m_referrer =
            new ReferrerURL(static_cast<ResourceURL*>(referrer), policy);
    }
    return data;
}

#if defined(STARFISH_ENABLE_CDP)
void Fetch::startCDPRequest(bool hasBlobBody, Optional<String*> clonedText)
{
    if (!executionContext()->hasDocument()) {
        return;
    }
    Document* document = executionContext()->document();
    if (CDPDispatcher* dispatcher = cdpDispatcherForDocument(document)) {
        m_cdpFetchToken = dispatcher->network()->onDocumentFetchWillBeSent(
            document, m_resourceRequest, hasBlobBody, clonedText);
    }
}

void Fetch::finishCDPRequest(ResourceRequest* request)
{
    if (!m_cdpFetchToken) {
        return;
    }
    DocumentRequestToken* token = m_cdpFetchToken.value();
    m_cdpFetchToken = nullptr;
    Document* document = executionContext()->document();
    if (CDPDispatcher* dispatcher = cdpDispatcherForDocument(document)) {
        dispatcher->network()->onDocumentFetchFinished(document, token,
                                                       request);
    }
}
#endif

void Fetch::start()
{
    // A request blocked by CSP is a network error;
    // https://fetch.spec.whatwg.org/#main-fetch
    if (!executionContext()->contentSecurityPolicy()->allowSource(
            CSPDirectives::ConnectSrc, m_request->requestData()->m_url)) {
        fail();
        return;
    }
    // https://fetch.spec.whatwg.org/#main-fetch
    // The redirect mode of a cross-origin "no-cors" request must be "follow".
    auto requestData = m_request->requestData();
    if (requestData->m_mode == RequestMode::NoCORS &&
        requestData->m_redirect != RequestRedirect::Follow &&
        !executionContext()->webOrigin()->isSameOrigin(
            WebOrigin::createDocumentOrigin(requestData->m_url))) {
        fail();
        return;
    }
    m_resourceRequest->open(
        requestDataWithReferrer(executionContext(), m_request->requestData()),
        m_request->headers()->headersData());
#if defined(STARFISH_ENABLE_CDP)
    if (executionContext()->hasDocument() &&
        NetworkDomain::blockOfflineFetch(executionContext()->document(),
                                         m_resourceRequest)) {
        fail();
        return;
    }
#endif
    m_response = new Response(executionContext());
    if (m_request->method()->equals("GET") ||
        m_request->method()->equals("HEAD")) {
        // This is a method that cannot have a body
#if defined(STARFISH_ENABLE_CDP)
        startCDPRequest();
#endif
        m_resourceRequest->send();
        return;
    }

    if (!m_request->bodyInit().hasValue()) {
        // A method that is allowed a body, used without one - for example
        // fetch(url, { method: 'POST' }).
#if defined(STARFISH_ENABLE_CDP)
        startCDPRequest();
#endif
        m_resourceRequest->send();
        return;
    }

    const char* binaryData = nullptr;
    size_t binarySize = 0;
    if (m_request->requestBody()->extractBinary(&binaryData, &binarySize)) {
        // Blob and buffer-source bodies are bytes, not necessarily UTF-8;
        // https://fetch.spec.whatwg.org/#concept-bodyinit-extract
        m_resourceRequest->setBinaryRequestBody(binaryData, binarySize);
#if defined(STARFISH_ENABLE_CDP)
        startCDPRequest(m_request->bodyInit().getValue().isBlobValue());
#endif
        m_resourceRequest->send();
    } else if (m_request->requestBody()->isTextType()) {
        String* body = m_request->requestBody()->extract();
#if defined(STARFISH_ENABLE_CDP)
        if (m_request->requestData()->m_cdpClonedBody &&
            m_request->bodyInit().getValue().isUSVStringValue()) {
            startCDPRequest(false, body);
        } else {
            startCDPRequest();
        }
#endif
        m_resourceRequest->send(body);
    } else {
        // shortcut: the body of a stream cannot be sent, which is reported as
        // a network error. Send it in parts once ResourceRequest can.
        STARFISH_UNIMPLEMENTED("a stream as a request body");
        fail();
    }
}

static void fillResponse(Response* response, ResourceRequest* request)
{
    auto status = request->status();
    response->setStatus(status);
    response->setStatusText(request->responseStatusText());
    response->setOk(response->ok());
    response->setRedirected(request->isRedirected());
    response->setType(request->responseType());
    response->setMimeType(request->responseMimeType());
    response->setUrl(request->responseURL());
    response->setHeadersFromHeaderMap(request->responseHeaderMap(), request);
    response->responseBody()->pushResponseData(request);
}

void Fetch::reject(ScriptValue reason)
{
    if (m_stream) {
        m_stream->error(reason);
    } else {
        m_promise->reject(reason);
    }
}

void Fetch::stream(ResourceRequest* request)
{
    if (m_isFinished) {
        return;
    }
    auto instance = executionContext()->scriptBindingInstance();
    if (!m_stream) {
        fillResponse(m_response, request);
        m_stream = new ReadableStream(executionContext(), NullOption,
                                      scriptUndefined());
        BodyInit body;
        m_response->responseBody()->setBodyInit(
            BodyInit(BodyInit::createReadableStream(m_stream.value())));
        m_promise->fulfill(m_response->scriptValue());
    }
    auto& bytes = request->response();
    if (!bytes.empty()) {
        void* buffer = malloc(bytes.size());
        STARFISH_RELEASE_ASSERT(buffer);
        memcpy(buffer, bytes.data(), bytes.size());
        auto chunk = createScriptUint8Array(instance, buffer, bytes.size());
        bytes.clear();
        // A stream that script has cancelled takes no more.
        if (m_stream->state() == ReadableStream::Readable) {
            m_stream->enqueueScriptChunk(createScriptValue(chunk));
        }
    }
}

bool Fetch::finish()
{
    if (m_isFinished) {
        return false;
    }
    m_isFinished = true;
    if (m_abort) {
        // The signal can outlive many fetches.
        m_request->sourceSignal()->removeAlgorithm(m_abort.value());
        m_abort = nullptr;
    }
    return true;
}

// https://fetch.spec.whatwg.org/#abort-fetch
void Fetch::abort(ScriptValue reason)
{
    if (finish()) {
        reject(reason);
        m_resourceRequest->abort();
    }
}

void Fetch::success(ResourceRequest* request)
{
    // https://fetch.spec.whatwg.org/#concept-http-fetch
    // The redirect mode "error" makes a redirect a network error.
    if (m_request->requestData()->m_redirect == RequestRedirect::Error &&
        Response::isValidRedirectStatus(request->status())) {
        fail();
        return;
    }
    if (!finish()) {
        return;
    }
    if (m_stream) {
        m_stream->close();
        return;
    }
    auto type = request->responseType();
    // An opaque filtered response exposes no URL, headers, or body, and an
    // opaque-redirect one only the URL.
    // https://fetch.spec.whatwg.org/#concept-filtered-response-opaque
    // https://fetch.spec.whatwg.org/#concept-filtered-response-opaque-redirect
    if (type == ResponseType::Opaque || type == ResponseType::Opaqueredirect) {
        m_response->setType(type);
        if (type == ResponseType::Opaqueredirect) {
            m_response->setUrl(request->responseURL());
        }
        m_response->setStatus(0);
        m_response->headers()->setGuard(Guard::Immutable);
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
        auto internalResponse = new Response(executionContext());
        fillResponse(internalResponse, request);
        m_response->setInternalResponse(internalResponse);
#endif
        m_promise->fulfill(m_response->scriptValue());
        return;
    }

    fillResponse(m_response, request);
    m_promise->fulfill(m_response->scriptValue());
}

void Fetch::fail()
{
    if (!finish()) {
        return;
    }
    // fetch() rejects with a TypeError on a network error;
    // https://fetch.spec.whatwg.org/#dom-global-fetch
    auto error = scriptTypeError(executionContext()->scriptBindingInstance(),
                                 String::fromUTF8("Failed to fetch"));
    reject(createScriptValue(error));
}

// https://fetch.spec.whatwg.org/#fetch-method
Promise* Fetch::start(ExecutionContext* executionContext, Request* request,
                      Promise* promise)
{
    auto signal = request->sourceSignal();
    // 4. If requestObject's signal is aborted, reject with its abort reason.
    if (signal && signal->aborted()) {
        promise->reject(signal->reason());
        return promise;
    }
    Fetch* f = new Fetch(executionContext, request, promise);
    if (signal) {
        // 11. Add the abort steps to requestObject's signal.
        f->m_abort = new Abort(f);
        signal->addAlgorithm(f->m_abort.value());
    }
    f->start();
    return promise;
}

Promise* Fetch::fetch(ExecutionContext* executionContext, RequestInfo& info)
{
    Promise* promise = new Promise(executionContext->scriptBindingInstance());
    Request* request = nullptr;
    try {
        // https://fetch.spec.whatwg.org/#fetch-method step 2
        request = new Request(executionContext, info);
    } catch (DOMException* exception) {
        promise->reject(exception->scriptValue());
        return promise;
    }
    return start(executionContext, request, promise);
}

Promise* Fetch::fetch(ExecutionContext* executionContext, RequestInfo& info,
                      RequestInit& init)
{
    Promise* promise = new Promise(executionContext->scriptBindingInstance());
    Request* request = nullptr;
    try {
        // https://fetch.spec.whatwg.org/#fetch-method step 2
        request = new Request(executionContext, info, init);
    } catch (DOMException* exception) {
        promise->reject(exception->scriptValue());
        return promise;
    }
    return start(executionContext, request, promise);
}
} // namespace Starfish
