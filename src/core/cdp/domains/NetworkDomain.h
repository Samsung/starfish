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

#if defined(STARFISH_ENABLE_CDP) && !defined(__StarfishCDPNetworkDomain__)
#define __StarfishCDPNetworkDomain__

#include "../CDPDomain.h"
#include <map>
#include <string>

#include "rapidjson/document.h"
#include <map>
#include <memory>
#include <mutex>

namespace Starfish {

class CDPDispatcher;
class CDPCommand;
class CDPSession;
class WebView;
class Resource;
class ResourceRequest;
enum class ProgressState;
enum class CDPResponseBodyEncoding : uint8_t;
class Document;
class NetworkDomain;
class IMessageLoop;

struct DocumentFetchReceiver {
    std::mutex mutex;
    IMessageLoop* loop;
    NetworkDomain* domain;
    size_t pendingHeaderBytes = 0;
    size_t pendingHeaderCount = 0;
};

class DocumentFetchHeaders {
public:
    static std::unique_ptr<DocumentFetchHeaders> reserve(
        const std::weak_ptr<DocumentFetchReceiver>& receiver, size_t cost);
    ~DocumentFetchHeaders();
    DocumentFetchHeaders(const DocumentFetchHeaders&) = delete;
    DocumentFetchHeaders& operator=(const DocumentFetchHeaders&) = delete;

    int status;
    double timestamp;
    std::string url;
    std::map<std::string, std::string> headers;

private:
    DocumentFetchHeaders(std::shared_ptr<DocumentFetchReceiver> receiver,
                         size_t cost);
    std::shared_ptr<DocumentFetchReceiver> m_receiver;
    size_t m_cost;
};

// Plain transfer state; the worker never dereferences the main-thread receiver.
struct DocumentFetchObservation {
    std::weak_ptr<DocumentFetchReceiver> receiver;
    std::string sessionId;
    std::string targetId;
    std::string frameId;
    std::string loaderId;
    uint64_t connectionId;
    uint64_t generation;
    uint32_t requestNumber;
    std::mutex mutex;
    std::unique_ptr<DocumentFetchHeaders> pending;
    bool sealed = false;
    bool captured = false;
    bool reported = false; // Main thread only.
    // Set on the main thread after the transport completes.
    Optional<uint64_t> encodedBodyLength;
    CDPResponseBodyEncoding encoding{};
    bool isXHR = false;

    static void deliver(const std::shared_ptr<DocumentFetchObservation>&);
    static void schedule(std::shared_ptr<DocumentFetchObservation>);
    void discardHeaders();
};

// This request owns no session pointer; a later phase must revalidate all
// three values against the live target and connection before using them.
struct DocumentRequestToken : public gc {
    uint64_t connectionId;
    uint64_t generation;
    uint64_t durableGeneration;
    uint32_t requestNumber;
};

// The host of an origin or URL string ("http://127.0.0.1:8770" ->
// "127.0.0.1"), or "" when there is none.
std::string urlHost(const std::string& url);

class NetworkDomain : public CDPDomain {
public:
    explicit NetworkDomain(CDPDispatcher* d);
    ~NetworkDomain() override;
    void processMessage(CDPCommand& cmd, const std::string& method) override;
    void resetConnection() override;
    void revokeDurableResponses(CDPSession& session);
    void disposeDurableContext(const std::string& browserContextId);
    void detachDurableBrowserRoot();

    static bool isOffline(Document* document);
    static bool blockOfflineFetch(Document* document, ResourceRequest* request);
    Optional<DocumentRequestToken*> onDocumentFetchWillBeSent(
        Document* document, ResourceRequest* request, bool hasBlobBody,
        Optional<String*> clonedText);
    Optional<DocumentRequestToken*> onDocumentXHRWillBeSent(
        Document* document, ResourceRequest* request,
        const std::string& postData);
    void onDocumentXHRTerminal(Document* document,
                               const DocumentRequestToken& token,
                               ProgressState outcome, size_t encodedDataLength);
    void onDocumentFetchFinished(Document* document,
                                 DocumentRequestToken* token,
                                 ResourceRequest* request);
    void onDocumentFetchHeaders(DocumentFetchObservation& observation);
    void observeDocumentResponse(ResourceRequest* request,
                                 DocumentRequestToken* token,
                                 CDPSession* session,
                                 const std::string& frameId, bool isXHR);

