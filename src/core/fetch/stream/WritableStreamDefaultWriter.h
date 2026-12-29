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

#ifndef __StarfishWritableStreamDefaultWriter__
#define __StarfishWritableStreamDefaultWriter__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class ExecutionContext;
class WritableStream;

// https://streams.spec.whatwg.org/#default-writer-class
class WritableStreamDefaultWriter : public ScriptWrappable {
public:
    WritableStreamDefaultWriter(ExecutionContext* executionContext,
                                WritableStream* stream);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(WritableStreamDefaultWriter)

    Promise* closed()
    {
        return m_closedPromise;
    }
    Optional<double> desiredSize();
    Promise* ready()
    {
        return m_readyPromise;
    }
    Promise* abort(ScriptValue reason = scriptUndefined());
    Promise* close();
    void releaseLock();
    Promise* write(ScriptValue chunk = scriptUndefined());

    // https://streams.spec.whatwg.org/#ws-default-writer-abstract-ops
    Promise* closeWithErrorPropagation();
    void ensureClosedPromiseRejected(ScriptValue error);
    void ensureReadyPromiseRejected(ScriptValue error);
    void resolveClosedPromise();
    void rejectClosedPromise(ScriptValue error);
    void resolveReadyPromise();
    void resetReadyPromise();

private:
    ScriptBindingInstance* m_scriptBindingInstance;
    Optional<WritableStream*> m_stream;
    Promise* m_closedPromise;
    Promise* m_readyPromise;
    bool m_closedPending;
    bool m_readyPending;
};
} // namespace Starfish

#endif
