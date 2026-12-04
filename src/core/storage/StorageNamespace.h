/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishStorageNamespace__
#define __StarfishStorageNamespace__

#include "binding/WindowHoldable.h"

namespace Starfish {

class WebOrigin;
class StorageInternal;
class Window;

class StorageNamespace : public gc {
public:
    virtual StorageInternal* storageInternal(WebOrigin* origin) = 0;
    virtual ~StorageNamespace()
    {
    }

    void addWindow(Window* window)
    {
        m_windows.push_back(window);
    }
    void removeWindow(Window* window)
    {
        auto it = std::find(m_windows.begin(), m_windows.end(), window);
        if (it != m_windows.end()) {
            m_windows.erase(it);
        }
    }
    const GCVector<Window*>& windows() const
    {
        return m_windows;
    }

private:
    GCVector<Window*> m_windows;

protected:
    StorageNamespace()
    {
    }
};
} // namespace Starfish

#endif