    // --- Real ResourceLoader hook (main thread) -------------------------
    // Called from Resource lifecycle methods when a real network resource is
    // requested / responds / completes / fails. Resolves the CDP session that
    // owns `wv` and, if Network is enabled, emits the matching real
    // Network.* events with actual url/method/status/headers/mimeType and
    // stores the body for getResponseBody. No-op if the WebView has no session
    // or Network is not enabled.
    //
    // onResourceWillBeSent returns the requestId assigned to the resource (the
    // loaderId for the top-level document, REQ-n for subresources), to be
    // passed back into the later phase callbacks. Returns "" when not emitted.
    // postData is the encoded request entity body for this load (empty for GET
    // / bodyless requests); when non-empty it is stored for
    // Network.getRequestPostData and surfaced in the requestWillBeSent event.
    std::string onResourceWillBeSent(WebView* wv, Resource* res,
                                     const std::string& postData);
    void onResourceResponse(WebView* wv, const std::string& requestId,
                            Resource* res, ResourceRequest* rr);
    void onResourceData(WebView* wv, const std::string& requestId,
                        const char* buf, size_t length, Resource* resource);
    void onResourceFinished(WebView* wv, const std::string& requestId,
                            Resource* resource);
    void onResourceFailed(WebView* wv, const std::string& requestId,
                          Resource* resource);

    // Decide whether a real outgoing request should be blocked, based on the
    // session's Network.emulateNetworkConditions(offline) / setBlockedURLs
    // state. Returns true and fills `errorText` (Chrome net:: error string)
    // when the request must be failed; the caller then aborts the load instead
    // of sending it. No-op (returns false) unless Network is enabled and the
    // resource is a real http(s) request -- non-network schemes (data:, etc.)
    // are never blocked, matching Chrome's offline behaviour.
    bool shouldBlockRequest(WebView* wv, Resource* res, std::string& errorText);
    // URL-string form of the same decision, for the navigate handler which must
    // decide before a Resource exists. http(s) only; fills `errorText`.
    bool shouldBlockUrl(CDPSession* s, const std::string& url,
                        std::string& errorText);
    // Emit Network.loadingFailed for a blocked request with an explicit
    // errorText (e.g. ERR_INTERNET_DISCONNECTED / ERR_BLOCKED_BY_CLIENT).
    void emitLoadingFailed(WebView* wv, const std::string& requestId,
                           const std::string& errorText, bool canceled = false,
                           Optional<Resource*> resource = {});

    // Inject Network.setExtraHTTPHeaders into a real outgoing request. Called
    // from the network hook before the request is sent. No-op if no session or
    // no extra headers set.
    void applyExtraHTTPHeaders(WebView* wv, ResourceRequest* rr);

    // --- networkidle lifecycle (real in-flight) -------------------------
    // Reset in-flight tracking + idle-emitted guards for a new navigation on
    // the session owning `wv`, cancelling any pending debounce timer. Called
    // from PageDomain.beginNavigation so each document starts from a clean
    // state.
    void resetNetworkIdle(WebView* wv);
    // Arm/cancel the 500ms networkidle debounce on the session owning `wv`.
    // Called after the in-flight count changes (a request started or finished):
    // when in-flight is small enough for a networkidle level whose event has
    // not yet fired this navigation, (re)arms the timer; a still-pending
    // request keeps the timer running so a new request resets the 500ms window.
    void scheduleNetworkIdleCheck(WebView* wv);

    // Synthesize the network event triple for a top-level navigation:
    // requestWillBeSent -> responseReceived -> loadingFinished. There is no
    // real ResourceLoader hook in this MVP, so these are composed from the
    // navigation URL/loaderId to satisfy clients that observe document loads.
    // No-op unless Network is enabled.
    void emitNavigation(const std::string& sessionId, const std::string& url);

    // Split phases for the Fetch interception path: the request fires when the
    // navigation is paused, the response/loadingFinished only after it resumes.
    // emitNavigation() calls both back to back for the non-intercepted path.
    void emitNavigationRequest(const std::string& sessionId,
                               const std::string& url);
    void emitNavigationResponse(const std::string& sessionId,
                                const std::string& url);

