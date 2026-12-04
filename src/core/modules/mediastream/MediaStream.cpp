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

#include "core/modules/mediastream/MediaStream.h"

#include "core/dom/ExecutionContext.h"

#if defined(STARFISH_ENABLE_WEBRTC)
#include "core/dom/Document.h"
#include "core/page/Window.h"
#include "core/page/Navigator.h"
#include "core/page/WebBase.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/Thread.h"
#include "core/modules/threading/Mutex.h"
#include "core/modules/threading/Locker.h"

#include "platform/multimedia/MediaPlayerWebRtc.h"

#include "core/page/GlobalScope.h"
#endif

#include <algorithm>

namespace Starfish {

#if defined(STARFISH_ENABLE_WEBRTC)

MediaStream::AudioTrackObserver::AudioTrackObserver(
    MediaStream* mediaStream, libwebrtc::RTCAudioTrack* audioTrack)
    : m_mediaStream(mediaStream)
    , m_audioTrack(audioTrack)
    , m_audioLock(new Mutex())
{
    // if (m_audioTrack) {
    //     m_audioTrack->AddSink(this);
    // }

    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            ((AudioTrackObserver*)obj)->~AudioTrackObserver();
        },
        NULL, NULL, NULL);
}

MediaStream::AudioTrackObserver::~AudioTrackObserver()
{
    stop();
    m_mediaStream = nullptr;
    m_audioTrack = nullptr;
}

void MediaStream::AudioTrackObserver::setSize(int size)
{
    STARFISH_UNSUPPORTED("Set size on this AudioTrack");
    // if (m_numberOfFrames == size) {
    //     return;
    // }

    // m_audioData.reset(new int16_t[size]);
}

void MediaStream::AudioTrackObserver::UpdateFrame(int id, uint32_t timestamp,
                                                  const int16_t* data,
                                                  size_t samples_per_channel,
                                                  int sample_rate_hz,
                                                  size_t num_channels)
{
    // ?? setSize(numberOfFrames);

    m_id = id;
    m_timestamp = timestamp;
    m_samplesPerChannel = samples_per_channel;
    m_sampleRateHz = sample_rate_hz;
    m_numChannels = num_channels;

    if (m_mediaStream && m_mediaStream->m_mediaPlayer) {
        // m_mediaStream->m_mediaPlayer->onData(this);
    }
}

void MediaStream::AudioTrackObserver::CopyFrom(const AudioFrame& src)
{
    STARFISH_UNSUPPORTED("Copy from a AudioFrame");
}

void MediaStream::AudioTrackObserver::Add(const AudioFrame& frameToAdd)
{
    STARFISH_UNSUPPORTED("Add a AudioFrame to this AudioTrack");
}

void MediaStream::AudioTrackObserver::Mute()
{
    STARFISH_UNSUPPORTED("Mute this AudioTrack");
}

void MediaStream::AudioTrackObserver::stop()
{
    // if (m_audioTrack) {
    //     m_audioTrack->RemoveSink(this);
    // }

    if (m_mediaStream && m_audioTrack.get()) {
        m_audioTrack = nullptr;
    }
}

MediaStream::VideoFrameObserver::VideoFrameObserver(
    MediaStream* mediaStream, libwebrtc::RTCVideoTrack* videoTrack)
    : m_mediaStream(mediaStream)
    , m_videoTrack(videoTrack)
    , m_imageLock(new Mutex())
{
    if (m_videoTrack) {
        // m_videoTrack->RemoveRenderer(this);
        m_videoTrack->AddRenderer(this);
    }

    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            ((VideoFrameObserver*)obj)->~VideoFrameObserver();
        },
        NULL, NULL, NULL);
}

MediaStream::VideoFrameObserver::~VideoFrameObserver()
{
    stop();
    m_mediaStream = nullptr;
    m_videoTrack = nullptr;
}

void MediaStream::VideoFrameObserver::setSize(int width, int height)
{
    if (m_width == width && m_height == height) {
        return;
    }

    m_width = width;
    m_height = height;
    m_image.reset(new uint8_t[width * height * pixelStride()]);
}

void MediaStream::VideoFrameObserver::OnFrame(
    libwebrtc::scoped_refptr<libwebrtc::RTCVideoFrame> frame)
{
    {
        Locker<Mutex> lock(*imageLock());
        setSize(frame->width(), frame->height());
        frame->ConvertToARGB(libwebrtc::RTCVideoFrame::Type::kARGB,
                             m_image.get(), 0, m_width, m_height);
    }

    if (m_mediaStream && m_mediaStream->m_mediaPlayer) {
        m_mediaStream->m_mediaPlayer->onFrame(this);
    }
}

