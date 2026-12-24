/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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
#include <cstring>
#include <mutex>

#include "Starfish.h"
#include "PlatformIntegrationData.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/FetchUtils.h"
#include "core/page/GlobalScope.h"
#if defined(STARFISH_ENABLE_HTTPCACHE)
#include "platform/network/http/HTTPCache.h"
#include "platform/network/http/HTTPCacheEntry.h"
#endif
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "binding/ScriptWrappable.h"
#include "platform/network/curl/NetworkSharedResourceManager.h"
#include "platform/network/http/HTTPHeaderMap.h"
#include "platform/network/http/HTTPRequest.h"
#include "platform/network/http/HTTPResponse.h"
#include "platform/network/http/HTTPStatus.h"
#include "platform/network/http/HTTPTransaction.h"
#include "platform/network/http/HTTPUtil.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/resource_request/NetworkURLResourceRequestJobDelegate.h"
#include "platform/network/curl/NetworkSharedResourceManager.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/threading/Mutex.h"
#include "core/modules/threading/Semaphore.h"
#include "core/modules/threading/Locker.h"
#include "core/page/WebBase.h"
#include "core/dom/WebOrigin.h"
#if defined(STARFISH_ENABLE_CDP)
#include "core/cdp/domains/NetworkDomain.h"
#endif

#ifndef STARFISH_CURL_HANDLE_CACHE_CLEAR_TIMEOUT_IN_MS
#define STARFISH_CURL_HANDLE_CACHE_CLEAR_TIMEOUT_IN_MS 5000
#endif

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
#include "core/modules/serviceworker/client/ServiceWorkerFetchTask.h"
#endif