    // --- Shared cookie-jar helpers (reused by the Storage domain) -------
    // These operate directly on the process-wide curl cookie jar
    // (NetworkSharedResourceManager), the same backing store the Network
    // cookie methods use, so Storage.getCookies/setCookies/clearCookies share
    // state with Network.getCookies/setCookie/deleteCookies. currentHost/Path
    // (when non-empty) supply the fallback domain/path for cookies whose
    // url/domain is omitted.
    //
    // Append every cookie currently in the jar to `arr` as CDP Network.Cookie
    // objects (skipping expired). Static: no per-instance state.
    static void appendAllCookies(rapidjson::Value& arr,
                                 rapidjson::Document::AllocatorType& alloc);
    // Write the cookies in the `cookies` array (CDP CookieParam form) into the
    // jar. currentHost/currentPath are used when a cookie omits url/domain.
    // Returns false if a cookie fails validation (e.g. sourcePort doesn't
    // match the URL port), so the caller can return a CDP error.
    static bool writeCookieArray(const rapidjson::Value& cookies,
                                 const std::string& currentHost,
                                 const std::string& currentPath);
    // Expire every cookie in the jar (Storage.clearCookies).
    static void clearAllCookies();
    // Expire every cookie whose stored domain covers `host` (clearDataForOrigin
    // cookies). Empty host is a no-op.
    static void clearCookiesForHost(const std::string& host);

private:
    enum class RequestKind { Fetch, OfflineFetch, XHR };
    Optional<DocumentRequestToken*> emitDocumentRequestStart(
        Document* document, ResourceRequest* request, RequestKind kind,
        Optional<const std::string*> postData, bool inlineEligible,
        Optional<String*> clonedText);
    Optional<CDPSession*> documentRequestOwner(
        Document* document, const DocumentRequestToken& token);

    void handleEnable(CDPCommand& cmd, const std::string& method);
    void handleDisable(CDPCommand& cmd, const std::string& method);
    void handleConfigureDurableMessages(CDPCommand& cmd,
                                        const std::string& method);
    bool hasDurableAuthority(const CDPSession& session, CDPCommand& cmd);
    void sendFetchBody(CDPCommand& cmd, const std::string& bytes,
                       CDPResponseBodyEncoding encoding);
    void handleSetCookie(CDPCommand& cmd, const std::string& method);
    void handleSetCookies(CDPCommand& cmd, const std::string& method);
    void handleGetCookies(CDPCommand& cmd, const std::string& method);
    void handleDeleteCookies(CDPCommand& cmd, const std::string& method);
    void handleGetResponseBody(CDPCommand& cmd, const std::string& method);
    void handleSearchInResponseBody(CDPCommand& cmd, const std::string& method);
    void handleGetRequestPostData(CDPCommand& cmd, const std::string& method);
    void handleSetExtraHTTPHeaders(CDPCommand& cmd, const std::string& method);
    void handleEmulateNetworkConditions(CDPCommand& cmd,
                                        const std::string& method);
    void handleEmulateNetworkConditionsByRule(CDPCommand& cmd,
                                              const std::string& method);
    void handleSetBlockedURLs(CDPCommand& cmd, const std::string& method);
    void handleSetCacheDisabled(CDPCommand& cmd, const std::string& method);
    void handleClearBrowserCache(CDPCommand& cmd, const std::string& method);
    void handleClearBrowserCookies(CDPCommand& cmd, const std::string& method);
    void handleGetCertificate(CDPCommand& cmd, const std::string& method);
    void handleSetUserAgentOverride(CDPCommand& cmd, const std::string& method);
    void handleReplayXHR(CDPCommand& cmd, const std::string& method);

    // Resolve the CDP session that owns a WebView (nullptr if none / detached).
    CDPSession* sessionForWebView(WebView* wv);
    CDPSession* sessionForResource(WebView* wv, Optional<Resource*> resource);
    void retireNavigationForIdle(WebView* wv, Resource* resource);
    void sendResourceEvent(CDPCommand& event, Optional<Resource*> resource,
                           const char* method, rapidjson::Value& params,
                           rapidjson::Document& doc);

    // Timer::addTimer callback for the 500ms networkidle debounce. `data` is a
    // heap NetworkIdleTimerData (carries dispatcher + sessionId + loader
    // generation); the handler resolves the session, ignores stale fires, and
    // emits the reached networkidle lifecycle level(s).
    static void onNetworkIdleTimer(void* data);

    struct DurableResponses;
    CDPDispatcher* m_dispatcher;
    std::shared_ptr<DocumentFetchReceiver> m_documentFetchReceiver;
    std::unique_ptr<DurableResponses> m_durableResponses;
    // REQ IDs must not alias another target or a later connection.
    uint32_t m_requestCounter = 0;
};

} // namespace Starfish

#endif
