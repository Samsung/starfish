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
#include <curl/curl.h>

#include "Starfish.h"
#include "core/dom/ExecutionContext.h"
#include "core/xml/FormData.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/modules/resource_request/ResourceRequestJob.h"
#include "core/modules/resource_request/NetworkURLResourceRequestJobDelegate.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/modules/threading/Locker.h"
#include "core/modules/threading/Mutex.h"
#include "core/util/URL.h"
#include "core/page/WebBase.h"
#include "core/page/GlobalScope.h"
#include "core/dom/WebOrigin.h"
#include "core/fetch/Body.h"
#include "core/fetch/Response.h"
#include "core/fetch/FetchUtils.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/extra/MimeType.h"
#include "platform/network/http/HTTPHeaderMap.h"
#include "platform/network/http/HTTPResponse.h"
#include "platform/network/http/HTTPStatus.h"
#include "platform/network/http/HTTPUtil.h"
#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/CDPDispatcher.h"
#include "core/cdp/domains/NetworkDomain.h"
#endif

namespace Starfish {

static void resourceRequestClear(void* obj, void* cd)
{
    ResourceRequest* self = reinterpret_cast<ResourceRequest*>(obj);
    self->clearNativeResources();
}

void* ResourceRequest::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { resourceRequestClear,
                                                   nullptr };
    return GC_finalized_malloc(size, &data);
}

void ResourceRequest::clearNativeResources()
{
#if defined(STARFISH_ENABLE_CDP)
    m_documentFetchObservation.reset();
#endif
    std::string().swap(m_lastLocation);
    std::string().swap(m_lastEffectiveURL);
}

class ActiveResourceRequestTracker : public ResourceRequestClient {
public:
    virtual void onProgressEvent(ResourceRequest* request,
                                 bool isExplicitAction) override
    {
        if (request->progressState() == ProgressState::LoadStart) {
            request->executionContext()->addActiveResourceRequests(request);
        } else if (request->progressState() == ProgressState::LoadEnd) {
            request->executionContext()->removeActiveResourceRequests(request);
        } else if (request->progressState() == ProgressState::Abort) {
            m_isAbort = true;
        }
    }

    virtual void onReadyStateChange(ResourceRequest* request,
                                    bool isExplicitAction) override
    {
        if (request->isError()) {
            struct Param : public gc {
                RequestErrorType errorCode;
                String* url;
            };
            Param* p = new Param;
            p->errorCode = request->errorType();
            p->url = request->url()->urlString();
            bool needCallErrorCB = false;
            if (m_isAbort) {
                if (request->abortErrorType() ==
                    AbortRequestType::AbortWithError) {
                    needCallErrorCB = true;
                }
            } else {
                needCallErrorCB = true;
            }
            if (needCallErrorCB) {
                request->webBase()->callPublicWebViewHandler(OnReceivedError,
                                                             p);
            }
        }
    }

private:
    bool m_isAbort = false;
};

ResourceRequest::ResourceRequest(ExecutionContext* executionContext)
    : m_executionContext(executionContext)
    , m_requestData(nullptr)
    , m_preflightRequestData(nullptr)
    , m_requestWebOrigin(nullptr)
    , m_requestHeaders(nullptr)
    , m_responseData(nullptr)
    , m_responseHeaders(nullptr)
    , m_readyState(ReadyState::Unset)
    , m_progressState(ProgressState::None)
    , m_bodyType(BodyType::Empty)
    , m_timeout(0)
    , m_activeNetworkURLWorkerData(nullptr)
    , m_mutex(new Mutex())
    , m_lastLocation("")
    , m_lastEffectiveURL("")
    , m_jobDelegate(nullptr)
    , m_pendingOnHeaderReceivedEventIdlerHandle(MessageLoopInvalidID)
    , m_pendingOnProgressEventIdlerHandle(MessageLoopInvalidID)
    , m_loaded(0)
    , m_total(0)
    , m_abortRequestState(AbortRequestType::NoPendingRequest)
    , m_requestError(RequestErrorType::NoError)
{
    initVariables();
    addResourceRequestClient(new ActiveResourceRequestTracker());
}

