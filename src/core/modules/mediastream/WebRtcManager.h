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

#include "rtc_peerconnection.h"
#include "rtc_peerconnection_factory.h"
#include "rtc_video_device.h"
#include "rtc_audio_device.h"

namespace Starfish {
class RTCPeerConnection;
class MediaStreamTrack;
class PeerConnectionObserver;

class WebRtcManager : public gc {
public:
    WebRtcManager();
    virtual ~WebRtcManager();

    void dispose();

    bool isDisposed()
    {
        return m_peerConnectionFactory == nullptr;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory>
    peerConnectionFactory();

    void deletePeerConnection(RTCPeerConnection* peerConnection);

    libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> createAudioTrack(
        const char* label);

    void addPeerConnection(RTCPeerConnection* peerConnection);
    void addCaptureTrack(MediaStreamTrack* track);
    void removeCaptureTrack(MediaStreamTrack* track);

    libwebrtc::scoped_refptr<libwebrtc::RTCAudioDevice> audioDevice()
    {
        return m_audioDevice;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCVideoDevice> videoDevice()
    {
        return m_videoDevice;
    }

private:
    void deletePeerConnectionFactory();

    GCUnorderedSet<RTCPeerConnection*> m_peerConnections;
    // Tracks capturing from a device, stopped at teardown so the camera and
    // microphone turn off; other streams and tracks are left to the GC.
    GCVector<MediaStreamTrack*> m_captureTracks;
    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory>
        m_peerConnectionFactory;
    libwebrtc::scoped_refptr<libwebrtc::RTCAudioDevice> m_audioDevice;
    libwebrtc::scoped_refptr<libwebrtc::RTCVideoDevice> m_videoDevice;
};
} // namespace Starfish

#endif
