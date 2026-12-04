/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#include "StarfishConfig.h"
#include <EscargotPublic.h>
#include "binding/ScriptBindingInstance.h"
#include "core/fetch/stream/ReadableStream.h"

namespace Starfish {
using namespace Escargot;

ValueRef* readablestreamConstructor(ExecutionStateRef* state, ValueRef*,
                                    size_t argc, ValueRef** argv,
                                    OptionalRef<ObjectRef> newTarget)
{
    if (!newTarget) {
        COMPOSE_MESSAGE(msg, CALLED_CONSTRUCTOR_WITHOUT_NEW, "ReadableStream");
        THROW_EXCEPTION(msg);
    }
    // Streams retains the original receiver for the source callbacks. A
    // missing optional object becomes an empty UnderlyingSource dictionary.
    Optional<ScriptObject> source;
    if (argc && !isUndefinedScriptValue(argv[0])) {
        if (!isObjectScriptValue(argv[0])) {
            THROW_EXCEPTION("Expected an underlying source object");
        }
        source = scriptValueAsObject(argv[0]);
    }
    auto* result =
        new ReadableStream(fetchExecutionContext(state->context()), source,
                           argc > 1 ? argv[1] : scriptUndefined());
    auto* instance = fetchScriptBindingInstance(state->context());
    if (newTarget.value() != instance->fnReadableStream()) {
        auto* prototype =
            newTarget->get(state, scriptStringPrototype(instance));
        if (isObjectScriptValue(prototype)) {
            result->scriptObject()->setPrototype(state, prototype);
        }
    }
    return result->scriptValue();
}
} // namespace Starfish
