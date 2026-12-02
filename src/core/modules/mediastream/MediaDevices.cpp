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

// No camera mode is larger; the capturer takes sizes as int32_t.
static const size_t kMaxSize = 8192;

static size_t clampSize(size_t size)
{
    return std::min(std::max<size_t>(size, 1), kMaxSize);
}

// A width or height constraint: a bare value, or the exact or ideal value
// of a range. Returns 0 for an exact value no camera can meet.
// shortcut: the camera opens at its nearest mode, without the
// OverconstrainedError an unmet exact value in range calls for, and min, max
// and advanced are ignored (mediacapture-main "SelectSettings"); implement
// the fitness-distance selection when cameras report their modes.
static size_t constrainedSize(const unsignedlongOrConstrainULongRange& value,
                              size_t fallback)
{
    if (value.isunsignedlongValue()) {
        return clampSize(value.getunsignedlongValue());
    }
    if (value.isConstrainULongRangeValue()) {
        ConstrainULongRange range = value.getConstrainULongRangeValue();
        if (range.hasExact()) {
            return range.exact() && range.exact() <= kMaxSize ? range.exact()
                                                              : 0;
        }
        if (range.hasIdeal()) {
            return clampSize(range.ideal());
        }
    }
    return fallback;
}

// getUserMedia step 6.3.7: no device of the kind is NotFoundError, a device
// that cannot be started is NotReadableError.
static DOMException* captureError(ExecutionContext* executionContext,
                                  int deviceCount)
{
    if (!deviceCount) {
        return new DOMException(executionContext, DOMException::NOT_FOUND_ERR,
                                "Requested device not found");
    }
    return new DOMException(executionContext,
                            String::createASCIIString("Could not start device"),
                            String::createASCIIString("NotReadableError"));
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

            // getUserMedia() is [SecureContext], which the binding generator
            // does not enforce, and camera and microphone default to the
            // 'self' allowlist of Permissions Policy.
            if (!md->document()->isSecureContext() ||
                !md->document()->allowedToUseSelfFeature(false)) {
                STARFISH_LOG_ERROR("%s: NotAllowedError", __func__);
                auto exception = new DOMException(
                    md->executionContext(),
                    String::createASCIIString(
                        "Capture needs a secure, same-origin context"),
                    String::createASCIIString("NotAllowedError"));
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
            ExecutionContext* context = md->executionContext();
            WebRtcManager* manager =
                md->document()->window()->navigator()->webRtcManager();
            size_t width = kWidth;
            size_t height = kHeight;
            if (constraints.isEnableVideo() &&
                constraints.m_video.isMediaTrackConstraintsValue()) {
                MediaTrackConstraints videoConstraints =
                    constraints.m_video.getMediaTrackConstraintsValue();
                if (videoConstraints.hasWidth()) {
                    width = constrainedSize(videoConstraints.width(), kWidth);
                }
                if (videoConstraints.hasHeight()) {
                    height =
                        constrainedSize(videoConstraints.height(), kHeight);
                }
            }
            // shortcut: a DOMException named OverconstrainedError, without
            // the constraint attribute of the OverconstrainedError interface.
            if (!width || !height) {
                promise->reject(
                    (new DOMException(
                         context,
                         String::createASCIIString(
                             "No camera mode meets the exact size"),
                         String::createASCIIString("OverconstrainedError")))
                        ->scriptValue());
                return;
            }

            MediaStream* mediaStream = new MediaStream(context);
            if (constraints.isEnableAudio()) {
                // libwebrtc makes a silent track when there is no microphone.
                int devices = manager->audioDevice()->RecordingDevices();
                AudioStreamTrack* audioTrack =
                    devices ? new AudioStreamTrack(context) : nullptr;
                if (!audioTrack || !audioTrack->backend()) {
                    STARFISH_LOG_ERROR("%s: no audio track", __func__);
                    promise->reject(
                        captureError(context, devices)->scriptValue());
                    return;
                }
                mediaStream->addTrack(audioTrack);
            }

            if (constraints.isEnableVideo()) {
                WebCamStreamTrack* videoTrack =
                    new WebCamStreamTrack(context, width, height, kFps);
                if (!videoTrack->backend()) {
                    STARFISH_LOG_ERROR("%s: Failed to create a WebCamStream",
                                       __func__);
                    // Release the microphone opened above.
                    for (auto* track : mediaStream->getTracks()) {
                        track->stop();
                    }
                    promise->reject(
                        captureError(context,
                                     manager->videoDevice()->NumberOfDevices())
                            ->scriptValue());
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
