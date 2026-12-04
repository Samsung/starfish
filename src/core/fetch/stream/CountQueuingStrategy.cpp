/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#include "StarfishConfig.h"
#include "core/fetch/stream/CountQueuingStrategy.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/ExecutionContext.h"

namespace Starfish {

ScriptBindingInstance* CountQueuingStrategy::scriptBindingInstance()
{
    return m_context->scriptBindingInstance();
}

ScriptObject CountQueuingStrategy::size()
{
    auto* instance = scriptBindingInstance();
    auto& cached = instance->countQueuingStrategySize;
    if (!cached) {
        cached = scriptValueAsObject(createScriptFunction(
            instance, "size",
            [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
               bool) -> ScriptValue { return createScriptValue(1); },
            0, true, false));
    }
    return cached.value();
}
} // namespace Starfish
