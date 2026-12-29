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
#include "Starfish.h"
#include "core/dom/DOMStringList.h"
#include "core/dom/Event.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/WebBase.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/indexeddb/IDBConnection.h"
#include "core/modules/indexeddb/IDBDatabase.h"
#include "core/modules/indexeddb/IDBOpenDBRequest.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "core/modules/indexeddb/IDBTaskQueue.h"
#include "core/modules/indexeddb/IDBUtils.h"
#include "core/modules/indexeddb/IDBObjectStore.h"
#include "core/modules/indexeddb/IDBTransaction.h"

namespace Starfish {

IDBTransaction::IDBTransaction(ExecutionContext* executionContext,
                               IDBDatabase* db, DOMStringList* objectStoreNames,
                               IDBTransactionMode mode,
                               IDBTransactionDurability durability)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_objectStoreNames(objectStoreNames)
    , m_mode(mode)
    , m_durability(durability)
    , m_db(db)
    , m_error(nullptr)
    , m_state(State::Active)
{
}

IDBTransaction::IDBTransaction(ExecutionContext* executionContext,
                               IDBDatabase* db)
    : IDBTransaction(executionContext, db, db->objectStoreNames(),
                     IDBTransactionMode::ReadOnly,
                     IDBTransactionDurability::Default)
{
}

IDBObjectStore* IDBTransaction::objectStore(String* name)
{
    return new IDBObjectStore(m_executionContext, this, name);
}

String* IDBTransaction::mode() const
{
    return IDBUtils::transactionModeToString(m_mode);
}

String* IDBTransaction::durability() const
{
    return IDBUtils::transactionDurabilityToString(m_durability);
}

void IDBTransaction::addRequest(IDBRequest* request)
{
    m_requestList.push_back(request);
}

void IDBTransaction::removeRequest(IDBRequest* request)
{
    m_requestList.erase(
        std::remove(m_requestList.begin(), m_requestList.end(), request),
        m_requestList.end());
}

void IDBTransaction::deactivate()
{
    if (m_state != State::Active) {
        return;
    }
    m_state = State::Inactive;
    if (m_requestList.empty()) {
        commit();
    }
}

void IDBTransaction::commit()
{
    // https://w3c.github.io/IndexedDB/#commit-a-transaction
    // Each request is written to the backing store as it runs, so there is
    // nothing left to flush but the version of an upgrade; only the completion
    // is queued.
    m_state = State::Committing;

    if (m_openRequest) {
        CommitUpgradeData* data = new CommitUpgradeData();
        data->idbRequest = m_openRequest;
        data->connection = m_db->connection();
        IDBStorageManager::instance().taskQueue()->addTask(
            std::make_unique<IDBTaskQueueItem>(
                [](IDBConnectionData* connectionData,
                   IDBTaskQueueItemData* data) {
                    IDBConnection::commitUpgrade(
                        connectionData, static_cast<CommitUpgradeData*>(data));
                },
                [](IDBTaskQueueItemData* data) {
                    data->idbRequest->transaction()->finish();
                    delete static_cast<CommitUpgradeData*>(data);
                },
                [](IDBTaskQueueItemData* data) {
                    delete static_cast<CommitUpgradeData*>(data);
                },
                data));
        return;
    }

    m_executionContext->webBase()->messageLoop()->addIdler(
        m_executionContext->globalScope(),
        [](size_t, void* data) {
            static_cast<IDBTransaction*>(data)->finish();
        },
        this);
}

// shortcut: no "abort" event, writes already made stay in the backing store,
// requests already queued still report success, and an aborted upgrade keeps
// the new version until the process ends (the IDB thread records it at open),
// so reopening with it skips upgradeneeded; roll back once the backing store
// keeps changes per transaction.
void IDBTransaction::abortWithError(DOMException* error)
{
    // A finished transaction never commits, so "complete" is not fired.
    m_error = error;
    m_state = State::Finished;
    if (m_mode == IDBTransactionMode::VersionChange) {
        m_db->endVersionChangeTransaction();
    }

    // https://w3c.github.io/IndexedDB/#open-a-database-connection
    // An aborted upgrade fails the open request with an "AbortError".
    if (m_openRequest) {
        m_openRequest->upgradeTransactionAborted();
    }
}

void IDBTransaction::finish()
{
    m_state = State::Finished;
    if (m_mode == IDBTransactionMode::VersionChange) {
        m_db->endVersionChangeTransaction();
    }

    dispatchEventByUA(
        new Event(m_executionContext, staticStrings()->m_complete.localName()));

    if (m_openRequest) {
        m_openRequest->upgradeTransactionFinished();
    }
}

DEFINE_EVENT_LISTENER(IDBTransaction, complete);

} // namespace Starfish

#endif