void MediaStream::VideoFrameObserver::stop()
{
    if (m_videoTrack.get()) {
        m_videoTrack->RemoveRenderer(this);
        m_image.reset();
    }

    if (m_mediaStream && m_videoTrack.get()) {
        m_videoTrack = nullptr;
    }
}

#if 0 && defined(STARFISH_WEBRTC_DEBUG)
void MediaStream::VideoFrameObserver::writeImageToFile(std::string& filename)
{
    FILE* imageFile = fopen(filename.data(), "wb");
    if (imageFile == nullptr) {
        STARFISH_LOG_WARN("ERROR: Cannot open output file");
        return;
    }

    fprintf(imageFile, "P3\n");                       // P3 filetype
    fprintf(imageFile, "%d %d\n", m_width, m_height); // dimensions
    fprintf(imageFile, "255\n");                      // Max pixel

    int pos = 0;
    for (int y = 0; y < m_height; y++) {
        for (int x = 0; x < m_width; x++) {
            fprintf(imageFile, "%d ", m_image[pos + 0]); // r
            fprintf(imageFile, "%d ", m_image[pos + 1]); // g
            fprintf(imageFile, "%d ", m_image[pos + 2]); // b
            pos += 4;                                    // skip a
        }
        fprintf(imageFile, "\n");
    }
    fprintf(imageFile, "\n");
    fclose(imageFile);
}
#endif

#endif

// https://w3c.github.io/mediacapture-main/#dom-mediastream-constructor
MediaStream::MediaStream(ExecutionContext* executionContext)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_id(createMediaCaptureUUID())
{
#if defined(STARFISH_ENABLE_WEBRTC)
    initializeBackend();
    m_backend = m_webRtcManager->peerConnectionFactory()->CreateStream(
        m_id->toUTF8String().data());
#endif
}

MediaStream::MediaStream(ExecutionContext* executionContext,
                         MediaStream& mediaStream)
    : MediaStream(executionContext)
{
    // 4. If the constructor's argument is a MediaStream, let tracks be its
    // track set; add each to the new stream.
    for (MediaStreamTrack* track : mediaStream.m_tracks) {
        addTrack(track);
    }
}

MediaStream::MediaStream(ExecutionContext* executionContext,
                         GCVector<MediaStreamTrack*>& tracks)
    : MediaStream(executionContext)
{
    // 4. ... a sequence of MediaStreamTrack objects; a track already in the
    // set is skipped.
    for (MediaStreamTrack* track : tracks) {
        addTrack(track);
    }
}

ScriptBindingInstance* MediaStream::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

ExecutionContext* MediaStream::executionContext() const
{
    return m_executionContext;
}

GCVector<MediaStreamTrack*> MediaStream::getAudioTracks()
{
    GCVector<MediaStreamTrack*> tracks;
    for (MediaStreamTrack* track : m_tracks) {
        if (track->kind() == MediaStreamTrack::Kind::Audio) {
            tracks.push_back(track);
        }
    }
    return tracks;
}

GCVector<MediaStreamTrack*> MediaStream::getVideoTracks()
{
    GCVector<MediaStreamTrack*> tracks;
    for (MediaStreamTrack* track : m_tracks) {
        if (track->kind() == MediaStreamTrack::Kind::Video) {
            tracks.push_back(track);
        }
    }
    return tracks;
}

GCVector<MediaStreamTrack*> MediaStream::getTracks()
{
    return m_tracks;
}

// https://w3c.github.io/mediacapture-main/#dom-mediastream-gettrackbyid
Optional<MediaStreamTrack*> MediaStream::getTrackById(String* trackId)
{
    for (MediaStreamTrack* track : m_tracks) {
        if (track->id()->equals(trackId)) {
            return track;
        }
    }
    return nullptr;
}

// https://w3c.github.io/mediacapture-main/#dom-mediastream-addtrack
void MediaStream::addTrack(MediaStreamTrack* track)
{
    // 2. If track is already in stream's track set, then abort these steps.
    if (std::find(m_tracks.begin(), m_tracks.end(), track) != m_tracks.end()) {
        return;
    }
#if defined(STARFISH_ENABLE_WEBRTC)
    if (track->isAudioStreamTrack()) {
        auto audioTrack = track->asAudioStreamTrack();
        if (!audioTrack->backend()) {
            return;
        }
        m_backend->AddTrack(audioTrack->backend());
        audioTrack->attachTo(this);
    } else if (track->isVideoStreamTrack()) {
        auto videoTrack = track->asVideoStreamTrack();
        if (!videoTrack->backend()) {
            return;
        }
        m_backend->AddTrack(videoTrack->backend());
        videoTrack->attachTo(this);
    }
#endif
    // 3. Add track to stream's track set.
    m_tracks.push_back(track);
}

