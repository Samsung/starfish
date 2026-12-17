/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_IDB)

#ifndef __StarfishIDBVersionChangeEvent__
#define __StarfishIDBVersionChangeEvent__

#include "core/dom/Event.h"

namespace Starfish {

struct IDBVersionChangeEventInit : EventInit {
    DEFINE_GETTER_SETTER(uint64_t, oldVersion, OldVersion);
    DEFINE_GETTER_SETTER(Optional<uint64_t>, newVersion, NewVersion);

private:
    uint64_t m_oldVersion{ 0 };
    Optional<uint64_t> m_newVersion;
};

class IDBVersionChangeEvent : public Event {
public:
    IDBVersionChangeEvent(
        ExecutionContext* context, String* type,
        const IDBVersionChangeEventInit& init = IDBVersionChangeEventInit())
        : Event(context, type, init)
        , m_oldVersion(init.oldVersion())
        , m_newVersion(init.newVersion())
    {
    }

    // https://w3c.github.io/IndexedDB/#fire-a-version-change-event
    IDBVersionChangeEvent(ExecutionContext* context, String* type,
                          uint64_t oldVersion, Optional<uint64_t> newVersion)
        : Event(context, type, EventInit(false, false))
        , m_oldVersion(oldVersion)
        , m_newVersion(newVersion)
    {
    }

    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(IDBVersionChangeEvent);

    DEFINE_GETTER(uint64_t, oldVersion);
    DEFINE_GETTER(Optional<uint64_t>, newVersion);

private:
    uint64_t m_oldVersion;
    Optional<uint64_t> m_newVersion;
};

} // namespace Starfish

#endif
#endif
