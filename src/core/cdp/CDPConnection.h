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

#if defined(STARFISH_ENABLE_CDP) && !defined(__StarfishCDPConnection__)
#define __StarfishCDPConnection__

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace Starfish {

class CDPServer;

// One socket: HTTP discovery -> WS upgrade -> frame decode/encode.
// GC: not inherited (IO-thread only, raw bytes).
class CDPConnection {
public:
    enum class State { Handshaking, Live, Closed };

    CDPConnection(CDPServer* server, int fd, Optional<uint64_t> connectionId);
    ~CDPConnection();

    // Called on IO loop. recv -> process. Returns false to close connection.
    bool pump();

    // Encode a server->client text frame (no masking) and write it.
    // Called on main thread (see design 2.6). Returns false on write failure.
    bool sendText(const std::string& utf8json);

    State state() const
    {
        return m_state;
    }
    int fd() const
    {
        return m_fd;
    }
    Optional<uint64_t> connectionId() const
    {
        return m_connectionId;
    }
    bool isBrowserEndpoint() const
    {
        return m_browserEndpoint.load();
    }

private:
    bool doHandshake(const std::string& request);
    bool handleHttpDiscovery(const std::string& requestLine,
                             const std::string& url);
    bool readFrames();
    bool writeAll(const char* data, size_t len);
    void sendHttp(const std::string& body, const char* contentType);

    CDPServer* m_server;
    int m_fd;
    Optional<uint64_t> m_connectionId;
    // The IO thread answers pings while the main thread sends replies; one
    // frame must reach the socket whole before the next starts.
    std::mutex m_writeMutex;
    State m_state;
    std::atomic<bool> m_browserEndpoint{ false };
    std::string m_recvBuf;
};

} // namespace Starfish

#endif
