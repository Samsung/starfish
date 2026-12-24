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

#ifdef STARFISH_ENABLE_WORKER

#include "StarfishConfig.h"
#include "binding/ScriptWrappable.h"
#include "core/modules/worker/WorkerScriptController.h"
#include "core/modules/serviceworker/host/ServiceWorkerScriptController.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"
#include "core/extra/MimeType.h"

namespace Starfish {

class WorkerScriptControllerClient : public ResourceRequestClient {
public:
    WorkerScriptControllerClient(WorkerScriptController* workerScriptController)
        : m_workerScriptController(workerScriptController)
        , m_scriptLoadResult(ScriptLoadResult::NotHandled)
    {
        STARFISH_ASSERT(workerScriptController != nullptr);
    }

    void onProgressEvent(ResourceRequest* request, bool isExplicitAction)
    {
        STARFISH_ASSERT(request != nullptr);
        ProgressState progState = request->progressState();
    }

    void onReadyStateChange(ResourceRequest* request, bool fromExplicit)
    {
        STARFISH_ASSERT(request != nullptr);

        if (!fromExplicit) {
            return;
        }

        if (request->readyState() == ReadyState::Done) {
            // shortcut: only nosniff makes a JavaScript MIME type required;
            // HTML requires one for every worker script, which the worker
            // script fetch rework should enforce.
            if (request->isError() == false && request->status() == 200 &&
                !request->isBlockedByNosniff()) {
                auto& response = request->response();
                auto* scriptSource = createScriptSource(
                    m_workerScriptController->scriptBindingInstance(),
                    response.data(), response.size(), String::emptyString);

                auto effectiveURL = request->lastEffectiveURL();
                auto* sourceURL = effectiveURL.empty()
                                      ? request->url()->urlString()
                                      : String::fromUTF8(effectiveURL.data(),
                                                         effectiveURL.size());
                bool result = false;
                Optional<ScriptFetchOptions*> options;
                // importScripts() uses an about:blank base for a
                // CORS-cross-origin response.
                // https://html.spec.whatwg.org/#fetch-a-classic-worker-imported-script
                if (!request->isCORSSameOrigin()) {
                    options = new ScriptFetchOptions(
                        request->requestCredentials(), ReferrerPolicy::Empty,
                        sourceURL, String::emptyString,
                        String::createASCIIString("about:blank"));
                }
                evaluateScript(
                    m_workerScriptController->scriptBindingInstance(),
                    scriptSource, sourceURL, &result, options);

                if (result) {
                    m_scriptLoadResult = ScriptLoadResult::Success;
                } else {
                    m_scriptLoadResult = ScriptLoadResult::ScriptError;
                }

                response.clear();
                response.shrink_to_fit();

            } else {
                m_scriptLoadResult = ScriptLoadResult::NetworkError;
            }
        }
    }

    ScriptLoadResult scriptLoadResult()
    {
        return m_scriptLoadResult;
    }

private:
    WorkerScriptController* m_workerScriptController;
    ScriptLoadResult m_scriptLoadResult;
};

class WorkerScriptTextFetchClient : public ResourceRequestClient {
public:
    void onProgressEvent(ResourceRequest* request, bool isExplicitAction)
    {
    }

    void onReadyStateChange(ResourceRequest* request, bool fromExplicit)
    {
        STARFISH_ASSERT(request != nullptr);

        if (!fromExplicit) {
            return;
        }

        if (request->readyState() == ReadyState::Done) {
            auto mimeType =
                MimeType::parseFromString(request->responseMimeType());
            if (!request->isError() && request->status() >= 200 &&
                request->status() < 300 &&
                MimeType::isJavaScriptMIMEType(
                    mimeType.stringWithoutParameter())) {
                auto& response = request->response();
                m_text = String::fromUTF8(response.data(), response.size());
                auto effectiveURL = request->lastEffectiveURL();
                m_responseURL = effectiveURL.empty()
                                    ? request->url()->urlString()
                                    : String::fromUTF8(effectiveURL.data(),
                                                       effectiveURL.size());

                response.clear();
                response.shrink_to_fit();
            }
        }
    }

    Optional<String*> text()
    {
        return m_text;
    }

