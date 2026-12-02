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

#include "core/modules/mediastream/RTCRtpSender.h"

#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/mediastream/MediaStreamTrack.h"
#include "core/modules/mediastream/RTCRtpTransceiver.h"
#include "core/modules/mediastream/RTCPeerConnection.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/page/Navigator.h"
#include "core/page/Window.h"
#include "core/page/WebBase.h"

namespace Starfish {

RTCRtpSender::RTCRtpSender(
    ExecutionContext* executionContext, RTCRtpTransceiver* transceiver,
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpSender> rtpSender)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_transceiver(transceiver)
    , m_backend(rtpSender)
{
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) { ((RTCRtpSender*)obj)->~RTCRtpSender(); },
        NULL, NULL, NULL);
}

RTCRtpSender::~RTCRtpSender()
{
    dispose();
}

void RTCRtpSender::dispose()
{
    m_backend = nullptr;
    m_track = nullptr;
    m_transceiver = nullptr;
}

ScriptBindingInstance* RTCRtpSender::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

MediaStreamTrack* RTCRtpSender::track()
{
    return m_track;
}

bool RTCRtpSender::setTrack(MediaStreamTrack* track)
{
    m_track = track;
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaTrack> newTrack;
    if (m_track) {
        if (m_track->isAudioStreamTrack()) {
            newTrack = m_track->asAudioStreamTrack()->backend();
        } else if (m_track->isVideoStreamTrack()) {
            newTrack = m_track->asVideoStreamTrack()->backend();
        }
    }
    bool r = backend()->set_track(newTrack);
    if (!r) {
        STARFISH_LOG_ERROR("%s: failed", __func__);
    }
    return r;
}

#if 0 // Disable functions in progress
RTCDtlsTransport* RTCRtpSender::transport()
{
    STARFISH_UNIMPLEMENTED();
    return nullptr;
}
#endif

