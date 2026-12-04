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

#ifndef __StarfishMediaDevices__
#define __StarfishMediaDevices__

#include "core/dom/EventTarget.h"
#include "binding/ScriptWrappable.h"
#include "core/modules/mediastream/MediaTrackConstraints.h"
#include "binding/generated/booleanOrMediaTrackConstraintsUnion.h"

namespace Starfish {
class ExecutionContext;

struct MediaStreamConstraints {
    DEFINE_GETTER_SETTER(booleanOrMediaTrackConstraints, video, Video)
    DEFINE_GETTER_SETTER(booleanOrMediaTrackConstraints, audio, Audio)

    booleanOrMediaTrackConstraints m_video;
    booleanOrMediaTrackConstraints m_audio;

    bool isEnable()
    {
        return isEnableAudio() || isEnableVideo();
    }

    bool isEnableAudio()
    {
        bool result = false;
        if (m_audio.isbooleanValue()) {
            result = m_audio.getbooleanValue();
        } else if (m_audio.isMediaTrackConstraintsValue()) {
            MediaTrackConstraints audioConstraint =
                m_audio.getMediaTrackConstraintsValue();
            result =
                audioConstraint.hasAdvanced() ||
                (audioConstraint.hasWidth() && audioConstraint.hasHeight());
        }
        return result;
    }

    bool isEnableVideo()
    {
        bool result = false;
        if (m_video.isbooleanValue()) {
            result = m_video.getbooleanValue();
        } else if (m_video.isMediaTrackConstraintsValue()) {
            MediaTrackConstraints videoConstraint =
                m_video.getMediaTrackConstraintsValue();
            result =
                videoConstraint.hasAdvanced() ||
                (videoConstraint.hasWidth() && videoConstraint.hasHeight());
        }
        return result;
    }
};

class MediaDevices : public EventTarget, public DocumentHoldable {
public:
    static const size_t kWidth = 640;
    static const size_t kHeight = 480;
    static const size_t kFps = 30;

    MediaDevices(ExecutionContext* executionContext, Document* document);
    virtual ~MediaDevices();

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaDevices)
    virtual ExecutionContext* executionContext() const override;

    Promise* getUserMedia(
        MediaStreamConstraints constraints = MediaStreamConstraints());
    Promise* enumerateDevices();
    // https://webaudio.github.io/web-audio-api/#validating-sink-identifier
    // Whether |deviceId| names an audio output enumerateDevices() lists.
    static bool isAudioOutputDevice(String* deviceId);

private:
    ExecutionContext* m_executionContext{ nullptr };
};
} // namespace Starfish

#endif
#endif
