/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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
#include "binding/BindingInterface.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/dom/EventTarget.h"
#if !defined(STARFISH_WEBWORKER_HOST)
#include "core/dom/Element.h"
#include "StaticStrings.h"
#endif
#include <EscargotPublic.h>
#include <limits>

using namespace Escargot;

namespace Starfish {

#if !defined(STARFISH_WEBWORKER_HOST)
ValueRef* getReflectedString(ExecutionStateRef* state, Element* element,
                             ReflectedAttribute attribute)
{
    const auto& name = fetchStaticStrings(state->context())->*attribute;
    return ValueRef::create(toJSString(element->getAttributeOrEmpty(name)));
}

ValueRef* getReflectedBoolean(ExecutionStateRef* state, Element* element,
                              ReflectedAttribute attribute)
{
    const auto& name = fetchStaticStrings(state->context())->*attribute;
    return ValueRef::create(element->getAttribute(name).hasValue());
}

void setReflectedString(ExecutionStateRef* state, Element* element,
                        ReflectedAttribute attribute, ValueRef* value)
{
    element->setAttribute(fetchStaticStrings(state->context())->*attribute,
                          toBrowserString(state, value));
}

void setReflectedBoolean(ExecutionStateRef* state, Element* element,
                         ReflectedAttribute attribute, ValueRef* value)
{
    bool enabled = value->toBoolean(state);
    const auto& name = fetchStaticStrings(state->context())->*attribute;
    if (enabled) {
        element->setAttribute(name, String::emptyString);
    } else {
        element->removeAttribute(name);
    }
}
#endif

ValueRef* bindingEventHandlerValue(Optional<EventListener*> listener)
{
    return listener ? listener->scriptValue() : ValueRef::createNull();
}

static BindingInterface createBindingInterface(
    ExecutionStateRef* state, ScriptBindingInstance* instance,
    const FunctionObjectRef::NativeFunctionInfo& info,
    Optional<BindingConstructorGetter> parent, bool inheritsError)
{
    auto* constructor = FunctionObjectRef::createBuiltinFunction(state, info);
    auto* prototype = constructor->getFunctionPrototype(state)->asObject();
    prototype->removeFromHiddenClassChain(state);
    if (parent) {
        auto* parentConstructor = (instance->*parent.value())();
        prototype->setPrototype(state,
                                parentConstructor->getFunctionPrototype(state));
        constructor->setPrototype(state, parentConstructor);
    } else {
        auto* global = instance->scriptContext()->globalObject();
        prototype->setPrototype(state, inheritsError
                                           ? global->errorPrototype()
                                           : global->objectPrototype());
    }
    prototype->defineDataProperty(
        state, instance->scriptContext()->vmInstance()->toStringTagSymbol(),
        info.m_name->string(), false, false, true);
    return { constructor, prototype };
}

BindingInterface createBindingInterface(
    ExecutionStateRef* state, ScriptBindingInstance* instance, const char* name,
    ScriptNativeFunctionPointer callback, size_t length,
    Optional<BindingConstructorGetter> parent, bool inheritsError)
{
    auto* bindingName =
        AtomicStringRef::create(instance->scriptContext(), name, strlen(name));
    FunctionObjectRef::NativeFunctionInfo info(bindingName, callback, length,
                                               true, true);
    return createBindingInterface(state, instance, info, parent, inheritsError);
}

BindingInterface createBindingInterface(
    ExecutionStateRef* state, ScriptBindingInstance* instance, const char* name,
    FunctionObjectRef::NativeFunctionWithNewTargetPointer callback,
    size_t length, Optional<BindingConstructorGetter> parent,
    bool inheritsError)
{
    auto* bindingName =
        AtomicStringRef::create(instance->scriptContext(), name, strlen(name));
    FunctionObjectRef::NativeFunctionInfo info(bindingName, callback, length,
                                               true, true);
    return createBindingInterface(state, instance, info, parent, inheritsError);
}

void initializeBindingObject(ScriptBindingInstance* instance, void* domObject,
                             ObjectRef*& object,
                             BindingConstructorGetter getConstructor)
{
    struct InitData {
        ScriptBindingInstance* instance;
        void* domObject;
        ObjectRef*& object;
        BindingConstructorGetter getConstructor;
    } data{ instance, domObject, object, getConstructor };

    Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, InitData* data) -> ValueRef* {
            auto* object = ObjectRef::create(state);
            data->object = object;
            object->setExtraData(data->domObject);
            auto* constructor = (data->instance->*data->getConstructor)();
            object->setObjectPrototype(
                state, constructor->getFunctionPrototype(state));
            return ValueRef::createUndefined();
        },
        &data);
}