namespace Starfish {
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
int64_t NetworkURLWorkerData::reqCnt = 0;
int64_t NetworkURLWorkerData::hitCnt = 0;
extern uint64_t g_profilingBaseTime;
#endif

NetworkURLWorkerData::NetworkURLWorkerData(ResourceRequest* orgRequest)
    : isAborted(false)
    , needsToHandleError(false)
    , lastTransactionResponseCode(0)
    , redirectCountAtHop()
    , corsFlag(false)
    , corsPreflightFlag(false)
    , hasCorsUnsafeRequestHeaderNames(false)
    , needsToSendPreflightRequest(false)
    , inPreflightRequest(false)
    , isPreflightReqeustDone(false)
    , readptrToUpload(nullptr)
    , sizeleftToUpload(0)
    , request(orgRequest)
    , helper(nullptr)
    , curlMultiRequestData(
          orgRequest->webBase()->useHttp2() && !orgRequest->isSync()
              ? new(NoGC) CurlMultiRequestData(new Semaphore(0))
              : nullptr)
    , httpTransaction(HTTPTransaction::create(curlMultiRequestData))
    , responseSpaceReserved(false)
    , contentEncoded(false)
    , flushedResponseBytes(0)
#ifdef STARFISH_ENABLE_HTTPCACHE
    , cachedEntry(nullptr)
#endif
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
    , workingTime(0)
    , cachehit(false)
#endif
{
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
    NetworkURLWorkerData::reqCnt++;
#endif
}

NetworkURLWorkerData::~NetworkURLWorkerData()
{
#ifdef STARFISH_ENABLE_HTTPCACHE
    if (cachedEntry) {
        cachedEntry->deref();
    }
#endif
    if (curlMultiRequestData) {
        delete curlMultiRequestData;
    }
}

// Navigations and no-cors subresource loads carry credentials for the whole
// redirect chain and are never CORS-checked. A CORS-mode image request
// (<img crossorigin>) follows its credentials mode and is checked, because
// the result decides whether its pixels may be read back
// (https://html.spec.whatwg.org/multipage/urls-and-fetching.html#cors-same-origin).
// A text track is always fetched in "cors" or "same-origin" mode and
// checked, because its cues are readable
// (https://html.spec.whatwg.org/multipage/media.html#sourcing-out-of-band-text-tracks).
// Document module scripts always use CORS
// (https://html.spec.whatwg.org/#fetch-a-single-module-script).
// Other CORS-mode subresources keep the no-cors handling for now.
static bool bypassesCors(ResourceRequest* request)
{
    if (request->requestMode() == RequestMode::Navigate) {
        return true;
    }
    return request->isSubresourceRequest() &&
           request->requestDestination() != RequestDestination::Track &&
           !(request->requestMode() == RequestMode::CORS &&
             (request->requestDestination() == RequestDestination::Image ||
              request->requestDestination() == RequestDestination::Script));
}

static const size_t kMaxResponseReserveBytes = 64 * 1024 * 1024;

// A small content-encoded body can decode to any size, so past this much of
// it in memory the fetch ends with a network error, which Fetch leaves to the
// user agent (https://fetch.spec.whatwg.org/#concept-network-error).
static const size_t kMaxDecodedResponseBytes = 64 * 1024 * 1024;

// Caller must hold request->m_mutex.
static bool exceedsDecodedResponseLimit(NetworkURLWorkerData* nwd,
                                        size_t incomingBytes)
{
    if (!nwd->contentEncoded) {
        return false;
    }
    // An async body is owned by the main thread once flushed, so the curl
    // thread counts what it last flushed rather than reading the live body.
    size_t heldBytes = nwd->request->isSync() ? nwd->request->response().size()
                                              : nwd->flushedResponseBytes;
    return heldBytes + nwd->pendingResponseData.size() + incomingBytes >
           kMaxDecodedResponseBytes;
}

// Reads what the body's buffering depends on from the headers, once per
// response. Caller must hold request->m_mutex.
static void prepareResponseBodyOnce(NetworkURLWorkerData* nwd,
                                    std::vector<char>& target)
{
    if (nwd->responseSpaceReserved) {
        return;
    }
    nwd->responseSpaceReserved = true;

    const HeaderMap& headers = nwd->request->responseHeaderMap();
    auto encoding = headers.find(HTTPHeaderMap::kContentEncoding);
    nwd->contentEncoded =
        encoding != headers.end() &&
        !StringUtils::equalsIgnoreCase(encoding->second, "identity");

    auto it = headers.find(HTTPHeaderMap::kContentLength);
    if (it == headers.end()) {
        return;
    }

    errno = 0;
    char* end = nullptr;
    unsigned long long contentLength = strtoull(it->second.c_str(), &end, 10);
    if (errno != 0 || end == it->second.c_str() || contentLength == 0) {
        return;
    }
    target.reserve(
        std::min(static_cast<size_t>(contentLength), kMaxResponseReserveBytes));
}

// A decoded body stops at kMaxDecodedResponseBytes, so its buffer does not
// double past that on the way.
static void appendResponseData(NetworkURLWorkerData* nwd,
                               std::vector<char>& target, const char* data,
                               size_t size)
{
    size_t needed = target.size() + size;
    if (nwd->contentEncoded && needed > target.capacity()) {
        target.reserve(std::max(
            needed, std::min(target.capacity() * 2, kMaxDecodedResponseBytes)));
    }
    target.insert(target.end(), data, data + size);
}

// Caller must hold request->m_mutex.
static void flushPendingResponseData(NetworkURLWorkerData* nwd)
{
    auto& response = nwd->request->response();
    if (response.empty()) {
        response = std::move(nwd->pendingResponseData);
    } else {
        appendResponseData(nwd, response, nwd->pendingResponseData.data(),
                           nwd->pendingResponseData.size());
    }
    nwd->pendingResponseData.clear();
    nwd->flushedResponseBytes = response.size();
}

// A 3xx header block with a Location is taken for a redirect hop and skips
// the CORS check, but curl alone decides whether to follow it. A block taken
// for a hop that curl did not follow is the final response, unchecked, so the
// load fails closed. curl's redirect count grows when it follows a Location,
// and also when it re-requests after a 401, 407 or 417 (an auth reload, an
// Expect retry). Those never answer a 3xx, so after a hop the count grows
// only if curl followed that hop.
// https://fetch.spec.whatwg.org/#concept-cors-check
static bool curlFollowedLastHop(NetworkURLWorkerData* nwd)
{
    return !nwd->redirectCountAtHop || nwd->httpTransaction->redirectCount() >
                                           nwd->redirectCountAtHop.value();
}

void* NetworkURLResourceRequestJobDelegate::networkWorker(void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    if (nwd->needsToSendPreflightRequest) {
        nwd->httpTransaction->startPreFlightRequest();
        if (!nwd->httpTransaction->httpResponse()
                 .isRedirectionResponseStatus() &&
            (!nwd->httpTransaction->httpResponse()
                  .isSuccessfulResponseStatus() ||
             nwd->needsToHandleError)) {
            nwd->helper->abortHandlerWrapper(nwd);
            return nullptr;
        } else if (nwd->httpTransaction->httpResponse()
                       .isRedirectionResponseStatus()) {
            nwd->helper->abortHandlerWrapper(nwd);
            return nullptr;
        }
        Locker<Mutex> locker(*nwd->request->m_mutex);
        // TODO : Below codes will be removed after refactoring HTTPTransaction
        // Note : Preflight-request ensures that the main thread does not read
        // or write these. because it does not trigger an event. So I remove it
        // now.
        EntityBody().swap(nwd->request->m_responseData->m_responseBody);
        HeaderMap().swap(
            nwd->request->m_responseHeaders->httpHeaderMap()->headerMap());
    }

    nwd->httpTransaction->start();

    // A response without a body reaches no write callback.
    if (nwd->httpTransaction->res() == CURLE_OK && !curlFollowedLastHop(nwd)) {
        nwd->helper->abortHandlerWrapper(nwd);
        return nullptr;
    }

    if (!(nwd->httpTransaction->res() == CURLE_ABORTED_BY_CALLBACK ||
          nwd->httpTransaction->res() == CURLE_WRITE_ERROR)) {
#ifdef STARFISH_ENABLE_HTTPCACHE
        if (nwd->cachedEntry) {
            nwd->cachedEntry->setNeedsPropertiesUpdate(true);
            // Only a 304 for the stored response's own URL revalidates it.
            if (nwd->httpTransaction->httpResponse().responseCode() ==
                    HTTPStatusCode::HTTP_STATUS_NOT_MODIFIED &&
                !nwd->redirectCountAtHop) {
                NetworkURLResourceRequestJobDelegate::httpCacheWorker(nwd);
            } else {
                nwd->cachedEntry->setNeedsRawDataUpdate(true);
                nwd->helper->responseHandlerWrapper(nwd);
            }
        } else {
            nwd->helper->responseHandlerWrapper(nwd);
        }
#else
        nwd->helper->responseHandlerWrapper(nwd);
#endif
    } else {
        nwd->helper->abortHandlerWrapper(nwd);
    }
    return nullptr;
}

#ifdef STARFISH_ENABLE_HTTPCACHE
void* NetworkURLResourceRequestJobDelegate::httpCacheWorker(void* data)
{
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
    uint64_t start = longTickCount();
#endif
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    ResourceRequest* request = (ResourceRequest*)nwd->request;

    bool ret;
    {
        Locker<Mutex> locker(*request->m_mutex);
        ret = nwd->cachedEntry->readRawDataFromEntryFile(
            nwd->request->response());
        nwd->cachedEntry->readEntryHeaders(
            nwd->request->m_responseHeaders->httpHeaderMap()->headerMap());
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
        nwd->cachehit = true;
        uint64_t end = longTickCount();
        nwd->workingTime += end - start;
        STARFISH_LOG_INFO("[NETWORK_PROFILING] Http disk cache hit! %s at %dms",
                          nwd->httpTransaction->httpRequest().url().data(),
                          (int)(timestamp() - g_profilingBaseTime));
#endif
    }
    if (ret) {
        request->m_responseData->m_status = 200;
        nwd->helper->responseHandlerWrapper(nwd);
    } else {
        nwd->helper->abortHandlerWrapper(nwd);
    }
    return nullptr;
}
#endif

// A synchronous request's network error leaves the handler as the
// "NetworkError" exception send() throws, so the handlers free their data
// on any exit.
// https://xhr.spec.whatwg.org/#request-error-steps
void NetworkURLWorkerHelper::releaseWorkerData(NetworkURLWorkerData* nwd)
{
    {
        Locker<Mutex> locker(*nwd->request->m_mutex);
        // A handler may have sent the request again; that fetch stays active.
        if (nwd == nwd->request->m_activeNetworkURLWorkerData) {
            nwd->request->m_activeNetworkURLWorkerData = nullptr;
        }
    }
    nwd->~NetworkURLWorkerData();
    GC_FREE(nwd);
}

void NetworkURLWorkerHelper::abortHandeler(size_t handle, void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;

    bool isActive;
    {
        Locker<Mutex> locker(*nwd->request->m_mutex);
        isActive = nwd == nwd->request->m_activeNetworkURLWorkerData;
    }
    if (!isActive) {
        releaseWorkerData(nwd);
        return;
    }
    // A revoked transfer can outlive the realm. Never enter it after abort.
    MicroTaskExecutionManager microTaskExecutionManager(
        nwd->request->executionContext()
            ->scriptBindingInstance()
            ->engineInstance());
    std::unique_ptr<NetworkURLWorkerData, void (*)(NetworkURLWorkerData*)>
        release(nwd, releaseWorkerData);
    nwd->request->m_responseData->m_status = 0;
    nwd->request->handleError(ProgressState::InError,
                              RequestErrorType::UnknownError);
}

void NetworkURLWorkerHelper::responseHandler(size_t handle, void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    STARFISH_ASSERT(nwd->httpTransaction->res() != CURLE_ABORTED_BY_CALLBACK);
    STARFISH_ASSERT(nwd->httpTransaction->res() != CURLE_WRITE_ERROR);
    if (nwd->isAborted) {
        abortHandeler(handle, data);
        return;
    }
    bool isActive;
    {
        Locker<Mutex> locker(*nwd->request->m_mutex);
        isActive = nwd == nwd->request->m_activeNetworkURLWorkerData;
    }
    if (!isActive) {
        releaseWorkerData(nwd);
        return;
    }
    STARFISH_ASSERT(nwd->request->executionContext()->isContextThread());
    MicroTaskExecutionManager microTaskExecutionManager(
        nwd->request->executionContext()
            ->scriptBindingInstance()
            ->engineInstance());
    std::unique_ptr<NetworkURLWorkerData, void (*)(NetworkURLWorkerData*)>
        release(nwd, releaseWorkerData);

    if (nwd->request->m_responseData->m_redirected &&
        nwd->httpTransaction->isPreflightReqeustDone()) {
        // TODO : https://fetch.spec.whatwg.org/#http-redirect-fetch
        nwd->request->m_responseData->m_status = 0;
        nwd->request->handleResponseEOFwithPreflightRequestRedirected();
    } else if (nwd->httpTransaction->res() == 0) {
        ResourceRequest* request = nwd->request;
        bool hadPendingProgress;
        {
            Locker<Mutex> locker(*request->m_mutex);
            hadPendingProgress = request->m_pendingOnProgressEventIdlerHandle !=
                                 MessageLoopInvalidID;
            if (hadPendingProgress) {
                if (!request->isSync()) {
                    flushPendingResponseData(nwd);
                }
                request->webBase()->messageLoop()->removeIdlerWithNoGCRooting(
                    request->m_pendingOnProgressEventIdlerHandle);
                request->m_pendingOnProgressEventIdlerHandle =
                    MessageLoopInvalidID;
            }
        }
        // Event handlers may open() and send() the request again, which takes
        // the lock, so they run without it.
        if (hadPendingProgress) {
            request->changeReadyState(ReadyState::Loading, true);
            request->changeProgress(ProgressState::Progress, true);
            // A handler aborted or re-opened the request; what is left here
            // belongs to the old fetch.
            if (nwd != request->m_activeNetworkURLWorkerData) {
                return;
            }
        }
#ifdef STARFISH_ENABLE_HTTPCACHE
        Optional<HTTPCache*> cache = nwd->request->starfish()->httpCache();
        // Keep an opaque fetch out of the shared disk cache.
        bool opaqueFetch =
            request->isNoCorsFetch() && !request->isSameOriginRequest();
        // One that follows redirects could not use a stored redirect.
        bool followsRedirects =
            request->requestData()->m_redirect == RequestRedirect::Follow;
        if (cache.hasValue() && !request->isRedirected() && !opaqueFetch &&
            followsRedirects) {
            // FIXME : remove '!nwd->corsPreflightFlag'
            // When 'network-or-cache-fetch' is implemented, the response for
            // request that has useCorsPreflightFlag can be cached.
            if (!nwd->cachedEntry && !nwd->corsPreflightFlag) {
                cache->put(nwd);
            } else if (nwd->cachedEntry) { // TODO : If the entry is before it
                                           // expires but is no longer fresh
                cache->update(nwd, nwd->cachedEntry);
            }
        }
#endif
#if defined(STARFISH_ENABLE_CDP)
        const auto& observation = nwd->documentFetchObservation;
        if (observation && !nwd->corsFlag &&
            observation == request->m_documentFetchObservation) {
            observation->encodedBodyLength =
                nwd->httpTransaction->encodedResponseBodyBytes();
        }
#endif
        request->handleResponseEOF();
    } else if (nwd->httpTransaction->res() == CURLE_OPERATION_TIMEDOUT) {
        auto s = nwd->request->url()->urlString()->toUTF8NonGCString();
        STARFISH_LOG_INFO(
            "got timeout %s[%d]", s.data(),
            (int)nwd->httpTransaction->httpResponse().responseCode());
        nwd->request->handleError(ProgressState::TimeOut,
                                  RequestErrorType::TimeoutError);
    } else {
        auto s = nwd->request->url()->urlString()->toUTF8NonGCString();
        STARFISH_LOG_INFO("failed to open[%d] %s", nwd->httpTransaction->res(),
                          s.data());
        RequestErrorType errorType;
        switch (nwd->httpTransaction->res()) {
        case CURLE_COULDNT_RESOLVE_HOST:
            errorType = RequestErrorType::HostLookupError;
            break;

        case CURLE_COULDNT_CONNECT:
            errorType = RequestErrorType::ConnectError;
            break;

        case CURLE_UNSUPPORTED_PROTOCOL:
            errorType = RequestErrorType::UnsupportedSchemeError;
            break;

        default:
            errorType = RequestErrorType::UnknownError;
        }
        nwd->request->m_responseData->m_status = 0;
        nwd->request->handleError(ProgressState::InError, errorType);
    }

    if (isMainThread()) {
        // Only clear SharedResource from the main thread. If multiple worker
        // threads each store their cacheClearTimerID, the invalid idler
        // will be removed.
        if (NetworkSharedResourceManager::getInstance()->cacheClearTimerID() !=
            TimerInvalidID) {
            if (nwd->request->webBase()->timer()) {
                nwd->request->webBase()->timer()->removeTimer(
                    NetworkSharedResourceManager::getInstance()
                        ->cacheClearTimerID());
            }
        }

        if (nwd->request->webBase()->timer()) {
            size_t timerID = nwd->request->webBase()->timer()->addTimer(
                STARFISH_CURL_HANDLE_CACHE_CLEAR_TIMEOUT_IN_MS,
                nwd->request->globalScope(),
                [](void* data) {
                    NetworkSharedResourceManager::getInstance()
                        ->clearAllCurlHandleDataCache();
                    NetworkSharedResourceManager::getInstance()
                        ->setCacheClearTimerID(TimerInvalidID);
                },
                nullptr, false);

            NetworkSharedResourceManager::getInstance()->setCacheClearTimerID(
                timerID);
        }
    }
}

void SyncNetworkWorkHelper::responseHandlerWrapper(NetworkURLWorkerData* nwd)
{
    responseHandler(0, nwd);
}

void SyncNetworkWorkHelper::abortHandlerWrapper(NetworkURLWorkerData* nwd)
{
    abortHandeler(0, nwd);
}

void AsyncNetworkWorkHelper::responseHandlerWrapper(NetworkURLWorkerData* nwd)
{
    Locker<Mutex> locker(*nwd->request->m_mutex);
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
    if (nwd->cachehit) {
        NetworkURLWorkerData::hitCnt++;
    }
    STARFISH_LOG_INFO(
        "[NETWORK_PROFILING] Resource Raw data(%zu byte) Load in %f ms, "
        "diskcache: "
        "%s, HitRate: %lf",
        nwd->request->response().size(), (float)((nwd->workingTime) / 1000.f),
        (nwd->cachehit) ? "hit" : "miss",
        (NetworkURLWorkerData::hitCnt) ? (double)NetworkURLWorkerData::hitCnt /
                                             NetworkURLWorkerData::reqCnt
                                       : 0);
#endif
    nwd->request->webBase()
        ->messageLoop()
        ->addIdlerWithNoGCRootingInOtherThread(nullptr, this->responseHandler,
                                               nwd);
}

void AsyncNetworkWorkHelper::abortHandlerWrapper(NetworkURLWorkerData* nwd)
{
    Locker<Mutex> locker(*nwd->request->m_mutex);
    nwd->request->webBase()
        ->messageLoop()
        ->addIdlerWithNoGCRootingInOtherThread(nullptr, this->abortHandeler,
                                               nwd);
}

NetworkURLResourceRequestJobDelegate::NetworkURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
    , m_serviceWorkerFetchTask(new ServiceWorkerFetchTask(proxy, this))
#endif
{
}

// https://w3c.github.io/webappsec-mixed-content/#should-block-fetch
// shortcut: images, audio and video are optionally-blockable and load over
// http without being upgraded; upgrade them with Mixed Content Level 2.
// shortcut: all navigations are exempt, nested ones included, as requests
// do not say whether they target an iframe; block nested ones once they do.
static bool isMixedContentBlockable(ResourceRequest* request)
{
    switch (request->requestDestination()) {
    case RequestDestination::Document:
    case RequestDestination::Image:
    case RequestDestination::Audio:
    case RequestDestination::Video:
        return false;
    default:
        return request->requestMode() != RequestMode::Navigate &&
               request->webBase()->getWebSecurityMode() !=
                   LWE::WebSecurityMode::Disable &&
               FetchUtils::prohibitsMixedSecurityContexts(
                   request->executionContext());
    }
}

void NetworkURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    STARFISH_ASSERT(m_orgProxy->url()->isHTTPFamilyURL());

