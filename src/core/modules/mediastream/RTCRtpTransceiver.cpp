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

#include "core/modules/mediastream/RTCRtpTransceiver.h"

#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/modules/mediastream/RTCPeerConnection.h"
#include "core/modules/mediastream/RTCRtpSender.h"
#include "core/modules/mediastream/RTCRtpReceiver.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/page/Navigator.h"
#include "core/page/Window.h"

namespace Starfish {

RTCRtpTransceiver::RTCRtpTransceiver(
    ExecutionContext* executionContext, RTCPeerConnection* peerConnection,
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver> rtpTransceiver)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_peerConnection(peerConnection)
    , m_backend(rtpTransceiver)
{
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            ((RTCRtpTransceiver*)obj)->~RTCRtpTransceiver();
        },
        NULL, NULL, NULL);
}

RTCRtpTransceiver::~RTCRtpTransceiver()
{
    dispose();
}

void RTCRtpTransceiver::dispose()
{
    if (m_sender) {
        m_sender->dispose();
    }
    if (m_receiver) {
        m_receiver->dispose();
    }
    m_sender = nullptr;
    m_receiver = nullptr;
    m_backend = nullptr;
    m_peerConnection = nullptr;
}

ScriptBindingInstance* RTCRtpTransceiver::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

String* RTCRtpTransceiver::mid()
{
    if (!m_backend) {
        return nullptr;
    }

    std::string mid = m_backend->mid().std_string();
    if (mid == "") {
        // NOTE: mid() returns "" even if it doesn't have any value internally.
        // currently, we can't determine if it has no value or if it has "".
        return nullptr;
    }

    return String::createASCIIString(mid.c_str(), mid.length());
}

RTCRtpSender* RTCRtpTransceiver::sender()
{
    if (!m_sender) {
        m_sender =
            new RTCRtpSender(m_executionContext, this, m_backend->sender());
    }
    return m_sender;
}

RTCRtpReceiver* RTCRtpTransceiver::receiver()
{
    if (!m_receiver) {
        m_receiver =
            new RTCRtpReceiver(m_executionContext, this, m_backend->receiver());
    }
    return m_receiver;
}

RTCRtpTransceiverDirection RTCRtpTransceiver::direction()
{
    if (stopped()) {
        return RTCRtpTransceiverDirection::Stopped;
    }

    switch (m_backend->direction()) {
    case libwebrtc::RTCRtpTransceiverDirection::kSendRecv:
        return RTCRtpTransceiverDirection::Sendrecv;
    case libwebrtc::RTCRtpTransceiverDirection::kSendOnly:
        return RTCRtpTransceiverDirection::Sendonly;
    case libwebrtc::RTCRtpTransceiverDirection::kRecvOnly:
        return RTCRtpTransceiverDirection::Recvonly;
    default: // case libwebrtc::RTCRtpTransceiverDirection::kInactive:
        return RTCRtpTransceiverDirection::Inactive;
    }
}

void RTCRtpTransceiver::setDirection(RTCRtpTransceiverDirection direction)
{
    if (direction == RTCRtpTransceiverDirection::Sendrecv) {
        m_backend->SetDirectionWithError(
            libwebrtc::RTCRtpTransceiverDirection::kSendRecv);
    } else if (direction == RTCRtpTransceiverDirection::Sendonly) {
        m_backend->SetDirectionWithError(
            libwebrtc::RTCRtpTransceiverDirection::kSendOnly);
    } else if (direction == RTCRtpTransceiverDirection::Recvonly) {
        m_backend->SetDirectionWithError(
            libwebrtc::RTCRtpTransceiverDirection::kRecvOnly);
    } else if (direction == RTCRtpTransceiverDirection::Inactive) {
        m_backend->SetDirectionWithError(
            libwebrtc::RTCRtpTransceiverDirection::kInactive);
    }

    if ((m_backend->current_direction() ==
         libwebrtc::RTCRtpTransceiverDirection::kSendRecv) ||
        (m_backend->current_direction() ==
         libwebrtc::RTCRtpTransceiverDirection::kSendOnly)) {
        m_sentBefore = true;
    }
}