void defineBindingUnscopables(ScriptBindingInstance* instance,
                              ObjectRef* target,
                              std::initializer_list<const char*> names)
{
    Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ObjectRef* target,
           std::initializer_list<const char*>* names) -> ValueRef* {
            auto* unscopables = ObjectRef::create(state);
            for (const auto* name : *names) {
                unscopables->defineDataProperty(
                    state, StringRef::createFromASCII(name, strlen(name)),
                    ValueRef::create(true), true, true, true);
            }
            target->defineDataProperty(
                state, state->context()->vmInstance()->unscopablesSymbol(),
                unscopables, false, false, true);
            return ValueRef::createUndefined();
        },
        target, &names);
}

void throwBindingOperationError(ExecutionStateRef* state,
                                const char* interfaceName,
                                const char* operation, const char* reason,
                                const char* file, int line)
{
    COMPOSE_MESSAGE(message, FAILED_TO_EXECUTE, operation, interfaceName,
                    reason);
    throwBindingTypeError(state, message, file, line);
}

void throwBindingSetterError(ExecutionStateRef* state,
                             const char* interfaceName, const char* property,
                             const char* reason, const char* file, int line)
{
    COMPOSE_MESSAGE(message, FAILED_TO_SET_PROPERTY, property, interfaceName,
                    reason);
    throwBindingTypeError(state, message, file, line);
}

void throwBindingConstructorError(ExecutionStateRef* state,
                                  const char* interfaceName, const char* reason,
                                  const char* file, int line)
{
    COMPOSE_MESSAGE(message, FAILED_TO_CONSTRUCT, interfaceName, reason);
    throwBindingTypeError(state, message, file, line);
}

void throwBindingConstructorWithoutNew(ExecutionStateRef* state,
                                       const char* interfaceName,
                                       const char* file, int line)
{
    COMPOSE_MESSAGE(message, CALLED_CONSTRUCTOR_WITHOUT_NEW, interfaceName);
    throwBindingTypeError(state, message, file, line);
}

void throwBindingArgumentCountError(ExecutionStateRef* state,
                                    const char* interfaceName,
                                    Optional<const char*> operation,
                                    const char* required, size_t actual,
                                    const char* file, int line)
{
    char count[std::numeric_limits<size_t>::digits10 + 2];
    snprintf(count, sizeof(count), "%zu", actual);
    COMPOSE_MESSAGE(reason, ARGS_NOT_ENOUGH, required, count);
    if (operation) {
        throwBindingOperationError(state, interfaceName, operation.value(),
                                   reason, file, line);
    }
    throwBindingConstructorError(state, interfaceName, reason, file, line);
}

void rethrowBindingDOMException(ExecutionStateRef* state,
                                DOMException* exception, const char* file,
                                int line)
{
    state->throwException(exception->scriptValue());
    reportReleaseAssertNotReached(file, line);
}

void setDerivedBindingPrototype(ExecutionStateRef* state, ObjectRef* newTarget,
                                ScriptWrappable* result)
{
    ValueRef* prototype;
    if (newTarget->isFunctionObject()) {
        prototype = newTarget->asFunctionObject()->getFunctionPrototype(state);
    } else {
        auto* instance = fetchScriptBindingInstance(state->context());
        prototype = newTarget->get(state, scriptStringPrototype(instance));
    }
    result->scriptObject()->setPrototype(state, prototype);
}

} // namespace Starfish