    // Blocked mixed content, and a "same-origin" request to another origin,
    // are network errors before anything is sent.
    // https://fetch.spec.whatwg.org/#main-fetch
    bool blockMixedContent = isMixedContentBlockable(m_orgProxy);
    if ((blockMixedContent &&
         !FetchUtils::isPotentiallyTrustworthyURL(m_orgProxy->url())) ||
        (m_orgProxy->requestMode() == RequestMode::SameOrigin &&
         !m_orgProxy->isSameOriginRequest() &&
         m_orgProxy->webBase()->getWebSecurityMode() !=
             LWE::WebSecurityMode::Disable)) {
        dispatchWorker(m_orgProxy, m_orgProxy->url()->urlString(),
                       [](ResourceRequest* request, String*) {
                           request->m_responseData->m_status = 0;
                           request->handleError(ProgressState::InError,
                                                RequestErrorType::ConnectError);
                       });
        return;
    }

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    defined(STARFISH_WEBWORKER_NOT_HOST)
    if (m_serviceWorkerFetchTask->request(body, allowCache)) {
        return;
    }
#endif
    NetworkURLWorkerData* nwd = new (NoGC) NetworkURLWorkerData(m_orgProxy);
    STARFISH_ASSERT(nwd->request->executionContext()->isContextThread());

