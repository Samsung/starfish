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

#if defined(STARFISH_ENABLE_WEBAUDIO)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/modules/mediastream/MediaStreamTrack.h"

#include "core/dom/ExecutionContext.h"
#include "core/util/RandomEngine.h"

#if defined(STARFISH_ENABLE_WEBRTC)
#include "core/dom/Document.h"
#include "core/page/Window.h"
#include "core/page/Navigator.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/modules/mediastream/RTCPeerConnection.h"

#include "rtc_peerconnection_factory.h"
#endif

#include <cstdio>
#include <random>

namespace Starfish {

// https://w3c.github.io/mediacapture-main/#dom-mediastreamtrack-id
// https://w3c.github.io/mediacapture-main/#dom-mediastream-id
// Both ids SHOULD be UUIDs (RFC 9562 version 4).
String* createMediaCaptureUUID()
{
    std::uniform_int_distribution<uint32_t> distribution(0, 0xFFFFFFFFu);
    uint8_t bytes[16];
    for (size_t i = 0; i < sizeof(bytes); i += 4) {
        uint32_t bits = distribution(RandomEngine::instance().device());
        for (size_t j = 0; j < 4; j++) {
            bytes[i + j] = static_cast<uint8_t>(bits >> (j * 8));
        }
    }
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    char uuid[37];
    snprintf(uuid, sizeof(uuid),
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-"
             "%02x%02x%02x%02x%02x%02x",
             bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5],
             bytes[6], bytes[7], bytes[8], bytes[9], bytes[10], bytes[11],
             bytes[12], bytes[13], bytes[14], bytes[15]);
    return String::createASCIIString(uuid, 36);
}

MediaStreamTrack::MediaStreamTrack(ExecutionContext* executionContext,
                                   Kind kind)
    : m_executionContext(executionContext)
    , m_id(createMediaCaptureUUID())
    , m_kind(kind)
{
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            ((MediaStreamTrack*)obj)->~MediaStreamTrack();
        },
        NULL, NULL, NULL);
}

MediaStreamTrack::~MediaStreamTrack()
{
}

ScriptBindingInstance* MediaStreamTrack::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

ExecutionContext* MediaStreamTrack::executionContext() const
{
    return m_executionContext;
}

String* MediaStreamTrack::kindString()
{
    if (m_kind == Kind::Audio) {
        return String::createASCIIString("audio");
    }
    return String::createASCIIString("video");
}

void MediaStreamTrack::setEnabled(bool enabled)
{
    m_enabled = enabled;
}

String* MediaStreamTrack::readyState()
{
    if (m_ended) {
        return String::createASCIIString("ended");
    }
    return String::createASCIIString("live");
}

// https://w3c.github.io/mediacapture-main/#dom-mediastreamtrack-stop
void MediaStreamTrack::stop()
{
    // 2. If track's [[ReadyState]] is "ended", then abort these steps.
    if (m_ended) {
        return;
    }
    // 3-4. Notify track's source that track is ended; set [[ReadyState]].
    m_ended = true;
    stopSource();
}

#if defined(STARFISH_ENABLE_WEBRTC)
static WebRtcManager* webRtcManager(ExecutionContext* executionContext)
{
    return executionContext->document()->window()->navigator()->webRtcManager();
}

AudioStreamTrack* MediaStreamTrack::asAudioStreamTrack()
{
    STARFISH_ASSERT(isAudioStreamTrack());
    return static_cast<AudioStreamTrack*>(this);
}

VideoStreamTrack* MediaStreamTrack::asVideoStreamTrack()
{
    STARFISH_ASSERT(isVideoStreamTrack());
    return static_cast<VideoStreamTrack*>(this);
}

WebCamStreamTrack* MediaStreamTrack::asWebCamStreamTrack()
{
    STARFISH_ASSERT(isWebCamStreamTrack());
    return static_cast<WebCamStreamTrack*>(this);
}

