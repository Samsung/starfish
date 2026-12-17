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
#include "core/util/debug/Trace.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Event.h"
#include "core/modules/indexeddb/IDBDatabase.h"
#include "core/modules/indexeddb/IDBTransaction.h"
#include "core/modules/indexeddb/IDBVersionChangeEvent.h"
#include "core/modules/indexeddb/IDBOpenDBRequest.h"

namespace Starfish {

IDBOpenDBRequest::IDBOpenDBRequest(ExecutionContext* executionContext)
    : IDBRequest(executionContext)
{
}

void IDBOpenDBRequest::successOpenRequest()
{
    STARFISH_ASSERT(m_executionContext->isContextThread());
    STARFISH_ASSERT(m_database);
    TRACE(IDB);

    m_result = m_database->scriptValue();
    m_done = true;
    dispatchSuccessEvent();
}

void IDBOpenDBRequest::failOpenRequest(IDBRequestErrorType error)
{
    STARFISH_ASSERT(m_executionContext->isContextThread());
    TRACE(IDB);

    m_error = errorCodeToDOMException(m_executionContext, error);
    m_result = scriptUndefined();
    m_done = true;
    dispatchErrorEvent();
}

void IDBOpenDBRequest::successDeleteRequest(unsigned long long oldVersion)
{
    STARFISH_ASSERT(m_executionContext->isContextThread());
    TRACE(IDB);

    // https://w3c.github.io/IndexedDB/#dom-idbfactory-deletedatabase
    // The result stays undefined, and success is a version change event.
    m_done = true;
    // Queued like the other open request events, to fire in request order.
    dispatchEventIdleTimeByUA(new IDBVersionChangeEvent(
        m_executionContext, staticStrings()->m_success.localName(), oldVersion,
        Optional<uint64_t>()));
}

void IDBOpenDBRequest::upgradeNeeded(unsigned long long oldVersion)
{
    STARFISH_ASSERT(m_database);
    TRACE(IDB);

    // https://w3c.github.io/IndexedDB/#upgrade-a-database
    IDBTransaction* transaction = m_database->startVersionChangeTransaction();
    transaction->setOpenRequest(this);
    m_transaction = transaction;

    m_result = m_database->scriptValue();
    m_done = true;

    Event* event = new IDBVersionChangeEvent(
        m_executionContext, staticStrings()->m_upgradeneeded.localName(),
        oldVersion, Optional<uint64_t>(m_database->version()));

    // Dispatched from this task so the transaction is inactive once the
    // listeners return.
    dispatchEventByUA(event);

    transaction->deactivate();
}

void IDBOpenDBRequest::upgradeTransactionFinished()
{
    // https://w3c.github.io/IndexedDB/#commit-a-transaction
    // The request drops the upgrade transaction, then succeeds.
    m_transaction = nullptr;
    successOpenRequest();
}

void IDBOpenDBRequest::upgradeTransactionAborted()
{
    m_transaction = nullptr;
    failOpenRequest(IDBRequestErrorType::AbortError);
}

DEFINE_EVENT_LISTENER(IDBOpenDBRequest, upgradeneeded);

} // namespace Starfish

#endif
