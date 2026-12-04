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

#include "Storage.h"

#include "core/storage/StorageInternal.h"
#include "core/dom/QuotaExceededError.h"
#include "core/page/Window.h"
#include "core/dom/Document.h"
#include "core/dom/WebOrigin.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/WebView.h"
#include "core/storage/StorageEvent.h"
#include "core/storage/StorageNamespace.h"
#include "platform/loader/ResourceURL.h"

namespace Starfish {

Storage::Storage(Window* window, StorageInternal* storageInternal)
    : ScriptWrappable(this)
    , WindowHoldable(window)
    , m_storageInternal(storageInternal)
{
}

unsigned long Storage::length()
{
    return m_storageInternal->length();
}

Optional<String*> Storage::key(unsigned long index)
{
    return m_storageInternal->key(index);
}

Optional<String*> Storage::getItem(String* key)
{
    return m_storageInternal->getItem(key);
}

bool Storage::setItem(String* key, String* value)
{
    auto oldValue = getItem(key);
    if (oldValue && oldValue.value()->equals(value)) {
        return true;
    }
    // A string coming from script can be an EscargotStringView, which keeps
    // a live pointer into its VM instance. Storage outlives the document
    // that wrote the entry, so storing the view as-is would pin the
    // previous VM instance - and with it the whole previous document.
    // Detach from the view before handing it to storage.
    auto* storedKey = String::fromStringView(key);
    auto* storedValue = String::fromStringView(value);
    if (!m_storageInternal->setItem(storedKey, storedValue)) {
        // HTML setItem() step 4: a value that cannot be stored throws.
        throw new QuotaExceededError(window()->executionContext(),
                                     "The origin's storage quota is full.");
    }
    broadcast(storedKey, oldValue, storedValue);
    return true;
}

void Storage::defaultNamedEnumerator(GCVector<String*>& enums)
{
    enums = m_storageInternal->getKeyNames();
}

bool Storage::defaultNamedDeleter(String* key)
{
    return removeItem(key);
}

bool Storage::removeItem(String* key)
{
    auto oldValue = getItem(key);
    if (!oldValue) {
        return true;
    }
    if (!m_storageInternal->removeItem(key)) {
        return false;
    }
    broadcast(String::fromStringView(key), oldValue, {});
    return true;
}

void Storage::clear()
{
    if (!length()) {
        return;
    }
    m_storageInternal->clear();
    broadcast({}, {}, {});
}

void Storage::broadcast(Optional<String*> key, Optional<String*> oldValue,
                        Optional<String*> newValue)
{
    // The namespace selects the profile or top-level session. Within it,
    // notify the other same-origin windows using each recipient's Storage.
    // https://html.spec.whatwg.org/multipage/webstorage.html#concept-storage-broadcast
    bool local = m_storageInternal->storageType() == StorageType::Local;
    auto* view = window()->webView();
    auto* scope =
        local ? view->localStorageNamespace() : view->sessionStorageNamespace();
    auto* origin = document()->webOrigin();
    StorageEventInit init;
    init.setKey(key);
    init.setOldValue(oldValue);
    init.setNewValue(newValue);
    init.setUrl(document()->documentURI()->href());

    for (auto* recipient : scope->windows()) {
        if (recipient == window() ||
            !origin->isSameOrigin(recipient->document()->webOrigin())) {
            continue;
        }
        init.setStorageArea(local ? recipient->localStorage()
                                  : recipient->sessionStorage());
        auto* event = new StorageEvent(
            recipient->executionContext(),
            recipient->staticStrings()->m_storage.localName(), init);
        recipient->webView()->messageLoop()->addIdler(
            recipient,
            [](size_t, void* target, void* data) {
                static_cast<Window*>(target)->dispatchEventByUA(
                    static_cast<StorageEvent*>(data));
            },
            recipient, event);
    }
}
} // namespace Starfish
