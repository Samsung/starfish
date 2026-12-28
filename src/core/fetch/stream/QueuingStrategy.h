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

#ifndef __StarfishQueuingStrategy__
#define __StarfishQueuingStrategy__

#include "binding/ScriptWrappable.h"

namespace Starfish {

// Readers for the dictionaries the stream constructors take. They run within
// a script evaluation and throw what a getter or a conversion throws.
ScriptValue readStreamMember(ScriptExecutionState state, ScriptObject object,
                             const char* key);
Optional<ScriptValue> readStreamCallback(ScriptExecutionState state,
                                         ScriptObject object, const char* key);

// https://streams.spec.whatwg.org/#qs-api
struct QueuingStrategy {
    explicit QueuingStrategy(double defaultHighWaterMark)
        : highWaterMark(defaultHighWaterMark)
    {
    }

    void read(ScriptExecutionState state, ScriptValue strategy);
    // https://streams.spec.whatwg.org/#validate-and-normalize-high-water-mark
    void validateHighWaterMark(ScriptExecutionState state) const;

    double highWaterMark;
    Optional<ScriptValue> size;
};
} // namespace Starfish

#endif
