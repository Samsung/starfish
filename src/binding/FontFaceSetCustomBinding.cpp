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
#include "binding/BindingInterface.h"
#include "binding/ScriptBindingInstance.h"
#include "core/style/FontFace.h"
#include "core/style/FontFaceSet.h"

#include <EscargotPublic.h>

using namespace Escargot;

namespace Starfish {

namespace {

    struct FaceIteration : public gc {
        GCVector<FontFace*> faces;
        size_t index{ 0 };
    };

    // shortcut: the faces are those of the set when the iteration starts, as
    // in Chromium, while Web IDL has it follow later changes.
    template <bool isEntries>
    ValueRef* createIterator(ExecutionStateRef* state, FontFaceSet* fonts)
    {
        auto* iteration = new FaceIteration;
        iteration->faces = fonts->faces();
        return GenericIteratorObjectRef::create(
            state,
            [](ExecutionStateRef* state,
               void* data) -> std::pair<ValueRef*, bool> {
                auto* iteration = static_cast<FaceIteration*>(data);
                if (iteration->index == iteration->faces.size()) {
                    return { ValueRef::createUndefined(), true };
                }
                ValueRef* face =
                    iteration->faces[iteration->index++]->scriptValue();
                if (!isEntries) {
                    return { face, false };
                }
                auto* entry = ValueVectorRef::create();
                entry->pushBack(face);
                entry->pushBack(face);
                return { ArrayObjectRef::create(state, entry), false };
            },
            iteration);
    }

} // namespace

// https://webidl.spec.whatwg.org/#js-setlike
ValueRef* entriesFontFaceSetFunction(ExecutionStateRef* state,
                                     ValueRef* thisValue, size_t argc,
                                     ValueRef** argv, bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(FontFaceSet);
    return createIterator<true>(state, originalObj);
}

ValueRef* keysFontFaceSetFunction(ExecutionStateRef* state, ValueRef* thisValue,
                                  size_t argc, ValueRef** argv,
                                  bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(FontFaceSet);
    return createIterator<false>(state, originalObj);
}

ValueRef* valuesFontFaceSetFunction(ExecutionStateRef* state,
                                    ValueRef* thisValue, size_t argc,
                                    ValueRef** argv, bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(FontFaceSet);
    return createIterator<false>(state, originalObj);
}

ValueRef* forEachFontFaceSetFunction(ExecutionStateRef* state,
                                     ValueRef* thisValue, size_t argc,
                                     ValueRef** argv, bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(FontFaceSet);
    if (argc < 1) {
        throwBindingArgumentCountError(state, "FontFaceSet", "forEach", "1",
                                       argc, __MODULE__, __LINE__);
    }
    if (!argv[0]->isCallable()) {
        throwBindingOperationError(state, "FontFaceSet", "forEach",
                                   "The callback is not a function.",
                                   __MODULE__, __LINE__);
    }

    ValueRef* receiver = argc > 1 ? argv[1] : ValueRef::createUndefined();
    const auto faces = originalObj->faces();
    for (auto* face : faces) {
        ValueRef* value = face->scriptValue();
        ValueRef* arguments[] = { value, value, thisValue };
        argv[0]->call(state, receiver, 3, arguments);
    }
    return ValueRef::createUndefined();
}

void FontFaceSet::postInit(ScriptBindingInstance* instance)
{
    // An IDL operation cannot be named @@iterator.
    Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, FontFaceSet* self) -> ValueRef* {
            auto* prototype = self->m_object->getPrototype(state)->asObject();
            auto* iterator = state->context()->vmInstance()->iteratorSymbol();
            if (!prototype->hasOwnProperty(state, iterator)) {
                prototype->defineDataProperty(
                    state, iterator,
                    prototype->get(state, StringRef::createFromASCII("values")),
                    true, false, true);
            }
            return ValueRef::createUndefined();
        },
        this);
}

} // namespace Starfish
