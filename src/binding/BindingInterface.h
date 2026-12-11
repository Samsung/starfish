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

#ifndef __StarfishBindingInterface__
#define __StarfishBindingInterface__

#include "binding/ScriptWrappable.h"
#include <EscargotPublic.h>
#include <initializer_list>

namespace Starfish {

class DOMException;
class Element;
class EventListener;
class QualifiedName;
class StaticStrings;

using ReflectedAttribute = QualifiedName StaticStrings::*;
Escargot::ValueRef* getReflectedString(Escargot::ExecutionStateRef* state,
                                       Element* element,
                                       ReflectedAttribute attribute);
Escargot::ValueRef* getReflectedBoolean(Escargot::ExecutionStateRef* state,
                                        Element* element,
                                        ReflectedAttribute attribute);
void setReflectedString(Escargot::ExecutionStateRef* state, Element* element,
                        ReflectedAttribute attribute,
                        Escargot::ValueRef* value);
void setReflectedBoolean(Escargot::ExecutionStateRef* state, Element* element,
                         ReflectedAttribute attribute,
                         Escargot::ValueRef* value);
Escargot::ValueRef* bindingEventHandlerValue(Optional<EventListener*> listener);

using BindingConstructorGetter =
    Escargot::FunctionObjectRef* (ScriptBindingInstance::*)();

struct BindingInterface {
    Escargot::FunctionObjectRef* constructor;
    Escargot::ObjectRef* prototype;
};

BindingInterface createBindingInterface(
    Escargot::ExecutionStateRef* state, ScriptBindingInstance* instance,
    const char* name, Escargot::ScriptNativeFunctionPointer callback,
    size_t length, Optional<BindingConstructorGetter> parent,
    bool inheritsError);
BindingInterface createBindingInterface(
    Escargot::ExecutionStateRef* state, ScriptBindingInstance* instance,
    const char* name,
    Escargot::FunctionObjectRef::NativeFunctionWithNewTargetPointer callback,
    size_t length, Optional<BindingConstructorGetter> parent,
    bool inheritsError);

void initializeBindingObject(ScriptBindingInstance* instance, void* domObject,
                             Escargot::ObjectRef*& object,
                             BindingConstructorGetter getConstructor);

void defineBindingUnscopables(ScriptBindingInstance* instance,
                              Escargot::ObjectRef* target,
                              std::initializer_list<const char*> names);

NO_RETURN NEVER_INLINE void throwBindingOperationError(
    Escargot::ExecutionStateRef* state, const char* interfaceName,
    const char* operation, const char* reason, const char* file, int line);
NO_RETURN NEVER_INLINE void throwBindingSetterError(
    Escargot::ExecutionStateRef* state, const char* interfaceName,
    const char* property, const char* reason, const char* file, int line);
NO_RETURN NEVER_INLINE void throwBindingConstructorError(
    Escargot::ExecutionStateRef* state, const char* interfaceName,
    const char* reason, const char* file, int line);
NO_RETURN NEVER_INLINE void throwBindingConstructorWithoutNew(
    Escargot::ExecutionStateRef* state, const char* interfaceName,
    const char* file, int line);
NO_RETURN NEVER_INLINE void throwBindingArgumentCountError(
    Escargot::ExecutionStateRef* state, const char* interfaceName,
    Optional<const char*> operation, const char* required, size_t actual,
    const char* file, int line);
NO_RETURN NEVER_INLINE void rethrowBindingDOMException(
    Escargot::ExecutionStateRef* state, DOMException* exception,
    const char* file, int line);

NEVER_INLINE void setDerivedBindingPrototype(Escargot::ExecutionStateRef* state,
                                             Escargot::ObjectRef* newTarget,
                                             ScriptWrappable* result);

} // namespace Starfish

#endif