    String* responseURL() const
    {
        return m_responseURL.value();
    }

private:
    Optional<String*> m_text;
    Optional<String*> m_responseURL;
};

WorkerScriptController::WorkerScriptController(
    ExecutionContext* executionContext)
    : m_executionContext(executionContext)
{
    STARFISH_ASSERT(executionContext != nullptr);
}

ScriptBindingInstance* WorkerScriptController::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

ScriptLoadResult WorkerScriptController::loadJavaScript(
    ResourceURL* resourceURL)
{
    return loadJavaScriptInternal<WorkerScriptControllerClient,
                                  WorkerScriptController>(resourceURL, this);
}

RequestDestination WorkerScriptController::destinationOf(
    ResourceURL* resourceURL)
{
    // https://html.spec.whatwg.org/multipage/workers.html#run-a-worker
    // The worker's own script, for which loadMainScript() passes the worker's
    // URL object itself, has the destination "worker"; imports have "script".
    return resourceURL == executionContext()->documentURI()
               ? RequestDestination::Worker
               : RequestDestination::Script;
}

template <typename ClientType, typename ControllerType>
ScriptLoadResult WorkerScriptController::loadJavaScriptInternal(
    ResourceURL* resourceURL, ControllerType* controller)
{
    STARFISH_ASSERT(resourceURL != nullptr);
    RequestData* requestData = new RequestData();
    requestData->m_url = resourceURL;
    requestData->m_destination = destinationOf(resourceURL);
    requestData->m_syncLevel = RequestSyncLevel::AlwaysSync;

    ResourceRequest* resourceRequest = new ResourceRequest(executionContext());
    ClientType* client = new ClientType(controller);
    resourceRequest->addResourceRequestClient(client);
    resourceRequest->open(requestData, new HeadersData());
    resourceRequest->send();

    return client->scriptLoadResult();
}

template ScriptLoadResult WorkerScriptController::loadJavaScriptInternal<
    WorkerScriptControllerClient, WorkerScriptController>(
    ResourceURL*, WorkerScriptController*);
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
template ScriptLoadResult WorkerScriptController::loadJavaScriptInternal<
    ServiceWorkerScriptControllerClient, ServiceWorkerScriptController>(
    ResourceURL*, ServiceWorkerScriptController*);
#endif

Optional<ScriptModule> WorkerScriptController::fetchModuleTree(
    ResourceURL* resourceURL, bool& hadNetworkError)
{
    STARFISH_ASSERT(resourceURL != nullptr);

    for (auto* data : m_moduleScripts) {
        if (data->url.hasValue() && *data->url.value() == *resourceURL) {
            if (data->hasLoadingError) {
                return Optional<ScriptModule>();
            }
            return data->module;
        }
    }

    // Register before fetching sub modules so that cyclic imports terminate.
    auto* data = new Document::ScriptModuleData(nullptr, resourceURL);
    m_moduleScripts.push_back(data);

    RequestData* requestData = new RequestData();
    requestData->m_url = resourceURL;
    requestData->m_destination = destinationOf(resourceURL);
    requestData->m_syncLevel = RequestSyncLevel::AlwaysSync;

    ResourceRequest* resourceRequest = new ResourceRequest(executionContext());
    requestData->m_mode = RequestMode::CORS;
    requestData->m_credentials = RequestCredentials::SameOrigin;
    WorkerScriptTextFetchClient* client = new WorkerScriptTextFetchClient();
    resourceRequest->addResourceRequestClient(client);
    resourceRequest->open(requestData, new HeadersData());
    resourceRequest->send();

    if (!client->text()) {
        data->hasLoadingError = true;
        hadNetworkError = true;
        return Optional<ScriptModule>();
    }

    Optional<ScriptModule> module = initModule(
        scriptBindingInstance(), client->text().value(), client->responseURL());
    if (!module) {
        data->hasLoadingError = true;
        return Optional<ScriptModule>();
    }
    data->module = module;

    // Resolve sub module URLs the same way the platform's onLoadModule
    // callback does, so that link-time lookups find these entries.
    auto requests = moduleRequests(module.value());
    for (auto* specifier : requests) {
        auto subURL =
            ResourceURL::parseModuleSpecifier(specifier, client->responseURL());
        if (!subURL || !fetchModuleTree(subURL.value(), hadNetworkError)) {
            data->hasLoadingError = true;
            return Optional<ScriptModule>();
        }
    }

    return module;
}

ScriptLoadResult WorkerScriptController::loadJavaScriptModule(
    ResourceURL* resourceURL)
{
    bool hadNetworkError = false;
    Optional<ScriptModule> root = fetchModuleTree(resourceURL, hadNetworkError);
    if (!root) {
        return hadNetworkError ? ScriptLoadResult::NetworkError
                               : ScriptLoadResult::ScriptError;
    }

    // A runtime exception is reported to the worker's global scope, as for a
    // classic script; only a fetch or parse failure fails "run a worker".
    // https://html.spec.whatwg.org/multipage/workers.html#run-a-worker
    executeModule(scriptBindingInstance(), root.value());
    return ScriptLoadResult::Success;
}

bool WorkerScriptController::evaluatefromString(String* string)
{
    STARFISH_ASSERT(string != nullptr);
    bool result = false;
    evaluateString(scriptBindingInstance(), string, String::emptyString,
                   &result);
    return result;
}
} // namespace Starfish

#endif /* STARFISH_ENABLE_WORKER */
