/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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
#include "Starfish.h"
#include "core/dom/AbortSignal.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include <EscargotPublic.h>

namespace Starfish {

AbortSignal::AbortSignal(ExecutionContext* executionContext)
    : EventTargetWithExecutionContext(executionContext)
    , m_reason(scriptUndefined())
{
}

bool AbortSignal::aborted() const
{
    return !m_reason->isUndefined();
}

void AbortSignal::setAbortReason(ScriptValue reason)
{
    // https://dom.spec.whatwg.org/#abortsignal-abort-reason
    // Only undefined selects the default exception; null is a valid reason.
    m_reason =
        reason->isUndefined()
            ? (new DOMException(executionContext(), DOMException::ABORT_ERR))
                  ->scriptValue()
            : reason;
}

AbortSignal* AbortSignal::abort(ExecutionContext* executionContext,
                                ScriptValue reason)
{
    auto signal = new AbortSignal(executionContext);
    // A signal created already aborted must not dispatch an abort event.
    signal->setAbortReason(reason);
    return signal;
}

void AbortSignal::signalAbort(ScriptValue reason)
{
    if (aborted()) {
        return;
    }
    setAbortReason(reason);
    // Every dependent signal is aborted before the steps of any run.
    for (auto dependent : m_dependents) {
        dependent->m_reason = m_reason;
    }
    runAbortSteps();
}

void AbortSignal::runAbortSteps()
{
    GCVector<AbortSignal*> dependents;
    dependents.swap(m_dependents);
    // Set the reason before synchronous dispatch, including reentrant abort().
    // https://dom.spec.whatwg.org/#run-the-abort-steps: run then empty the
    // abort algorithms, then fire abort.
    GCVector<ListenerRemoval> removals;
    removals.swap(m_listenerRemovals);
    for (auto& removal : removals) {
        // Abort removes that very listener; once removed (by
        // removeEventListener or once) it must not take a later equal one.
        // While it is listed it is the only (type, callback, capture) match,
        // since duplicates are never added.
        if (removal.m_listener->isRemoved()) {
            continue;
        }
        removal.m_target->removeEventListener(
            removal.m_type, removal.m_listener, removal.m_listener->capture());
    }
    GCVector<AbortAlgorithm*> algorithms;
    algorithms.swap(m_algorithms);
    for (auto algorithm : algorithms) {
        algorithm->run(m_reason);
    }
    dispatchEventByUA(
        new Event(executionContext(), staticStrings()->m_abort.localName()));
    for (auto dependent : dependents) {
        dependent->runAbortSteps();
    }
}

void AbortSignal::addAlgorithm(AbortAlgorithm* algorithm)
{
    m_algorithms.push_back(algorithm);
}

void AbortSignal::removeAlgorithm(AbortAlgorithm* algorithm)
{
    m_algorithms.erase(
        std::remove(m_algorithms.begin(), m_algorithms.end(), algorithm),
        m_algorithms.end());
}

void AbortSignal::follow(AbortSignal* source)
{
    if (source->aborted()) {
        m_reason = source->m_reason;
    } else {
        source->m_dependents.push_back(this);
    }
}

void AbortSignal::addListenerRemoval(EventTarget* target, const String* type,
                                     EventListener* listener)
{
    // A long-lived signal must not pin listeners already removed. Prune only
    // when full, and grow if at least half is still live, so a push stays
    // amortized O(1).
    size_t capacity = m_listenerRemovals.capacity();
    if (m_listenerRemovals.size() == capacity) {
        m_listenerRemovals.erase(
            std::remove_if(m_listenerRemovals.begin(), m_listenerRemovals.end(),
                           [](const ListenerRemoval& removal) {
                               return removal.m_listener->isRemoved();
                           }),
            m_listenerRemovals.end());
        if (m_listenerRemovals.size() * 2 > capacity) {
            m_listenerRemovals.reserve(capacity + 1);
        }
    }
    m_listenerRemovals.push_back({ target, type, listener });
}

void AbortSignal::throwIfAborted()
{
    if (aborted()) {
        throwScriptException(scriptBindingInstance(), m_reason);
    }
}

EventListener* AbortSignal::onabort()
{
    return attributeEventListener(staticStrings()->m_abort);
}

void AbortSignal::setOnabort(EventListener* listener)
{
    if (listener) {
        setAttributeEventListener(staticStrings()->m_abort, listener);
    } else {
        clearAttributeEventListener(staticStrings()->m_abort);
    }
}

} // namespace Starfish
