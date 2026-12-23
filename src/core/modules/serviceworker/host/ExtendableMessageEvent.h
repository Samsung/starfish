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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
#ifndef __StarfishExtendableMessageEvent__
#define __StarfishExtendableMessageEvent__

#include "core/modules/serviceworker/host/ExtendableEvent.h"

namespace Starfish {

class Client;
class MessagePort;

// https://w3c.github.io/ServiceWorker/#dictdef-extendablemessageeventinit
struct ExtendableMessageEventInit : ExtendableEventInit {
    STARFISH_MAKE_STACK_ALLOCATED();

public:
    ExtendableMessageEventInit()
        : ExtendableEventInit()
    {
    }

    ScriptValue data() const
    {
        return m_data;
    }
    void setData(ScriptValue data)
    {
        m_data = data;
    }
    String* origin() const
    {
        return m_origin;
    }
    void setOrigin(String* origin)
    {
        m_origin = origin;
    }
    String* lastEventId() const
    {
        return m_lastEventId;
    }
    void setLastEventId(String* lastEventId)
    {
        m_lastEventId = lastEventId;
    }
    Optional<Client*> source() const
    {
        return m_source;
    }
    void setSource(Optional<Client*> source)
    {
        m_source = source;
    }
    GCVector<MessagePort*> ports() const
    {
        return m_ports;
    }
    void setPorts(GCVector<MessagePort*>& ports)
    {
        m_ports = ports;
    }

private:
    ScriptValue m_data{ scriptNull() };
    String* m_origin{ String::emptyString };
    String* m_lastEventId{ String::emptyString };
    Optional<Client*> m_source;
    GCVector<MessagePort*> m_ports;
};

// https://w3c.github.io/ServiceWorker/#extendablemessageevent-interface
class ExtendableMessageEvent : public ExtendableEvent {
public:
    ExtendableMessageEvent(ExecutionContext* executionContext,
                           String* eventType)
        : ExtendableEvent(executionContext, eventType)
    {
    }
    ExtendableMessageEvent(ExecutionContext* executionContext,
                           String* eventType,
                           const ExtendableMessageEventInit& init)
        : ExtendableEvent(executionContext, eventType, init)
        , m_data(init.data())
        , m_origin(init.origin())
        , m_lastEventId(init.lastEventId())
        , m_source(init.source())
        , m_ports(init.ports())
    {
    }

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(ExtendableMessageEvent);

    ScriptValue data() const
    {
        return m_data;
    }
    String* origin() const
    {
        return m_origin;
    }
    String* lastEventId() const
    {
        return m_lastEventId;
    }
    Optional<Client*> source() const
    {
        return m_source;
    }
    GCVector<MessagePort*> ports() const
    {
        return m_ports;
    }

private:
    ScriptValue m_data{ scriptNull() };
    String* m_origin{ String::emptyString };
    String* m_lastEventId{ String::emptyString };
    Optional<Client*> m_source;
    GCVector<MessagePort*> m_ports;
};

} // namespace Starfish

#endif
#endif
