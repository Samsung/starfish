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
#if !defined(STARFISH_USE_MOCK_MEDIAPLAYER) && defined(STARFISH_TIZEN)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "platform/multimedia/MediaPlayerWebRtcTizen.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/Compositor.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/Thread.h"
#include "core/modules/threading/Mutex.h"
#include "core/modules/threading/Locker.h"

#include "core/dom/HTMLMediaElement.h"
#include "core/layout/FrameReplacedVideo.h"

namespace Starfish {

MediaPlayer* MediaPlayerWebRtc::create(HTMLMediaElement* element)
{
    return new MediaPlayerWebRtcTizen(element);
}

MediaPlayerWebRtcTizen::MediaPlayerWebRtcTizen(HTMLMediaElement* element)
    : MediaPlayerWebRtc(element)
{
    PLAYER_LOGI("MediaPlayerWebRtcTizen::%s", __func__);
}

MediaPlayerWebRtcTizen::~MediaPlayerWebRtcTizen()
{
    try {
        destroy();
    } catch (...) {
        PLAYER_LOGE("MediaPlayerWebRtcTizen::%s", __func__);
    }
}

void MediaPlayerWebRtcTizen::destroy()
{
    STARFISH_RELEASE_ASSERT(isMainThread());
    PLAYER_LOGI("MediaPlayerWebRtcTizen::%s", __func__);

    m_alive = false;
    pause();
    if (m_mediaProvider) {
        m_mediaProvider->stopAudioTrack();
        m_mediaProvider->stopVideoTrack();
        m_mediaProvider->setMediaPlayer(nullptr);
    }
    m_mediaProvider = nullptr;
    cancelFrame();

    if (m_container) {
        m_container->mediaPlayerNotifyUpdateReadyStateItsContainer(
            HTMLMediaElement::HAVE_NOTHING);
    }
    m_container = nullptr;

    m_seekState = SEEKSTATE_NO_SEEK;
    m_playbackState = PLAYBACK_STATE_NONE;
}

void MediaPlayerWebRtcTizen::play()
{
    STARFISH_RELEASE_ASSERT(isMainThread());
    PLAYER_LOGI("MediaPlayerWebRtcTizen::%s", __func__);

    // TODO: Impl resource selection algorithm
    // TODO: The spec assumes there is one video track
    // TODO: Plays the first audio track.
    STARFISH_ASSERT(m_mediaProvider);
    GCVector<MediaStreamTrack*> videoTracks = m_mediaProvider->getVideoTracks();
    if (!videoTracks.empty()) {
        STARFISH_ASSERT(m_mediaProvider);
        m_mediaProvider->playVideoTrack(videoTracks[0]);
    }
    GCVector<MediaStreamTrack*> audioTracks = m_mediaProvider->getAudioTracks();
    if (!audioTracks.empty()) {
        STARFISH_ASSERT(m_mediaProvider);
        m_mediaProvider->playAudioTrack(audioTracks[0]);
    }
    setPlaybackState(PLAYBACK_STATE_PLAYING);
}

void MediaPlayerWebRtcTizen::pause()
{
    // A paused stream keeps showing its last frame; stopping the renderers
    // also frees libwebrtc's frame buffers until play() is called again.
    // shortcut: a MediaStream has one renderer per kind, so pausing one of
    // several elements showing the same stream stops the others too; give
    // each player its own observer to fix that.
    if (m_playbackState == PLAYBACK_STATE_PLAYING) {
        setPlaybackState(PLAYBACK_STATE_PAUSED);
        m_mediaProvider->stopVideoTrack();
        m_mediaProvider->stopAudioTrack();
    }
}

void MediaPlayerWebRtcTizen::prepare(MediaProvider* mediaProvider)
{
    STARFISH_RELEASE_ASSERT(isMainThread());
    PLAYER_LOGI("MediaPlayerWebRtcTizen::%s", __func__);

    STARFISH_ASSERT(mediaProvider);
    m_mediaProvider = mediaProvider;
    m_mediaProvider->setMediaPlayer(this);

    MessageLoop* msgLoop = m_container->webView()->messageLoop();
    msgLoop->addIdler(
        m_container->window(),
        [](size_t, void* data) {
            MediaPlayerWebRtcTizen* self = (MediaPlayerWebRtcTizen*)data;
            // destroy() ran after this task was queued.
            if (!self->m_alive) {
                return;
            }
            self->processNextOperationQueueInContainer();
            self->container()->mediaPlayerNotifyUpdateReadyStateItsContainer(
                HTMLMediaElement::HAVE_METADATA);
            self->container()->mediaPlayerNotifyUpdateReadyStateItsContainer(
                HTMLMediaElement::HAVE_ENOUGH_DATA);
        },
        this);
}

void MediaPlayerWebRtcTizen::onFrame(MediaStream::VideoFrameObserver* observer)
{
    if (!container()->isHTMLVideoElement()) {
        return;
    }

    int videoFrameWidth;
    int videoFrameHeight;
    {
        // OnFrame() resizes and refills the image under this lock.
        Locker<Mutex> lock(*observer->imageLock());
        // stop() may have freed the image after this task was posted.
        if (!observer->image()) {
            return;
        }
        videoFrameWidth = observer->width();
        videoFrameHeight = observer->height();
    }

    // The surface is a GC allocation, which can run a finalizer that waits in
    // RemoveRenderer() for libwebrtc's sink lock; OnFrame() holds that lock
    // while it waits for imageLock, so allocate outside imageLock.
    CanvasSurface* surface = m_canvasSurface;
    if (!surface || surface->width() != videoFrameWidth ||
        surface->height() != videoFrameHeight) {
        surface = CanvasSurface::create(container()->webView()->renderer(),
                                        videoFrameWidth, videoFrameHeight);
    }

    bool stale;
    {
        Locker<Mutex> lock(*observer->imageLock());
        // A frame of another size or a stop() came in meanwhile; the task
        // queued for it draws instead, and the last frame stays up.
        stale = !observer->image() || observer->width() != videoFrameWidth ||
                observer->height() != videoFrameHeight;
        if (!stale) {
            auto ptr = surface->mapBuffer();
            memcpy(ptr, observer->image(),
                   videoFrameWidth * videoFrameHeight *
                       observer->pixelStride());
            surface->unmapBufferAndNotifyUpdatedRegion(0, 0, surface->width(),
                                                       surface->height());
        }
    }
    if (stale) {
        // Freed outside imageLock, like the allocation above.
        if (surface != m_canvasSurface) {
            surface->detachNativeBuffer();
        }
        return;
    }

    if (surface != m_canvasSurface) {
        if (m_canvasSurface) {
            m_canvasSurface->detachNativeBuffer();
        }
        m_canvasSurface = surface;
    }

    container()->window()->browsingContext()->setNeedsComposite();

    // https://html.spec.whatwg.org/multipage/media.html#dom-video-videowidth
    // The frame size is the intrinsic size; the width and height content
    // attributes belong to the author.
    // shortcut: no resize event fires, and HAVE_METADATA is announced before
    // the first frame, so videoWidth is 0 at loadedmetadata; hook both into
    // HTMLMediaElement when a player needs them.
    if (!m_hasVideo || m_videoWidth != (unsigned long)videoFrameWidth ||
        m_videoHeight != (unsigned long)videoFrameHeight) {
        m_videoWidth = videoFrameWidth;
        m_videoHeight = videoFrameHeight;
        m_hasVideo = true;
        container()->setNeedsLayout();
    }
}

void MediaPlayerWebRtcTizen::onData(MediaStream::AudioTrackObserver* observer)
{
}

} // namespace Starfish

#endif
#endif