    m_orgProxy->m_activeNetworkURLWorkerData = nwd;
    HTTPHeaderMap headers = *(m_orgProxy->m_requestHeaders->httpHeaderMap());
    if (m_orgProxy->method()->equals("GET")) {
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
        uint64_t start = longTickCount();
#endif
#ifdef STARFISH_ENABLE_HTTPCACHE
        // A stored response (or a 304 revalidating one) never meets the CORS
        // check, which runs on a final network response only, so a
        // cross-origin request that needs the check skips the disk cache.
        if (allowCache && m_orgProxy->starfish()->httpCache() &&
            m_orgProxy->requestDestination() != RequestDestination::Document &&
            (bypassesCors(m_orgProxy) || m_orgProxy->isSameOriginRequest())) {
            auto entry =
                m_orgProxy->starfish()->httpCache()->get(m_orgProxy->url());

            if (entry) {
                nwd->cachedEntry = entry.getValue();
                nwd->cachedEntry->ref();
                fillHeadersWithCachedEntry(headers, nwd->cachedEntry);
            }
        }
#endif
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
        uint64_t end = longTickCount();
        nwd->workingTime += end - start;
#endif
    }

    bool includeCredentials = false;
    switch (m_orgProxy->requestCredentials()) {
    case RequestCredentials::SameOrigin:
        if (m_orgProxy->isSameOriginRequest()) {
            includeCredentials = true;
        }
        break;
    case RequestCredentials::Include:
        includeCredentials = true;
        break;
    default:
        includeCredentials = false;
        break;
    }

    if (bypassesCors(m_orgProxy)) {
        includeCredentials = true;
    }
    auto unsafeHeaders = FetchUtils::corsUnsafeRequestHeaderNames(headers);
    nwd->hasCorsUnsafeRequestHeaderNames = unsafeHeaders.size() != 0;

    // https://fetch.spec.whatwg.org/#ref-for-use-cors-preflight-flag%E2%91%A1
    if (!m_orgProxy->isSameOriginRequest() && !m_orgProxy->isNoCorsFetch()) {
        if (m_orgProxy->useCorsPreflightFlag() ||
            (m_orgProxy->unsafeRequestFlag() &&
             (!FetchUtils::isCorsSafelistedMethod(m_orgProxy->method()) ||
              nwd->hasCorsUnsafeRequestHeaderNames))) {
            m_orgProxy->setResponseTainting(ResponseTainting::Cors);
            nwd->corsFlag = true;
            nwd->corsPreflightFlag = true;
        } else {
            m_orgProxy->setResponseTainting(ResponseTainting::Cors);
            nwd->corsFlag = true;
        }
    }

    fillHeadersWithClientHeaders(headers);
    fillHeadersWithGeneralHeaders(headers);
    nwd->httpTransaction->setUseHttp2(m_orgProxy->webBase()->useHttp2());
    nwd->httpTransaction->setFollowsRedirects(
        m_orgProxy->requestData()->m_redirect == RequestRedirect::Follow);
    // curl follows redirects itself, so keep them off plain http too.
    // shortcut: this also refuses a redirect to http://localhost; check each
    // hop's URL once the engine follows redirects.
    nwd->httpTransaction->setHTTPSRedirectsOnly(blockMixedContent);
    ResourceURL* referrer = m_orgProxy->referrer();
    nwd->httpTransaction->setSameOriginReferrerPolicy(
        referrer && referrer->isReferrerURL() &&
        referrer->asReferrerURL()->policy() == ReferrerPolicy::SameOrigin);
    {
        std::string entityBody;
        if (m_orgProxy->hasBinaryRequestBody()) {
            entityBody = m_orgProxy->binaryRequestBody();
        } else {
            entityBody = body->toUTF8NonGCString();
        }
#if defined(STARFISH_ENABLE_CDP)
        m_orgProxy->startDocumentXHRObservation(entityBody);
        nwd->documentFetchObservation = m_orgProxy->m_documentFetchObservation;
        // The disk cache keeps decoded data, not the encoded entity length.
        if (!allowCache && nwd->documentFetchObservation &&
            !nwd->documentFetchObservation->isXHR &&
            m_orgProxy->isSameOriginRequest()) {
            nwd->httpTransaction->measureEncodedResponseBody();
        }
#endif
        // Fetch sends a URL's username and password only for a request that
        // includes credentials, and curl would send them up front whatever
        // the mode, so they are left out of the URL curl gets otherwise.
        // https://fetch.spec.whatwg.org/#http-network-or-cache-fetch
        // shortcut: an included URL credential still goes out before any 401
        // rather than in answer to one; move it to the 401 retry once the
        // engine handles authentication challenges itself.
        ResourceURL* url = m_orgProxy->url();
        if (!includeCredentials &&
            (!url->username()->isEmpty() || !url->password()->isEmpty())) {
            url = url->setUsername(String::emptyString)
                      ->setPassword(String::emptyString);
        }
        nwd->httpTransaction->setHTTPRequest(HTTPRequest::create(
            url->urlString()->toUTF8NonGCString(),
            m_orgProxy->url()->host()->toUTF8NonGCString(),
            m_orgProxy->method()->toUTF8NonGCString(), headers,
            std::move(entityBody), includeCredentials));
    }
    nwd->httpTransaction->httpRequest().setUnsafeRequestHeaderNames(
        unsafeHeaders);
    nwd->httpTransaction->setTimeout(
        static_cast<unsigned long>(m_orgProxy->m_timeout));
    nwd->httpTransaction->setProxyURL(m_orgProxy->webBase()->proxyURL());
    nwd->httpTransaction->setProgressCallbackAndData(curlProgressCallback, nwd);
    nwd->httpTransaction->setWriteHeaderCallbackAndData(curlWriteHeaderCallback,
                                                        nwd);
    nwd->httpTransaction->setWriteCallbackAndData(curlWriteCallback, nwd);

    if (m_orgProxy->method()->equals("PUT")) {
        nwd->readptrToUpload =
            nwd->httpTransaction->httpRequest().entityBody().data();
        nwd->sizeleftToUpload =
            nwd->httpTransaction->httpRequest().entityBody().length();
        nwd->httpTransaction->setUploadBufferDataCallbackAndData(
            curlUploadBufferDataCallback, nwd);
    }

    if (nwd->curlMultiRequestData) {
        NetworkSharedResourceManager::getInstance()
            ->startMultiRequestThreadIfNeeds(
                m_orgProxy->webBase()->messageLoop(),
                nwd->httpTransaction->httpRequest().baseURL());
    }

    if (m_orgProxy->isSync()) {
        nwd->helper = new SyncNetworkWorkHelper();
        worker(nwd);
    } else {
        auto& header = headers.headerMap();
        auto pos = std::find_if(
            header.begin(), header.end(),
            [](const std::unordered_map<std::string, std::string>::value_type&
                   o) { return o.second == "text/event-stream"; });

        if (pos != header.end()) {
            nwd->helper = new AsyncNetworkWorkHelper();
            Thread* t = new Thread(m_orgProxy->webBase()->threadPool());
            t->run(
                m_orgProxy->webBase()->messageLoop(),
                [](void* data) -> void* {
                    NetworkURLWorkerData* d = (NetworkURLWorkerData*)data;
                    NetworkURLResourceRequestJobDelegate::worker(d);
                    return nullptr;
                },
                nwd);
        } else {
            nwd->helper = new AsyncNetworkWorkHelper();
            m_orgProxy->webBase()->threadPool()->addWork(
                m_orgProxy->executionContext(),
                NetworkURLResourceRequestJobDelegate::worker, nwd, true);
        }
    }
}

