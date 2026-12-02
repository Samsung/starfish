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

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/modules/mediastream/RTCDataChannel.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/dom/Event.h"
#include "core/dom/MessageEvent.h"
#include "core/dom/DOMException.h"
#include "core/fileapi/Blob.h"
#include "core/modules/mediastream/RTCPeerConnection.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/page/GlobalScope.h"

namespace Starfish {

void RTCDataChannelObserver::post(
    std::function<void(RTCDataChannel*)> notification)
{
    m_connection->postCallback(
        [target = m_target, notification = std::move(notification)] {
            if (target->channel) {
                notification(target->channel);
            }
        });
}

void RTCDataChannelObserver::OnStateChange(libwebrtc::RTCDataChannelState state)
{
    post([state](RTCDataChannel* channel) { channel->didChangeState(state); });
}

void RTCDataChannelObserver::OnMessage(const char* buffer, int length,
                                       bool binary)
{
    // libwebrtc owns |buffer| only for this call.
    std::string data(buffer, length);
    post([data = std::move(data), binary](RTCDataChannel* channel) {
        channel->didReceiveMessage(data, binary);
    });
}

RTCDataChannel::RTCDataChannel(
    ExecutionContext* executionContext, RTCPeerConnection* peerConnection,
    const RTCDataChannelInit& init,
    libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> backend,
    RTCDataChannelObserver* observer, ReadyState readyState)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_peerConnection(peerConnection)
    , m_observer(observer)
    , m_protocol(init.m_protocol)
    , m_readyState(readyState)
    , m_ordered(init.m_ordered)
    , m_negotiated(init.m_negotiated)
    , m_factory(peerConnection->factory())
    , m_backend(backend)
{
    if (init.hasMaxPacketLifeTime()) {
        m_maxPacketLifeTime = init.maxPacketLifeTime();
    }
    if (init.hasMaxRetransmits()) {
        m_maxRetransmits = init.maxRetransmits();
    }
    m_observer->bind(this);
    std::string label = m_backend->label().std_string();
    m_label = String::fromUTF8(label.data(), label.length());

    // A closed channel has left its connection, so release it with the
    // window; the connection disposes the ones that are still open.
    executionContext->document()->window()->registerDisposer(
        this, [](void* holder) {
            RTCDataChannel* channel = static_cast<RTCDataChannel*>(holder);
            if (channel->m_readyState == ReadyState::Closed) {
                channel->dispose();
            }
        });

    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) { ((RTCDataChannel*)obj)->~RTCDataChannel(); },
        NULL, NULL, NULL);
}

RTCDataChannel::~RTCDataChannel()
{
    dispose();
}

void RTCDataChannel::dispose()
{
    if (!m_backend.get()) {
        return;
    }

    // detach() frees the observer, so libwebrtc must be done calling it. A
    // channel is only disposed once closed: after libwebrtc's closed
    // notification, the wrapper's Close() (which unregisters through the
    // signaling thread) or the connection's native Close(). The wrapper's
    // own UnregisterObserver() below does not lock.
    STARFISH_ASSERT(m_readyState == ReadyState::Closed);
    m_backend->UnregisterObserver();
    m_observer->detach();
    // Keep the id readable once the native channel is gone.
    id();
    m_backend = nullptr;
    m_observer = nullptr;
    m_factory = nullptr;
}

ExecutionContext* RTCDataChannel::executionContext() const
{
    return m_executionContext;
}

ScriptBindingInstance* RTCDataChannel::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

String* RTCDataChannel::label()
{
    return m_label;
}

bool RTCDataChannel::ordered()
{
    return m_ordered;
}

Optional<uint32_t> RTCDataChannel::maxPacketLifeTime()
{
    return m_maxPacketLifeTime;
}

Optional<uint32_t> RTCDataChannel::maxRetransmits()
{
    return m_maxRetransmits;
}

bool RTCDataChannel::negotiated()
{
    return m_negotiated;
}

// https://w3c.github.io/webrtc-pc/#dom-datachannel-id
// The id is assigned once the SCTP transport connects and then kept.
Optional<uint32_t> RTCDataChannel::id()
{
    if (m_backend) {
        int id = m_backend->id();
        if (id >= 0) {
            m_id = id;
        }
    }
    return m_id;
}

String* RTCDataChannel::priority()
{
    return String::createASCIIString("low");
}

String* RTCDataChannel::readyState()
{
    switch (m_readyState) {
    case ReadyState::Connecting:
        return String::createASCIIString("connecting");
    case ReadyState::Open:
        return String::createASCIIString("open");
    case ReadyState::Closing:
        return String::createASCIIString("closing");
    case ReadyState::Closed:
        break;
    }
    return String::createASCIIString("closed");
}

void RTCDataChannel::didChangeState(libwebrtc::RTCDataChannelState state)
{
    switch (state) {
    case libwebrtc::RTCDataChannelState::RTCDataChannelConnecting:
        break;
    case libwebrtc::RTCDataChannelState::RTCDataChannelOpen:
        // A channel announced by the remote peer starts out open.
        if (m_readyState == ReadyState::Connecting) {
            announceOpen();
        }
        break;
    case libwebrtc::RTCDataChannelState::RTCDataChannelClosing:
        // https://w3c.github.io/webrtc-pc/#data-transport-closing-procedure
        // Only a close the remote peer started gets here, since close()
        // detaches the observer; it fires closing.
        if (m_readyState == ReadyState::Connecting ||
            m_readyState == ReadyState::Open) {
            m_readyState = ReadyState::Closing;
            dispatchEventByUA(
                new Event(executionContext(), executionContext()
                                                  ->starfish()
                                                  ->staticStrings()
                                                  ->m_closing.localName()));
        }
        break;
    case libwebrtc::RTCDataChannelState::RTCDataChannelClosed:
        didClose();
        break;
    }
}