// https://w3c.github.io/mediacapture-main/#dom-mediastream-removetrack
void MediaStream::removeTrack(MediaStreamTrack* track)
{
#if defined(STARFISH_ENABLE_WEBRTC)
    if (track->isAudioStreamTrack()) {
        removeAudioTrack(track->asAudioStreamTrack());
        track->removeFrom(this);
        return;
    }
    if (track->isVideoStreamTrack()) {
        removeVideoTrack(track->asVideoStreamTrack());
        track->removeFrom(this);
        return;
    }
#endif
    // 2-3. Remove track from the track set, if it is there.
    m_tracks.erase(std::remove(m_tracks.begin(), m_tracks.end(), track),
                   m_tracks.end());
}

#if defined(STARFISH_ENABLE_WEBRTC)
MediaStream::MediaStream(
    ExecutionContext* executionContext,
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> backend)
    : EventTarget()
    , m_executionContext(executionContext)
    , m_backend(backend)
{
    std::string id = m_backend->id().std_string();
    m_id = String::createASCIIString(id.data(), id.length());
    initializeBackend();

    std::vector<libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack>>
        backendAudioTracks = m_backend->audio_tracks().std_vector();
    for (auto audioTrack : backendAudioTracks) {
        AudioStreamTrack* newAudioTrack =
            new AudioStreamTrack(this->executionContext(), audioTrack);
        m_tracks.push_back(newAudioTrack);
        newAudioTrack->attachTo(this);
    }

    std::vector<libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack>>
        backendVideoTracks = m_backend->video_tracks().std_vector();
    for (auto videoTrack : backendVideoTracks) {
        VideoStreamTrack* newVideoTrack =
            new VideoStreamTrack(this->executionContext(), videoTrack);
        m_tracks.push_back(newVideoTrack);
        newVideoTrack->attachTo(this);
    }
}

void MediaStream::initializeBackend()
{
    m_webRtcManager = this->executionContext()
                          ->document()
                          ->window()
                          ->navigator()
                          ->webRtcManager();
    m_webRtcManager->addMediaStream(this);

    GC_REGISTER_FINALIZER_NO_ORDER(
        this, [](void* obj, void* cd) { ((MediaStream*)obj)->~MediaStream(); },
        NULL, NULL, NULL);
}

MediaStream::~MediaStream()
{
    if (!isDisposed()) {
        dispose();
    }
}

void MediaStream::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("MediaStream[%p] is already disposed.", this);
        return;
    }

    stopAudioTrack();
    stopVideoTrack();

    if (m_audioTrackObserver) {
        m_audioTrackObserver->m_mediaStream = nullptr;
        m_audioTrackObserver = nullptr;
    }

    if (m_videoFrameObserver) {
        m_videoFrameObserver->m_mediaStream = nullptr;
        m_videoFrameObserver = nullptr;
    }

    GCVector<MediaStreamTrack*> tracks = m_tracks;
    for (MediaStreamTrack* track : tracks) {
        track->dispose();
    }
    m_tracks.clear();

    m_mediaPlayer = nullptr;
    m_backend = nullptr;
}

void MediaStream::removeAudioTrack(AudioStreamTrack* track)
{
    if (track->backend()) {
        m_backend->RemoveTrack(track->backend());
    }
    m_tracks.erase(std::remove(m_tracks.begin(), m_tracks.end(), track),
                   m_tracks.end());
}

void MediaStream::removeVideoTrack(VideoStreamTrack* track)
{
    if (track->backend()) {
        m_backend->RemoveTrack(track->backend());
    }
    m_tracks.erase(std::remove(m_tracks.begin(), m_tracks.end(), track),
                   m_tracks.end());
}

void MediaStream::playAudioTrack(MediaStreamTrack* track)
{
    STARFISH_ASSERT(track);

    if (track->isAudioStreamTrack()) {
        AudioStreamTrack* audioTrack = track->asAudioStreamTrack();
        if (audioTrack->backend()) {
            m_audioTrackObserver =
                new AudioTrackObserver(this, audioTrack->backend());
        } else {
            STARFISH_LOG_WARN("backend() == nullptr");
        }
    }
}

void MediaStream::playVideoTrack(MediaStreamTrack* track)
{
    STARFISH_ASSERT(track);

    if (track->isVideoStreamTrack()) {
        VideoStreamTrack* videoTrack = track->asVideoStreamTrack();
        if (videoTrack->backend()) {
            m_videoFrameObserver =
                new VideoFrameObserver(this, videoTrack->backend());
        } else {
            STARFISH_LOG_WARN("backend() == nullptr");
        }
    }
}

void MediaStream::stopAudioTrack()
{
    if (m_audioTrackObserver) {
        m_audioTrackObserver->stop();
    }
}

void MediaStream::stopVideoTrack()
{
    if (m_videoFrameObserver) {
        m_videoFrameObserver->stop();
    }
}
#endif
} // namespace Starfish
#endif