void ResourceRequest::initVariables()
{
    m_requestError = RequestErrorType::NoError;
    m_contentLanguage = String::emptyString;
    std::string().swap(m_lastLocation);
    std::string().swap(m_lastEffectiveURL);
    m_containsBase64Content = false;
    m_didSend = false;
    m_total = 0;
    m_loaded = 0;
    m_abortRequestState = AbortRequestType::NoPendingRequest;
}

void ResourceRequest::clearIdlers()
{
#if defined(STARFISH_ENABLE_CDP)
    if (m_documentFetchObservation) {
        m_documentFetchObservation->discardHeaders();
    }
#endif
    auto iter2 = m_requstedIdlers.begin();
    auto messageLoop = webBase()->messageLoop();
    while (iter2 != m_requstedIdlers.end()) {
        messageLoop->removeIdler(*iter2);
        iter2++;
    }
    m_requstedIdlers.clear();

    // Revoking the transfer and withdrawing its posted callbacks must be
    // atomic with respect to the worker publishing another progress callback.
    Locker<Mutex> locker(*m_mutex);
    if (m_pendingOnHeaderReceivedEventIdlerHandle != MessageLoopInvalidID) {
        messageLoop->removeIdlerWithNoGCRooting(
            m_pendingOnHeaderReceivedEventIdlerHandle);
        m_pendingOnHeaderReceivedEventIdlerHandle = MessageLoopInvalidID;
    }

    if (m_pendingOnProgressEventIdlerHandle != MessageLoopInvalidID) {
        messageLoop->removeIdlerWithNoGCRooting(
            m_pendingOnProgressEventIdlerHandle);
        m_pendingOnProgressEventIdlerHandle = MessageLoopInvalidID;
    }

    if (m_activeNetworkURLWorkerData) {
        m_activeNetworkURLWorkerData->isAborted = true;
        m_activeNetworkURLWorkerData = nullptr;
    }
}

#if defined(STARFISH_ENABLE_CDP)
void ResourceRequest::startDocumentXHRObservation(const std::string& entityBody)
{
    if (!m_observeDocumentXHR) {
        return;
    }
    m_observeDocumentXHR = false;
    auto* document = executionContext()->document();
    if (auto* dispatcher = cdpDispatcherForDocument(document)) {
        // The transport has already serialized the entity. GET has no CDP
        // post data, regardless of the argument passed to XMLHttpRequest.send.
        static const std::string emptyBody;
        m_cdpXHRToken = dispatcher->network()->onDocumentXHRWillBeSent(
            document, this, method()->equals("POST") ? entityBody : emptyBody);
    }
}

void ResourceRequest::reportDocumentXHRTerminal(ProgressState outcome)
{
    m_observeDocumentXHR = false;
    if (!m_cdpXHRToken) {
        return;
    }
    auto* token = m_cdpXHRToken.value();
    m_cdpXHRToken = nullptr;
    if (auto observation = std::move(m_documentFetchObservation)) {
        // The header callback can still be queued when the transfer ends.
        // Deliver a pending response before reporting successful completion.
        if (outcome == ProgressState::Load) {
            DocumentFetchObservation::deliver(observation);
        }
        observation->discardHeaders();
    }
    auto* document = executionContext()->document();
    if (auto* dispatcher = cdpDispatcherForDocument(document)) {
        dispatcher->network()->onDocumentXHRTerminal(document, *token, outcome,
                                                     loaded());
    }
}
#endif