static std::string buildAcceptLanguageHeader(const std::string& locale)
{
    std::string primary = locale;
    std::replace(primary.begin(), primary.end(), '_', '-');

    if (primary.empty()) {
        return "en-US,en;q=0.9";
    }

    if (primary == "en-US") {
        return "en-US,en;q=0.9";
    } else if (primary == "en") {
        return "en,en-US;q=0.9";
    }

    std::string result = primary;
    size_t hyphen = primary.find('-');
    if (hyphen != std::string::npos) {
        std::string baseLang = primary.substr(0, hyphen);
        result += "," + baseLang + ";q=0.9";
        if (baseLang != "en") {
            result += ",en-US;q=0.8,en;q=0.7";
        } else {
            result += ",en-US;q=0.8";
        }
    } else {
        result += ",en-US;q=0.9,en;q=0.8";
    }

    return result;
}

void NetworkURLResourceRequestJobDelegate::fillHeadersWithGeneralHeaders(
    HTTPHeaderMap& headers)
{
    // Set General header
    //  * Cache-Control, Connection, Date, Pragma, Trailer, Transfer-Encoding,
    //  * Upgrade, Via, Warning ...
    headers.append(HTTPHeaderMap::kConnection, "keep-alive");
}

void NetworkURLResourceRequestJobDelegate::fillHeadersWithClientHeaders(
    HTTPHeaderMap& headers)
{
    // Set Client Request header
    //  * Accept, Accept-Charset, Accept-Encoding, Accept-Language,
    //  * Authorization, Cookie, Expect, From, Host, If-Match,
    //  * Max-Forwards, Origin, Proxy-Authorization, Range, Referer, TE,
    //  * User-Agent ...

    bool hasAcceptLanguage = false;
    auto it = headers.headerMap().begin();
    for (; it != headers.headerMap().end(); ++it) {
        if (StringUtils::equalsIgnoreCase(it->first,
                                          HTTPHeaderMap::kAcceptLanguage)) {
            hasAcceptLanguage = true;
            break;
        }
    }

    if (!hasAcceptLanguage) {
        headers.headerMap()[HTTPHeaderMap::kAcceptLanguage] =
            buildAcceptLanguageHeader(m_orgProxy->webBase()->locale());
    }

    headers.append(HTTPHeaderMap::kUserAgent,
                   m_orgProxy->webBase()->userAgent()->toUTF8NonGCString());

    headers.append(HTTPHeaderMap::kHost,
                   m_orgProxy->url()->host()->toUTF8NonGCString());

    // Only a CORS or WebSocket request, or one whose method is neither GET
    // nor HEAD, carries Origin; servers treat it as the mark of such a
    // request and may refuse a plain image fetch that has it.
    // https://fetch.spec.whatwg.org/#append-a-request-origin-header
    RequestMode mode = m_orgProxy->requestMode();
    String* method = m_orgProxy->method();
    bool carriesOrigin = mode == RequestMode::CORS ||
                         mode == RequestMode::Websocket ||
                         !(method->equals("GET") || method->equals("HEAD"));
    if (carriesOrigin && !m_orgProxy->isSameOriginRequest()) {
        headers.append(HTTPHeaderMap::kOrigin, m_orgProxy->executionContext()
                                                   ->webOrigin()
                                                   ->serialize()
                                                   ->toUTF8NonGCString());
    }

    auto it2 = headers.find(HTTPHeaderMap::kReferer);
    if (it2 == headers.headerMap().end() && m_orgProxy->referrer()) {
        ResourceURL* rUrl = m_orgProxy->referrer();
        String* rString;
        if (rUrl->isReferrerURL()) {
            rString = rUrl->asReferrerURL()->referrerString(m_orgProxy->url());
        } else {
            rString = (new ReferrerURL(rUrl, ReferrerPolicy::Empty))
                          ->referrerString(m_orgProxy->url());
        }
        if (!rString->isEmpty()) {
            headers.append(HTTPHeaderMap::kReferer,
                           rString->toUTF8NonGCString());
        }
    }
}

#ifdef STARFISH_ENABLE_HTTPCACHE
void NetworkURLResourceRequestJobDelegate::fillHeadersWithCachedEntry(
    HTTPHeaderMap& headers, HTTPCacheEntry* cachedEntry)
{
    // * If-Modified-Since, If-None-Match, If-Range, If-Unmodified-Since
    if (!cachedEntry->shouldReValidate()) {
        return;
    }

    // If-Modified-Since = lastModified or HTTP-date
    // When used for cache updates, a cache will typically use the value of
    // the cached message's Last-Modified field to generate the field value
    // of If-Modified-Since.  This behavior is most interoperable for cases
    // where clocks are poorly synchronized or when the server has chosen to
    // only honor exact timestamp matches (due to a problem with
    // Last-Modified dates that appear to go "back in time" when the origin
    // server's clock is corrected or a representation is restored from an
    // archived backup).  However, caches occasionally generate the field
    // value based on other data, such as the Date header field of the
    // cached message or the local clock time that the message was received,
    // particularly when the cached message does not contain a Last-Modified
    // field.
    std::string value;
    HTTPFreshnessInfo info = cachedEntry->httpFreshnessInfo();

    if (info.lastModified) {
        std::string value =
            timeToUTCString(
                m_orgProxy->executionContext()->scriptBindingInstance(),
                info.lastModified * 1000)
                ->toUTF8NonGCString();
        headers.append(HTTPHeaderMap::kIfModifiedSince, value);
    } else if (info.date) {
        std::string value =
            timeToUTCString(
                m_orgProxy->executionContext()->scriptBindingInstance(),
                info.date * 1000)
                ->toUTF8NonGCString();
        headers.append(HTTPHeaderMap::kIfModifiedSince, value);
    }

    if (info.etag.size()) {
        headers.append(HTTPHeaderMap::kIfNoneMatch, info.etag);
    }
}
#endif

#ifdef STARFISH_ENABLE_NETWORK_PROFILING
class NetworkProifileRAIILogger {
public:
    NetworkProifileRAIILogger(NetworkURLWorkerData* nwd)
        : nwd(nwd)
    {
        if (nwd->httpTransaction) {
            STARFISH_LOG_INFO(
                "[NETWORK_PROFILING] Start network request %s at %dms",
                nwd->httpTransaction->httpRequest().url().data(),
                (int)(timestamp() - g_profilingBaseTime));
        }
    }

    ~NetworkProifileRAIILogger()
    {
        if (nwd->httpTransaction) {
            STARFISH_LOG_INFO(
                "[NETWORK_PROFILING] End network request %s at %dms",
                nwd->httpTransaction->httpRequest().url().data(),
                (int)(timestamp() - g_profilingBaseTime));
        }
    }

    NetworkURLWorkerData* nwd;
};

#endif

void* NetworkURLResourceRequestJobDelegate::worker(void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
#ifdef STARFISH_ENABLE_NETWORK_PROFILING
    NetworkProifileRAIILogger logger(nwd);
#endif

    if (nwd->corsPreflightFlag) {
        ResourceRequest* request = nwd->request;
        Locker<Mutex> locker(*request->m_mutex);
        // https://fetch.spec.whatwg.org/#concept-http-fetch
        if ((!FetchUtils::isCorsSafelistedMethod(request->method()) ||
             request->useCorsPreflightFlag()) ||
            nwd->hasCorsUnsafeRequestHeaderNames) {
            nwd->needsToSendPreflightRequest = true;

            // https://fetch.spec.whatwg.org/#cors-preflight-fetch-0
            request->m_preflightRequestData->m_url =
                request->m_requestData->m_url;
            request->m_preflightRequestData->m_destination =
                request->m_requestData->m_destination;
            request->m_preflightRequestData->m_referrer =
                request->m_requestData->m_referrer;
        }
    }

#ifdef STARFISH_ENABLE_HTTPCACHE
    if (!nwd->cachedEntry || (nwd->cachedEntry->shouldReValidate())) {
        return networkWorker(data);
    } else {
        return httpCacheWorker(data);
    }
#else
    return networkWorker(data);
#endif
}

