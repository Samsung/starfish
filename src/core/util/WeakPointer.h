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
        STARFISH_ASSERT(GC_base(target) && m_slot);
        *m_slot = target;
        if (GC_GENERAL_REGISTER_DISAPPEARING_LINK_SAFE(m_slot, target) !=
            GC_SUCCESS) {
            *m_slot = nullptr;
            STARFISH_ASSERT(false);
        }
    }

    Optional<T*> get() const
    {
        // Access only on the thread that owns this isolated GC heap.
        return m_slot ? static_cast<T*>(*m_slot) : nullptr;
    }

private:
    void** m_slot{ nullptr };
};

} // namespace Starfish

#endif