// The end of a fetch fires several events, and a handler of any of them may
// abort() or open() the request again. The rest of the old fetch's events
// must then not reach the request, which by now belongs to the new fetch.
// https://xhr.spec.whatwg.org/#the-open()-method
void ResourceRequest::handleResponseEOF()
{
    uint32_t fetch = m_fetchCount;
    changeProgress(ProgressState::Progress, true);
    if (fetch != m_fetchCount) {
        return;
    }
    changeReadyState(ReadyState::Done, true, true);
    if (fetch != m_fetchCount) {
        return;
    }
    // A client may fail the response once its headers arrive, as late as
    // the DONE transition, when the transfer has no body left to stop.
    changeProgress(isError() ? ProgressState::InError : ProgressState::Load,
                   true);
    if (fetch != m_fetchCount) {
        return;
    }
    changeProgress(ProgressState::LoadEnd, true);
}

void ResourceRequest::handleError(ProgressState error,
                                  RequestErrorType errorType)
{
    m_requestError = errorType;
    finishWithError(error);
}

void ResourceRequest::handleResponseEOFwithPreflightRequestRedirected()
{
    finishWithError(ProgressState::InError);
}

void ResourceRequest::finishWithError(ProgressState error)
{
#if defined(STARFISH_ENABLE_CDP)
    reportDocumentXHRTerminal(error);
#endif
    uint32_t fetch = m_fetchCount;
    changeReadyState(ReadyState::Done, true);
    if (fetch != m_fetchCount) {
        return;
    }
    changeProgress(ProgressState::Progress, true);
    if (fetch != m_fetchCount) {
        return;
    }
    changeProgress(error, true);
    if (fetch != m_fetchCount) {
        return;
    }
    changeProgress(ProgressState::LoadEnd, true);
}