String* RTCRtpTransceiver::directionStr()
{
    if (!m_backend) {
        return String::createASCIIString("stopped");
    }

    switch (m_backend->direction()) {
    case libwebrtc::RTCRtpTransceiverDirection::kSendRecv:
        return String::createASCIIString("sendrecv");
    case libwebrtc::RTCRtpTransceiverDirection::kSendOnly:
        return String::createASCIIString("sendonly");
    case libwebrtc::RTCRtpTransceiverDirection::kRecvOnly:
        return String::createASCIIString("recvonly");
    case libwebrtc::RTCRtpTransceiverDirection::kInactive:
        return String::createASCIIString("inactive");
    default:
        return String::createASCIIString("stopped");
    }
}

// https://w3c.github.io/webrtc-pc/#dom-rtcrtptransceiver-direction
void RTCRtpTransceiver::setDirectionStr(String* direction)
{
    // The binding does not check RTCRtpTransceiverDirection values; WebIDL
    // ignores an assignment of any other string.
    RTCRtpTransceiverDirection newDirection;
    if (direction->equals("sendrecv")) {
        newDirection = RTCRtpTransceiverDirection::Sendrecv;
    } else if (direction->equals("sendonly")) {
        newDirection = RTCRtpTransceiverDirection::Sendonly;
    } else if (direction->equals("recvonly")) {
        newDirection = RTCRtpTransceiverDirection::Recvonly;
    } else if (direction->equals("inactive")) {
        newDirection = RTCRtpTransceiverDirection::Inactive;
    } else if (!direction->equals("stopped")) {
        return;
    }

    // 3-4; a disposed transceiver counts as stopping.
    if (stopping() || m_peerConnection->isClosed()) {
        throw new DOMException(m_executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }
    // 7
    if (direction->equals("stopped")) {
        throw new DOMException(m_executionContext,
                               DOMException::SCRIPT_TYPE_ERR,
                               "direction cannot be set to \"stopped\"");
    }
    setDirection(newDirection);
}

Optional<String*> RTCRtpTransceiver::currentDirection()
{
    if (!m_backend) {
        return nullptr;
    }

    libwebrtc::RTCRtpTransceiverDirection curDirection =
        m_backend->current_direction();
    auto a = m_backend->direction();

    switch (curDirection) {
    case libwebrtc::RTCRtpTransceiverDirection::kSendRecv:
        return String::createASCIIString("sendrecv");
    case libwebrtc::RTCRtpTransceiverDirection::kSendOnly:
        return String::createASCIIString("sendonly");
    case libwebrtc::RTCRtpTransceiverDirection::kRecvOnly:
        return String::createASCIIString("recvonly");
    case libwebrtc::RTCRtpTransceiverDirection::kStopped:
        return String::createASCIIString("stopped");
    case libwebrtc::RTCRtpTransceiverDirection::kInactive: {
        // NOTE: current_direction() never return null.
        // This is workaround to return null.
        if (!stopped() && !sentBefore() &&
            !(m_representedInLocalDescription &&
              m_representedInRemoteDescription)) {
            return nullptr;
        }
        return String::createASCIIString("inactive");
    }
    }

    return nullptr;
}

bool RTCRtpTransceiver::stopped()
{
    if (!m_backend) {
        return true;
    }

    return m_backend->Stopped();
}

bool RTCRtpTransceiver::stopping()
{
    if (!m_backend) {
        return true;
    }

    return m_backend->Stopping();
}

bool RTCRtpTransceiver::sentBefore()
{
    return m_sentBefore;
}

// https://w3c.github.io/webrtc-pc/#dom-rtcrtptransceiver-stop
void RTCRtpTransceiver::stop()
{
    // A disposed transceiver belongs to a closed connection.
    if (!m_backend || m_peerConnection->isClosed()) {
        throw new DOMException(m_executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }
    if (stopping()) {
        return;
    }
    // libwebrtc stops sending and receiving and updates the
    // negotiation-needed flag.
    m_backend->StopStandard();
}

void RTCRtpTransceiver::stopInternal()
{
    if (!m_backend) {
        return;
    }

    m_backend->StopInternal();
}

} // namespace Starfish

#endif
