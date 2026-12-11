/*
 * Copyright (C) 2010 Google, Inc. All Rights Reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

// Entity data from WebCore/html/parser/create-html-entity-table.

#include "StarfishConfig.h"
#include "HTMLEntityTable.h"

namespace Starfish {

// Store the spellings contiguously. Each spelling's length comes from the
// same literal as its lookup entry, so the pool needs no terminators.
const char HTMLEntityTableEntry::names[] =
#define HTML_ENTITY(id, name, first, second) name
#include "HTMLEntityNames.inc"
#undef HTML_ENTITY
    ;

namespace {
    struct EntityNames {
#define HTML_ENTITY(id, name, first, second) char entity##id[sizeof(name) - 1];
#include "HTMLEntityNames.inc"
#undef HTML_ENTITY
    };
    static_assert(sizeof(EntityNames) <= UINT16_MAX,
                  "entity names must fit in a 16-bit offset");
    static_assert(sizeof(HTMLEntityTableEntry) == 8,
                  "entity metadata must fit in eight bytes");
    static constexpr HTMLEntityTableEntry staticEntityTable[] = {
#define HTML_ENTITY(id, name, first, second) \
    { offsetof(EntityNames, entity##id), second, first, sizeof(name) - 1 },
#include "HTMLEntityNames.inc"
#undef HTML_ENTITY
    };

    static constexpr uint16_t uppercaseOffset[] = {
        0,   27,  39,  75,  129, 159, 167, 189, 201, 230, 237, 245, 305, 314,
        386, 415, 434, 439, 484, 524, 547, 587, 604, 609, 613, 624, 634,
    };

    static constexpr uint16_t lowercaseOffset[] = {
        634,  703,  819,  918,  984,  1051, 1090, 1150, 1178,
        1234, 1242, 1252, 1406, 1446, 1614, 1675, 1744, 1755,
        1859, 2017, 2075, 2127, 2169, 2180, 2204, 2218, 2231,
    };
} // namespace

const HTMLEntityTableEntry* HTMLEntityTable::firstEntryStartingWith(char32_t c)
{
    if (c >= 'A' && c <= 'Z') {
        return staticEntityTable + uppercaseOffset[c - 'A'];
    }
    if (c >= 'a' && c <= 'z') {
        return staticEntityTable + lowercaseOffset[c - 'a'];
    }
    return 0;
}

const HTMLEntityTableEntry* HTMLEntityTable::lastEntryStartingWith(char32_t c)
{
    if (c >= 'A' && c <= 'Z') {
        return staticEntityTable + uppercaseOffset[c - 'A' + 1] - 1;
    }
    if (c >= 'a' && c <= 'z') {
        return staticEntityTable + lowercaseOffset[c - 'a' + 1] - 1;
    }
    return 0;
}

const HTMLEntityTableEntry* HTMLEntityTable::firstEntry()
{
    return &staticEntityTable[0];
}

const HTMLEntityTableEntry* HTMLEntityTable::lastEntry()
{
    return &staticEntityTable[sizeof(staticEntityTable) /
                                  sizeof(staticEntityTable[0]) -
                              1];
}
} // namespace Starfish
