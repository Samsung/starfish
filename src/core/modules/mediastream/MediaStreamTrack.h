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

#ifndef __StarfishMediaStreamTrack__
#define __StarfishMediaStreamTrack__

#include "core/dom/EventTarget.h"
#include "binding/ScriptWrappable.h"

#if defined(STARFISH_ENABLE_WEBRTC)
#include "rtc_video_renderer.h"
#include "rtc_video_track.h"
#include "rtc_video_source.h"
#include "rtc_audio_track.h"
#endif

namespace Starfish {

class ExecutionContext;
class MediaStream;
class MediaStreamAudioSource;
#if defined(STARFISH_ENABLE_WEBRTC)
class AudioStreamTrack;
class VideoStreamTrack;
class WebCamStreamTrack;
class MediaPlayerWebRtc;
class WebRtcManager;
#endif

String* createMediaCaptureUUID();

// https://w3c.github.io/mediacapture-main/#mediastreamtrack
// The source-independent part of a track. Subclasses provide the source:
// a Web Audio graph, a canvas, or (with WebRTC) a libwebrtc track.
class MediaStreamTrack : public EventTarget {
public:
    enum class Kind { Audio, Video };

    MediaStreamTrack(ExecutionContext* executionContext, Kind kind);
    virtual ~MediaStreamTrack();

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaStreamTrack)

    virtual ExecutionContext* executionContext() const override;

    Kind kind() const
    {
        return m_kind;
    }
    String* kindString();
    String* id()
    {
        return m_id;
    }
    String* label()
    {
        return String::emptyString;
    }
    bool enabled() const
    {
        return m_enabled;
    }
    virtual void setEnabled(bool enabled);
    bool ended() const
    {
        return m_ended;
    }
    virtual String* readyState();
    void stop();

    // The PCM a Web Audio source node reads; absent when the track carries
    // no audio this engine can render.
    virtual Optional<MediaStreamAudioSource*> audioSource()
    {
        return nullptr;
    }

#if defined(STARFISH_ENABLE_WEBRTC)
    virtual void dispose()
    {
    }

    virtual bool isAudioStreamTrack()
    {
        return false;
    }

    virtual bool isVideoStreamTrack()
    {
        return false;
    }

    virtual bool isWebCamStreamTrack()
    {
        return false;
    }

    void attachTo(MediaStream* stream)
    {
        m_attachedMediaStreams.insert(stream);
    }

    void removeFrom(MediaStream* stream)
    {
        m_attachedMediaStreams.erase(stream);
    }

    AudioStreamTrack* asAudioStreamTrack();

    VideoStreamTrack* asVideoStreamTrack();

    WebCamStreamTrack* asWebCamStreamTrack();
#endif

protected:
    // Releases the source once the track has ended.
    virtual void stopSource()
    {
    }
#if defined(STARFISH_ENABLE_WEBRTC)
    void setIdFromBackend(const libwebrtc::string& id);
#endif

    ExecutionContext* m_executionContext{ nullptr };
    String* m_id{ nullptr };
    Kind m_kind;
    bool m_enabled{ true };
    bool m_ended{ false };
#if defined(STARFISH_ENABLE_WEBRTC)
    WebRtcManager* m_webRtcManager{ nullptr };
    GCUnorderedSet<MediaStream*> m_attachedMediaStreams;
#endif
};

#if defined(STARFISH_ENABLE_WEBRTC)
class AudioStreamTrack : public MediaStreamTrack {
public:
    String* m_audioTrackLabel = String::createASCIIString("AudioTrack");

    AudioStreamTrack(ExecutionContext* executionContext);
    AudioStreamTrack(
        ExecutionContext* executionContext,
        libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> backend);
    virtual ~AudioStreamTrack();
    void dispose() override;

    virtual bool isAudioStreamTrack() override
    {
        return true;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> backend()
    {
        return m_backend;
    }

    bool isDisposed()
    {
        return m_backend == nullptr;
    }

    String* readyState() override;
    void setEnabled(bool enabled) override;

protected:
    void stopSource() override
    {
        dispose();
    }

private:
    libwebrtc::scoped_refptr<libwebrtc::RTCAudioTrack> m_backend;
};

class VideoStreamTrack : public MediaStreamTrack {
public:
    const std::string m_videoTrackLabel = "VideoTrack";

    class VideoStreamTrackObserver
        : public gc,
          public libwebrtc::RTCVideoRenderer<
              libwebrtc::scoped_refptr<libwebrtc::RTCVideoFrame>> {
    public:
        VideoStreamTrackObserver(libwebrtc::RTCVideoTrack* trackToRender);
        // VideoSinkInterface implementation
        void OnFrame(
            libwebrtc::scoped_refptr<libwebrtc::RTCVideoFrame> frame) override;

    private:
        libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> m_back;
    };

    VideoStreamTrack(ExecutionContext* executionContext);
    VideoStreamTrack(
        ExecutionContext* executionContext,
        libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> backend);

    virtual ~VideoStreamTrack();
    void dispose() override;

    virtual bool isVideoStreamTrack() override
    {
        return true;
    }

    virtual libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> backend()
    {
        return m_backend;
    }

    void play();

    bool isDisposed()
    {
        return m_backend == nullptr;
    }

    String* readyState() override;
    void setEnabled(bool enabled) override;

protected:
    void stopSource() override
    {
        dispose();
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> m_backend;
    VideoStreamTrackObserver* m_source{ nullptr };
};

class WebCamStreamTrack : public VideoStreamTrack {
public:
    WebCamStreamTrack(ExecutionContext* executionContext, size_t width,
                      size_t height, size_t fps);
    WebCamStreamTrack(
        ExecutionContext* executionContext,
        libwebrtc::scoped_refptr<libwebrtc::RTCVideoTrack> backend);
    virtual ~WebCamStreamTrack();
    void dispose() override;

    bool isWebCamStreamTrack() override
    {
        return true;
    }
};

class MediaStreamTrackObserver {
public:
    virtual void removeAudioTrack(AudioStreamTrack* track) = 0;
    virtual void removeVideoTrack(VideoStreamTrack* track) = 0;
    virtual ~MediaStreamTrackObserver(){};
};
#endif
} // namespace Starfish

#endif
#endif
