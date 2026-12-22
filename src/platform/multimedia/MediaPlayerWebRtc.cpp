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

#include "MediaPlayerWebRtc.h"

#include "core/dom/HTMLMediaElement.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/Locker.h"
#include "core/modules/threading/Mutex.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"

namespace Starfish {

MediaPlayerWebRtc::MediaPlayerWebRtc(HTMLMediaElement* element)
    : MediaPlayer(element)
{
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            // Not the destructor: the element's finalizer may still call
            // destroy() after this.
            ((MediaPlayerWebRtc*)obj)->destroy();
        },
        NULL, NULL, NULL);
}

// The queued task owns its FrameTask. The loop may drop the task without
// running it (clearPendingIdlers), so the player never keeps a handle into
// the loop; it only clears FrameTask::player when it is destroyed.
void MediaPlayerWebRtc::scheduleFrame()
{
    Locker<Mutex> lock(*m_playerStateMutex);
    if (m_frameTask) {
        return; // The queued task draws the newest image.
    }
    m_frameTask = new FrameTask{ this };
    container()->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
        container()->window(),
        [](size_t, void* data) {
            std::unique_ptr<FrameTask> task(static_cast<FrameTask*>(data));
            MediaPlayerWebRtc* self = task->player;
            if (!self) {
                return; // destroy() ran after this task was queued.
            }
            {
                Locker<Mutex> lock(*self->m_playerStateMutex);
                self->m_frameTask = nullptr;
            }
            if (auto* observer = self->m_mediaProvider->videoFrameObserver()) {
                self->onFrame(observer);
            }
        },
        [](void* data) {
            std::unique_ptr<FrameTask> task(static_cast<FrameTask*>(data));
            if (MediaPlayerWebRtc* self = task->player) {
                Locker<Mutex> lock(*self->m_playerStateMutex);
                self->m_frameTask = nullptr;
            }
        },
        m_frameTask);
}

void MediaPlayerWebRtc::cancelFrame()
{
    Locker<Mutex> lock(*m_playerStateMutex);
    if (m_frameTask) {
        m_frameTask->player = nullptr;
        m_frameTask = nullptr;
    }
}
} // namespace Starfish

#endif
