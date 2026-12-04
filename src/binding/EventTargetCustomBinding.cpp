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

#include "StarfishConfig.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptBindingSecurity.h"
#include "core/dom/AbortSignal.h"
#include "core/dom/DOMException.h"
#include "core/dom/EventListenerOptions.h"
#include "core/dom/EventTargetWithExecutionContext.h"
#include <EscargotPublic.h>

using namespace Escargot;

namespace Starfish {

ValueRef* eventtargetConstructor(ExecutionStateRef* state, ValueRef* thisValue,
                                 size_t argc, ValueRef** argv,
                                 OptionalRef<ObjectRef> newTarget)
{
    if (!newTarget) {
        COMPOSE_MESSAGE(msg, CALLED_CONSTRUCTOR_WITHOUT_NEW, "EventTarget");
        THROW_EXCEPTION(msg);
    }

    EventTargetWithExecutionContext* eventTargetWithExecutionContext = nullptr;
    ExecutionContext* exeuctionContext =
        fetchExecutionContext(state->context());
    ScriptBindingInstance* instance =
        fetchScriptBindingInstance(state->context());

    eventTargetWithExecutionContext =
        new EventTargetWithExecutionContext(exeuctionContext);

    if (newTarget.value() != instance->fnEventTarget()) {
        ValueRef* proto = ValueRef::createUndefined();
        if (newTarget->isFunctionObject()) {
            proto = newTarget->asFunctionObject()->getFunctionPrototype(state);
        } else {
            proto = newTarget->get(state, scriptStringPrototype(instance));
        }
        eventTargetWithExecutionContext->scriptObject()->setPrototype(state,
                                                                      proto);
    }

    return eventTargetWithExecutionContext->scriptValue();
}

// shortcut: hand-written until the generated union converter ToBoolean()s a
// non-object (https://webidl.spec.whatwg.org/#js-union step 17) and the
// dictionary converter reads inherited members first
// (https://webidl.spec.whatwg.org/#js-dictionary); then drop [Custom].
template <size_t N>
static ValueRef* optionsMember(ExecutionStateRef* state, ValueRef* options,
                               const char (&name)[N])
{
    return options->asObject()->get(
        state, ValueRef::create(StringRef::createFromASCII(name)));
}

static void checkListenerArgCount(ExecutionStateRef* state, size_t argc,
                                  const char* operation)
{
    if (argc < 2) {
        char buffer[2];
        snprintf(buffer, 2, "%zu", argc);
        COMPOSE_MESSAGE(reason, ARGS_NOT_ENOUGH, "2", buffer);
        COMPOSE_MESSAGE(msg, FAILED_TO_EXECUTE, operation, "EventTarget",
                        reason);
        THROW_EXCEPTION(msg);
    }
}

// https://dom.spec.whatwg.org/#dom-eventtarget-addeventlistener
ValueRef* addEventListenerEventTargetFunction(ExecutionStateRef* state,
                                              ValueRef* thisValue, size_t argc,
                                              ValueRef** argv,
                                              bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(EventTarget);
    checkListenerArgCount(state, argc, "addEventListener");
    String* type = toBrowserString(state, argv[0]);
    EventListener* callback = argv[1]->isUndefinedOrNull()
                                  ? nullptr
                                  : EventListener::toEventListener(argv[1]);
    ValueRef* options = argc > 2 ? argv[2] : ValueRef::createUndefined();
    AddEventListenerOptions flattened;
    if (options->isObject()) {
        flattened.setCapture(
            optionsMember(state, options, "capture")->toBoolean(state));
        flattened.setOnce(
            optionsMember(state, options, "once")->toBoolean(state));
        ValueRef* passive = optionsMember(state, options, "passive");
        if (!passive->isUndefined()) {
            flattened.setPassive(passive->toBoolean(state));
        }
        ValueRef* signal = optionsMember(state, options, "signal");
        if (!signal->isUndefined()) {
            CHECK_TYPEOF(signal, AbortSignal);
            flattened.setSignal(
                static_cast<AbortSignal*>(signal->asObject()->extraData()));
        }
    } else {
        flattened.setCapture(options->toBoolean(state));
    }
    originalObj->addEventListener(type, callback, flattened);
    return ValueRef::createUndefined();
}

// https://dom.spec.whatwg.org/#dom-eventtarget-removeeventlistener
ValueRef* removeEventListenerEventTargetFunction(ExecutionStateRef* state,
                                                 ValueRef* thisValue,
                                                 size_t argc, ValueRef** argv,
                                                 bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(EventTarget);
    checkListenerArgCount(state, argc, "removeEventListener");
    String* type = toBrowserString(state, argv[0]);
    EventListener* callback = argv[1]->isUndefinedOrNull()
                                  ? nullptr
                                  : EventListener::toEventListener(argv[1]);
    ValueRef* options = argc > 2 ? argv[2] : ValueRef::createUndefined();
    bool capture =
        options->isObject()
            ? optionsMember(state, options, "capture")->toBoolean(state)
            : options->toBoolean(state);
    originalObj->removeEventListener(type, callback, capture);
    return ValueRef::createUndefined();
}

} // namespace Starfish
