/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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
#include "binding/ScriptEngineInstance.h"
#include "binding/ScriptBindingInstance.h"

#include "core/modules/message_loop/MessageLoop.h"

#ifdef STARFISH_TIZEN
#include <app_common.h>
#endif
#include <EscargotPublic.h>

namespace Starfish {

#ifdef STARFISH_ENABLE_TEST
ESCARGOT_EXPORT void reseedScriptEngineForTest();
#endif

ScriptEngineInstance::ScriptEngineInstance(const char* locale,
                                           const char* timezone)
    : m_inDrainMicroTaskQueue(false)
    , m_hasPendingFinalizationRegistryCleanupJob(false)
    , m_macroTaskCounter(0)
{
#ifdef STARFISH_ENABLE_TEST
    reseedScriptEngineForTest();
#endif
#ifdef STARFISH_TIZEN
    // add argument for CodeCache directory
    auto cachePath = app_get_cache_path();
    m_engineInstance =
        Escargot::VMInstanceRef::create(locale, timezone, cachePath);
    free(cachePath);
#else
    m_engineInstance = Escargot::VMInstanceRef::create(locale, timezone);
#endif
    if (m_engineInstance->isCodeCacheEnabled()) {
#if defined(STARFISH_64)
        m_engineInstance->setMaxCompiledByteCodeSize(1024 * 1024 * 8 * 2);
#else
        m_engineInstance->setMaxCompiledByteCodeSize(1024 * 1024 * 8);
#endif
        m_engineInstance->setCodeCacheMinSourceLength(1024);
        m_engineInstance->setCodeCacheMaxCacheCount(16);
        m_engineInstance->setCodeCacheShouldLoadFunctionOnScriptLoading(true);
    } else {
        m_engineInstance->setMaxCompiledByteCodeSize(1024 * 1024 * 4);
    }

    size_t c = m_engineInstance->config();
    c = c & (~static_cast<size_t>(Escargot::VMInstanceRef::ConfigFlag::
                                      CompressCompressibleStringsWhileGC));
    m_engineInstance->setConfig(c);
}

void ScriptEngineInstance::dispose()
{
    m_engineInstance = nullptr;
}

void ScriptEngineInstance::enterIdleMode()
{
    m_engineInstance->enterIdleMode();
}

void ScriptEngineInstance::drainMicroTaskQueue()
{
    if (m_inDrainMicroTaskQueue) {
        return;
    }
    m_inDrainMicroTaskQueue = true;
    auto vm = engineInstance();
    while (vm->hasPendingJob()) {
        auto jobResult = vm->executePendingJob();
        if (jobResult.error) {
            STARFISH_LOG_ERROR("Uncaught Error in JS job");
        }
    }
    // The loop also ran any cleanup job a GC enqueued while it was draining.
    m_hasPendingFinalizationRegistryCleanupJob = false;
    m_inDrainMicroTaskQueue = false;
}

// HTML "clean up after running script": once a script has run and the JS
// execution context stack is empty, perform a microtask checkpoint. Callers
// run this before "execute the script element" restores currentScript, so
// microtasks queued by the script still see it. A counter of 1 is only the
// enclosing task's own MicroTaskExecutionManager, meaning no script is
// running; deeper, a script is still on the stack and the queue must wait.
void ScriptEngineInstance::performMicrotaskCheckpointAfterScript()
{
    if (m_macroTaskCounter == 1) {
        drainMicroTaskQueue();
    }
}

void MicroTaskExecutionManager::forceInvokeDrainMicroTaskQueue()
{
    m_engine->drainMicroTaskQueue();
    m_fired = true;
}

MicroTaskExecutionManager::~MicroTaskExecutionManager()
{
    // drainMicroTaskQueue must be called while macroTaskCounter > 0
    // because JS code executed during drain (e.g. Promise reactions)
    // can call queueMicrotask(), which asserts macroTaskCounter > 0
    // A GC can enqueue a FinalizationRegistry cleanup job after a forced
    // drain; run it here so it does not wait for an unrelated later task.
    if ((!m_fired || m_engine->hasPendingFinalizationRegistryCleanupJob()) &&
        m_engine->macroTaskCounter() == 1) {
        m_engine->drainMicroTaskQueue();
    }
    m_engine->macroTaskCounter()--;

    // DIAGNOSTIC: the whole nested-Manager stack for this turn just
    // unwound (counter back to 0), so nothing else on this call stack
    // is going to drain the queue. If a job is still pending here, it
    // was either enqueued after a forceInvokeDrainMicroTaskQueue() call
    // (m_fired skip above) or leaked from some JS-entry path that never
    // opened a MicroTaskExecutionManager at all. Either way it will now
    // sit stuck until some unrelated future Manager happens to close at
    // counter==1 - remove once the leaking call site is found.
    STARFISH_ASSERT(!(m_engine->macroTaskCounter() == 0 &&
                      m_engine->engineInstance()->hasPendingJob()));
}
} // namespace Starfish
