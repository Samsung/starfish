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

#include "core/modules/mediastream/RTCRtpReceiver.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/mediastream/MediaStreamTrack.h"
#include "core/modules/mediastream/RTCPeerConnection.h"
#include "core/modules/mediastream/RTCRtpTransceiver.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/page/Navigator.h"
#include "core/page/Window.h"

namespace Starfish {
RTCRtpReceiver::RTCRtpReceiver(
    ExecutionContext* executionContext, RTCRtpTransceiver* transceiver,
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpReceiver> rtpReceiver)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_transceiver(transceiver)
    , m_backend(rtpReceiver)
{
    syncStreams();

    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) { ((RTCRtpReceiver*)obj)->~RTCRtpReceiver(); },
        NULL, NULL, NULL);
}

RTCRtpReceiver::~RTCRtpReceiver()
{
    dispose();
}

void RTCRtpReceiver::dispose()
{
    // The page may still hold the remote streams (e.g. as srcObject), so the
    // receiver only lets go of them; each stream releases its native side
    // when it is finalized.
    m_streams.clear();
    m_backend = nullptr;
}

ScriptBindingInstance* RTCRtpReceiver::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

// https://w3c.github.io/webrtc-pc/#dom-rtcrtpreceiver-track
MediaStreamTrack* RTCRtpReceiver::track()
{
    // [[ReceiverTrack]] is fixed at creation and outlives the track's end.
    if (m_track) {
        return m_track;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCMediaTrack> mediaTrack =
        m_backend->track();

    if (!mediaTrack.get()) {
        return nullptr;
    }

    if (mediaTrack->kind().std_string() == "audio") {
        libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> audioTrack(
            (libwebrtc::RTCAudioTrack*)(mediaTrack.get()));
        m_track = new AudioStreamTrack(m_executionContext, audioTrack);
    } else if (mediaTrack->kind().std_string() == "video") {
        libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> videoTrack(
            (libwebrtc::RTCVideoTrack*)(mediaTrack.get()));
        m_track = new VideoStreamTrack(m_executionContext, videoTrack);
    }

    return m_track;
}

void RTCRtpReceiver::syncStreams()
{
    m_streams.clear();
    for (auto stream : m_backend->streams().std_vector()) {
        m_streams.push_back(
            m_transceiver->peerConnection()->remoteStream(stream));
    }
}
} // namespace Starfish

#endif
