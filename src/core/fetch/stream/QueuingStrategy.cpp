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
#include "core/fetch/stream/QueuingStrategy.h"

namespace Starfish {

ScriptValue readStreamMember(ScriptExecutionState state, ScriptObject object,
                             const char* key)
{
    return getScriptValueProperty(state, createScriptValue(object),
                                  createScriptASCIIString(key, strlen(key)));
}

Optional<ScriptValue> readStreamCallback(ScriptExecutionState state,
                                         ScriptObject object, const char* key)
{
    auto value = readStreamMember(state, object, key);
    if (isUndefinedScriptValue(value)) {
        return {};
    }
    if (!isCallableScriptValue(value)) {
        throwScriptTypeError(state, createScriptASCIIString(
                                        "Expected a callable stream callback"));
    }
    return value;
}

void QueuingStrategy::read(ScriptExecutionState state, ScriptValue strategy)
{
    if (isNullOrUndefinedScriptValue(strategy)) {
        return;
    }
    if (!isObjectScriptValue(strategy)) {
        throwScriptTypeError(
            state, createScriptASCIIString("Expected a queuing strategy"));
    }
    auto* object = scriptValueAsObject(strategy);
    auto mark = readStreamMember(state, object, "highWaterMark");
    if (!isUndefinedScriptValue(mark)) {
        highWaterMark = scriptValueToNumber(state, mark);
    }
    size = readStreamCallback(state, object, "size");
}

void QueuingStrategy::validateHighWaterMark(ScriptExecutionState state) const
{
    if (!(highWaterMark >= 0)) {
        throwScriptRangeError(state,
                              createScriptASCIIString("Invalid highWaterMark"));
    }
}

} // namespace Starfish
