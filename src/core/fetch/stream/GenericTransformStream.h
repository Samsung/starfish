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

#ifndef __StarfishGenericTransformStream__
#define __StarfishGenericTransformStream__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class ExecutionContext;
class ReadableStream;
class TransformStream;
class WritableStream;

// https://streams.spec.whatwg.org/#generictransformstream
// An interface that wraps a TransformStream whose transformer is native.
class GenericTransformStream : public ScriptWrappable {
public:
    ReadableStream* readable();
    WritableStream* writable();

    // The transformer's algorithms. They run within a script evaluation of the
    // stream's realm; an exception they throw errors both sides.
    virtual void transform(ScriptExecutionState state, ScriptValue chunk) = 0;
    virtual void flush(ScriptExecutionState state) = 0;

protected:
    template <typename T>
    GenericTransformStream(T* self, ExecutionContext* executionContext)
        : ScriptWrappable(self)
        , m_executionContext(executionContext)
        , m_transform(nullptr)
    {
    }

    // https://streams.spec.whatwg.org/#transformstream-set-up
    // Called once the subclass can run its algorithms.
    void setUp();
    void enqueue(ScriptValue chunk);

    ExecutionContext* m_executionContext;

private:
    TransformStream* m_transform;
};
} // namespace Starfish

#endif
