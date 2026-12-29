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

#ifndef __StarfishIDBConnection__
#define __StarfishIDBConnection__

#include <string>
#include <unordered_map>

#include "core/modules/indexeddb/IDBDatabaseIdentifier.h"
#include "core/modules/indexeddb/IDBRequest.h"

namespace Starfish {

class IDBBackingStore;
struct OpenDBRequestData;
struct DeleteDBRequestData;
struct CommitUpgradeData;

// State of the IDB thread. It lives on that thread's stack and holds plain
// data only: the thread collects its own heap and must not keep anything
// that belongs to a requester's heap.
class IDBConnectionData {
public:
    // Version of every database opened so far, by "<origin> <name>". The
    // backing store has the versions of committed upgrades.
    // TODO: resolve the issues when multiple processes modify the same storage
    // key.
    std::unordered_map<std::string, unsigned long long> m_versions;
};

// NOTE: The IDBConnection class is created from Window and Worker by
// IDBStorageManager. And This class is not thread-safe. Functions in this class
// must be called only on the main work thread of IDBTaskQueue.

class IDBConnection {
public:
    friend class IDBStorageManager;

    IDBConnection(const std::string& dbName, IDBDatabaseIdentifier identifier);

    static void openDatabase(IDBConnectionData* connectionData,
                             OpenDBRequestData* data);
    static void deleteDatabase(IDBConnectionData* connectionData,
                               DeleteDBRequestData* data);
    static void commitUpgrade(IDBConnectionData* connectionData,
                              CommitUpgradeData* data);

    IDBRequestErrorType storeRecode(const std::string& name, const char* value,
                                    size_t valueSize, int64_t keyHash,
                                    bool noOverwrite);

    bool retrieveValue(const std::string& name, int64_t keyHash, char*& data,
                       size_t& dataSize);

    IDBBackingStore* backingStore();

    DEFINE_GETTER(IDBDatabaseIdentifier, dbIdentifier);
    DEFINE_GETTER_SETTER(unsigned long long, version, Version);

private:
    std::unique_ptr<IDBBackingStore> m_backingStore;
    const std::string m_dbName;
    IDBDatabaseIdentifier m_dbIdentifier;
    unsigned long long m_version;
    // Key of the database in IDBConnectionData::m_versions.
    std::string m_databaseKey;
};

} // namespace Starfish

#endif
#endif