int NetworkURLResourceRequestJobDelegate::curlProgressCallback(
    void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t ultotal,
    curl_off_t ulnow)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)clientp;
    ResourceRequest* request = nwd->request;
    if (nwd->isAborted) {
        return 1;
    }

    Locker<Mutex> locker(*request->m_mutex);
    request->m_loaded = static_cast<uint32_t>(dlnow);
    request->m_total = static_cast<uint32_t>(dltotal);
    return 0;
}

size_t NetworkURLResourceRequestJobDelegate::curlWriteCallback(void* ptr,
                                                               size_t size,
                                                               size_t nmemb,
                                                               void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    ResourceRequest* request = nwd->request;
    if (nwd->isAborted) {
        return 0;
    }

    size_t realSize = size * nmemb;
    {
        Locker<Mutex> locker(*request->m_mutex);
        if (nwd->isAborted) {
            return 0;
        }

        if (nwd->httpTransaction->inPreflightRequest()) {
            return realSize;
        }

        // curl never hands over the body of a redirect it follows.
        if (!curlFollowedLastHop(nwd)) {
            nwd->isAborted = true;
            return 0;
        }

        auto& target =
            request->isSync() ? request->response() : nwd->pendingResponseData;
        prepareResponseBodyOnce(nwd, target);
        if (exceedsDecodedResponseLimit(nwd, realSize)) {
            nwd->isAborted = true;
            return 0;
        }
        appendResponseData(nwd, target, (const char*)ptr, realSize);

        if (!request->isSync() &&
            request->m_pendingOnProgressEventIdlerHandle ==
                MessageLoopInvalidID) {
            request->m_pendingOnProgressEventIdlerHandle =
                request->webBase()
                    ->messageLoop()
                    ->addIdlerWithNoGCRootingInOtherThread(
                        nullptr,
                        [](size_t handle, void* data) {
                            NetworkURLWorkerData* nwd =
                                (NetworkURLWorkerData*)data;
                            ResourceRequest* request = nwd->request;
                            MicroTaskExecutionManager microTaskExecutionManager(
                                request->executionContext()
                                    ->scriptBindingInstance()
                                    ->engineInstance());
                            {
                                Locker<Mutex> locker(*request->m_mutex);
                                {
                                    STARFISH_ASSERT(
                                        handle ==
                                        request
                                            ->m_pendingOnProgressEventIdlerHandle);
                                    request
                                        ->m_pendingOnProgressEventIdlerHandle =
                                        MessageLoopInvalidID;
                                }
                                if (!request->isSync()) {
                                    flushPendingResponseData(nwd);
                                }
                            }

                            request->changeReadyState(ReadyState::Loading,
                                                      true);
                            request->changeProgress(ProgressState::Progress,
                                                    true);

                            if (request->m_abortRequestState !=
                                AbortRequestType::NoPendingRequest) {
                                nwd->isAborted = true;
                                nwd->needsToHandleError =
                                    (request->m_abortRequestState ==
                                     AbortRequestType::AbortWithError)
                                        ? true
                                        : false;
                                request->m_responseData->m_status = 0;
                                request->m_abortRequestState =
                                    AbortRequestType::NoPendingRequest;
                            }
                        },
                        nwd);
        }
    }
    if (!request->isSync()) {
        return realSize;
    }

    // A synchronous request runs on the context thread, and event handlers
    // may open() and send() it again, which takes the lock, so they run
    // without it.
    request->changeReadyState(ReadyState::Loading, true);
    request->changeProgress(ProgressState::Progress, true);

    if (request->m_abortRequestState != AbortRequestType::NoPendingRequest) {
        nwd->isAborted = true;
        nwd->needsToHandleError =
            (request->m_abortRequestState == AbortRequestType::AbortWithError)
                ? true
                : false;
        request->m_responseData->m_status = 0;
        request->m_abortRequestState = AbortRequestType::NoPendingRequest;
        return 0;
    }
    return realSize;
}

// https://fetch.spec.whatwg.org/#cors-preflight-fetch-0
// Caution : Use in curlWriteHeaderCallback only
static bool checkCORSPreflight(NetworkURLWorkerData* nwd)
{
    // TODO: 'Access-Control-Max-Age' and CORS-preflight cache
    const auto request = nwd->request;
    const auto& resHeaders = nwd->httpTransaction->httpResponse().headers();

    std::vector<std::string> methods;
    bool ret1 = resHeaders.extractHeaderListValues(
        methods, HTTPHeaderMap::kAccessControlAllowMethods);

    std::vector<std::string> headerNames;
    bool ret2 = resHeaders.extractHeaderListValues(
        headerNames, HTTPHeaderMap::kAccessControlAllowHeaders);

    if (ret1 == false || ret2 == false) {
        return false;
    }
    std::string requestMethod = request->method()->toUTF8NonGCString();
    if (methods.size() == 0 && request->useCorsPreflightFlag()) {
        methods.push_back(requestMethod);
    }
    bool hasRequestMethod = false;
    bool hasWildCard = false;
    bool isCorsSafelistedMethod =
        StringUtils::equalsIgnoreCase("GET", requestMethod) ||
        StringUtils::equalsIgnoreCase("POST", requestMethod) ||
        StringUtils::equalsIgnoreCase("HEAD", requestMethod);

    for (const auto& method : methods) {
        if (StringUtils::equalsIgnoreCase(requestMethod, method)) {
            hasRequestMethod = true;
        }
        if (method == "*") {
            hasWildCard = true;
        }
    }
    if (request->webBase()->getWebSecurityMode() ==
        LWE::WebSecurityMode::Enable) {
        if ((!hasRequestMethod && !isCorsSafelistedMethod) &&
            ((request->requestCredentials() == RequestCredentials::Include) ||
             !hasWildCard)) {
            STARFISH_LOG_WARN(
                "Failed to load %s : Request doesn't pass CORS Preflight "
                "request, "
                "please check %s header in reponse",
                nwd->httpTransaction->httpRequest().url().data(),
                HTTPHeaderMap::kAccessControlAllowMethods);
            return false;
        }
    }

    auto unsafeNames =
        nwd->httpTransaction->httpRequest().unsafeRequestHeaderNames();

    bool hasUnsafeName = unsafeNames.size() == 0;
    for (const auto& unsafeName : unsafeNames) {
        hasUnsafeName = false;
        for (const auto& name : headerNames) {
            if (StringUtils::equalsIgnoreCase(unsafeName, name)) {
                hasUnsafeName = true;
                break;
            }
        }
        if (!hasUnsafeName) {
            break;
        }
    }

    bool hasWildCardHeaderValue = unsafeNames.size() == 0;
    for (const auto& name : headerNames) {
        if (name == "*") {
            hasWildCardHeaderValue = true;
            break;
        }
    }

    if (request->webBase()->getWebSecurityMode() ==
        LWE::WebSecurityMode::Enable) {
        if (!hasUnsafeName &&
            ((request->requestCredentials() == RequestCredentials::Include) ||
             !hasWildCardHeaderValue)) {
            STARFISH_LOG_WARN(
                "Failed to load %s : Request doesn't pass CORS Preflight "
                "request, "
                "please check %s header in reponse",
                nwd->httpTransaction->httpRequest().url().data(),
                HTTPHeaderMap::kAccessControlAllowHeaders);
            return false;
        }
    }

    return true;
}

