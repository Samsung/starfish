/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_CDP)

#include "StarfishConfig.h"
#include "Starfish.h"
#include "CDPServer.h"
#include "CDPConnection.h"
#include "CDPDispatcher.h"
#include "core/page/WebView.h"
#include "core/modules/threading/Thread.h"
#include "core/modules/threading/ThreadPool.h"

#include <limits>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace Starfish {

CDPServer::CDPServer(WebView* webView, uint16_t port)
    : m_webView(webView)
    , m_dispatcher(nullptr)
    , m_conn(nullptr)
    , m_ioThread(nullptr)
    , m_listenFd(-1)
    , m_port(port)
    , m_isRunning(false)
    , m_connAlive(false)
{
    m_dispatcher = new CDPDispatcher(this, webView);
}

CDPServer::~CDPServer()
{
    // Also joins an IO thread that already ended on its own (a failed bind).
    if (m_ioThread) {
        stop();
    }
    delete m_dispatcher;
    m_dispatcher = nullptr;
}

void CDPServer::start()
{
    STARFISH_ASSERT(isMainThread());
    // Publish the initial target before the IO thread accepts requests.
    m_dispatcher->rebuildDiscoveryJson();

    m_ioThread = new Thread(m_webView->threadPool());
    // Set before the thread starts, so a stop() that runs before the thread
    // gets going is not overwritten.
    m_isRunning = true;
    try {
        m_ioThread->run(m_webView->messageLoop(), CDPServer::acceptLoop, this);
    } catch (...) {
        m_ioThread = nullptr;
        m_isRunning = false;
    }
}

void CDPServer::stop()
{
    STARFISH_ASSERT(isMainThread());
    m_isRunning = false;

    // Wake a blocking accept() by shutting down the listen socket.
    {
        // Wake a blocking accept() and a recv() on the connected client. The
        // lock keeps the IO thread from closing either socket meanwhile, so
        // a reused descriptor number is never shut down.
        std::lock_guard<std::mutex> lock(m_connMutex);
        if (m_listenFd >= 0) {
            ::shutdown(m_listenFd, SHUT_RDWR);
        }
        if (m_conn) {
            ::shutdown(m_conn->fd(), SHUT_RDWR);
        }
    }

    if (!m_ioThread) {
        return;
    }
    m_ioThread->joinIfNeeds();
    m_ioThread = nullptr;
}

void CDPServer::sendText(const std::string& utf8json)
{
    // Hold the lock across the liveness check and the write so the IO thread
    // cannot delete m_conn between them.
    std::lock_guard<std::mutex> lock(m_connMutex);
    if (m_connAlive.load() && m_conn) {
        m_conn->sendText(utf8json);
    }
}

bool CDPServer::isConnectionCurrent(Optional<uint64_t> connectionId,
                                    bool requireBrowserEndpoint)
{
    std::lock_guard<std::mutex> lock(m_connMutex);
    return connectionId && m_connAlive.load() && m_conn &&
           m_conn->connectionId() &&
           m_conn->connectionId().value() == connectionId.value() &&
           (!requireBrowserEndpoint || m_conn->isBrowserEndpoint());
}

bool CDPServer::isConnectionReadyForFetch(Optional<uint64_t> connectionId,
                                          bool requireBrowserEndpoint)
{
    std::lock_guard<std::mutex> lock(m_connMutex);
    return m_pendingConnectionResets.empty() && connectionId &&
           m_connAlive.load() && m_conn && m_conn->connectionId() &&
           m_conn->connectionId().value() == connectionId.value() &&
           (!requireBrowserEndpoint || m_conn->isBrowserEndpoint());
}

void CDPServer::didResetConnection(Optional<uint64_t> connectionId)
{
    std::lock_guard<std::mutex> lock(m_connMutex);
    if (connectionId) {
        m_pendingConnectionResets.erase(connectionId.value());
    }
}

