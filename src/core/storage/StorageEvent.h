/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishStorageEvent__
#define __StarfishStorageEvent__

#include "core/dom/Event.h"
#include "core/storage/Storage.h"

namespace Starfish {

struct StorageEventInit : EventInit {
    STARFISH_MAKE_STACK_ALLOCATED()
public:
    DEFINE_GETTER_SETTER(Optional<String*>, key, Key);
    DEFINE_GETTER_SETTER(Optional<String*>, oldValue, OldValue);
    DEFINE_GETTER_SETTER(Optional<String*>, newValue, NewValue);
    DEFINE_GETTER_SETTER(String*, url, Url);
    DEFINE_GETTER_SETTER(Optional<Storage*>, storageArea, StorageArea);

private:
    Optional<String*> m_key;
    Optional<String*> m_oldValue;
    Optional<String*> m_newValue;
    String* m_url{ String::emptyString };
    Optional<Storage*> m_storageArea;
};

class StorageEvent : public Event {
public:
    explicit StorageEvent(ExecutionContext* context)
        : Event(context)
    {
    }
    StorageEvent(ExecutionContext* context, String* type,
                 const StorageEventInit& init = StorageEventInit())
        : Event(context, type, init)
        , m_key(init.key())
        , m_oldValue(init.oldValue())
        , m_newValue(init.newValue())
        , m_url(init.url())
        , m_storageArea(init.storageArea())
    {
    }
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    bool isStorageEvent() const override;

    DEFINE_GETTER(Optional<String*>, key);
    DEFINE_GETTER(Optional<String*>, oldValue);
    DEFINE_GETTER(Optional<String*>, newValue);
    DEFINE_GETTER(String*, url);
    DEFINE_GETTER(Optional<Storage*>, storageArea);

    void initStorageEvent(String* type, bool bubbles = false,
                          bool cancelable = false, Optional<String*> key = {},
                          Optional<String*> oldValue = {},
                          Optional<String*> newValue = {},
                          String* url = String::emptyString,
                          Optional<Storage*> storageArea = {})
    {
        if (isDispatched()) {
            return;
        }
        initEvent(type, bubbles, cancelable);
        m_key = key;
        m_oldValue = oldValue;
        m_newValue = newValue;
        m_url = url;
        m_storageArea = storageArea;
    }

private:
    Optional<String*> m_key;
    Optional<String*> m_oldValue;
    Optional<String*> m_newValue;
    String* m_url{ String::emptyString };
    Optional<Storage*> m_storageArea;
};

} // namespace Starfish
#endif
