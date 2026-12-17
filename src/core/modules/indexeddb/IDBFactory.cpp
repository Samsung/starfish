/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_IDB)

#include "StarfishConfig.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"
#include "core/dom/WebOrigin.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "core/modules/indexeddb/IDBConnection.h"
#include "core/modules/indexeddb/IDBDatabase.h"
#include "core/modules/indexeddb/IDBOpenDBRequest.h"
#include "core/modules/indexeddb/IDBFactory.h"

namespace Starfish {

IDBFactory::IDBFactory(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
{
}

ScriptBindingInstance* IDBFactory::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

// "obtain a storage key" fails for an opaque origin, whose serialization
// "null" would otherwise make every such document share one bucket.
// Local documents (WebOrigin::isLocal) share one origin and keep theirs.
WebOrigin* IDBFactory::storageOrigin()
{
    WebOrigin* origin = m_executionContext->webOrigin();
    if (origin->isOpaque() && !origin->isLocal()) {
        throw new DOMException(m_executionContext,
                               DOMException::Code::SECURITY_ERR);
    }
    return origin;
}

IDBOpenDBRequest* IDBFactory::open(String* name)
{
    return open(name, Optional<unsigned long long>());
}

IDBOpenDBRequest* IDBFactory::open(String* name, unsigned long long version)
{
    return open(name, Optional<unsigned long long>(version));
}

IDBOpenDBRequest* IDBFactory::open(String* name,
                                   Optional<unsigned long long> version)
{
    // https://w3c.github.io/IndexedDB/#dom-idbfactory-open

    if (version.hasValue() && version.getValue() == 0) {
        throw new DOMException(m_executionContext,
                               DOMException::Code::SCRIPT_TYPE_ERR);
    }

    WebOrigin* origin = storageOrigin();

    IDBOpenDBRequest* request = new IDBOpenDBRequest(m_executionContext);

    OpenDBRequestData* data = new OpenDBRequestData();
    data->idbRequest = request;
    data->origin = origin->serialize()->toUTF8NonGCString();
    data->name = name->toUTF8NonGCString();
    data->version = version;
    data->identifier =
        IDBDatabaseIdentifier(m_executionContext->webOrigin(), name);

    auto task = std::make_unique<IDBTaskQueueItem>(
        [](IDBConnectionData* connectionData, IDBTaskQueueItemData* data) {
            OpenDBRequestData* requestData =
                reinterpret_cast<OpenDBRequestData*>(data);
            IDBConnection::openDatabase(connectionData, requestData);
        },
        [](IDBTaskQueueItemData* data) {
            OpenDBRequestData* requestData =
                reinterpret_cast<OpenDBRequestData*>(data);
            IDBOpenDBRequest* request =
                reinterpret_cast<IDBOpenDBRequest*>(requestData->idbRequest);
            STARFISH_ASSERT(request->isOpenDBRequest());

            if (requestData->error != IDBRequestErrorType::None) {
                request->failOpenRequest(requestData->error);
            } else {
                STARFISH_ASSERT(requestData->version.hasValue());

                IDBDatabase* db = new IDBDatabase(
                    request->executionContext(), requestData->connection,
                    String::fromUTF8(requestData->name.data(),
                                     requestData->name.length()),
                    requestData->version.getValue());

                request->setDatabase(db);

                // An upgrade succeeds once its transaction finishes.
                if (requestData->upgradeNeeded) {
                    request->upgradeNeeded(requestData->oldVersion);
                } else {
                    request->successOpenRequest();
                }
            }

            delete requestData;
        },
        [](IDBTaskQueueItemData* data) {
            delete reinterpret_cast<OpenDBRequestData*>(data);
        },
        data);

    IDBStorageManager::instance().taskQueue()->addTask(std::move(task));

    return request;
}

IDBOpenDBRequest* IDBFactory::deleteDatabase(String* name)
{
    // https://w3c.github.io/IndexedDB/#dom-idbfactory-deletedatabase
    WebOrigin* origin = storageOrigin();

    IDBOpenDBRequest* request = new IDBOpenDBRequest(m_executionContext);

    DeleteDBRequestData* data = new DeleteDBRequestData();
    data->idbRequest = request;
    data->origin = origin->serialize()->toUTF8NonGCString();
    data->name = name->toUTF8NonGCString();

    auto task = std::make_unique<IDBTaskQueueItem>(
        [](IDBConnectionData* connectionData, IDBTaskQueueItemData* data) {
            IDBConnection::deleteDatabase(
                connectionData, static_cast<DeleteDBRequestData*>(data));
        },
        [](IDBTaskQueueItemData* data) {
            DeleteDBRequestData* requestData =
                static_cast<DeleteDBRequestData*>(data);
            IDBOpenDBRequest* request =
                static_cast<IDBOpenDBRequest*>(requestData->idbRequest);

            if (requestData->error != IDBRequestErrorType::None) {
                request->failOpenRequest(requestData->error);
            } else {
                request->successDeleteRequest(requestData->oldVersion);
            }

            delete requestData;
        },
        [](IDBTaskQueueItemData* data) {
            delete static_cast<DeleteDBRequestData*>(data);
        },
        data);

    IDBStorageManager::instance().taskQueue()->addTask(std::move(task));

    return request;
}
} // namespace Starfish

#endif