bool CDPServer::sendTextIfConnection(Optional<uint64_t> connectionId,
                                     const std::string& utf8json,
                                     bool requireWrite)
{
    std::lock_guard<std::mutex> lock(m_connMutex);
    if (!connectionId || !m_connAlive.load() || !m_conn ||
        !m_conn->connectionId() ||
        m_conn->connectionId().value() != connectionId.value()) {
        return false;
    }
    const bool written = m_conn->sendText(utf8json);
    return !requireWrite || written;
}

// Process-wide identity prevents a new CDPServer from reusing a live token.
static Optional<uint64_t> nextConnectionId()
{
    static std::atomic<uint64_t> lastId{ 0 };
    uint64_t current = lastId.load();
    while (current != std::numeric_limits<uint64_t>::max()) {
        if (lastId.compare_exchange_weak(current, current + 1)) {
            return current + 1;
        }
    }
    return nullptr;
}

void* CDPServer::acceptLoop(void* data)
{
    CDPServer* self = (CDPServer*)data;

    int listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd < 0) {
        STARFISH_LOG_INFO("cdp: socket() failed");
        self->m_isRunning = false;
        return nullptr;
    }

    int opt = 1;
    ::setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    // Loopback only, like Chrome's --remote-debugging-port: a CDP client has
    // full control of every page (script, cookies, TLS policy), so exposing
    // the port beyond this host is an explicit embedder opt-in, never a
    // default web content or a LAN peer can rely on. Only the documented
    // value opts in, so STARFISH_CDP_BIND_ANY=0 keeps the loopback default.
    const char* bindAny = getenv("STARFISH_CDP_BIND_ANY");
    const bool bindAllInterfaces = bindAny && !strcmp(bindAny, "1");
    addr.sin_addr.s_addr =
        htonl(bindAllInterfaces ? INADDR_ANY : INADDR_LOOPBACK);
    addr.sin_port = htons(self->m_port);

    if (::bind(listenFd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        STARFISH_LOG_INFO("cdp: bind() failed (port in use?)");
        ::close(listenFd);
        self->m_isRunning = false;
        return nullptr;
    }

    if (::listen(listenFd, 1) < 0) {
        STARFISH_LOG_INFO("cdp: listen() failed");
        ::close(listenFd);
        self->m_isRunning = false;
        return nullptr;
    }

    self->m_listenFd = listenFd;
    STARFISH_LOG_INFO("cdp: devtools server listening on port %d",
                      (int)self->m_port);

    while (self->m_isRunning) {
        int fd = ::accept(listenFd, nullptr, nullptr);
        if (fd < 0) {
            break; // shutdown() or error
        }

        CDPConnection* conn = new CDPConnection(self, fd, nextConnectionId());
        {
            std::lock_guard<std::mutex> lock(self->m_connMutex);
            self->m_conn = conn;
            self->m_connAlive.store(true);
        }

        while (self->m_isRunning && conn->pump()) {
        }

        auto closedId = conn->connectionId();
        {
            // Publish the pending reset before another connection can be ready.
            std::lock_guard<std::mutex> lock(self->m_connMutex);
            if (closedId) {
                self->m_pendingConnectionResets.insert(closedId.value());
            }
            self->m_connAlive.store(false);
            self->m_conn = nullptr;
            delete conn;
        }

        // Reset connection-scoped session state on the main thread so the next
        // client gets a fresh attach handshake (otherwise browser.pages() is
        // empty on reconnect). Skip during shutdown.
        if (self->m_isRunning && self->m_dispatcher) {
            self->m_dispatcher->onConnectionClosed(closedId);
        }
    }

    {
        // Unpublish and close under the lock stop() shuts the socket down with.
        std::lock_guard<std::mutex> lock(self->m_connMutex);
        self->m_listenFd = -1;
        ::close(listenFd);
    }
    self->m_isRunning = false;
    STARFISH_LOG_INFO("cdp: devtools io thread end");
    return nullptr;
}

} // namespace Starfish

#endif
