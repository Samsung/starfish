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
    !defined(__StarfishWorkerFetchBridge__)
#define __StarfishWorkerFetchBridge__

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>

#include "core/util/Id.h"
#include "core/modules/serviceworker/ServiceWorkerTypes.h"

namespace Starfish {

class FetchEventHandler;
class FetchEventRequestData;
class GlobalScope;
class MessageLoop;

// A dedicated worker is a client of its own, but only the page's thread talks
// to the service workers' process. This carries the worker's fetches there and
// the answers back. The two threads collect separate heaps, so what crosses is
// the text of the messages.
class WorkerFetchBridge {
public:
    WorkerFetchBridge(MessageLoop* pageLoop, Id<GlobalScope> clientId,
                      const std::string& scopeURL)
        : m_pageLoop(pageLoop)
        , m_clientId(clientId)
        , m_scopeURL(scopeURL)
    {
    }

    // Called on the page's thread.
    // An answer from the service workers' process for the fetch |taskId|.
    void receive(ServiceWorkerFetchKey taskId, const std::string& message);
    // The worker is terminated: it no longer waits for any answer.
    void close();

    // Called on the worker's thread.
    // No answer is delivered while there is no loop.
    void setWorkerLoop(MessageLoop* workerLoop);
    void setHandler(FetchEventHandler* handler)
    {
        m_handler = handler;
    }
    void send(FetchEventRequestData* data);
    // Blocks until the answer to |taskId| has arrived, and delivers it. False
    // if the worker is terminated.
    bool waitFor(ServiceWorkerFetchKey taskId);

    Id<GlobalScope> clientId() const
    {
        return m_clientId;
    }
    // Empty if no service worker controls the worker.
    const std::string& scopeURL() const
    {
        return m_scopeURL;
    }

private:
    struct Answer {
        ServiceWorkerFetchKey taskId;
        std::string message;
    };

    void deliver(const std::string& message);

    MessageLoop* m_pageLoop;
    const Id<GlobalScope> m_clientId;
    const std::string m_scopeURL;
    // The worker's global scope keeps it alive.
    FetchEventHandler* m_handler{ nullptr };

    std::mutex m_mutex;
    std::condition_variable m_changed;
    // The members below are guarded by m_mutex.
    std::deque<Answer> m_answers;
    MessageLoop* m_workerLoop{ nullptr };
    bool m_isClosed{ false };
};

} // namespace Starfish

#endif
