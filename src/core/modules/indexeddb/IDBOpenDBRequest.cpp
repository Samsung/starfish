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

void IDBOpenDBRequest::successDeleteRequest()
{
    m_result = scriptUndefined();
    m_done = true;
    // shortcut: the event is no IDBVersionChangeEvent, which does not exist
    // yet, so it has no oldVersion.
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

void IDBOpenDBRequest::upgradeNeeded()
{
    STARFISH_ASSERT(m_database);
    TRACE(IDB);

    // https://w3c.github.io/IndexedDB/#upgrade-a-database
    IDBTransaction* transaction = m_database->startVersionChangeTransaction();
    transaction->setOpenRequest(this);
    m_transaction = transaction;

    m_result = m_database->scriptValue();
    m_done = true;

    Event* event = new Event(m_executionContext,
                             staticStrings()->m_upgradeneeded.localName(),
                             EventInit(true, true));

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