// https://w3c.github.io/webrtc-pc/#receiving-messages-on-a-data-channel
void RTCDataChannel::didReceiveMessage(const std::string& data, bool binary)
{
    // A message means libwebrtc has opened the channel; its open
    // notification can still be queued behind the message.
    if (m_readyState == ReadyState::Connecting) {
        announceOpen();
    }
    if (m_readyState != ReadyState::Open) {
        return;
    }

    MessageEvent* event = new MessageEvent(
        executionContext(),
        executionContext()->starfish()->staticStrings()->m_message.localName());
    event->setOrigin(executionContext()->document()->origin());
    if (!binary) {
        event->setData(
            createScriptString(String::fromUTF8(data.data(), data.size())));
    } else if (m_binaryType == BinaryType::Blob) {
        void* buffer = malloc(data.size());
        memcpy(buffer, data.data(), data.size());
        Blob* blob = new Blob(executionContext(), data.size(),
                              String::emptyString, buffer, false, false, true);
        event->setData(createScriptValue(blob->scriptObject()));
    } else {
        ScriptArrayBuffer arrayBuffer = createScriptArrayBuffer(
            executionContext()->scriptBindingInstance(), data.size());
        memcpy(arrayBuffer->rawBuffer(), data.data(), data.size());
        event->setData(createScriptValue(arrayBuffer));
    }
    dispatchEventByUA(event);
}

// https://w3c.github.io/webrtc-pc/#announce-datachannel-open
void RTCDataChannel::announceOpen()
{
    if (m_readyState == ReadyState::Closing ||
        m_readyState == ReadyState::Closed) {
        return;
    }
    m_readyState = ReadyState::Open;
    m_peerConnection->didOpenDataChannel();
    dispatchEventByUA(new Event(
        executionContext(),
        executionContext()->starfish()->staticStrings()->m_open.localName()));
}

// https://w3c.github.io/webrtc-pc/#announce-datachannel-closed
void RTCDataChannel::didClose()
{
    if (m_readyState == ReadyState::Closed) {
        return;
    }
    m_readyState = ReadyState::Closed;
    m_backend->UnregisterObserver();
    m_peerConnection->removeDataChannel(this);
    dispatchEventByUA(new Event(
        executionContext(),
        executionContext()->starfish()->staticStrings()->m_close.localName()));
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-close
void RTCDataChannel::closeWithConnection()
{
    m_readyState = ReadyState::Closed;
    m_backend->UnregisterObserver();
}

DEFINE_EVENT_LISTENER(RTCDataChannel, open);
DEFINE_EVENT_LISTENER(RTCDataChannel, bufferedamountlow);
DEFINE_EVENT_LISTENER(RTCDataChannel, error);
DEFINE_EVENT_LISTENER(RTCDataChannel, closing);
DEFINE_EVENT_LISTENER(RTCDataChannel, close);
DEFINE_EVENT_LISTENER(RTCDataChannel, message);

String* RTCDataChannel::binaryType()
{
    if (m_binaryType == BinaryType::Blob) {
        return String::createASCIIString("blob");
    }
    return String::createASCIIString("arraybuffer");
}

// https://w3c.github.io/webrtc-pc/#dom-datachannel-binarytype
// The IDL type is the BinaryType enum, so other values are ignored.
void RTCDataChannel::setBinaryType(String* binaryType)
{
    if (binaryType->equals("blob")) {
        m_binaryType = BinaryType::Blob;
    } else if (binaryType->equals("arraybuffer")) {
        m_binaryType = BinaryType::Arraybuffer;
    }
}

// https://w3c.github.io/webrtc-pc/#dom-rtcdatachannel-close
void RTCDataChannel::close()
{
    if (m_readyState == ReadyState::Closing ||
        m_readyState == ReadyState::Closed) {
        return;
    }
    m_readyState = ReadyState::Closing;
    m_backend->Close();
    // The wrapper's Close() detaches the observer before closing, so
    // libwebrtc's closed notification never arrives; announce it here.
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t, void* data) {
            static_cast<RTCDataChannel*>(data)->didClose();
        },
        this);
}

// https://w3c.github.io/webrtc-pc/#dom-datachannel-send
void RTCDataChannel::throwIfNotOpen()
{
    if (m_readyState != ReadyState::Open) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "RTCDataChannel.readyState is not 'open'");
    }
}

void RTCDataChannel::send(String* data)
{
    throwIfNotOpen();
    data->peekUTF8Buffer(
        [](const char* buf, size_t len, void* data) -> size_t {
            static_cast<RTCDataChannel*>(data)->m_backend->Send(
                reinterpret_cast<const uint8_t*>(buf), len);
            return 0;
        },
        this);
}

void RTCDataChannel::send(Blob* data)
{
    throwIfNotOpen();
    m_backend->Send(static_cast<const uint8_t*>(data->data()), data->size(),
                    true);
}

void RTCDataChannel::send(ScriptArrayBuffer data)
{
    throwIfNotOpen();
    if (!data->isDetachedBuffer()) {
        m_backend->Send(static_cast<const uint8_t*>(data->rawBuffer()),
                        data->byteLength(), true);
    }
}

void RTCDataChannel::send(ScriptArrayBufferView data)
{
    throwIfNotOpen();
    if (data->buffer()->isArrayBufferObject() &&
        data->buffer()->asArrayBufferObject()->isDetachedBuffer()) {
        return;
    }
    m_backend->Send(static_cast<const uint8_t*>(data->rawBuffer()),
                    data->byteLength(), true);
}

} // namespace Starfish

#endif
