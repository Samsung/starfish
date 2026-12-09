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

#ifndef __StarfishWeakPointer__
#define __StarfishWeakPointer__

#include "StarfishBase.h"

namespace Starfish {

// Copies share a collectable atomic slot. Its address stays registered even
// when a GCVector relocates, and BDWGC retires the link with the slot.
template <typename T>
class WeakPointer {
public:
    WeakPointer() = default;

    explicit WeakPointer(T* target)
        : m_slot(static_cast<void**>(GC_MALLOC_ATOMIC(sizeof(void*))))
    {
        void* base = GC_base(target);
        STARFISH_RELEASE_ASSERT(base && m_slot);
        *m_slot = target;
        int result = GC_general_register_disappearing_link(m_slot, base);
        STARFISH_RELEASE_ASSERT(result == GC_SUCCESS);
    }

    Optional<T*> get() const
    {
        if (!m_slot) {
            return nullptr;
        }
        // Promote the weak target while the collector cannot clear the slot.
        return static_cast<T*>(GC_call_with_alloc_lock(readSlot, m_slot));
    }

private:
    static void* GC_CALLBACK readSlot(void* slot)
    {
        return *static_cast<void**>(slot);
    }

    void** m_slot{ nullptr };
};

} // namespace Starfish

#endif