// Serializes url's scheme, host and port ("" if unparsable) with curl's
// parser, as this runs on the network thread and must stay off the GC heap.
// A relative url is resolved against base.
static std::string curlURLOrigin(const char* url, const char* base = nullptr)
{
    std::string origin;
#if LIBCURL_VERSION_NUM < 0x073E00
    // No URL API before 7.62: an empty origin taints every redirect "cors".
    return origin;
#else
    CURLU* handle = curl_url();
    if ((!base || curl_url_set(handle, CURLUPART_URL, base, 0) == CURLUE_OK) &&
        curl_url_set(handle, CURLUPART_URL, url, 0) == CURLUE_OK) {
        const CURLUPart parts[] = { CURLUPART_SCHEME, CURLUPART_HOST,
                                    CURLUPART_PORT };
        for (CURLUPart part : parts) {
            char* value = nullptr;
            if (curl_url_get(handle, part, &value, CURLU_DEFAULT_PORT) !=
                CURLUE_OK) {
                origin.clear();
                break;
            }
            origin += value;
            origin += '|';
            curl_free(value);
        }
    }
    curl_url_cleanup(handle);
    std::transform(origin.begin(), origin.end(), origin.begin(), ::tolower);
    return origin;
#endif
}

// Sets the CORS flag when the URL curl is currently fetching is not same
// origin with the initial URL. Caution : Use in curlWriteHeaderCallback only
static void taintIfEffectiveURLIsCrossOrigin(NetworkURLWorkerData* nwd)
{
    if (nwd->corsFlag) {
        return;
    }
    char* effectiveURL = nwd->httpTransaction->effectiveURL();
    std::string initialOrigin =
        curlURLOrigin(nwd->httpTransaction->httpRequest().url().data());
    if (!effectiveURL || initialOrigin.empty() ||
        initialOrigin != curlURLOrigin(effectiveURL)) {
        nwd->corsFlag = true;
    }
}

// Whether the Location of the redirect response being received leads off
// the initial URL's origin (an unparsable one counts as leaving).
// Caution : Use in curlWriteHeaderCallback only, on a redirect response
static bool redirectLeavesInitialOrigin(HTTPTransaction* transaction,
                                        const std::string& location)
{
    char* effectiveURL = transaction->effectiveURL();
    std::string initialOrigin =
        curlURLOrigin(transaction->httpRequest().url().data());
    return !effectiveURL || initialOrigin.empty() ||
           initialOrigin != curlURLOrigin(location.data(), effectiveURL);
}

// A redirect from a URL off the request's origin to yet another origin
// taints the request's origin. A request that started on its own origin has
// no Origin header, and its origin is the initial URL's.
// https://fetch.spec.whatwg.org/#http-redirect-fetch
// Caution : Use in curlWriteHeaderCallback only, on a redirect response
static void taintOriginIfRedirectCrossesOrigins(NetworkURLWorkerData* nwd,
                                                const std::string& location)
{
    HTTPTransaction* transaction = nwd->httpTransaction.get();
    char* effectiveURL = transaction->effectiveURL();
    if (!effectiveURL) {
        return;
    }
    const auto& reqHeaders = transaction->httpRequest().headers().headerMap();
    auto originHeader = reqHeaders.find(HTTPHeaderMap::kOrigin);
    std::string requestOrigin =
        originHeader != reqHeaders.end()
            ? curlURLOrigin(originHeader->second.data())
            : curlURLOrigin(transaction->httpRequest().url().data());
    std::string currentOrigin = curlURLOrigin(effectiveURL);
    if (requestOrigin != currentOrigin &&
        currentOrigin != curlURLOrigin(location.data(), effectiveURL)) {
        transaction->taintOriginForRemainingRedirects();
    }
}

// Fetch includes credentials in a "same-origin" request only while its
// response tainting is "basic", so they are dropped for every hop after the
// chain leaves the request's origin, even one that returns there.
// https://fetch.spec.whatwg.org/#http-network-or-cache-fetch
// Caution : Use in curlWriteHeaderCallback only, on a redirect response
static void excludeCredentialsIfRedirectLeavesOrigin(NetworkURLWorkerData* nwd)
{
    ResourceRequest* request = nwd->request;
    if (request->requestCredentials() == RequestCredentials::Include ||
        bypassesCors(request)) {
        return;
    }
    HTTPTransaction* transaction = nwd->httpTransaction.get();
    std::string location = transaction->httpResponse().lastLocation();
    if (location.empty()) {
        return; // curl does not follow a redirect without Location.
    }
    if (nwd->corsFlag || redirectLeavesInitialOrigin(transaction, location)) {
        transaction->excludeCredentialsFromRemainingRedirects();
    }
}

// https://fetch.spec.whatwg.org/#concept-cors-check
// Caution : Use in curlWriteHeaderCallback only
static bool checkCors(NetworkURLWorkerData* nwd)
{
    const auto request = nwd->request;
    const auto& reqHeaders =
        nwd->httpTransaction->httpRequest().headers().headerMap();
    const auto& resHeaders =
        nwd->httpTransaction->httpResponse().headers().headerMap();

    if (request->webBase()->getWebSecurityMode() ==
        LWE::WebSecurityMode::Disable) {
        return true;
    }

    auto origin = resHeaders.find(HTTPHeaderMap::kAccessControlAllowOrigin);
    if (origin == resHeaders.end()) {
        STARFISH_LOG_WARN(
            "Failed to load %s : request doesn't pass CORS check, please "
            "check %s header in reponse",
            nwd->httpTransaction->httpRequest().url().data(),
            HTTPHeaderMap::kAccessControlAllowOrigin);
        return false;
    }

    // A request whose credentials mode is not "include" reaches here
    // without credentials, as a redirect off its origin excluded them.
    bool credentialed =
        request->requestCredentials() == RequestCredentials::Include;
    if (!credentialed && origin->second == "*") {
        return true;
    }

    // The origin in request header was serialized
    auto serializedRequestOrigin = reqHeaders.find(HTTPHeaderMap::kOrigin);
    if (serializedRequestOrigin == reqHeaders.end() ||
        serializedRequestOrigin->second != origin->second) {
        STARFISH_LOG_WARN(
            "Failed to load %s : request doesn't pass CORS check, please "
            "check %s header in reponse",
            nwd->httpTransaction->httpRequest().url().data(),
            HTTPHeaderMap::kAccessControlAllowOrigin);
        return false;
    }

    if (!credentialed) {
        return true;
    }

    auto credentials =
        resHeaders.find(HTTPHeaderMap::kAccessControlAllowCredentials);
    if (credentials != resHeaders.end() && credentials->second == "true") {
        return true;
    }
    STARFISH_LOG_WARN(
        "Failed to load %s : request doesn't pass CORS check, please "
        "check %s header in reponse",
        nwd->httpTransaction->httpRequest().url().data(),
        HTTPHeaderMap::kAccessControlAllowCredentials);

    return false;
}