void ResourceRequest::changeReadyState(ReadyState readyState,
                                       bool isExplicitAction,
                                       bool fromResponseEOF)
{
    STARFISH_ASSERT(executionContext()->isContextThread());
#if defined(STARFISH_ENABLE_CDP)
    auto eofToken =
        fromResponseEOF ? m_cdpXHRToken : Optional<DocumentRequestToken*>();
#endif
    if (!isError() && readyState == ReadyState::Loading &&
        m_readyState == ReadyState::Opened) {
        changeReadyState(ReadyState::HeadersReceived, true);
    }

    if (!isError() && readyState == ReadyState::Done &&
        m_readyState == ReadyState::HeadersReceived) {
        changeReadyState(ReadyState::Loading, true);
    } else if (!isError() && readyState == ReadyState::Done &&
               m_readyState == ReadyState::Opened) {
        changeReadyState(ReadyState::HeadersReceived, true);
        changeReadyState(ReadyState::Loading, true);
    }
    if (readyState == ReadyState::HeadersReceived) {
        auto& headerMap = m_responseHeaders->httpHeaderMap()->headerMap();
        auto it = headerMap.find(HTTPHeaderMap::kContentType);
        if (it != headerMap.end()) {
            m_responseData->m_mimeType =
                String::fromUTF8(it->second.data(), it->second.size());
        }

        it = headerMap.find(HTTPHeaderMap::kContentLanguage);
        if (it != headerMap.end()) {
            size_t pos = it->second.find(";");
            if (pos != std::string::npos) {
                m_contentLanguage =
                    String::fromUTF8(it->second.data(), it->second.size());
            } else {
                auto str = it->second.substr(0, pos);
                m_contentLanguage = String::fromUTF8(str.data(), str.size());
            }
        }

        it = headerMap.find(HTTPHeaderMap::kContentTransferEncoding);
        if (it != headerMap.end()) {
            std::string part = it->second;
            std::transform(part.begin(), part.end(), part.begin(), tolower);
            if (part.compare("base64") == 0) {
                m_containsBase64Content = true;
            }
        }

        std::vector<std::string> values;
        m_responseHeaders->httpHeaderMap()->extractHeaderListValues(
            values, HTTPHeaderMap::kAccessControlExposeHeaders);

        for (const auto& value : values) {
            m_responseData->m_corsExposedHeaderNameList.push_back(
                String::fromUTF8(value.data(), value.size()));
        }

        // https://fetch.spec.whatwg.org/#main-fetch
        // 14. If response is not a network error and response is not a filtered
        // response, then:
        ResourceURL* resURL = nullptr;
        if (m_lastLocation == "") {
            resURL = m_requestData->m_url;
        } else {
            resURL = new ResourceURL(
                String::createASCIIString(m_lastLocation.data(),
                                          m_lastLocation.size()),
                String::createASCIIString(m_lastEffectiveURL.data(),
                                          m_lastEffectiveURL.size()));
        }

        auto resWebOrigin = WebOrigin::createDocumentOrigin(resURL);
        if (m_responseData->m_fromServiceWorker) {
            // It already is a filtered response, whose type is its own.
        } else if (m_requestData->m_redirect == RequestRedirect::Manual &&
                   Response::isValidRedirectStatus(m_responseData->m_status)) {
            // https://fetch.spec.whatwg.org/#concept-http-fetch
            // The redirect mode "manual" makes a redirect an opaque-redirect
            // filtered response.
            m_responseData->m_type = ResponseType::Opaqueredirect;
        } else if (m_responseData->m_corsTainted ||
                   (!executionContext()->webOrigin()->isSameOrigin(
                        resWebOrigin) &&
                    !resWebOrigin->isOpaque())) {
            // 14.1 If request's response tainting is "cors", then:
            m_responseData->m_type =
                isNoCorsFetch() ? ResponseType::Opaque : ResponseType::Cors;
        } else {
            // 14.2 Set response to the following filtered response with
            // response as its internal response, depending on request's
            // response tainting: "basic" for a same-origin response. The
            // header list a script may see is narrowed accordingly where the
            // response is exposed (Response::setHeadersFromHeaderMap and
            // XMLHttpRequest's header getters).
            m_responseData->m_type = ResponseType::Basic;
        }
    } else if (readyState == ReadyState::Done) {
        if (m_containsBase64Content) {
            m_responseData->m_responseBody =
                parseBase64String(m_responseData->m_responseBody, 0,
                                  m_responseData->m_responseBody.size());
        }
    }

#if defined(STARFISH_ENABLE_CDP)
    // Synthesized headers can reject a redirect or run script that replaces
    // the transfer. Settle only the original token before DONE runs script.
    if (eofToken && m_cdpXHRToken &&
        eofToken.value() == m_cdpXHRToken.value()) {
        reportDocumentXHRTerminal(isError() ? ProgressState::InError
                                            : ProgressState::Load);
    }
#endif
    if (readyState != m_readyState || readyState == ReadyState::Loading) {
        m_readyState = readyState;
        for (size_t i = 0; i < m_clients.size(); i++) {
            m_clients[i]->onReadyStateChange(this, isExplicitAction);
        }
    }

    if (m_readyState == ReadyState::Done) {
        webBase()->messageLoop()->addIdler(
            globalScope(),
            [](size_t, void* data, void* data2) {
                ResourceRequest* self = (ResourceRequest*)data2;
                ((ExecutionContext*)data)->removePointerFromRootSet(data2);
            },
            executionContext(), this);
        if (m_jobDelegate) {
            m_jobDelegate = nullptr;
        }
    }
}

void ResourceRequest::changeProgress(ProgressState progress,
                                     bool isExplicitAction)
{
    STARFISH_ASSERT(executionContext()->isContextThread());
    if (m_progressState != progress || (progress == ProgressState::Progress)) {
        m_progressState = progress;
        for (size_t i = 0; i < m_clients.size(); i++) {
            m_clients[i]->onProgressEvent(this, isExplicitAction);
        }
    }

    if (m_progressState == ProgressState::LoadEnd) {
        if (m_responseData) {
            ResponseBody().swap(m_responseData->m_responseBody);
        }
    }
}

