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

#ifndef __StarfishMemoryBackingStore__
#define __StarfishMemoryBackingStore__

#include "core/modules/indexeddb/IDBBackingStore.h"

namespace Starfish {

// NOTE: The MemoryBackingStore class is called only on the main work thread of
// IDBTaskQueue.

class MemoryBackingStore final : public IDBBackingStore {
public:
    void open(const std::string& origin, const std::string& name,
              unsigned long long version) override;

    bool storeVersion(unsigned long long version) override;

    // The stored version of a database; 0 when there is none.
    static unsigned long long readVersion(const std::string& origin,
                                          const std::string& name);

    // Removes a database's records; true when none are left, so also when
    // there was no such database.
    static bool remove(const std::string& origin, const std::string& name);

    IDBRequestErrorType addOrPut(const std::string& storeName, const char* data,
                                 size_t dataSize, int64_t keyHash,
                                 bool noOverwrite) override;

    bool get(const std::string& storeName, int64_t keyHash, char*& data,
             size_t& dataSize) override;

private:
    std::string m_openPath;
};
} // namespace Starfish

#endif
#endif
