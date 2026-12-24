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

#ifdef STARFISH_USE_WORKER_PROCESS

#include "StarfishConfig.h"
#include "core/modules/worker/WorkerConfig.h"

#include "core/modules/threading/IRunnable.h"
#include "core/modules/worker/util/network/IORunnable.h"
#include "core/modules/worker/util/network/Connection.h"

#include <nanomsg/nn.h>
#include <nanomsg/pair.h>
#include <nanomsg/pipeline.h>
#include <nanomsg/pubsub.h>
#include <nanomsg/reqrep.h>

#include "core/modules/worker/util/network/SocketNN.h"

namespace Starfish {

#define RECV_TIMEOUT 1000
#define COLOR_SEND "\033[0;36m"
#define COLOR_RECV "\033[0;32m"
#define COLOR_RESET "\033[0m"

Connection::Connection()
    : Connection(SocketNN::kPairProtocol)
{
}

Connection::Connection(int protocol)
    : m_socket(new SocketNN(AF_SP, protocol))
{
    STARFISH_ASSERT(m_socket != nullptr);
}

Connection::~Connection()
{
    m_socket->~Socket();
}

void Connection::send(const char* data, size_t len)
{
    STARFISH_ASSERT(data != nullptr);
    STARFISH_ASSERT(len > 0);

    try {
        // Note: At the first sending, send() works in blocking mode. Since
        // we're using IPC or in-process commnication for service worker, we
        // assume that we can wait till the endpoint is ready.
        if (m_socket->send(data, len,
                           m_blockingMode ? SCK_WAIT : SCK_DONTWAIT) < 0) {
            STARFISH_LOG_WARN("The peer is gone or slow: %zu bytes dropped",
                              len);
        }
        if (m_blockingMode == true) {
            m_blockingMode = false;
        }
    } catch (const Socket::Exception& e) {
        STARFISH_LOG_ERROR("Sending data is failed due to %s", e.what());
    }

    TRACEF(CONNECTION, COLOR_SEND "[SEND] %zu byte(s)" COLOR_RESET, len);
}

Socket* Connection::socket()
{
    STARFISH_ASSERT(m_socket != nullptr);
    return m_socket;
}

void Connection::onReceived(Socket* socket, const char* data, size_t len)
{
    STARFISH_ASSERT(socket != nullptr);
    STARFISH_ASSERT(data != nullptr);

    // Note: guarantee that a null terminator exists to enable treating this
    // recv buffer like a string.
    STARFISH_ASSERT(memchr(data, '\0', len));

    TRACEF(CONNECTION, COLOR_RECV "[RECV] %zu byte(s)\n%s" COLOR_RESET, len,
           data);
}

void Connection::onStopped()
{
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
