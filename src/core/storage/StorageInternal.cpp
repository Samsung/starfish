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

#include "StarfishConfig.h"
#include "core/storage/StorageInternal.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/WebOrigin.h"

namespace Starfish {

StorageInternal::~StorageInternal()
{
}

StorageInternal::StorageInternal(StorageType storageType, WebOrigin* webOrigin)
    : m_storageType(storageType)
    , m_webOrigin(webOrigin)
{
}

// https://storage.spec.whatwg.org/#obtain-a-storage-key
Optional<StorageKey*> StorageInternal::getStorageKey(ExecutionContext* context)
{
    if (context->webOrigin()->isOpaque()) {
        return nullptr;
    }

    // TODO: 3. If the user has disabled storage, then return failure.
    // The key is the origin itself, never the <base href>-controlled URL.
    return context->webOrigin();
}

// shortcut: a supplementary character counts as one code unit when the
// string is not stored as UTF-16, so the quota is approximate; count UTF-16
// code units if it must be exact.
size_t StorageInternal::storedBytes(String* key, String* value)
{
    return (key->length() + value->length()) * sizeof(char16_t);
}

bool StorageInternal::reserve(String* key, Optional<String*> old, String* value)
{
    size_t used = m_usedBytes + storedBytes(key, value);
    if (old) {
        used -= storedBytes(key, old.value());
    }
    // An origin already past the quota (a file from before it) may still
    // replace a value with one that does not grow its usage.
    if (used > kQuotaBytes && used > m_usedBytes) {
        return false;
    }
    m_usedBytes = used;
    return true;
}

void StorageInternal::release(String* key, String* value)
{
    m_usedBytes -= storedBytes(key, value);
}

StorageMemory::StorageMemory(StorageType storageType, WebOrigin* webOrigin)
    : StorageInternal(storageType, webOrigin)
{
}

unsigned long StorageMemory::length()
{
    return m_map.size();
}

Optional<String*> StorageMemory::key(unsigned long index)
{
    if (index >= m_map.size()) {
        return nullptr;
    }
    auto itr = std::next(m_map.begin(), index);
    return itr->first;
}

Optional<String*> StorageMemory::getItem(String* key)
{
    auto itr = m_map.find(key);
    if (itr == m_map.end()) {
        return nullptr;
    }

    return itr->second;
}

GCVector<String*> StorageMemory::getKeyNames()
{
    GCVector<String*> ret;

    auto iter = m_map.begin();
    while (iter != m_map.end()) {
        ret.push_back(iter->first);
        iter++;
    }

    return ret;
}

bool StorageMemory::setItem(String* key, String* value)
{
    auto iter = m_map.find(key);
    if (!reserve(key, iter == m_map.end() ? Optional<String*>() : iter->second,
                 value)) {
        return false;
    }
    if (iter == m_map.end()) {
        m_map.insert(std::make_pair(key, value));
    } else {
        iter.value() = value;
    }

    return true;
}

bool StorageMemory::removeItem(String* key)
{
    auto iter = m_map.find(key);
    if (iter != m_map.end()) {
        release(key, iter->second);
        m_map.erase(iter);
    }

    return true;
}

void StorageMemory::clear()
{
    m_map.clear();
    m_usedBytes = 0;
}
} // namespace Starfish