void MediaStreamTrack::setIdFromBackend(const libwebrtc::string& id)
{
    std::string value = id.std_string();
    m_id = String::createASCIIString(value.data(), value.length());
}

void MediaStreamTrack::registerNativeTrack()
{
    m_factory = webRtcManager(m_executionContext)->peerConnectionFactory();
    // Release the native track with the window instead of at finalization,
    // so the window's factory and its threads go when the page goes.
    m_executionContext->document()->window()->registerDisposer(
        this, [](void* holder) {
            MediaStreamTrack* track = static_cast<MediaStreamTrack*>(holder);
            if (!track->isDisposed()) {
                track->dispose();
            }
            // A track whose capture failed has no native track to release,
            // only the factory.
            track->m_factory = nullptr;
        });
}

void MediaStreamTrack::stopNativeTrack()
{
    dispose();
    webRtcManager(m_executionContext)->removeCaptureTrack(this);
}

AudioStreamTrack::AudioStreamTrack(ExecutionContext* executionContext)
    : AudioStreamTrack(executionContext, nullptr)
{
    // TODO: find audio devices for each real target device
    WebRtcManager* manager = webRtcManager(executionContext);
    m_backend = manager->createAudioTrack("AudioTrack");
    if (!m_backend) {
        STARFISH_LOG_ERROR("AudioStreamTrack: failed");
        return;
    }
    setIdFromBackend(m_backend->id());
    manager->addCaptureTrack(this);
}

AudioStreamTrack::AudioStreamTrack(
    ExecutionContext* executionContext,
    libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> backend)
    : MediaStreamTrack(executionContext, Kind::Audio)
{
    m_backend = backend;
    if (m_backend) {
        setIdFromBackend(m_backend->id());
    }
    registerNativeTrack();
}

AudioStreamTrack::~AudioStreamTrack()
{
    // A finalizer: the attached streams may have been finalized first (no
    // finalization order), and a live stream with this track in its set
    // would keep it alive, so only the native side is released.
    m_attachedMediaStreams.clear();
    if (!isDisposed()) {
        dispose();
    }
}

void AudioStreamTrack::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("AudioStreamTrack[%p] is already disposed.", this);
        return;
    }
    for (auto* mediaStream : m_attachedMediaStreams) {
        mediaStream->removeAudioTrack(this);
    }
    m_attachedMediaStreams.clear();

    if (m_backend.get()) {
        m_backend = nullptr;
    }
    m_factory = nullptr;
}

void AudioStreamTrack::setEnabled(bool enabled)
{
    MediaStreamTrack::setEnabled(enabled);
    if (!isDisposed()) {
        m_backend->set_enabled(enabled);
    }
}

String* AudioStreamTrack::readyState()
{
    if (m_ended || isDisposed()) {
        return String::createASCIIString("ended");
    }

    switch (m_backend->state()) {
    case libwebrtc::RTCMediaTrack::RTCTrackState::kLive:
        return String::createASCIIString("live");
    case libwebrtc::RTCMediaTrack::RTCTrackState::kEnded:
        return String::createASCIIString("ended");
    default:
        return String::emptyString;
    }
}

VideoStreamTrack::VideoStreamTrack(ExecutionContext* executionContext)
    : VideoStreamTrack(executionContext, nullptr)
{
}

VideoStreamTrack::VideoStreamTrack(
    ExecutionContext* executionContext,
    libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> backend)
    : MediaStreamTrack(executionContext, Kind::Video)
{
    m_backend = backend;
    if (m_backend) {
        setIdFromBackend(m_backend->id());
    }
    registerNativeTrack();
}

VideoStreamTrack::~VideoStreamTrack()
{
    // A finalizer; see ~AudioStreamTrack().
    m_attachedMediaStreams.clear();
    if (!isDisposed()) {
        dispose();
    }
}

