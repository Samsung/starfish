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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)

#include "StarfishConfig.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#include "core/modules/serviceworker/host/WindowClient.h"

namespace Starfish {

static ServiceWorkerHostJobHandler* jobHandler()
{
    return ServiceWorkerAgent::instance()->serviceWorkerServer()->jobHandler();
}

WindowClient::WindowClient(ServiceWorkerGlobalScope* globalScope,
                           ServiceWorkerClientId id)
    : Client(globalScope, id, jobHandler()->clients().find(id)->second)
    , m_isVisible(false)
    , m_focused(false)
{
    // https://w3c.github.io/ServiceWorker/#capture-window-client
    auto& clients = jobHandler()->clients();
    auto entry = clients.find(id)->second;
    m_isVisible = entry->isVisible;
    // The focus is in the most recently focused client of a page. That one and
    // the ones that contain it have it.
    ServiceWorkerClientId focusedId;
    uint32_t focusOrder = 0;
    for (const auto& client : clients) {
        if (client.second->connection == entry->connection &&
            client.second->focusOrder > focusOrder) {
            focusedId = client.first;
            focusOrder = client.second->focusOrder;
        }
    }
    for (auto focused = clients.find(focusedId); focused != clients.end();
         focused = clients.find(focused->second->parentId)) {
        if (focused->first == id) {
            m_focused = true;
            break;
        }
    }
}

String* WindowClient::visibilityState() const
{
    return m_isVisible ? String::fromUTF8("visible")
                       : String::fromUTF8("hidden");
}

Promise* WindowClient::focus()
{
    // https://w3c.github.io/ServiceWorker/#client-focus
    // 1. If no Window in this origin has transient activation, return a
    //    promise rejected with an "InvalidAccessError" DOMException.
    // shortcut: no event of a service worker carries a user activation yet.
    // Move the focus once "notificationclick" does.
    auto promise = new Promise(scriptBindingInstance());
    promise->reject((new DOMException(globalScope()->executionContext(),
                                      DOMException::INVALID_ACCESS_ERR,
                                      "Not allowed to focus a window"))
                        ->scriptValue());
    return promise;
}

} // namespace Starfish

#endif
