/*
 * Copyright (c) 2022-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    !defined(__StarfishServiceWorkerFetchTask__)
#define __StarfishServiceWorkerFetchTask__

#include "core/modules/serviceworker/ServiceWorkerTypes.h"

namespace Starfish {

class ResourceRequest;
class ResourceRequestJobInterface;
class FetchEventResponseData;
class FetchEventHandler;

class ServiceWorkerFetchTask : public gc {
public:
    // job sends the request again, to the network, when the worker does not
    // answer it.
    ServiceWorkerFetchTask(ResourceRequest* resourceRequest,
                           ResourceRequestJobInterface* job);

    bool request(String* body, bool allowCache);

    void onResponse(FetchEventResponseData* data);

    DEFINE_GETTER(ResourceRequest*, resourceRequest);
    DEFINE_GETTER(ServiceWorkerFetchKey, id);

private:
    ResourceRequest* m_resourceRequest;
    ResourceRequestJobInterface* m_job;
    String* m_body{ nullptr };
    bool m_allowCache{ false };
    FetchEventHandler* m_fetchEventHandler{ nullptr };
    ServiceWorkerFetchKey m_id{ 0 };
    bool m_enabled{ false };
};

} // namespace Starfish

#endif
