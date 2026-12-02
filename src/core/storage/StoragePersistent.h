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

#ifndef __StarfishStoragePersistent__
#define __StarfishStoragePersistent__

#include "core/storage/StorageInternal.h"

#include "rapidjson/document.h"

namespace Starfish {

class WebOrigin;
class StorageDiskWriter;

// CrtAllocator frees a replaced or removed value; the default pool
// allocator would keep every value ever set for the process lifetime.
typedef rapidjson::GenericDocument<rapidjson::UTF8<>, rapidjson::CrtAllocator>
    JsonDocument;

class StoragePersistent : public StorageInternal {
public:
    StoragePersistent(StorageType storageType, WebOrigin* webOrigin,
                      StorageDiskWriter* diskWriter);
    virtual ~StoragePersistent(){};

    unsigned long length() override;
    Optional<String*> key(unsigned long index) override;
    Optional<String*> getItem(String* key) override;
    bool setItem(String* key, String* value) override;
    bool removeItem(String* key) override;
    void clear() override;

    GCVector<String*> getKeyNames() override;

private:
    GCUnorderedMap<String*, String*> m_cache;
    StorageDiskWriter* m_diskWriter = nullptr;
};

// Holds the whole file, read once, and writes it back on every change.
class StorageDiskWriter : public gc {
public:
    StorageDiskWriter(String* localStoragePath);
    virtual ~StorageDiskWriter(){};

    void load(GCUnorderedMap<String*, String*>& out, WebOrigin* webOrigin);
    void setItem(WebOrigin* webOrigin, String* key, String* value);
    void removeItem(WebOrigin* webOrigin, String* key);
    void clear(WebOrigin* webOrigin);
    unsigned long size(WebOrigin* webOrigin);

private:
    void loadFromFileToJsonDocument();
    void writeJsonDocumentAsFile();

    String* m_localStoragePath;
    JsonDocument* m_jsonDocument;
};
} // namespace Starfish

#endif
