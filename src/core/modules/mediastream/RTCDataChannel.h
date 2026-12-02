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

#if defined(STARFISH_ENABLE_WEBRTC)

#ifndef __StarfishRTCDataChannel__
#define __StarfishRTCDataChannel__

#include "core/dom/EventTarget.h"
#include "binding/ScriptWrappable.h"
#include "core/modules/networking/BinaryType.h"

#include "rtc_data_channel.h"
#include "rtc_peerconnection_factory.h"

namespace Starfish {
class Blob;
class RTCDataChannel;
class RTCDataChannelObserver;
class RTCPeerConnection;

struct RTCDataChannelInit {
    DEFINE_GETTER_SETTER(bool, ordered, Ordered)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(uint32_t, maxPacketLifeTime,
                                      MaxPacketLifeTime)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(uint32_t, maxRetransmits, MaxRetransmits)
    DEFINE_GETTER_SETTER(String*, protocol, Protocol)
    DEFINE_GETTER_SETTER(bool, negotiated, Negotiated)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(uint32_t, id, Id)

    bool m_ordered{ true };
    uint32_t m_maxPacketLifeTime{ 0 };
    uint32_t m_maxRetransmits{ 0 };
    String* m_protocol{ String::emptyString };
    bool m_negotiated{ false };
    uint32_t m_id{ 0 };

    bool m_hasMaxPacketLifeTime{ false };
    bool m_hasMaxRetransmits{ false };
    bool m_hasId{ false };
};

class RTCDataChannel : public EventTarget {
public:
    enum class ReadyState : uint8_t { Connecting, Open, Closing, Closed };

    RTCDataChannel(ExecutionContext* executionContext,
                   RTCPeerConnection* peerConnection,
                   const RTCDataChannelInit& init,
                   libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> backend,
                   RTCDataChannelObserver* observer, ReadyState readyState);
    virtual ~RTCDataChannel();
    void dispose();

    virtual ExecutionContext* executionContext() const;
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(RTCDataChannel)

    String* label();
    bool ordered();
    Optional<uint32_t> maxPacketLifeTime();
    Optional<uint32_t> maxRetransmits();
    DEFINE_GETTER(String*, protocol);
    bool negotiated();
    Optional<uint32_t> id();
    String* priority();
    String* readyState();

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(open);
    DECLARE_EVENT_LISTENER(bufferedamountlow);
    DECLARE_EVENT_LISTENER(error);
    DECLARE_EVENT_LISTENER(closing);
    DECLARE_EVENT_LISTENER(close);
    DECLARE_EVENT_LISTENER(message);
#undef VIRTUAL
#undef OVERRIDE

    String* binaryType();
    void setBinaryType(String* binaryType);

    void close();
    void send(String* data);
    void send(Blob* data);
    void send(ScriptArrayBuffer data);
    void send(ScriptArrayBufferView data);

    libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> backend()
    {
        return m_backend;
    }

    // Main-thread handlers for libwebrtc's notifications.
    void didChangeState(libwebrtc::RTCDataChannelState state);
    void didReceiveMessage(const std::string& data, bool binary);
    void announceOpen();
    // Closes the channel with its connection, which fires no events.
    void closeWithConnection();

private:
    void didClose();
    void throwIfNotOpen();

    ExecutionContext* m_executionContext{ nullptr };
    RTCPeerConnection* m_peerConnection{ nullptr };
    RTCDataChannelObserver* m_observer{ nullptr };

    String* m_protocol{ String::emptyString };
    Optional<uint32_t> m_maxPacketLifeTime;
    Optional<uint32_t> m_maxRetransmits;
    // https://w3c.github.io/webrtc-pc/#dfn-readystate
    ReadyState m_readyState;
    BinaryType m_binaryType{ BinaryType::Arraybuffer };
    bool m_ordered;
    bool m_negotiated;
    // Readable after dispose() released m_backend.
    String* m_label;
    Optional<uint32_t> m_id;

    // A closed channel leaves its connection and may be finalized after the
    // window has dropped its factory; this keeps libwebrtc's threads alive
    // until m_backend is released.
    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory> m_factory;
    libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> m_backend;
};
} // namespace Starfish
#endif
#endif
