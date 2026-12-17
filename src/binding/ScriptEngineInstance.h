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

#ifndef __StarfishScriptEngineInstance__
#define __StarfishScriptEngineInstance__

namespace Escargot {
class VMInstanceRef;
class ExecutionStateRef;
class JobRef;
} // namespace Escargot

namespace Starfish {

using ScriptEngine = Escargot::VMInstanceRef*;

class ScriptEngineInstance : public gc {
public:
    ScriptEngineInstance(const char* locale, const char* timezone);

    ScriptEngine engineInstance()
    {
        return m_engineInstance;
    }

    void dispose();
    void enterIdleMode();
    void drainMicroTaskQueue();
    void performMicrotaskCheckpointAfterScript();

    size_t& macroTaskCounter()
    {
        return m_macroTaskCounter;
    }

    bool inDrainMicroTaskQueue()
    {
        return m_inDrainMicroTaskQueue;
    }

    // Set from a GC finalizer, so it must stay a plain flag write.
    void markFinalizationRegistryCleanupJobPending()
    {
        m_hasPendingFinalizationRegistryCleanupJob = true;
    }

    bool hasPendingFinalizationRegistryCleanupJob()
    {
        return m_hasPendingFinalizationRegistryCleanupJob;
    }

protected:
    bool m_inDrainMicroTaskQueue;
    bool m_hasPendingFinalizationRegistryCleanupJob;
    size_t m_macroTaskCounter;
    ScriptEngine m_engineInstance;
};

class MicroTaskExecutionManager {
public:
    MicroTaskExecutionManager(ScriptEngineInstance* e)
        : m_engine(e)
        , m_fired(false)
    {
        e->macroTaskCounter()++;
    }

    void forceInvokeDrainMicroTaskQueue();

    ~MicroTaskExecutionManager();

private:
    ScriptEngineInstance* m_engine;
    bool m_fired;
};

} // namespace Starfish

#endif
