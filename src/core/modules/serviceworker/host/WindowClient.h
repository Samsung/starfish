/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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
#ifndef __StarfishWindowClient__
#define __StarfishWindowClient__

#include "core/modules/serviceworker/host/Client.h"

namespace Starfish {

// https://w3c.github.io/ServiceWorker/#windowclient-interface
class WindowClient : public Client {
public:
    // Its state is that of the time it is created.
    WindowClient(ServiceWorkerGlobalScope* globalScope,
                 ServiceWorkerClientId id);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WindowClient);

    String* visibilityState() const;
    bool focused() const
    {
        return m_focused;
    }
    Promise* focus();

private:
    bool m_isVisible;
    bool m_focused;
};

} // namespace Starfish

#endif
#endif
