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

#include "core/modules/mediastream/WebRtcManager.h"
#include "core/modules/mediastream/RTCPeerConnection.h"
#include "core/modules/mediastream/MediaStreamTrack.h"

#include "libwebrtc.h"

namespace Starfish {

WebRtcManager::WebRtcManager()
{
    libwebrtc::LibWebRTC::Initialize();
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) { ((WebRtcManager*)obj)->~WebRtcManager(); },
        NULL, NULL, NULL);
}

WebRtcManager::~WebRtcManager()
{
    if (!isDisposed()) {
        dispose();
    }
}

void WebRtcManager::deletePeerConnectionFactory()
{
    for (auto track : m_captureTracks) {
        if (!track->isDisposed()) {
            track->dispose();
        }
    }
    m_captureTracks.clear();

    GCVector<RTCPeerConnection*> pcs;
    pcs.insert(pcs.end(), m_peerConnections.begin(), m_peerConnections.end());
    for (auto pc : pcs) {
        pc->dispose();
    }
    m_peerConnections.clear();
    // Window disposers released the factory references of every stream,
    // track, channel and connection, including tracks whose capture failed;
    // the factory and its threads go with this last reference, and the
    // audio device with it.
    m_audioDevice = nullptr;
    m_videoDevice = nullptr;
    m_peerConnectionFactory = nullptr;
}

libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory>
WebRtcManager::peerConnectionFactory()
{
    if (m_peerConnectionFactory.get() == nullptr) {
        m_peerConnectionFactory =
            libwebrtc::LibWebRTC::CreateRTCPeerConnectionFactory();
        m_audioDevice = m_peerConnectionFactory->GetAudioDevice();
        m_videoDevice = m_peerConnectionFactory->GetVideoDevice();
    }
    return m_peerConnectionFactory;
}

void WebRtcManager::deletePeerConnection(RTCPeerConnection* peerConnection)
{
    m_peerConnections.erase(peerConnection);
}

libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack>
WebRtcManager::createAudioTrack(const char* label)
{
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints> audioConstraints =
        libwebrtc::RTCMediaConstraints::Create();
    std::string sourceId = "";
    std::string deviceId = "";

    char strRecordingName[256] = {
        0,
    };
    char strRecordingGuid[256] = {
        0,
    };

    int playoutDevices = m_audioDevice->PlayoutDevices();
    int recordingDevices = m_audioDevice->RecordingDevices();

    for (uint16_t i = 0; i < recordingDevices; i++) {
        // TODO : FIXME
        m_audioDevice->RecordingDeviceName(i, strRecordingName,
                                           strRecordingGuid);
        m_audioDevice->SetRecordingDevice(i);
        break;
    }

    char strPlayoutName[256] = {
        0,
    };
    char strPlayoutGuid[256] = {
        0,
    };

    for (uint16_t i = 0; i < playoutDevices; i++) {
        // TODO : FIXME
        m_audioDevice->PlayoutDeviceName(i, strPlayoutName, strPlayoutGuid);
        m_audioDevice->SetPlayoutDevice(i);
        break;
    }
    libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> audioTrack;
    libwebrtc::scoped_refptr<libwebrtc::RTCAudioSource> audioSource =
        m_peerConnectionFactory->CreateAudioSource("audio_input");
    if (audioSource) {
        audioTrack =
            m_peerConnectionFactory->CreateAudioTrack(audioSource, label);
    } else {
        STARFISH_LOG_ERROR("AudioStreamTrack: failed");
    }
    return audioTrack;
}

void WebRtcManager::addPeerConnection(RTCPeerConnection* peerConnection)
{
    m_peerConnections.insert(peerConnection);
}

void WebRtcManager::addCaptureTrack(MediaStreamTrack* track)
{
    m_captureTracks.push_back(track);
}

void WebRtcManager::removeCaptureTrack(MediaStreamTrack* track)
{
    auto iter =
        std::find(m_captureTracks.begin(), m_captureTracks.end(), track);
    if (iter != m_captureTracks.end()) {
        m_captureTracks.erase(iter);
    }
}

void WebRtcManager::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("WebRtcManager[%p] is already disposed.", this);
        return;
    }
    deletePeerConnectionFactory();
}
} // namespace Starfish

#endif
