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
#include "binding/ScriptBindingInstance.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/TransformStream.h"
#include "core/fetch/stream/TransformStreamDefaultController.h"

namespace Starfish {

TransformStreamDefaultController::TransformStreamDefaultController(
    TransformStream* stream)
    : ScriptWrappable(this)
    , m_stream(stream)
{
}

ScriptBindingInstance* TransformStreamDefaultController::scriptBindingInstance()
{
    return m_stream->scriptBindingInstance();
}

// https://streams.spec.whatwg.org/#ts-default-controller-desired-size
Optional<double> TransformStreamDefaultController::desiredSize()
{
    return m_stream->readable()->desiredSize();
}

// https://streams.spec.whatwg.org/#ts-default-controller-enqueue
void TransformStreamDefaultController::enqueue(ScriptValue chunk)
{
    if (auto exception = m_stream->controllerEnqueue(chunk)) {
        throwScriptException(scriptBindingInstance(), exception.value());
    }
}

// https://streams.spec.whatwg.org/#ts-default-controller-error
void TransformStreamDefaultController::error(ScriptValue reason)
{
    m_stream->streamError(reason);
}

// https://streams.spec.whatwg.org/#ts-default-controller-terminate
void TransformStreamDefaultController::terminate()
{
    m_stream->controllerTerminate();
}

} // namespace Starfish
