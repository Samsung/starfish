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

#include "StarfishConfig.h"
#include "core/util/debug/Trace.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "core/modules/indexeddb/MemoryBackingStore.h"
#include "core/modules/indexeddb/IDBOpenDBRequest.h"
#include "core/modules/indexeddb/IDBConnection.h"

namespace Starfish {

// Databases are partitioned by storage key (origin).
static std::string databaseKey(const std::string& origin,
                               const std::string& name)
{
    return origin + ' ' + name;
}

// The version of a database; 0 when it does not exist.
static unsigned long long databaseVersion(
    const IDBConnectionData* connectionData, const std::string& origin,
    const std::string& name)
{
    auto found = connectionData->m_versions.find(databaseKey(origin, name));
    return found != connectionData->m_versions.end()
               ? found->second
               : MemoryBackingStore::readVersion(origin, name);
}

void IDBConnection::openDatabase(IDBConnectionData* connectionData,
                                 OpenDBRequestData* data)
{
    // https://w3c.github.io/IndexedDB/#open-a-database-connection

    unsigned long long dbVersion =
        databaseVersion(connectionData, data->origin, data->name);

    if (!data->version.hasValue()) {
        data->version = Optional<unsigned long long>(dbVersion ? dbVersion : 1);
    }
    data->oldVersion = dbVersion;

    if (dbVersion > data->version.getValue()) {
        data->error = IDBRequestErrorType::VersionError;
        return;
    }

    data->connection = IDBStorageManager::instance().createConnection(
        data->name, data->identifier);
    data->connection->setVersion(data->version.getValue());
    data->connection->m_databaseKey = databaseKey(data->origin, data->name);

    if (dbVersion < data->version.getValue()) {
        // TODO: 10. If db’s version is less than version, then:
        dbVersion = data->version.getValue();
        connectionData->m_versions[data->connection->m_databaseKey] = dbVersion;

        data->upgradeNeeded = true;
    }

    TRACE(IDB, "dbname:", data->name, "version:", dbVersion);
    data->connection->m_backingStore->open(data->origin, data->name, dbVersion);
}

// https://w3c.github.io/IndexedDB/#delete-a-database
// shortcut: open connections get no "versionchange" event and the request no
// "blocked" event; the database goes at once and later writes of such a
// connection fail. Wait for them once IDBDatabase::close() is implemented.
void IDBConnection::deleteDatabase(IDBConnectionData* connectionData,
                                   DeleteDBRequestData* data)
{
    unsigned long long oldVersion =
        databaseVersion(connectionData, data->origin, data->name);

    // Records written before versions were stored have none, so the files are
    // removed even when no version is known.
    if (!MemoryBackingStore::remove(data->origin, data->name)) {
        data->error = IDBRequestErrorType::Unknown;
        return;
    }

    data->oldVersion = oldVersion;
    connectionData->m_versions.erase(databaseKey(data->origin, data->name));
}

// https://w3c.github.io/IndexedDB/#commit-a-transaction
// Stored only now, so an upgrade that is aborted or cut off by the end of the
// process runs again after a restart.
void IDBConnection::commitUpgrade(IDBConnectionData* connectionData,
                                  CommitUpgradeData* data)
{
    IDBConnection* connection = data->connection;
    auto found = connectionData->m_versions.find(connection->m_databaseKey);
    // Deletion does not wait for this connection: the database may be gone or
    // created anew by now.
    if (found == connectionData->m_versions.end() ||
        found->second != connection->m_version) {
        return;
    }

    // shortcut: a failure does not abort the upgrade, which only runs again
    // after a restart; abort once transactions can be rolled back.
    if (!connection->m_backingStore->storeVersion(connection->m_version)) {
        STARFISH_LOG_ERROR("Failed to store an IndexedDB version");
    }
}

IDBConnection::IDBConnection(const std::string& dbName,
                             IDBDatabaseIdentifier identifier)
    : m_backingStore(std::make_unique<MemoryBackingStore>())
    , m_dbName(dbName)
    , m_dbIdentifier(identifier)
    , m_version(0)
{
}

IDBRequestErrorType IDBConnection::storeRecode(const std::string& name,
                                               const char* data,
                                               size_t dataSize, int64_t keyHash,
                                               bool noOverwrite)
{
    // TODO:
    // https://w3c.github.io/IndexedDB/#store-a-record-into-an-object-store
    return m_backingStore->addOrPut(name, data, dataSize, keyHash, noOverwrite);
}

bool IDBConnection::retrieveValue(const std::string& name, int64_t keyHash,
                                  char*& data, size_t& dataSize)
{
    // TODO:
    // https://w3c.github.io/IndexedDB/#retrieve-a-value-from-an-object-store
    return m_backingStore->get(name, keyHash, data, dataSize);
}

IDBBackingStore* IDBConnection::backingStore()
{
    return m_backingStore.get();
}

} // namespace Starfish

#endif
