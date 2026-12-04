/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#include "StarfishConfig.h"
#include "core/fetch/stream/ByteLengthQueuingStrategy.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {

ScriptBindingInstance* ByteLengthQueuingStrategy::scriptBindingInstance()
{
    return m_context->scriptBindingInstance();
}

ScriptObject ByteLengthQueuingStrategy::size()
{
    auto* instance = scriptBindingInstance();
    auto& cached = instance->byteLengthQueuingStrategySize;
    if (!cached) {
        cached = scriptValueAsObject(createScriptFunction(
            instance, "size",
            [](ScriptExecutionState state, ScriptValue, size_t argc,
               ScriptValue* argv, bool) -> ScriptValue {
                return getScriptValueProperty(
                    state, argc ? argv[0] : scriptUndefined(),
                    createScriptASCIIString("byteLength"));
            },
            1, true, false));
    }
    return cached.value();
}
} // namespace Starfish
