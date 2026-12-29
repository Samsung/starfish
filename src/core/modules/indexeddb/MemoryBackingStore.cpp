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
#include "platform/file/PlatformDirectory.h"
#include "platform/file/PlatformFile.h"
#include "core/util/debug/Trace.h"
#include "core/modules/indexeddb/IDBRequest.h"
#include "core/modules/indexeddb/IDBStorageManager.h"
#include "core/modules/indexeddb/MemoryBackingStore.h"

namespace Starfish {

// The strings built here live on the IDB thread's own heap and only serve
// the file-system calls below.
static String* pathString(const std::string& s)
{
    return String::fromUTF8(s.data(), s.length());
}

static String* joinPath(String* first)
{
    return first;
}

template <typename... Types>
static String* joinPath(String* first, Types... args)
{
    return first->concat("/")->concat(joinPath(args...));
}

// Origins and database/store names come from web content: percent-encode
// all but [A-Za-z0-9_-] so no name can contain "/" or form "..", and prefix
// "_" so that no component is empty.
static String* toPathComponent(const std::string& name)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out = "_";
    for (unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            out += c;
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0xF];
        }
    }
    // A file name is limited to 255 bytes and encoding can triple a name:
    // keep a long one's prefix plus a hash of the whole name (FNV-1a, stable
    // across builds). '~' is always encoded, so no short name looks alike.
    static const size_t kMaxLength = 200;
    if (out.length() > kMaxLength) {
        uint64_t hash = 14695981039346656037ULL;
        for (unsigned char c : name) {
            hash = (hash ^ c) * 1099511628211ULL;
        }
        char suffix[18];
        snprintf(suffix, sizeof(suffix), "~%016llx",
                 static_cast<unsigned long long>(hash));
        out.resize(kMaxLength - (sizeof(suffix) - 1));
        out += suffix;
    }
    return String::createASCIIString(out.c_str(), out.length());
}

static String* originDirectoryPath(const std::string& origin)
{
    return joinPath(IDBStorageManager::instance().getIDBLocalStoragePath(),
                    toPathComponent(origin));
}

void MemoryBackingStore::open(const std::string& origin,
                              const std::string& name,
                              unsigned long long version)
{
    String* originPath = originDirectoryPath(origin);
    PlatformDirectoryUtil::createDirectory(originPath);

    String* openPath = joinPath(originPath, toPathComponent(name));

    m_openPath = openPath->toUTF8NonGCString();

    PlatformDirectoryUtil::createDirectory(openPath);

    TRACE(IDB, m_openPath);
}

// Kept in the database's directory, so it is removed along with the records.
// The directory of an object store starts with "_", so none has this name.
static const char kVersionFileName[] = "version";

bool MemoryBackingStore::storeVersion(unsigned long long version)
{
    std::string path = m_openPath + "/" + kVersionFileName;
    std::string temporaryPath = path + ".tmp";
    std::string text = std::to_string(version);

    auto out = PlatformFile::open(temporaryPath, PlatformFile::FileMode::Write);
    if (!out) {
        return false;
    }
    bool written = out->write((void*)text.data(), sizeof(char), text.size()) ==
                       text.size() &&
                   out->flush() == 0;
    out.reset();

    return written && PlatformFileUtil::replaceFile(temporaryPath, path);
}

unsigned long long MemoryBackingStore::readVersion(const std::string& origin,
                                                   const std::string& name)
{
    auto in = PlatformFile::open(joinPath(originDirectoryPath(origin),
                                          toPathComponent(name),
                                          pathString(kVersionFileName)),
                                 PlatformFile::FileMode::Read);
    if (!in) {
        return 0;
    }

    // The longest unsigned long long has 20 digits.
    char text[21];
    size_t length = in->read(text, sizeof(char), sizeof(text));
    if (length == sizeof(text)) {
        return 0;
    }
    unsigned long long version = 0;
    for (size_t i = 0; i < length; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
        version = version * 10 + (text[i] - '0');
    }
    return version;
}

bool MemoryBackingStore::remove(const std::string& origin,
                                const std::string& name)
{
    String* path = joinPath(originDirectoryPath(origin), toPathComponent(name));
    PlatformDirectory* dir = PlatformDirectory::create();
    if (!dir->open(path)) {
        return true;
    }
    dir->close();
    dir->removeDir();
    if (!dir->open(path)) {
        return true;
    }
    dir->close();
    return false;
}

IDBRequestErrorType MemoryBackingStore::addOrPut(const std::string& storeName,
                                                 const char* data,
                                                 size_t dataSize,
                                                 int64_t keyHash,
                                                 bool noOverwrite)
{
    String* path = joinPath(pathString(m_openPath), toPathComponent(storeName));

    PlatformDirectoryUtil::createDirectory(path);

    path = joinPath(path, String::fromInt64(keyHash));
    // Checked before opening for write, which truncates the record.
    if (noOverwrite && PlatformFile::open(path, PlatformFile::FileMode::Read)) {
        return IDBRequestErrorType::OverWriteError;
    }

    auto out = PlatformFile::open(path, PlatformFile::FileMode::Write);
    if (!out) {
        return IDBRequestErrorType::Unknown;
    }

    TRACE(CSTR(path));
    size_t size = out->write((void*)data, sizeof(char), dataSize);

    return size == dataSize ? IDBRequestErrorType::None
                            : IDBRequestErrorType::Unknown;
}

bool MemoryBackingStore::get(const std::string& storeName, int64_t keyHash,
                             char*& data, size_t& dataSize)
{
    String* path = joinPath(pathString(m_openPath), toPathComponent(storeName),
                            String::fromInt64(keyHash));
    TRACE(IDB, CSTR(path));

    auto in = PlatformFile::open(path, PlatformFile::FileMode::Read);
    if (!in) {
        return true;
    }

    dataSize = in->size();
    data = static_cast<char*>(malloc(dataSize));
    if (in->read(data, sizeof(char), dataSize) != dataSize) {
        free(data);
        // The caller frees a buffer it is handed, failure or not.
        data = nullptr;
        dataSize = 0;
        TRACE(IDB, "read error");
        return false;
    }

    TRACE(IDB, "get data: size(", dataSize, ")");

    return true;
}

} // namespace Starfish

#endif
