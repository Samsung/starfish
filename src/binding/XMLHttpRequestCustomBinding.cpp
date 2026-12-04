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
#include "core/dom/DOMException.h"
#include "binding/generated/BlobOrBufferSourceOrFormDataOrURLSearchParamsOrUSVStringUnion.h"
#include "core/xml/XMLHttpRequest.h"

#include <EscargotPublic.h>
using namespace Escargot;

namespace Starfish {

extern XMLHttpRequestBodyInit
toBlobOrBufferSourceOrFormDataOrURLSearchParamsOrUSVStringFromValueRef(
    ExecutionStateRef* state, ValueRef* from);

ValueRef* sendXMLHttpRequestFunction(ExecutionStateRef* state,
                                     ValueRef* thisValue, size_t argc,
                                     ValueRef** argv, bool isNewExpression)
{
    GENERATE_THIS_AND_CHECK_TYPE(XMLHttpRequest);

    XMLHttpRequestBodyInit body;
    if (argc && !argv[0]->isUndefinedOrNull()) {
        ValueRef* value = argv[0];
        if (value->isObject()) {
            auto* object = value->asObject();
            if (object->isSharedArrayBufferObject() ||
                (object->isArrayBufferView() &&
                 object->asArrayBufferView()
                     ->buffer()
                     ->isSharedArrayBufferObject())) {
                THROW_EXCEPTION(
                    "Shared buffers cannot be sent by XMLHttpRequest");
            }
        }
        body =
            toBlobOrBufferSourceOrFormDataOrURLSearchParamsOrUSVStringFromValueRef(
                state, value);
        if (body.isNoneValue()) {
            body = XMLHttpRequestBodyInit::createUSVString(
                toBrowserString(state, value));
        }
    }
    try {
        originalObj->send(body);
    } catch (DOMException* e) {
        state->throwException(e->scriptValue());
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    return ValueRef::createUndefined();
}

} // namespace Starfish
