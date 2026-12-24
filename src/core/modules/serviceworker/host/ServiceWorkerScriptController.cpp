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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)

#include "StarfishConfig.h"
#include "binding/ScriptWrappable.h"
#include "core/modules/serviceworker/host/ServiceWorkerScriptController.h"
#include "core/modules/serviceworker/RegistrationStore.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"

namespace Starfish {

void ServiceWorkerScriptControllerClient::onProgressEvent(
    ResourceRequest* request, bool isExplicitAction)
{
    STARFISH_ASSERT(request != nullptr);
    ProgressState progState = request->progressState();
}

void ServiceWorkerScriptControllerClient::onReadyStateChange(
    ResourceRequest* request, bool fromExplicit)
{
    STARFISH_ASSERT(request != nullptr);

    if (!fromExplicit) {
        return;
    }

    if (request->readyState() == ReadyState::Done) {
        // nosniff as for the importScripts() of other workers.
        if (request->isError() == false && request->status() == 200 &&
            !request->isBlockedByNosniff()) {
            auto& response = request->response();
            String* text = String::fromUTF8(response.data(), response.size());
            auto controller = m_serviceWorkerScriptController;
            auto context = controller->executionContext();
            bool isMainScript = controller->loadedScripts().empty();
            controller->addLoadedScript(request->url()->urlString(), text);
            if (controller->evaluatefromString(text)) {
                m_scriptLoadResult = ScriptLoadResult::Success;

                // Keyed by the registration's scope, the same key as the
                // stored registration: clients match it as a scope, and
                // unregistering removes it. Only the main script is stored;
                // it imports the others again when it runs.
                if (isMainScript) {
                    controller->registrationStore()->saveWorkerScripts(
                        static_cast<ServiceWorkerGlobalScope*>(
                            context->globalScope())
                            ->serviceWorkerData()
                            ->scopeURL,
                        context->urlString(), text);
                }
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

ServiceWorkerScriptController::ServiceWorkerScriptController(
    ExecutionContext* executionContext, RegistrationStore* registrationStore)
    : WorkerScriptController(executionContext)
    , m_registrationStore(registrationStore)
{
    STARFISH_ASSERT(executionContext != nullptr);
}

ScriptLoadResult ServiceWorkerScriptController::loadJavaScript(
    ResourceURL* resourceURL)
{
    return loadJavaScriptInternal<ServiceWorkerScriptControllerClient,
                                  ServiceWorkerScriptController>(resourceURL,
                                                                 this);
}

Optional<String*> ServiceWorkerScriptController::fetchScriptText(
    String* url, RequestCache cache)
{
    class TextClient : public ResourceRequestClient {
    public:
        void onProgressEvent(ResourceRequest*, bool) override
        {
        }
        void onReadyStateChange(ResourceRequest* request,
                                bool fromExplicit) override
        {
            if (fromExplicit && request->readyState() == ReadyState::Done &&
                !request->isError() && request->status() == 200 &&
                !request->isBlockedByNosniff()) {
                auto& response = request->response();
                m_text = String::fromUTF8(response.data(), response.size());
            }
        }
        Optional<String*> m_text;
    };
    auto requestData = new RequestData();
    requestData->m_url = new ResourceURL(url);
    requestData->m_destination = RequestDestination::Script;
    requestData->m_syncLevel = RequestSyncLevel::AlwaysSync;
    requestData->m_cache = cache;
    auto request = new ResourceRequest(executionContext());
    auto client = new TextClient();
    request->addResourceRequestClient(client);
    request->open(requestData, new HeadersData());
    request->send();
    return client->m_text;
}

ScriptLoadResult ServiceWorkerScriptController::loadJavaScriptFromCache(
    String* scope)
{
    auto script = m_registrationStore->loadWorkerScript(scope);
    if (!script.hasValue()) {
        return ScriptLoadResult::FileError;
    }

    addLoadedScript(executionContext()->urlString(), script.getValue());
    if (!evaluatefromString(script.getValue())) {
        return ScriptLoadResult::ScriptError;
    }

    return ScriptLoadResult::Success;
}

} // namespace Starfish

#endif /* STARFISH_WEBWORKER_HOST */
