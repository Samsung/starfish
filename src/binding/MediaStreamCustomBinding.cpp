/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_WEBAUDIO)

#include "StarfishConfig.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/modules/mediastream/MediaStream.h"
#include <EscargotPublic.h>
using namespace Escargot;

namespace Starfish {
// https://w3c.github.io/mediacapture-main/#dom-mediastream-constructor
// constructor(), constructor(MediaStream stream) and
// constructor(sequence<MediaStreamTrack> tracks), resolved per Web IDL
// overload resolution on the first argument.
ValueRef* mediastreamConstructor(ExecutionStateRef* state, ValueRef* thisValue,
                                 size_t argc, ValueRef** argv,
                                 OptionalRef<ObjectRef> newTarget)
{
    if (!newTarget) {
        COMPOSE_MESSAGE(msg, CALLED_CONSTRUCTOR_WITHOUT_NEW, "MediaStream");
        THROW_EXCEPTION(msg);
    }

    ExecutionContext* callWith = fetchExecutionContext(state->context());
    ScriptBindingInstance* instance =
        fetchScriptBindingInstance(state->context());
    MediaStream* result = nullptr;
    if (argc == 0 || argv[0]->isUndefined()) {
        result = new MediaStream(callWith);
    } else {
        ValueRef* arg = argv[0];
        if (!arg->isObject()) {
            THROW_EXCEPTION(ILLEGAL_INVOKE);
        }
        ScriptWrappable* wrappable =
            static_cast<ScriptWrappable*>(arg->asObject()->extraData());
        if (wrappable && wrappable->isMediaStream()) {
            result = new MediaStream(callWith, *wrappable->asMediaStream());
        } else {
            int length =
                static_cast<int>(arg->asObject()
                                     ->get(state, scriptStringLength(instance))
                                     ->toNumber(state));
            GCVector<MediaStreamTrack*> mediaStreamTracks;
            for (int i = 0; i < length; i++) {
                ValueRef* valueRef =
                    arg->asObject()->get(state, ValueRef::create(i));
                if (!_CHECK_TYPEOF(valueRef, MediaStreamTrack)) {
                    THROW_EXCEPTION(ILLEGAL_INVOKE);
                }
                mediaStreamTracks.push_back(
                    static_cast<ScriptWrappable*>(
                        valueRef->asObject()->extraData())
                        ->asMediaStreamTrack());
            }
            result = new MediaStream(callWith, mediaStreamTracks);
        }
    }

    if (newTarget.value() != instance->fnMediaStream()) {
        ValueRef* proto = ValueRef::createUndefined();
        if (newTarget->isFunctionObject()) {
            proto = newTarget->asFunctionObject()->getFunctionPrototype(state);
        } else {
            proto = newTarget->get(state, scriptStringPrototype(instance));
        }
        result->scriptObject()->setPrototype(state, proto);
    }
    return result->scriptValue();
}

} // namespace Starfish

#endif