void VideoStreamTrack::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("VideoStreamTrack[%p] is already disposed.", this);
        return;
    }

    for (auto* mediaStream : m_attachedMediaStreams) {
        mediaStream->removeVideoTrack(this);
    }
    m_attachedMediaStreams.clear();

    if (m_backend.get()) {
        m_backend = nullptr;
    }
    m_factory = nullptr;
}

void VideoStreamTrack::setEnabled(bool enabled)
{
    MediaStreamTrack::setEnabled(enabled);
    if (!isDisposed()) {
        m_backend->set_enabled(enabled);
    }
}

String* VideoStreamTrack::readyState()
{
    if (m_ended || isDisposed()) {
        return String::createASCIIString("ended");
    }

    switch (m_backend->state()) {
    case libwebrtc::RTCMediaTrack::RTCTrackState::kLive:
        return String::createASCIIString("live");
    case libwebrtc::RTCMediaTrack::RTCTrackState::kEnded:
        return String::createASCIIString("ended");
    default:
        return String::emptyString;
    }
}

WebCamStreamTrack::WebCamStreamTrack(ExecutionContext* executionContext,
                                     size_t width_, size_t height_, size_t fps_)
    : WebCamStreamTrack(executionContext, nullptr)
{
    WebRtcManager* manager = webRtcManager(executionContext);
    libwebrtc::scoped_refptr<libwebrtc::RTCVideoCapturer> video_capturer;
    char strNameUTF8[256] = {
        0,
    };

    char strGuidUTF8[256] = {
        0,
    };

    int numberOfVideoDevices = manager->videoDevice()->NumberOfDevices();

    int32_t width = MediaDevices::kWidth;
    int32_t height = MediaDevices::kHeight;
    int32_t fps = MediaDevices::kFps;

    for (int i = 0; i < numberOfVideoDevices; i++) {
        manager->videoDevice()->GetDeviceName(i, strNameUTF8, 256, strGuidUTF8,
                                              256);
        // if (sourceId != "" && sourceId == strGuidUTF8) {
        video_capturer =
            manager->videoDevice()->Create(strNameUTF8, i, width, height, fps);
        break;
        // }
    }

    if (numberOfVideoDevices == 0) {
        return;
    }

    if (!video_capturer.get()) {
        manager->videoDevice()->GetDeviceName(0, strNameUTF8, 128, strGuidUTF8,
                                              128);
        video_capturer =
            manager->videoDevice()->Create(strNameUTF8, 0, width, height, fps);
    }

    if (!video_capturer.get()) {
        return;
    }

    const char* videoSourceLabel = "video_input";
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints> constraints =
        libwebrtc::RTCMediaConstraints::Create();

    libwebrtc::scoped_refptr<libwebrtc::RTCVideoSource> source =
        manager->peerConnectionFactory()->CreateVideoSource(
            video_capturer, videoSourceLabel, constraints);

    m_backend = manager->peerConnectionFactory()->CreateVideoTrack(
        source, "VideoTrack");

    if (!m_backend.get()) {
        STARFISH_LOG_ERROR("Construction failed");
        return;
    }
    setIdFromBackend(m_backend->id());
    manager->addCaptureTrack(this);
}

WebCamStreamTrack::WebCamStreamTrack(
    ExecutionContext* executionContext,
    libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> backend)
    : VideoStreamTrack(executionContext, backend)
{
}

WebCamStreamTrack::~WebCamStreamTrack()
{
    // A finalizer; see ~AudioStreamTrack().
    m_attachedMediaStreams.clear();
    if (!isDisposed()) {
        dispose();
    }
}

void WebCamStreamTrack::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("WebCamStreamTrack[%p] is already disposed.", this);
        return;
    }

    for (auto* mediaStream : m_attachedMediaStreams) {
        mediaStream->removeVideoTrack(this);
    }
    m_attachedMediaStreams.clear();

    if (m_backend.get()) {
        m_backend = nullptr;
    }
    m_factory = nullptr;
}

#endif
} // namespace Starfish

#endif
