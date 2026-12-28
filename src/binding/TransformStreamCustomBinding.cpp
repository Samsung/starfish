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
#include "core/fetch/stream/TransformStream.h"

namespace Starfish {
using namespace Escargot;

ValueRef* transformstreamConstructor(ExecutionStateRef* state, ValueRef*,
                                     size_t argc, ValueRef** argv,
                                     OptionalRef<ObjectRef> newTarget)
{
    if (!newTarget) {
        COMPOSE_MESSAGE(msg, CALLED_CONSTRUCTOR_WITHOUT_NEW, "TransformStream");
        THROW_EXCEPTION(msg);
    }
    // Streams retains the original receiver for the transformer callbacks. A
    // missing optional object becomes an empty Transformer dictionary.
    Optional<ScriptObject> transformer;
    if (argc && !isUndefinedScriptValue(argv[0])) {
        if (!isObjectScriptValue(argv[0])) {
            THROW_EXCEPTION("Expected a transformer object");
        }
        transformer = scriptValueAsObject(argv[0]);
    }
    auto* result =
        new TransformStream(fetchExecutionContext(state->context()),
                            transformer, argc > 1 ? argv[1] : scriptUndefined(),
                            argc > 2 ? argv[2] : scriptUndefined());
    auto* instance = fetchScriptBindingInstance(state->context());
    if (newTarget.value() != instance->fnTransformStream()) {
        auto* prototype =
            newTarget->get(state, scriptStringPrototype(instance));
        if (isObjectScriptValue(prototype)) {
            result->scriptObject()->setPrototype(state, prototype);
        }
    }
    return result->scriptValue();
}
} // namespace Starfish
