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

#include "core/modules/mediastream/MediaDevices.h"

#include "EscargotPublic.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/Navigator.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/mediastream/MediaDeviceInfo.h"
#include "core/modules/mediastream/MediaStream.h"
#if defined(STARFISH_ENABLE_WEBRTC)
#include "core/modules/mediastream/WebRtcManager.h"
#endif

namespace Starfish {

MediaDevices* Navigator::mediaDevices()
{
    if (m_mediaDevices == nullptr) {
        m_mediaDevices = new MediaDevices(executionContext(), m_document);
    }
    return m_mediaDevices;
}

MediaDevices::MediaDevices(ExecutionContext* executionContext,
                           Document* document)
    : EventTarget()
    , DocumentHoldable(document)
    , m_executionContext(executionContext)
{
}

MediaDevices::~MediaDevices()
{
}

ScriptBindingInstance* MediaDevices::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

ExecutionContext* MediaDevices::executionContext() const
{
    return m_executionContext;
}

// https://w3c.github.io/mediacapture-main/#dom-mediadevices-getusermedia
Promise* MediaDevices::getUserMedia(MediaStreamConstraints constraints)
{
    Promise* promise = new Promise(scriptBindingInstance());

    // Collectable, so that the queued steps keep the constraints' "advanced"
    // list alive: memory from plain new is not scanned.
    struct Params : public gc {
        MediaDevices* self;
        MediaStreamConstraints constraints;
    };
    Params* p = new Params();
    p->self = this;
    p->constraints = constraints;

    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data1, void* data2) {
            Promise* promise = castTo<Promise*>(data1);
            Params* p = castTo<Params*>(data2);
            MediaDevices* md = p->self;
            MediaStreamConstraints constraints = p->constraints;

            // 1-3: TODO: Accept constraint sets
            if (!constraints.isEnable()) {
                STARFISH_LOG_ERROR("%s: TypeError", __func__);
                auto exception = new DOMException(md->executionContext(),
                                                  DOMException::SCRIPT_TYPE_ERR,
                                                  "TypeError");
                promise->reject(exception->scriptValue());
                return;
            }

            // 4
            if (!md->document()->isFullyActive()) {
                STARFISH_LOG_ERROR("%s: InvalidStateError", __func__);
                auto exception = new DOMException(
                    md->executionContext(), DOMException::INVALID_STATE_ERR,
                    "InvalidStateError");
                promise->reject(exception->scriptValue());
                return;
            }

#if !defined(STARFISH_ENABLE_WEBRTC)
        // No capture backend exists without WebRTC: "If the result is
        // an empty set, reject p with a new DOMException object whose
        // name attribute has the value NotFoundError". Test builds
        // stand in a silent microphone, as the fake devices other
        // engines run WPT with do.
#if defined(STARFISH_ENABLE_TEST)
            if (!constraints.isEnableVideo()) {
                MediaStream* fake = new MediaStream(md->executionContext());
                fake->addTrack(new MediaStreamTrack(
                    md->executionContext(), MediaStreamTrack::Kind::Audio));
                promise->fulfill(fake->scriptValue());
                return;
            }
#endif
            promise->reject((new DOMException(md->executionContext(),
                                              DOMException::NOT_FOUND_ERR,
                                              "No capture device"))
                                ->scriptValue());
#else
            // 5-6.3.1
            MediaStream* mediaStream = new MediaStream(md->executionContext());
            if (constraints.isEnableAudio()) {
                AudioStreamTrack* audioTrack =
                    new AudioStreamTrack(md->executionContext());
                mediaStream->addTrack(audioTrack);
            }

            if (constraints.isEnableVideo()) {
                WebCamStreamTrack* videoTrack = nullptr;
                if (constraints.m_video.isbooleanValue()) {
                    videoTrack = new WebCamStreamTrack(md->executionContext(),
                                                       kWidth, kHeight, kFps);
                } else {
                    size_t width = kWidth;
                    size_t height = kHeight;

                    MediaTrackConstraints videoConstraints =
                        constraints.m_video.getMediaTrackConstraintsValue();
                    unsignedlongOrConstrainULongRange width_c =
                        videoConstraints.width();
                    unsignedlongOrConstrainULongRange height_c =
                        videoConstraints.height();
                    if (width_c.isConstrainULongRangeValue() &&
                        height_c.isConstrainULongRangeValue()) {
                        width = width_c.getConstrainULongRangeValue().exact();
                        height = height_c.getConstrainULongRangeValue().exact();
                    }
                    videoTrack = new WebCamStreamTrack(md->executionContext(),
                                                       width, height, kFps);
                }
                if (!videoTrack->backend()) {
                    STARFISH_LOG_ERROR("%s: Failed to create a WebCamStream",
                                       __func__);
                    auto exception = new DOMException(
                        md->executionContext(), DOMException::DOM_EXCEPTION,
                        "Failed to create a WebCamStream");
                    promise->reject(exception->scriptValue());
                    return;
                }

                // 6.3.2-6.10: TODO: Support constraints and permissions
                // 7
                STARFISH_LOG_INFO("%s: video successful", __func__);
                mediaStream->addTrack(videoTrack);
            }

            promise->fulfill(mediaStream->scriptValue());
#endif
        },
        promise, p);

    return promise;
}

// The devices enumerateDevices() lists. Output goes to the host's default
// device only; test builds add a second output (rendered to the same
// device) and the silent microphone getUserMedia() hands out.
//
// Deliberate deviation: until microphone permission is granted the spec
// lists inputs without identifiers and no outputs at all. Starfish never
// prompts; a build that can capture grants it outright, the way WPT
// runners grant it to other engines, so the list is always exposed (WPT
// such as context-time-monotonic-on-setsinkid lists outputs without
// calling getUserMedia() first). Product builds list only the constant
// "default", which says nothing about the host.
static const struct {
    const char* kind;
    const char* deviceId;
} s_devices[] = {
    { "audiooutput", "default" },
#if defined(STARFISH_ENABLE_TEST)
    { "audiooutput", "starfish-test-output" },
    { "audioinput", "starfish-test-input" },
#endif
};

bool MediaDevices::isAudioOutputDevice(String* deviceId)
{
    for (const auto& device : s_devices) {
        if (!strcmp(device.kind, "audiooutput") &&
            deviceId->equals(device.deviceId, strlen(device.deviceId))) {
            return true;
        }
    }
    return false;
}

// https://w3c.github.io/mediacapture-main/#dom-mediadevices-enumeratedevices
Promise* MediaDevices::enumerateDevices()
{
    Promise* promise = new Promise(scriptBindingInstance());
    executionContext()->webBase()->messageLoop()->addIdler(
        executionContext()->globalScope(),
        [](size_t handle, void* data1, void* data2) {
            Promise* promise = castTo<Promise*>(data1);
            MediaDevices* self = castTo<MediaDevices*>(data2);
            auto result = Escargot::Evaluator::execute(
                self->scriptBindingInstance()->scriptContext(),
                [](Escargot::ExecutionStateRef* state,
                   MediaDevices* self) -> Escargot::ValueRef* {
                    auto* devices = Escargot::ValueVectorRef::create();
                    for (const auto& device : s_devices) {
                        devices->pushBack(
                            (new MediaDeviceInfo(self->executionContext(),
                                                 device.kind, device.deviceId))
                                ->scriptValue());
                    }
                    return Escargot::ArrayObjectRef::create(state, devices);
                },
                self);
            promise->fulfill(result.result);
        },
        promise, this);
    return promise;
}
} // namespace Starfish

#endif