// https://w3c.github.io/webrtc-pc/#dom-rtcrtpsender-setparameters
Promise* RTCRtpSender::setParameters(RTCRtpSendParameters parameters)
{
    Promise* promise = new Promise(scriptBindingInstance());

    // 4. If transceiver.[[Stopping]] is true, return a promise rejected with a
    // newly created InvalidStateError.
    if (m_transceiver->stopping()) {
        auto exception = new DOMException(
            m_executionContext, DOMException::INVALID_STATE_ERR,
            "Associated transceiver is stopping.");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 5. If sender.[[LastReturnedParameters]] is null, return a promise
    // rejected with a newly created InvalidStateError.
    if (!m_lastReturnedLibwebrtcRTCRtpParameters) {
        auto exception = new DOMException(m_executionContext,
                                          DOMException::INVALID_STATE_ERR,
                                          "Last returned parameters is null");
        promise->reject(exception->scriptValue());
        return promise;
    }

    if (!parameters.hasTransactionId()) {
        auto exception =
            new DOMException(m_executionContext, DOMException::SCRIPT_TYPE_ERR,
                             "The transactionId is not provided.");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 6.
    if (!RTCRtpSendParameters::validRTCRtpSendParameters(
            RTCRtpSendParameters::toRTCRtpSendParameters(
                m_lastReturnedLibwebrtcRTCRtpParameters),
            parameters)) {
        auto exception = new DOMException(
            m_executionContext, DOMException::INVALID_MODIFICATION_ERR,
            "RTCRtpSendParameters is not valid");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // https://w3c.github.io/webrtc-pc/#dfn-setparameters-validation-steps
    // A video encoding may only scale its resolution down.
    if (m_backend->media_type() == libwebrtc::RTCMediaType::VIDEO) {
        for (const auto& encoding : parameters.encodings()) {
            if (encoding.hasScaleResolutionDownBy() &&
                encoding.scaleResolutionDownBy() < 1) {
                auto exception = new DOMException(
                    m_executionContext, DOMException::SCRIPT_RANGE_ERR,
                    "scaleResolutionDownBy is less than 1.0");
                promise->reject(exception->scriptValue());
                return promise;
            }
        }
    }

    // Update properties
    const auto& newEncodings = parameters.encodings();
    auto& libwebrtcEncodings =
        m_lastReturnedLibwebrtcRTCRtpParameters->encodings();
    for (size_t i = 0; i < newEncodings.size(); i++) {
        libwebrtcEncodings[i]->set_active(newEncodings[i].active());

        if (newEncodings[i].hasMaxBitrate()) {
            libwebrtcEncodings[i]->set_max_bitrate_bps(
                newEncodings[i].maxBitrate());
        }

        if (newEncodings[i].hasMaxFramerate()) {
            libwebrtcEncodings[i]->set_max_framerate(
                newEncodings[i].maxFramerate());
        }

        if (newEncodings[i].hasScaleResolutionDownBy()) {
            libwebrtcEncodings[i]->set_scale_resolution_down_by(
                newEncodings[i].scaleResolutionDownBy());
        }
    }
    m_lastReturnedLibwebrtcRTCRtpParameters->set_encodings(libwebrtcEncodings);

    if (!m_backend->set_parameters(m_lastReturnedLibwebrtcRTCRtpParameters)) {
        auto exception = new DOMException(
            m_executionContext, String::createASCIIString("OperationError"),
            String::createASCIIString("OperationError"));
        promise->reject(exception->scriptValue());
        return promise;
    }

    m_lastReturnedLibwebrtcRTCRtpParameters = nullptr;

    m_executionContext->webBase()->messageLoop()->addIdler(
        m_executionContext->document()->window(),
        [](size_t handle, void* data) {
            Promise* promise = static_cast<Promise*>(data);
            promise->fulfill(scriptUndefined());
        },
        promise);

    return promise;
}

RTCRtpSendParameters RTCRtpSender::getParameters()
{
    if (!m_backend) {
        m_lastReturnedLibwebrtcRTCRtpParameters = nullptr;
        return RTCRtpSendParameters();
    }

    // https://w3c.github.io/webrtc-pc/#dom-rtcrtpsender-getparameters
    // [[LastReturnedParameters]] is only valid until a queued task clears it.
    // Calls in one task share the clearing task.
    m_lastReturnedLibwebrtcRTCRtpParameters = m_backend->parameters();
    if (!m_clearParametersQueued) {
        m_clearParametersQueued = true;
        m_executionContext->webBase()->messageLoop()->addIdler(
            m_executionContext->document()->window(),
            [](size_t, void* data) {
                RTCRtpSender* self = static_cast<RTCRtpSender*>(data);
                self->m_lastReturnedLibwebrtcRTCRtpParameters = nullptr;
                self->m_clearParametersQueued = false;
            },
            this);
    }
    return RTCRtpSendParameters::toRTCRtpSendParameters(
        m_lastReturnedLibwebrtcRTCRtpParameters);
}

// https://w3c.github.io/webrtc-pc/#dom-rtcrtpsender-replacetrack
Promise* RTCRtpSender::replaceTrack(Optional<MediaStreamTrack*> withTrack)
{
    Promise* promise = new Promise(scriptBindingInstance());

    // 1-5
    bool hasValidMediaType = false;
    if (withTrack) {
        if (withTrack->kind() == MediaStreamTrack::Kind::Audio &&
            (m_backend->media_type() == libwebrtc::RTCMediaType::AUDIO)) {
            hasValidMediaType = true;
        } else if (withTrack->kind() == MediaStreamTrack::Kind::Video &&
                   (m_backend->media_type() ==
                    libwebrtc::RTCMediaType::VIDEO)) {
            hasValidMediaType = true;
        }
    } else {
        hasValidMediaType = true;
    }

    if (!hasValidMediaType) {
        STARFISH_LOG_ERROR("%s: media types do not match", __func__);
        auto exception =
            new DOMException(m_executionContext, DOMException::SCRIPT_TYPE_ERR,
                             "media types do not match");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 6.1
    if (m_transceiver->stopping()) {
        STARFISH_LOG_ERROR("%s: transceiver is stopping", __func__);
        auto exception = new DOMException(m_executionContext,
                                          DOMException::INVALID_STATE_ERR,
                                          "transceiver is stopping");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 6.2-6.3
    bool sending = false;
    if ((m_transceiver->backend()->current_direction() ==
         libwebrtc::RTCRtpTransceiverDirection::kSendRecv) ||
        (m_transceiver->backend()->current_direction() ==
         libwebrtc::RTCRtpTransceiverDirection::kSendOnly)) {
        sending = true;
    }

    // 6.4
    struct Params : public gc {
        RTCRtpSender* self;
        Promise* promise;
        MediaStreamTrack* withTrack;
        bool sending;
    };

    Params* p = new Params();
    p->self = this;
    p->promise = promise;
    p->withTrack = withTrack.valueOrNull();
    p->sending = sending;

    m_executionContext->webBase()->messageLoop()->addIdler(
        m_executionContext->document()->window(),
        [](size_t handle, void* data) {
            Params* p = (Params*)data;
            if (p->self->m_transceiver->peerConnection()->isClosed()) {
                return;
            }

            // 6.4.2: libwebrtc refuses a track it cannot send.
            if (!p->self->setTrack(p->withTrack)) {
                STARFISH_LOG_ERROR("replaceTrack: failed");
                auto exception =
                    new DOMException(p->self->m_executionContext,
                                     DOMException::INVALID_MODIFICATION_ERR,
                                     "replaceTrack: failed");
                p->promise->reject(exception->scriptValue());
                return;
            }
            p->promise->fulfill(scriptUndefined());
        },
        p);

    return promise;
}

void RTCRtpSender::setStreams(GCVector<MediaStream*>& streams)
{
    std::vector<libwebrtc::string> streamIds;
    for (auto stream : streams) {
        streamIds.push_back(stream->id()->toUTF8NonGCString());
    }

    m_backend->set_stream_ids(streamIds);
}

libwebrtc::scoped_refptr<libwebrtc::RTCRtpSender> RTCRtpSender::backend()
{
    return m_backend;
}

} // namespace Starfish

#endif