void ResourceRequest::open(RequestData* reqData, HeadersData* headersData)
{
#if defined(STARFISH_ENABLE_CDP)
    reportDocumentXHRTerminal(ProgressState::Abort);
#endif
    bool shouldAbort = false;
    m_requestData = reqData;
    m_requestHeaders = headersData;
    m_binaryBody.clear();
    m_hasBinaryBody = false;

    m_preflightRequestData = new RequestData();
    m_preflightRequestData->m_method = String::createASCIIString("OPTIONS");
    m_requestWebOrigin = WebOrigin::createDocumentOrigin(m_requestData->m_url);

    m_responseData = new ResponseData();
    m_responseHeaders = new HeadersData();

    STARFISH_ASSERT(
        !((m_requestData->m_syncLevel == RequestSyncLevel::AlwaysSync) &&
          m_timeout != 0));
    shouldAbort = m_progressState >= ProgressState::LoadStart;

    if (shouldAbort) {
        abort(true);
    }
    initVariables();

    m_jobDelegate = ResourceRequestJobDelegateFactory::createJob(this);
    changeReadyState(ReadyState::Opened, true);
}

void ResourceRequest::abort(bool isExplicitAction)
{
#if defined(STARFISH_ENABLE_CDP)
    reportDocumentXHRTerminal(ProgressState::Abort);
#endif
    m_fetchCount++;
    clearIdlers();

    if (m_readyState >= ReadyState::Unset) {
        m_requestError = RequestErrorType::UnknownError;
        auto theStatusWas = m_progressState;
        if (m_readyState == ReadyState::Opened && m_didSend) {
            changeProgress(ProgressState::Abort, false);
        } else {
            changeProgress(ProgressState::Abort, isExplicitAction);
        }

        if (theStatusWas == ProgressState::LoadEnd && isExplicitAction) {
            changeReadyState(ReadyState::Done, false);
        } else {
            changeReadyState(ReadyState::Done, m_didSend);
        }
        changeProgress(ProgressState::LoadEnd, true);
        changeReadyState(ReadyState::Unset, false);
    }
}

void ResourceRequest::send(String* body, bool allowCache)
{
    executionContext()->addPointerInRootSet(this);
    m_didSend = true;

    STARFISH_ASSERT(m_jobDelegate);
    m_jobDelegate->send(body, allowCache);

    changeProgress(ProgressState::LoadStart, true);
}

bool ResourceRequest::isSameOriginRequest()
{
    STARFISH_ASSERT(m_requestWebOrigin);
    return executionContext()->webOrigin()->isSameOrigin(m_requestWebOrigin);
}

String* ResourceRequest::responseURL()
{
    // A response without a URL, as script makes them, takes the request's.
    // https://fetch.spec.whatwg.org/#main-fetch
    if (!m_responseData->m_url->isEmpty()) {
        return m_responseData->m_url;
    }
    // curl's effective URL is where the redirects led.
    if (isRedirected() && !m_lastEffectiveURL.empty()) {
        return String::createASCIIString(m_lastEffectiveURL.data(),
                                         m_lastEffectiveURL.size());
    }
    return url()->urlString();
}

String* ResourceRequest::responseStatusText()
{
    return m_responseData->m_fromServiceWorker ? m_responseData->m_statusText
                                               : httpStatusCodeToText(status());
}

bool ResourceRequest::isBlockedByNosniff()
{
    if (!HTTPUtil::determineNosniff(responseHeaderMap())) {
        return false;
    }
    switch (requestDestination()) {
    case RequestDestination::AudioWorkLet:
    case RequestDestination::PaintWorkLet:
    case RequestDestination::Script:
    case RequestDestination::ServiceWorker:
    case RequestDestination::SharedWorker:
    case RequestDestination::Worker:
        return !MimeType::isJavaScriptMIMEType(responseMimeType());
    case RequestDestination::Style: {
        MimeType mimeType = MimeType::parseFromString(responseMimeType());
        return !mimeType.isValid() ||
               !mimeType.stringWithoutParameter()->equalsIgnoreCase("text/css");
    }
    default:
        return false;
    }
}

