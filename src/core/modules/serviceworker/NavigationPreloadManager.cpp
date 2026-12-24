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

#if defined(STARFISH_ENABLE_SERVICE_WORKER)

#include "StarfishConfig.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/HeadersData.h"
#include "core/modules/serviceworker/NavigationPreloadManager.h"
#include "core/modules/serviceworker/ServiceWorkerRegistration.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"

namespace Starfish {

void NavigationPreloadData::settle(ExecutionContext* executionContext,
                                   Promise* promise)
{
    if (isInvalidState) {
        promise->reject(
            (new DOMException(executionContext, DOMException::INVALID_STATE_ERR,
                              "The registration has no active "
                              "service worker"))
                ->scriptValue());
        return;
    }
    if (operation != Operation::GetState) {
        promise->fulfill(scriptUndefined());
        return;
    }
    auto instance = executionContext->scriptBindingInstance();
    auto state = createEmptyScriptObject(instance);
    setScriptObjectProperty(instance, state, createScriptASCIIString("enabled"),
                            createScriptValue(enabled));
    setScriptObjectProperty(instance, state,
                            createScriptASCIIString("headerValue"),
                            createScriptValue(headerValue));
    promise->fulfill(createScriptValue(state));
}

NavigationPreloadManager::NavigationPreloadManager(
    ServiceWorkerRegistration* registration)
    : ScriptWrappable(this)
    , m_registration(registration)
{
}

ScriptBindingInstance* NavigationPreloadManager::scriptBindingInstance()
{
    return m_registration->executionContext()->scriptBindingInstance();
}

Promise* NavigationPreloadManager::enable()
{
    return run(NavigationPreloadData::Operation::Enable);
}

Promise* NavigationPreloadManager::disable()
{
    return run(NavigationPreloadData::Operation::Disable);
}

Promise* NavigationPreloadManager::setHeaderValue(String* value)
{
    if (!HeadersData::isValidHTTPHeaderValue(value)) {
        auto promise = new Promise(scriptBindingInstance());
        promise->reject(createScriptValue(scriptTypeError(
            scriptBindingInstance(),
            String::createASCIIString("Invalid header value"))));
        return promise;
    }
    return run(NavigationPreloadData::Operation::SetHeaderValue, value);
}

Promise* NavigationPreloadManager::getState()
{
    return run(NavigationPreloadData::Operation::GetState);
}

Promise* NavigationPreloadManager::run(
    NavigationPreloadData::Operation operation, String* value)
{
    auto promise = new Promise(scriptBindingInstance());
    auto data = new NavigationPreloadData();
    data->registrationId = m_registration->data()->id;
    data->operation = operation;
    data->headerValue = value;
    m_registration->jobClient()->runNavigationPreload(data, promise);
    return promise;
}

} // namespace Starfish

#endif
