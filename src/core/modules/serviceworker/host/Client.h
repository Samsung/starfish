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
#ifndef __StarfishClient__
#define __StarfishClient__

#include "binding/ScriptWrappable.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"

namespace Starfish {

class ServiceWorkerGlobalScope;
class String;
struct ServiceWorkerClientEntry;

// https://w3c.github.io/ServiceWorker/#client-interface
class Client : public ScriptWrappable {
public:
    Client(ServiceWorkerGlobalScope* globalScope, ServiceWorkerClientId id,
           ServiceWorkerClientEntry* entry);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual ScriptBindingInstance* scriptBindingInstance() override;
    DECLARE_BINDING_TYPE(Client);

    // binding interface
    String* url() const
    {
        return m_url;
    }
    String* id() const;
    String* type() const;
    String* frameType() const;
    void postMessage(ScriptValue message, GCVector<ScriptObject>& transfer);

protected:
    ServiceWorkerGlobalScope* globalScope() const
    {
        return m_globalScope;
    }

private:
    ServiceWorkerGlobalScope* m_globalScope;
    ServiceWorkerClientId m_id;
    String* m_url;
    bool m_isNested;
    bool m_isWorker;
};

} // namespace Starfish

#endif
#endif