size_t NetworkURLResourceRequestJobDelegate::curlWriteHeaderCallback(
    void* ptr, size_t size, size_t nmemb, void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    ResourceRequest* request = nwd->request;

    std::unique_lock<Mutex> locker(*request->m_mutex);
    nwd->httpTransaction->updateTransactionStatus();
    size_t realSize = size * nmemb;
    std::string rawHeader(static_cast<const char*>(ptr), realSize);

    request->m_responseData->m_status =
        nwd->httpTransaction->httpResponse().responseCode();

    HTTPResponse& response = nwd->httpTransaction->httpResponse();
    bool isEndOfHeaders =
        rawHeader.compare("\r\n") == 0 || rawHeader.compare("\n") == 0;
    // A 3xx response is a redirect only when it has a Location, which curl
    // follows; without one it is the final response like any other, and so it
    // is when the request's redirect mode is not "follow".
    // https://fetch.spec.whatwg.org/#http-redirect-fetch
    // This guesses what curl does; curlFollowedLastHop() checks the guess.
    auto location = response.headers().find(HTTPHeaderMap::kLocation);
    bool isRedirect =
        request->requestData()->m_redirect == RequestRedirect::Follow &&
        response.isRedirectionResponseStatus() && isEndOfHeaders &&
        location != response.headers().headerMap().end() &&
        !location->second.empty();

    // The CORS check applies to every final (non-1xx, non-redirect) response;
    // https://fetch.spec.whatwg.org/#concept-cors-check
    if (request->m_responseData->m_status >= HTTPStatusCode::HTTP_STATUS_OK &&
        !isRedirect) {
        if (isEndOfHeaders) {
            // A redirect to another origin taints the response "cors";
            // https://fetch.spec.whatwg.org/#http-redirect-fetch
            if (request->m_responseData->m_redirected) {
                taintIfEffectiveURLIsCrossOrigin(nwd);
                // A redirected cross-origin request stays "cors" too, even
                // when it lands back on the requester's origin.
                request->m_responseData->m_corsTainted = nwd->corsFlag;
            }
            if (nwd->corsFlag && !bypassesCors(request) &&
                !request->isNoCorsFetch()) {
                bool allowed = true;
                if (checkCors(nwd)) {
                    if (nwd->httpTransaction->inPreflightRequest()) {
                        if (!checkCORSPreflight(nwd)) {
                            allowed = false;
                        }
                    }
                } else {
                    allowed = false;
                }
                if (!allowed) {
                    nwd->isAborted = true;
                    nwd->needsToHandleError = true;
                }
                request->m_responseData->m_passedCorsCheck = allowed;
            }
            // Without a redirect of its own it keeps the one that a service
            // worker's response made before.
            auto lastLocation =
                nwd->httpTransaction->httpResponse().lastLocation();
            if (lastLocation.size() > 0) {
                request->m_lastLocation = lastLocation;
                char* effectiveURL = nwd->httpTransaction->effectiveURL();
                if (effectiveURL != nullptr) {
                    request->setLastEffectiveURL(effectiveURL);
                }
            }

            auto& headers =
                request->m_responseHeaders->httpHeaderMap()->headerMap();
            // TODO : Refactor HTTPTransction using RequestData, ResponseData,
            // HeadersData
            headers = std::move(
                nwd->httpTransaction->httpResponse().headers().headerMap());

#if defined(STARFISH_ENABLE_CDP)
            auto observer = nwd->documentFetchObservation;
            const int status = response.responseCode();
            // Only report the final response of a chain that stayed on the
            // initial origin. If curl did not follow the last Location, the
            // transport rejects the response rather than exposing unchecked
            // headers. Cache revalidation and auth blocks are not final.
            if (observer && !nwd->isAborted && !nwd->corsFlag &&
                curlFollowedLastHop(nwd) &&
                !nwd->httpTransaction->inPreflightRequest() && status != 304 &&
                status != 401 && status != 407) {
                const char* effectiveURL = nwd->httpTransaction->effectiveURL();
                if (effectiveURL && !std::strncmp(effectiveURL, "http://", 7)) {
                    {
                        std::lock_guard<std::mutex> lock(observer->mutex);
                        if (observer->sealed || observer->captured) {
                            return realSize;
                        }
                        // Even a skipped final block must not be replaced by
                        // a later trailer or duplicate observation.
                        observer->captured = true;
                        constexpr size_t maxSnapshotBytes = 64 * 1024;
                        constexpr size_t maxHeaders = 128;
                        // Include the map node, string terminators and a fixed
                        // allowance for allocations, not just payload bytes.
                        constexpr size_t entryCost =
                            sizeof(std::pair<const std::string, std::string>) +
                            8 * sizeof(void*) + 2;
                        size_t remaining =
                            maxSnapshotBytes - sizeof(DocumentFetchHeaders) - 1;
                        auto charge = [&remaining](size_t bytes) {
                            if (bytes > remaining) {
                                return false;
                            }
                            remaining -= bytes;
                            return true;
                        };
                        if (headers.size() > maxHeaders ||
                            !charge(std::strlen(effectiveURL))) {
                            return realSize;
                        }
                        for (const auto& entry : headers) {
                            if (!charge(entryCost) ||
                                !charge(entry.first.size()) ||
                                !charge(entry.second.size())) {
                                return realSize;
                            }
                        }
                        auto snapshot = DocumentFetchHeaders::reserve(
                            observer->receiver, maxSnapshotBytes - remaining);
                        if (!snapshot) {
                            return realSize;
                        }
                        try {
                            snapshot->url = effectiveURL;
                            snapshot->headers.insert(headers.begin(),
                                                     headers.end());
                        } catch (const std::bad_alloc&) {
                            return realSize;
                        }
                        snapshot->status = status;
                        snapshot->timestamp = (double)longTickCount();
                        observer->pending = std::move(snapshot);
                    }
                    locker.unlock();
                    DocumentFetchObservation::schedule(std::move(observer));
                }
            }
#endif
        } else {
            nwd->httpTransaction->didReceiveHeader(rawHeader);
            if (response.isRedirectionResponseStatus()) {
                nwd->httpTransaction->updateLastLocationIfNeeds(rawHeader);
            }
        }
    } else if (isRedirect) {
        // A redirect is fetched again through main fetch, so a "same-origin"
        // request fails instead of following it to another origin.
        // https://fetch.spec.whatwg.org/#http-redirect-fetch
        if (request->requestMode() == RequestMode::SameOrigin &&
            request->webBase()->getWebSecurityMode() !=
                LWE::WebSecurityMode::Disable &&
            redirectLeavesInitialOrigin(nwd->httpTransaction.get(),
                                        location->second)) {
            return 0;
        }
#ifdef STARFISH_WINDOWS
        if (!nwd->httpTransaction->redirectKeepsSystemProxy(location->second)) {
            return 0;
        }
#endif
        nwd->redirectCountAtHop = nwd->httpTransaction->redirectCount();
#ifdef STARFISH_ENABLE_HTTPCACHE
        if (nwd->cachedEntry) {
            nwd->httpTransaction->excludeValidatorsFromRemainingRedirects();
        }
#endif
        request->m_responseData->m_redirected = true;
        // Once a hop has left the initial origin the response stays "cors",
        // even if the chain returns there (A -> B -> A).
        taintIfEffectiveURLIsCrossOrigin(nwd);
        // A "cors"-tainted redirect response is CORS-checked like a final
        // one, so a hop off the request's origin cannot pass the request on
        // without consent. https://fetch.spec.whatwg.org/#http-fetch
        if (nwd->corsFlag && !bypassesCors(request) &&
            !request->isNoCorsFetch() && !checkCors(nwd)) {
            return 0;
        }
        taintOriginIfRedirectCrossesOrigins(nwd, location->second);
        excludeCredentialsIfRedirectLeavesOrigin(nwd);
        // curl follows the Location. Until the final response's header block
        // above recomputes it, the response is tainted, so a chain that ends
        // without one is never judged same-origin.
        request->m_responseData->m_corsTainted = true;
        // The hop's headers are not the final response's.
        response.headers().clear();
    }

    return realSize;
}

size_t NetworkURLResourceRequestJobDelegate::curlUploadBufferDataCallback(
    void* ptr, size_t size, size_t nmemb, void* data)
{
    NetworkURLWorkerData* nwd = (NetworkURLWorkerData*)data;
    ResourceRequest* request = nwd->request;

    if (nwd->isAborted) {
        return 0;
    }

    Locker<Mutex> locker(*request->m_mutex);

    size_t bufferSize = size * nmemb;
    if (nwd->sizeleftToUpload) {
        size_t copyThisMuch = nwd->sizeleftToUpload;
        if (copyThisMuch > bufferSize) {
            copyThisMuch = bufferSize;
        }
        memcpy(ptr, nwd->readptrToUpload, copyThisMuch);
        nwd->readptrToUpload += copyThisMuch;
        nwd->sizeleftToUpload -= copyThisMuch;
        return copyThisMuch;
    }
    return 0;
}
} // namespace Starfish