// connect-src applies to each URL a fetch reaches, redirect targets too.
// https://fetch.spec.whatwg.org/#main-fetch
// shortcut: the blocked request was already sent and intermediate hops are
// not checked; check each hop before it is sent once the engine, not curl,
// follows redirects.
bool ResourceRequest::redirectAllowedByConnectSrc()
{
    if (!isRedirected() || m_lastLocation.empty()) {
        return true;
    }
    // curl's effective URL is where the redirects led.
    ResourceURL* url = new ResourceURL(String::createASCIIString(
        m_lastEffectiveURL.data(), m_lastEffectiveURL.size()));
    return executionContext()->contentSecurityPolicy()->allowRedirectedSource(
        CSPDirectives::ConnectSrc, m_requestData->m_url, url);
}

void ResourceRequest::setRequestHeader(String* name, String* value)
{
    // Do not use HeadersData's append here, becuase name will change to lower
    // in the append. but xhr's behavior of append should not work that way
    m_requestHeaders->httpHeaderMap()->append(name->toUTF8NonGCString(),
                                              value->toUTF8NonGCString());
}

void ResourceRequest::deleteRequestHeader(String* name)
{
    m_requestHeaders->httpHeaderMap()->remove(name->toUTF8NonGCString());
}

bool ResourceRequest::isCORSsafelistedResponseHeaderName(
    const std::string& name)
{
    return FetchUtils::isCORSsafelistedResponseHeaderName(
        name, m_responseData ? &(m_responseData->m_corsExposedHeaderNameList)
                             : nullptr);
}

EncodeType ResourceRequest::toEncodeType(String* input)
{
    String* lowerType = input->toASCIILower();
    if (lowerType->equals("application/x-www-form-urlencoded")) {
        return EncodeType::ApplicationXWWWFormURLEncoded;
    } else if (lowerType->equals("multipart/form-data")) {
        return EncodeType::MultiPartFormData;
    } else if (lowerType->equals("text/plain")) {
        return EncodeType::TextPlain;
    }
    return EncodeType::MissingOrInvalidEncodeType;
}

String* ResourceRequest::encodeType(EncodeType input)
{
    switch (input) {
    case EncodeType::ApplicationXWWWFormURLEncoded:
        return String::createASCIIString("application/x-www-form-urlencoded");
    case EncodeType::MultiPartFormData:
        return String::createASCIIString("multipart/form-data");
    case EncodeType::TextPlain:
        return String::createASCIIString("text/plain");
    default:
        return String::emptyString;
    }
}

// https://www.w3.org/TR/html5/forms.html#application/
void ResourceRequest::setMultipartFormBody(FormSubmitData* form)
{
    m_binaryBody.clear();
    auto* contentType =
        FormSubmitData::encodeMultipart(*form->m_formDataSet, m_binaryBody);
    m_hasBinaryBody = true;
    setRequestHeader(String::fromUTF8("Content-Type"), contentType);
}

template <typename StrType>
ResponseBody ResourceRequest::parseBase64String(const StrType& str,
                                                size_t startAt, size_t endAt)
{
    std::string decodedStr = Base64Utils::decodeBase64(
        StrType(str.begin() + startAt, str.begin() + (endAt - startAt)));
    return ResponseBody(decodedStr.begin(), decodedStr.end());
}

WebBase* ResourceRequest::webBase()
{
    return m_executionContext->webBase();
}

GlobalScope* ResourceRequest::globalScope()
{
    return m_executionContext->globalScope();
}

Starfish* ResourceRequest::starfish()
{
    return m_executionContext->webBase()->starfish();
}
} // namespace Starfish
