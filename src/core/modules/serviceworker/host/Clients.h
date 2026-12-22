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
#ifndef __StarfishClients__
#define __StarfishClients__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class Promise;
class ServiceWorkerGlobalScope;
class String;

// https://w3c.github.io/ServiceWorker/#dictdef-clientqueryoptions
struct ClientQueryOptions : public gc {
    bool includeUncontrolled() const
    {
        return m_includeUncontrolled;
    }
    void setIncludeUncontrolled(bool includeUncontrolled)
    {
        m_includeUncontrolled = includeUncontrolled;
    }
    String* type() const
    {
        return m_type;
    }
    void setType(String* type)
    {
        m_type = type;
    }

private:
    bool m_includeUncontrolled{ false };
    String* m_type{ String::fromUTF8("window") };
};

// https://w3c.github.io/ServiceWorker/#clients-interface
class Clients : public ScriptWrappable {
public:
    explicit Clients(ServiceWorkerGlobalScope* globalScope);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual ScriptBindingInstance* scriptBindingInstance() override;
    DECLARE_BINDING_TYPE(Clients);

    // binding interface
    Promise* get(String* id);
    Promise* matchAll();
    Promise* matchAll(ClientQueryOptions& options);
    Promise* claim();

private:
    ServiceWorkerGlobalScope* m_globalScope;
};

} // namespace Starfish

#endif
#endif
