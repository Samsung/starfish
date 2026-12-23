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

#ifndef __StarfishWritableStreamDefaultController__
#define __StarfishWritableStreamDefaultController__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class AbortController;
class AbortSignal;
class ExecutionContext;
class WritableStream;

// https://streams.spec.whatwg.org/#ws-default-controller-class
// The script-visible handle of a WritableStream's controller state, which the
// stream itself holds.
class WritableStreamDefaultController : public ScriptWrappable {
public:
    WritableStreamDefaultController(ExecutionContext* executionContext,
                                    WritableStream* stream);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(WritableStreamDefaultController)

    AbortSignal* signal();
    void error(ScriptValue error = scriptUndefined());

    void signalAbort(ScriptValue reason);

private:
    ExecutionContext* m_executionContext;
    WritableStream* m_stream;
    // Created when script first asks for the signal. An abort that came
    // earlier is replayed on it, so most streams never allocate one.
    Optional<AbortController*> m_abortController;
    ScriptValue m_abortReason;
    bool m_abortSignaled;
};
} // namespace Starfish

#endif
