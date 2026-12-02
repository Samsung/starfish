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

#include "core/modules/mediastream/RTCPeerConnection.h"

#include "EscargotPublic.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/Document.h"
#include "core/page/Window.h"
#include "core/page/Navigator.h"
#include "core/modules/mediastream/WebRtcManager.h"
#include "core/modules/mediastream/RTCCertificate.h"
#include "core/modules/mediastream/RTCConfiguration.h"
#include "core/modules/mediastream/RTCSessionDescription.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/mediastream/RTCRtpSender.h"
#include "core/modules/mediastream/RTCRtpReceiver.h"
#include "core/modules/mediastream/RTCRtpTransceiver.h"
#include "core/modules/mediastream/RTCTrackEvent.h"
#include "core/modules/mediastream/RTCPeerConnectionIceEvent.h"
#include "core/modules/mediastream/RTCDataChannelEvent.h"
#include "core/modules/mediastream/RTCError.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/threading/Thread.h"
#include "core/modules/threading/Locker.h"
#include "core/modules/threading/Mutex.h"
#include "core/page/WebBase.h"
#include "core/page/GlobalScope.h"
#include "core/modules/mediastream/RTCStatsReport.h"
#include "core/modules/mediastream/RTCStats.h"

#include "rtc_rtp_sender.h"

namespace Starfish {

ExecutionContext* ObserverBase::executionContext()
{
    return m_peerConnection->executionContext();
}

void ObserverBase::addPromise(Promise* promise)
{
    m_promises.push_back(promise);
    m_peerConnection->m_nativeCallbacks++;
}

void ObserverBase::removePromise(Promise* promise)
{
    auto iter = m_promises.begin();
    while (iter != m_promises.end()) {
        if (*iter == promise) {
            m_promises.erase(iter);
            m_peerConnection->m_nativeCallbacks--;
            m_peerConnection->releaseIfIdle();
            break;
        }
        iter++;
    }
}

void ObserverBase::postCallback(Promise* promise,
                                std::function<void()> callback)
{
    // the callback is the observer's callback implementaions.
    // These callbacks might be called asynchronously by libwebrtc on child
    // threads. So, if this callback is called from a child thread, we should
    // post it to the main thread to allocate gc memory safety.
    if (isMainThread()) {
        callback(); // Execute callback
        removePromise(promise);
    } else {
        struct Params {
            // Declared before |callback| so it is released after it: native
            // objects the callback holds are torn down on the factory's
            // threads, and a task dropped at teardown is freed after the
            // window released its factory. Read here on a libwebrtc thread;
            // the connection resets it only after closing its backend.
            libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory>
                factory;
            ObserverBase* self;
            Promise* promise;
            std::function<void()> callback;
        };
        Params* p = new Params();
        p->factory = m_peerConnection->factory();
        p->self = this;
        p->promise = promise;
        p->callback = std::move(callback);
        m_peerConnection->m_nativeCallbacks++;
        executionContext()
            ->webBase()
            ->messageLoop()
            ->addIdlerWithNoGCRootingInOtherThread(
                executionContext()->globalScope(),
                [](size_t, void* data) {
                    Params* p = static_cast<Params*>(data);
                    p->callback(); // Execute callback safety.
                    p->self->removePromise(p->promise);
                    RTCPeerConnection* peerConnection =
                        p->self->m_peerConnection;
                    delete p;
                    peerConnection->m_nativeCallbacks--;
                    peerConnection->releaseIfIdle();
                },
                // Dropped at teardown, when the connection is disposed
                // anyway: only free the callback and what it captured.
                [](void* data) { delete static_cast<Params*>(data); }, p);
    }

    return;
}

PeerConnectionObserver::PeerConnectionObserver(
    RTCPeerConnection* peerConnection)
    : ObserverBase(peerConnection)
{
}

void PeerConnectionObserver::OnSignalingState(
    libwebrtc::RTCSignalingState state)
{
    postCallback([this, state] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        switch (state) {
        case libwebrtc::RTCSignalingState::RTCSignalingStateStable:
            m_peerConnection->m_signalingState =
                String::createASCIIString("stable");
            break;
        case libwebrtc::RTCSignalingState::RTCSignalingStateHaveLocalOffer:
            m_peerConnection->m_signalingState =
                String::createASCIIString("have-local-offer");
            break;
        case libwebrtc::RTCSignalingState::RTCSignalingStateHaveRemoteOffer:
            m_peerConnection->m_signalingState =
                String::createASCIIString("have-remote-offer");
            break;
        case libwebrtc::RTCSignalingState::RTCSignalingStateHaveLocalPrAnswer:
            m_peerConnection->m_signalingState =
                String::createASCIIString("have-local-pranswer");
            break;
        case libwebrtc::RTCSignalingState::RTCSignalingStateHaveRemotePrAnswer:
            m_peerConnection->m_signalingState =
                String::createASCIIString("have-remote-pranswer");
            break;
        case libwebrtc::RTCSignalingState::RTCSignalingStateClosed:
            m_peerConnection->m_signalingState =
                String::createASCIIString("closed");
            break;
        default:
            m_peerConnection->m_signalingState = String::emptyString;
            break;
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_signalingstatechange.localName();
        Event* e = new Event(executionContext(), eventType);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnPeerConnectionState(
    libwebrtc::RTCPeerConnectionState state)
{
    postCallback([this, state] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        switch (state) {
        // SCTP runs over DTLS, so the association is gone with it.
        case libwebrtc::RTCPeerConnectionState::RTCPeerConnectionStateClosed:
            m_peerConnection->m_connectionState =
                String::createASCIIString("closed");
            m_peerConnection->m_sctpEstablished = false;
            break;
        case libwebrtc::RTCPeerConnectionState::RTCPeerConnectionStateFailed:
            m_peerConnection->m_connectionState =
                String::createASCIIString("failed");
            m_peerConnection->m_sctpEstablished = false;
            break;
        case libwebrtc::RTCPeerConnectionState::
            RTCPeerConnectionStateDisconnected:
            m_peerConnection->m_connectionState =
                String::createASCIIString("disconnected");
            break;
        case libwebrtc::RTCPeerConnectionState::RTCPeerConnectionStateNew:
            m_peerConnection->m_connectionState =
                String::createASCIIString("new");
            break;
        case libwebrtc::RTCPeerConnectionState::
            RTCPeerConnectionStateConnecting:
            m_peerConnection->m_connectionState =
                String::createASCIIString("connecting");
            break;
        case libwebrtc::RTCPeerConnectionState::RTCPeerConnectionStateConnected:
            m_peerConnection->m_connectionState =
                String::createASCIIString("connected");
            break;
        default:
            m_peerConnection->m_connectionState = String::emptyString;
            break;
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_connectionstatechange.localName();
        Event* e = new Event(executionContext(), eventType);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnTrack(
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver> transceiver)
{
    postCallback([this, transceiver] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        RTCRtpTransceiver* rtpTransceiver =
            m_peerConnection->getOrCreateRTCRtpTransceiver(transceiver);
        if (!rtpTransceiver) {
            STARFISH_LOG_DEBUG("Transceiver is null");
            return;
        }
        RTCRtpReceiver* rtpReceiver = rtpTransceiver->receiver();
        if (!rtpReceiver) {
            STARFISH_LOG_DEBUG("Receiver is null");
            return;
        }
        MediaStreamTrack* track = rtpReceiver->track();
        if (!track) {
            STARFISH_LOG_DEBUG("MediaTrack is null");
            return;
        }
        // The associated remote streams are set before the track event.
        rtpReceiver->syncStreams();
        GCVector<MediaStream*> rtpStreams;
        for (auto stream : rtpReceiver->streams()) {
            stream->addTrack(track);
            rtpStreams.push_back(stream);
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_track.localName();
        RTCTrackEventInit init(rtpReceiver, track, rtpStreams, rtpTransceiver);
        RTCTrackEvent* e =
            new RTCTrackEvent(executionContext(), eventType, init);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnAddTrack(
    libwebrtc::vector<libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream>>
        streams,
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpReceiver> receiver)
{
    STARFISH_UNSUPPORTED("OnAddTrack event");
}

void PeerConnectionObserver::OnRemoveTrack(
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpReceiver> receiver)
{
    STARFISH_UNSUPPORTED("OnRemoveTrack event");
}

// https://w3c.github.io/webrtc-pc/#event-datachannel
void PeerConnectionObserver::OnDataChannel(
    libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> channel)
{
    // https://w3c.github.io/webrtc-pc/#receiving-messages-on-a-data-channel
    // Observe the channel right away, on this thread: the wrapper drops
    // messages that arrive while it has no observer.
    RTCDataChannelObserver* observer = new RTCDataChannelObserver(this);
    channel->RegisterObserver(observer);
    // Owns the observer until an RTCDataChannel takes it, so a notification
    // that is dropped at teardown, or finds the connection closed, still
    // unregisters and frees it.
    struct Unbound {
        libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> channel;
        RTCDataChannelObserver* observer;
        ~Unbound()
        {
            if (observer) {
                channel->UnregisterObserver();
                observer->detach();
            }
        }
    };
    std::shared_ptr<Unbound> unbound(new Unbound{ channel, observer });
    postCallback([this, unbound = std::move(unbound)] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        // shortcut: the wrapper exposes no protocol, ordering or
        // reliability of a remote channel, so they read as the defaults.
        // Upgrade when it gains getters for them.
        RTCDataChannelInit channelInit;
        // Open before the event, so its handler can send.
        RTCDataChannel* rtcChannel = new RTCDataChannel(
            executionContext(), m_peerConnection, channelInit, unbound->channel,
            std::exchange(unbound->observer, nullptr),
            RTCDataChannel::ReadyState::Open);
        m_peerConnection->m_dataChannels.push_back(rtcChannel);

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_datachannel.localName();
        RTCDataChannelEventInit eventInit;
        eventInit.setChannel(rtcChannel);
        RTCDataChannelEvent* e =
            new RTCDataChannelEvent(executionContext(), eventType, eventInit);
        m_peerConnection->dispatchEventByUA(e);
        rtcChannel->announceOpen();
    });
}

// https://w3c.github.io/webrtc-pc/#dfn-update-the-negotiation-needed-flag
void PeerConnectionObserver::OnRenegotiationNeeded()
{
    postCallback([this] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_negotiationneeded.localName();
        Event* e = new Event(executionContext(), eventType);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnIceConnectionState(
    libwebrtc::RTCIceConnectionState state)
{
    postCallback([this, state] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        switch (state) {
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateClosed:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("closed");
            break;
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateFailed:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("failed");
            break;
        case libwebrtc::RTCIceConnectionState::
            RTCIceConnectionStateDisconnected:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("disconnected");
            break;
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateNew:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("new");
            break;
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateChecking:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("checking");
            break;
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateCompleted:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("completed");
            break;
        case libwebrtc::RTCIceConnectionState::RTCIceConnectionStateConnected:
            m_peerConnection->m_iceConnectionState =
                String::createASCIIString("connected");
            break;
        default:
            m_peerConnection->m_iceConnectionState = String::emptyString;
            break;
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_iceconnectionstatechange.localName();
        Event* e = new Event(executionContext(), eventType);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnIceGatheringState(
    libwebrtc::RTCIceGatheringState state)
{
    postCallback([this, state] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        switch (state) {
        case libwebrtc::RTCIceGatheringState::RTCIceGatheringStateNew:
            m_peerConnection->m_iceGatheringState =
                String::createASCIIString("new");
            break;
        case libwebrtc::RTCIceGatheringState::RTCIceGatheringStateGathering:
            m_peerConnection->m_iceGatheringState =
                String::createASCIIString("gathering");
            break;
        case libwebrtc::RTCIceGatheringState::RTCIceGatheringStateComplete:
            m_peerConnection->m_iceGatheringState =
                String::createASCIIString("complete");
            break;
        default:
            m_peerConnection->m_iceGatheringState = String::emptyString;
            break;
        }

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_icegatheringstatechange.localName();
        Event* e = new Event(executionContext(), eventType);
        m_peerConnection->dispatchEventByUA(e);

        // https://w3c.github.io/webrtc-pc/#update-ice-gathering-state
        // step 6: completion is also announced by a null candidate, unless
        // an icegatheringstatechange handler has closed the connection.
        if (state ==
                libwebrtc::RTCIceGatheringState::RTCIceGatheringStateComplete &&
            !m_peerConnection->isClosed()) {
            m_peerConnection->dispatchEventByUA(
                new RTCPeerConnectionIceEvent(executionContext(),
                                              executionContext()
                                                  ->starfish()
                                                  ->staticStrings()
                                                  ->m_icecandidate.localName(),
                                              RTCPeerConnectionIceEventInit()));
        }
    });
}

void PeerConnectionObserver::OnIceCandidate(
    libwebrtc::scoped_refptr<libwebrtc::RTCIceCandidate> candidate)
{
    postCallback([this, candidate] {
        if (m_peerConnection->isClosed() || m_peerConnection->isDisposed()) {
            return;
        }

        std::string sdpMid = candidate->sdp_mid().std_string();
        int sdpMlineIndex = candidate->sdp_mline_index();
        libwebrtc::string sdp;
        candidate->ToString(sdp);

        RTCIceCandidateInit cinit(sdp.c_string(), sdpMid, sdpMlineIndex);
        RTCIceCandidate* cand = new RTCIceCandidate(executionContext(), cinit);

        RTCPeerConnectionIceEventInit init;
        init.m_candidate = cand;

        String* eventType = executionContext()
                                ->starfish()
                                ->staticStrings()
                                ->m_icecandidate.localName();
        RTCPeerConnectionIceEvent* e =
            new RTCPeerConnectionIceEvent(executionContext(), eventType, init);
        m_peerConnection->dispatchEventByUA(e);
    });
}

void PeerConnectionObserver::OnAddStream(
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> stream)
{
    STARFISH_UNSUPPORTED("OnAddStream event");
};

void PeerConnectionObserver::OnRemoveStream(
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> stream)
{
    STARFISH_UNSUPPORTED("OnRemoveStream event");
};

CreateOfferAnswerObserver::CreateOfferAnswerObserver(
    RTCPeerConnection* peerConnection)
    : ObserverBase(peerConnection)
{
}

void CreateOfferAnswerObserver::OnSuccess(Promise* promise,
                                          const libwebrtc::string sdp,
                                          const libwebrtc::string type)
{
    postCallback(promise, [this, promise, sdp, type] {
        // https://w3c.github.io/webrtc-pc/#chain-an-asynchronous-operation
        // A closed connection neither resolves nor rejects the operation.
        if (m_peerConnection->isClosed()) {
            return;
        }

        std::string sdpStdString = sdp.std_string();
        String* sdpString = String::createASCIIString(sdpStdString.c_str(),
                                                      sdpStdString.size());

        ObjectRef* sd = m_peerConnection->createSessionDescriptionInitObject(
            m_peerConnection->toRtcSdpType(type.std_string()), sdpString);
        if (isCreateOffer()) {
            m_peerConnection->m_lastCreatedOffer = sdpString;
        } else if (isCreateAnswer()) {
            m_peerConnection->m_lastCreatedAnswer = sdpString;
        }

        promise->fulfill(createScriptValue(sd));
    });
}

void CreateOfferAnswerObserver::OnFailure(Promise* promise,
                                          const std::string& error)
{
    postCallback(promise, [this, promise, error] {
        if (m_peerConnection->isClosed()) {
            return;
        }

        DOMException* exception = m_peerConnection->toDomException(error);
        STARFISH_ASSERT(exception);

        promise->reject(exception->scriptValue());
    });
}

SetLocalRemoteDescriptionObserver::SetLocalRemoteDescriptionObserver(
    RTCPeerConnection* peerConnection)
    : ObserverBase(peerConnection)
{
}

void SetLocalRemoteDescriptionObserver::OnSuccess(Promise* promise)
{
    postCallback(promise, [this, promise] {
        if (m_peerConnection->isClosed()) {
            return;
        }

        for (auto transceiver : m_peerConnection->getTransceivers()) {
            auto currentDirection = transceiver->currentDirection();
            if (currentDirection.hasValue()) {
                auto currentDirectionStr = currentDirection.value();
                // https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-addtrack
                if (currentDirectionStr->equals("sendrecv") ||
                    currentDirectionStr->equals("sendonly")) {
                    // The sender has never been used to send. More precisely,
                    // the [[CurrentDirection]] slot of the RTCRtpTransceiver
                    // associated with the sender has never had a value of
                    // "sendrecv" or "sendonly".
                    transceiver->MarkSentBefore();
                }
            }

            if (isLocalDescription()) {
                transceiver->MarkRepresentedInLocalDescription();
            } else {
                transceiver->MarkRepresentedInRemoteDescription();
            }
        }
        promise->fulfill(scriptUndefined());
    });
}

void SetLocalRemoteDescriptionObserver::OnFailure(Promise* promise,
                                                  const std::string& error)
{
    postCallback(promise, [this, promise, error] {
        if (m_peerConnection->isClosed()) {
            return;
        }

        DOMException* exception = m_peerConnection->toDomException(error);
        promise->reject(exception->scriptValue());
    });
}

GetStatsObserver::GetStatsObserver(RTCPeerConnection* peerConnection)
    : ObserverBase(peerConnection)
{
}

void GetStatsObserver::OnSuccess(
    Promise* promise,
    const libwebrtc::vector<libwebrtc::scoped_refptr<libwebrtc::MediaRTCStats>>
        reports)
{
    postCallback(promise, [this, promise, reports] {
        RTCStatsReport* rtcStatsReport =
            new RTCStatsReport(m_peerConnection->executionContext());

        for (auto mediaRTCStats : reports.std_vector()) {
            auto id = mediaRTCStats->id().std_string();
            ScriptValue rtcStats = RTCStats::createScriptValueFromMediaRTCStats(
                m_peerConnection->scriptBindingInstance()->scriptContext(),
                mediaRTCStats);
            rtcStatsReport->set(
                String::createASCIIString(id.c_str(), id.length()), rtcStats);
        }

        promise->fulfill(rtcStatsReport->scriptValue());
    });
}

void GetStatsObserver::OnFailure(Promise* promise, const std::string& error)
{
    postCallback(promise, [this, promise, error] {
        auto exception =
            new DOMException(m_peerConnection->executionContext(),
                             DOMException::INVALID_ACCESS_ERR, error.c_str());
        promise->reject(exception->scriptValue());
    });
}

void ChainedPromiseManager::AddChain(ChainedOperation chainedOperation)
{
    STARFISH_ASSERT(isMainThread());
    // Set onSettled to execute next chained operation.
    chainedOperation.first->setOnSettled(
        [](void* data) {
            ChainedPromiseManager* self =
                reinterpret_cast<ChainedPromiseManager*>(data);
            // https://w3c.github.io/webrtc-pc/#chain-an-asynchronous-operation
            // Once the connection is closed the chain stops: the remaining
            // operations never run and their promises stay pending.
            if (self->m_peerConnection->isClosed()) {
                self->m_chainedOperations.clear();
                return;
            }

            // Remove last executed operaton.
            STARFISH_ASSERT(self->m_lastExecutedPromise ==
                            self->m_chainedOperations.front().first);
            STARFISH_ASSERT(self->m_lastExecutedPromise->isSettled());
            self->m_chainedOperations.erase(self->m_chainedOperations.begin());

            self->m_lastExecutedPromise = nullptr;
            if (!self->m_chainedOperations.size()) {
                // End of chaining operations call.
                return;
            }

            // Execute next chained operatoin.
            // A copy: an operation that settles its promise synchronously
            // re-enters here and erases the front element while it runs.
            ChainedOperation nextChain = self->m_chainedOperations.front();
            STARFISH_ASSERT(!nextChain.first->isSettled());
            // the operation will call async method of libwebrtc.
            // this asnyc method ends, it will call call a callback method of
            // observers. and the promise will settled in that callback.
            self->m_lastExecutedPromise = nextChain.first;
            nextChain.second();
        },
        this);

    // Add operation to chain.
    m_chainedOperations.push_back(chainedOperation);

    // Execute a seed operation of chain.
    if (m_chainedOperations.size() == 1) {
        // Make it parallel.
        ExecutionContext* executionContext =
            m_peerConnection->executionContext();
        executionContext->webBase()->messageLoop()->addIdler(
            executionContext->globalScope(),
            [](size_t handle, void* data) {
                ChainedPromiseManager* self =
                    static_cast<ChainedPromiseManager*>(data);
                // Closed before the operation started; it never runs.
                if (self->m_peerConnection->isClosed()) {
                    return;
                }
                auto seedChain = self->m_chainedOperations.front();
                self->m_lastExecutedPromise = seedChain.first;
                seedChain.second();
            },
            this);
    }
}

// https://w3c.github.io/webrtc-pc/#constructor
RTCPeerConnection::RTCPeerConnection(ExecutionContext* executionContext,
                                     RTCConfiguration configuration)
    : EventTarget()
    , m_executionContext(executionContext)
{
    if (!configuration.certificates().empty()) {
        // TODO
        STARFISH_UNSUPPORTED("Handling empty certificate");
    } else {
    }

    setConfiguration(configuration, false);

    m_webRtcManager = this->executionContext()
                          ->document()
                          ->window()
                          ->navigator()
                          ->webRtcManager();

    if (!initializePeerConnection(configuration)) {
        m_peerConnectionObserver = nullptr;
        m_backend = nullptr;
        STARFISH_LOG_ERROR("PeerConnection: failed");
        throw new DOMException(executionContext, DOMException::DOM_EXCEPTION,
                               "Invalid Configuration");
    }

    m_webRtcManager->addPeerConnection(this);
    // A closed, idle connection has left the manager but still holds the
    // factory, so release it with the window as well.
    executionContext->document()->window()->registerDisposer(
        this, [](void* holder) {
            RTCPeerConnection* peerConnection =
                static_cast<RTCPeerConnection*>(holder);
            if (!peerConnection->isDisposed()) {
                peerConnection->dispose();
            }
        });

    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            ((RTCPeerConnection*)obj)->~RTCPeerConnection();
        },
        NULL, NULL, NULL);
}

bool RTCPeerConnection::initializePeerConnection()
{
    return initializePeerConnection(m_configuration);
}

bool RTCPeerConnection::initializePeerConnection(
    RTCConfiguration& configuration)
{
    m_peerConnectionObserver = new PeerConnectionObserver(this);
    STARFISH_ASSERT(m_webRtcManager->peerConnectionFactory());

    libwebrtc::RTCConfiguration config = configuration.genBackend();
    config.sdp_semantics = libwebrtc::SdpSemantics::kUnifiedPlan;

    libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints> constraints =
        libwebrtc::RTCMediaConstraints::Create();

    m_factory = m_webRtcManager->peerConnectionFactory();
    m_backend = m_factory->Create(config, constraints);
    m_backend->RegisterRTCPeerConnectionObserver(m_peerConnectionObserver);

    m_createOfferObserver = new CreateOfferObserver(this);
    m_createAnswerObserver = new CreateAnswerObserver(this);
    m_setLocalDescriptionObserver = new SetLocalDescriptionObserver(this);
    m_setRemoteDescriptionObserver = new SetRemoteDescriptionObserver(this);
    m_getStatsObserver = new GetStatsObserver(this);

    m_connectionState = String::createASCIIString("new");
    m_signalingState = String::createASCIIString("stable");
    m_iceGatheringState = String::createASCIIString("new");
    m_iceConnectionState = String::createASCIIString("new");

    m_chainedPromiseManager = new ChainedPromiseManager(this);

    return m_backend != nullptr;
}

RTCPeerConnection::~RTCPeerConnection()
{
    if (!isDisposed()) {
        dispose();
    }
}

void RTCPeerConnection::dispose()
{
    if (isDisposed()) {
        STARFISH_LOG_WARN("RTCPeerConnection[%p] is already disposed.", this);
        return;
    }

    m_webRtcManager->deletePeerConnection(this);

    m_backend->DeRegisterRTCPeerConnectionObserver();
    // Close() blocks on the signaling thread, so in-flight callbacks are
    // posted before the window clears its idlers, and the data channel
    // wrappers libwebrtc still notifies while closing are alive.
    if (!m_closed) {
        for (auto dataChannel : m_dataChannels) {
            dataChannel->closeWithConnection();
        }
        m_backend->Close();
    }

    for (auto dataChannel : m_dataChannels) {
        dataChannel->dispose();
    }
    m_dataChannels.clear();

    for (auto transceiver : m_transceivers) {
        transceiver->dispose();
    }
    m_transceivers.clear();
    // The page may still hold the remote streams; they release their native
    // side themselves.
    m_remoteStreams.clear();

    m_backend = nullptr;
    m_peerConnectionObserver = nullptr;
    m_factory = nullptr;
}

ScriptBindingInstance* RTCPeerConnection::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

ExecutionContext* RTCPeerConnection::executionContext() const
{
    return m_executionContext;
}

// webrtc-pc RTCOfferAnswerOptions as libwebrtc offer/answer constraints.
static libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints>
offerAnswerConstraints(const RTCOfferAnswerOptions& options)
{
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints> constraints =
        libwebrtc::RTCMediaConstraints::Create();
    if (!options.m_voiceActivityDetection) {
        constraints->AddMandatoryConstraint(
            libwebrtc::RTCMediaConstraints::kVoiceActivityDetection,
            libwebrtc::RTCMediaConstraints::kValueFalse);
    }
    return constraints;
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-createoffer
Promise* RTCPeerConnection::createOffer(RTCOfferOptions options)
{
    // 1-2
    if (isClosed()) {
        Promise* promise = new Promise(scriptBindingInstance());
        auto exception = new DOMException(executionContext(),
                                          DOMException::INVALID_STATE_ERR,
                                          "InvalidStateError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    if (backend() == nullptr) {
        Promise* promise = new Promise(scriptBindingInstance());
        STARFISH_LOG_WARN("backend() == nullptr");
        auto exception = new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Internal Error: backend() == nullptr");
        promise->reject(exception->scriptValue());
        return promise;
    }

    Promise* promise = new Promise(scriptBindingInstance());

    m_chainedPromiseManager->AddChain(
        { promise, [this, promise, options]() {
             String* state = signalingState();
             if (!state->equals("stable") &&
                 !state->equals("have-local-offer")) {
                 auto exception = new DOMException(
                     executionContext(), DOMException::INVALID_STATE_ERR,
                     "SignalingState is neither \"stable\" nor "
                     "\"have-local-offer\".");
                 promise->reject(exception->scriptValue());
                 return;
             }

             // Rooted until the libwebrtc callback settles it.
             m_createOfferObserver->addPromise(promise);
             libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints>
                 constraints = offerAnswerConstraints(options);
             if (options.m_iceRestart) {
                 constraints->AddMandatoryConstraint(
                     libwebrtc::RTCMediaConstraints::kIceRestart,
                     libwebrtc::RTCMediaConstraints::kValueTrue);
             }
             // An absent member stays absent: false would make libwebrtc
             // stop receiving on the existing transceivers.
             if (options.hasOfferToReceiveAudio()) {
                 constraints->AddMandatoryConstraint(
                     libwebrtc::RTCMediaConstraints::kOfferToReceiveAudio,
                     options.m_offerToReceiveAudio
                         ? libwebrtc::RTCMediaConstraints::kValueTrue
                         : libwebrtc::RTCMediaConstraints::kValueFalse);
             }
             if (options.hasOfferToReceiveVideo()) {
                 constraints->AddMandatoryConstraint(
                     libwebrtc::RTCMediaConstraints::kOfferToReceiveVideo,
                     options.m_offerToReceiveVideo
                         ? libwebrtc::RTCMediaConstraints::kValueTrue
                         : libwebrtc::RTCMediaConstraints::kValueFalse);
             }
             m_backend->CreateOffer(
                 [this, promise](const libwebrtc::string sdp,
                                 const libwebrtc::string type) {
                     m_createOfferObserver->OnSuccess(promise, sdp, type);
                 },
                 [this, promise](const char* error) {
                     m_createOfferObserver->OnFailure(promise, error);
                 },
                 constraints);
         } });

    return promise;
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-createanswer
Promise* RTCPeerConnection::createAnswer(RTCAnswerOptions options)
{
    if (isClosed()) {
        Promise* promise = new Promise(scriptBindingInstance());
        auto exception = new DOMException(executionContext(),
                                          DOMException::INVALID_STATE_ERR,
                                          "InvalidStateError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    if (backend() == nullptr) {
        Promise* promise = new Promise(scriptBindingInstance());
        STARFISH_LOG_WARN("backend() == nullptr");
        auto exception = new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Internal Error: backend() == nullptr");
        promise->reject(exception->scriptValue());
        return promise;
    }

    Promise* promise = new Promise(scriptBindingInstance());

    m_chainedPromiseManager->AddChain(
        { promise, [this, promise, options] {
             String* state = signalingState();
             if (!state->equals("have-remote-offer") &&
                 !state->equals("have-local-pranswer")) {
                 auto exception = new DOMException(
                     executionContext(), DOMException::INVALID_STATE_ERR,
                     "SignalingState is neither \"have-remote-offer\" nor "
                     "\"have-local-pranswer\".");
                 promise->reject(exception->scriptValue());
                 return;
             }

             // Rooted until the libwebrtc callback settles it.
             m_createAnswerObserver->addPromise(promise);
             libwebrtc::scoped_refptr<libwebrtc::RTCMediaConstraints>
                 constraints = offerAnswerConstraints(options);
             m_backend->CreateAnswer(
                 [this, promise](const libwebrtc::string sdp,
                                 const libwebrtc::string type) {
                     m_createAnswerObserver->OnSuccess(promise, sdp, type);
                 },
                 [this, promise](const std::string& error) {
                     m_createAnswerObserver->OnFailure(promise, error.c_str());
                 },
                 constraints);
         } });

    return promise;
}

RTCRtpTransceiver* RTCPeerConnection::getOrCreateRTCRtpTransceiver(
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver> backendTransceiver)
{
    // Try to search a transceiver from current set.
    for (auto transceiver : m_transceivers) {
        if (backendTransceiver->sender()->id().std_string() ==
                transceiver->backend()->sender()->id().std_string() &&
            backendTransceiver->receiver()->id().std_string() ==
                transceiver->backend()->receiver()->id().std_string()) {
            return transceiver;
        }
    }

    // Try to create a new transceiver from corresponding backend.
    std::vector<libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver>>
        backendTransceivers = m_backend->transceivers().std_vector();
    for (const auto& transceiver : backendTransceivers) {
        if (backendTransceiver->sender()->id().std_string() ==
                transceiver->sender()->id().std_string() &&
            backendTransceiver->receiver()->id().std_string() ==
                transceiver->receiver()->id().std_string()) {
            RTCRtpTransceiver* newTransceiver =
                new RTCRtpTransceiver(executionContext(), this, transceiver);
            // Add a new transceiver to current set.
            m_transceivers.push_back(newTransceiver);
            return newTransceiver;
        }
    }

    return nullptr;
}

RTCRtpSender* RTCPeerConnection::getOrCreateRTCRtpSender(
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpSender> backendSender)
{
    // Try to search a sencder from current set.
    for (auto transceiver : m_transceivers) {
        if (transceiver->sender()->backend()->id().std_string() ==
            backendSender->id().std_string()) {
            return transceiver->sender();
        }
    }

    // Try to create a new sencder from corresponding backend.
    std::vector<libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver>>
        backendTransceivers = m_backend->transceivers().std_vector();
    for (auto transceiver : backendTransceivers) {
        if (backendSender->id().std_string() ==
            transceiver->sender()->id().std_string()) {
            RTCRtpTransceiver* newTransceiver =
                new RTCRtpTransceiver(executionContext(), this, transceiver);
            // Add a new transceiver to current set.
            m_transceivers.push_back(newTransceiver);
            return newTransceiver->sender();
        }
    }

    return nullptr;
}

ScriptObject RTCPeerConnection::createSessionDescriptionInitObject(
    RTCSdpType type, String* sdp)
{
    ContextRef* ctx = scriptBindingInstance()->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, RTCSdpType type,
                  String* sdp) -> ValueRef* {
                   RTCSessionDescriptionInit sd(type, sdp);
                   ScriptObject obj = ObjectRef::create(state);
                   String* sdValue = sd.type();
                   obj->set(
                       state,
                       ValueRef::create(StringRef::createFromASCII("type")),
                       ValueRef::create(toJSString(sdValue)));
                   String* sdpValue = sd.sdp();
                   obj->set(state,
                            ValueRef::create(StringRef::createFromASCII("sdp")),
                            ValueRef::create(toJSString(sdpValue)));

                   return obj;
               },
               type, sdp)
        .result->asObject();
}

// https://w3c.github.io/webrtc-pc/#dom-peerconnection-setlocaldescription
Promise* RTCPeerConnection::setLocalDescription(
    RTCSessionDescriptionInit& description)
{
    if (isClosed()) {
        Promise* promise = new Promise(scriptBindingInstance());
        auto exception = new DOMException(executionContext(),
                                          DOMException::INVALID_STATE_ERR,
                                          "InvalidStateError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    if (backend() == nullptr) {
        Promise* promise = new Promise(scriptBindingInstance());
        STARFISH_LOG_WARN("backend() == nullptr");
        auto exception = new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Internal Error: backend() == nullptr");
        promise->reject(exception->scriptValue());
        return promise;
    }

    Promise* promise = new Promise(scriptBindingInstance());

    if (!toSdpType(description.m_type)) {
        STARFISH_LOG_ERROR("%s: rollback is not supported", __func__);
        auto exception =
            new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                             "rollback is not supported");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // The remaining steps run on the operations chain, so they see the state
    // left by the operations queued before this one.
    RTCSdpType type = description.m_type.value();
    std::string sdp = description.m_sdp->toUTF8NonGCString();
    m_chainedPromiseManager->AddChain(
        { promise, [this, promise, type, sdp] {
             // 4.2 is not implemented: a modified offer is not detected.
             // 4.3
             if ((type == RTCSdpType::Answer || type == RTCSdpType::Pranswer) &&
                 !sdp.empty() && !m_lastCreatedAnswer->isEmpty() &&
                 m_lastCreatedAnswer->toUTF8NonGCString() != sdp) {
                 auto exception = new DOMException(
                     executionContext(), DOMException::INVALID_MODIFICATION_ERR,
                     "setLocalDescription");
                 promise->reject(exception->scriptValue());
                 return;
             }

             // 4.4 and 4.5 create an offer or answer when none was created
             // yet. That is not implemented, so an empty last-created SDP
             // goes on to the state check and the sdp-syntax-error rejection.
             std::string sdpString = sdp;
             if (sdp.empty()) {
                 sdpString = (type == RTCSdpType::Offer ? m_lastCreatedOffer
                                                        : m_lastCreatedAnswer)
                                 ->toUTF8NonGCString();
             }

             // 4.6
             setRtcSessionDescription(type, sdpString, promise, false);
         } });
    return promise;
}

// https://w3c.github.io/webrtc-pc/#set-the-rtcsessiondescription
// Runs as a chained operation and settles |promise|.
void RTCPeerConnection::setRtcSessionDescription(RTCSdpType type,
                                                 const std::string& sdp,
                                                 Promise* promise,
                                                 bool isRemote)
{
    libwebrtc::RTCSignalingState signalingState = m_backend->signaling_state();

    // 3.1.2
    if (isRemote) {
        if ((type == RTCSdpType::Answer)) {
            if (!((signalingState == libwebrtc::RTCSignalingState::
                                         RTCSignalingStateHaveLocalOffer) ||
                  (signalingState ==
                   libwebrtc::RTCSignalingState::
                       RTCSignalingStateHaveRemotePrAnswer))) {
                auto exception = new DOMException(
                    executionContext(), DOMException::INVALID_STATE_ERR,
                    "InvalidStateError");
                promise->reject(exception->scriptValue());
                return;
            }
        }
    } else {
        if ((type == RTCSdpType::Answer) || (type == RTCSdpType::Pranswer)) {
            if (!((signalingState == libwebrtc::RTCSignalingState::
                                         RTCSignalingStateHaveRemoteOffer) ||
                  (signalingState == libwebrtc::RTCSignalingState::
                                         RTCSignalingStateHaveLocalPrAnswer))) {
                auto exception = new DOMException(
                    executionContext(), DOMException::INVALID_STATE_ERR,
                    "InvalidStateError");
                promise->reject(exception->scriptValue());
                return;
            }
        }
    }

    // 3.2.2 and 3.2.3
    if (type == RTCSdpType::Answer) {
        m_lastCreatedOffer = String::emptyString;
        m_lastCreatedAnswer = String::emptyString;
    }

    std::string typeString =
        RTCSessionDescriptionInit(type, String::emptyString)
            .type()
            ->toUTF8NonGCString();
    libwebrtc::SdpParseError error;
    libwebrtc::scoped_refptr<libwebrtc::RTCSessionDescription> des =
        libwebrtc::RTCSessionDescription::Create(typeString.c_str(),
                                                 sdp.c_str(), &error);

    // https://w3c.github.io/webrtc-pc/#set-description
    // A description that fails to parse rejects with an RTCError whose
    // errorDetail is "sdp-syntax-error". The wrapper returns an object even
    // then (with no description inside), so check the parse error instead.
    if (error.description.size()) {
        RTCErrorInit init;
        init.m_errorDetail = RTCErrorDetailType::SdpSyntaxError;
        auto exception = new RTCError(
            executionContext(), init,
            String::createASCIIString("Failed to parse SessionDescription."));
        promise->reject(exception->scriptValue());
        return;
    }

    // Rooted until the libwebrtc callback settles it.
    if (isRemote) {
        m_setRemoteDescriptionObserver->addPromise(promise);
        m_backend->SetRemoteDescription(
            des->sdp(), des->type(),
            [this, promise]() {
                m_setRemoteDescriptionObserver->OnSuccess(promise);
            },
            [this, promise](const char* error) {
                m_setRemoteDescriptionObserver->OnFailure(promise, error);
            });
    } else {
        m_setLocalDescriptionObserver->addPromise(promise);
        m_backend->SetLocalDescription(
            des->sdp(), des->type(),
            [this, promise]() {
                m_setLocalDescriptionObserver->OnSuccess(promise);
            },
            [this, promise](const char* error) {
                m_setLocalDescriptionObserver->OnFailure(promise, error);
            });
    }
}

RTCSessionDescription* RTCPeerConnection::localDescription()
{
    if (isClosed()) {
        STARFISH_LOG_WARN("RTCPeerConnection[%p] is already closed.", this);
        return nullptr;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCSessionDescription> description;
    libwebrtc::SdpParseError error;
    std::string sdpString;
    std::string typeString;

    m_backend->GetLocalDescription(
        [&sdpString, &typeString](const char* sdp, const char* type) {
            sdpString = std::string(sdp);
            typeString = std::string(type);
        },
        [](const std::string& error) {});

    if (sdpString.length() && typeString.length()) {
        description = libwebrtc::RTCSessionDescription::Create(
            typeString, sdpString, &error);
        return new RTCSessionDescription(executionContext(), description);
    }

    return nullptr;
}

RTCSessionDescription* RTCPeerConnection::currentLocalDescription()
{
    // TODO:FIX ME!!
    STARFISH_UNSUPPORTED("Returning current local RTC session description");
    return nullptr;
}

RTCSessionDescription* RTCPeerConnection::pendingLocalDescription()
{
    // TODO:FIX ME!!
    return localDescription();
}

// https://w3c.github.io/webrtc-pc/#dom-peerconnection-setremotedescription
Promise* RTCPeerConnection::setRemoteDescription(
    RTCSessionDescriptionInit& description)
{
    if (isClosed()) {
        Promise* promise = new Promise(scriptBindingInstance());
        auto exception = new DOMException(executionContext(),
                                          DOMException::INVALID_STATE_ERR,
                                          "InvalidStateError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    if (backend() == nullptr) {
        Promise* promise = new Promise(scriptBindingInstance());
        STARFISH_LOG_WARN("backend() == nullptr");
        auto exception = new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Internal Error: backend() == nullptr");
        promise->reject(exception->scriptValue());
        return promise;
    }

    Promise* promise = new Promise(scriptBindingInstance());

    if (!toSdpType(description.m_type)) {
        STARFISH_LOG_ERROR("%s: rollback is not supported", __func__);
        auto exception =
            new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                             "rollback is not supported");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // The remaining steps run on the operations chain, so they see the state
    // left by the operations queued before this one.
    RTCSdpType type = description.m_type.value();
    std::string sdp = description.m_sdp->toUTF8NonGCString();
    m_chainedPromiseManager->AddChain(
        { promise, [this, promise, type, sdp] {
             if (type == RTCSdpType::Offer && !isValidRemoteState(type)) {
                 auto exception = new DOMException(
                     executionContext(), DOMException::INVALID_STATE_ERR,
                     "setRemoteDescription");
                 promise->reject(exception->scriptValue());
                 return;
             }
             setRtcSessionDescription(type, sdp, promise, true);
         } });
    return promise;
}

RTCSessionDescription* RTCPeerConnection::remoteDescription()
{
    if (isClosed()) {
        STARFISH_LOG_WARN("RTCPeerConnection[%p] is already closed.", this);
        return nullptr;
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCSessionDescription> description;
    libwebrtc::SdpParseError error;
    std::string sdpString;
    std::string typeString;

    m_backend->GetRemoteDescription(
        [&sdpString, &typeString](const char* sdp, const char* type) {
            sdpString = std::string(sdp);
            typeString = std::string(type);
        },
        [](const std::string& error) {});

    if (sdpString.length() && typeString.length()) {
        description = libwebrtc::RTCSessionDescription::Create(
            typeString, sdpString, &error);
        return new RTCSessionDescription(executionContext(), description);
    }
    return nullptr;
}

RTCSessionDescription* RTCPeerConnection::currentRemoteDescription()
{
    // TODO:FIX ME!!
    STARFISH_UNSUPPORTED("Returning current remote RTC session description");
    return remoteDescription();
}

RTCSessionDescription* RTCPeerConnection::pendingRemoteDescription()
{
    // TODO:FIX ME!!
    STARFISH_UNSUPPORTED("Returning pending remote RTC session description");
    return remoteDescription();
}

// The prebuilt wrapper's RTCIceCandidate::Create() crashes on a candidate
// libwebrtc cannot parse, so candidates go straight to AddCandidate(), which
// drops those. This catches what libwebrtc refuses for certain: anything
// short of the RFC 5245 section 15.1 fields up to "typ" <type>.
static bool hasIceCandidateFields(const std::string& candidate)
{
    std::string line =
        candidate.compare(0, 2, "a=") ? candidate : candidate.substr(2);
    if (line.compare(0, 10, "candidate:")) {
        return false;
    }
    std::vector<std::string> fields = StringUtils::split(line.substr(10), ' ');
    return fields.size() >= 8 && fields[6] == "typ";
}

// https://w3c.github.io/webrtc-pc/#dom-peerconnection-addicecandidate
Promise* RTCPeerConnection::addIceCandidate(RTCIceCandidateInit init)
{
    Promise* promise = new Promise(scriptBindingInstance());

    // 3
    if (!init.m_candidate->equals(String::emptyString) &&
        !init.m_sdpMid.hasValue() && !init.m_sdpMLineIndex.hasValue()) {
        auto exception = new DOMException(
            executionContext(), DOMException::SCRIPT_TYPE_ERR, "TypeError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    // 4. Chaining an operation on a closed connection rejects.
    if (isClosed()) {
        auto exception = new DOMException(executionContext(),
                                          DOMException::INVALID_STATE_ERR,
                                          "InvalidStateError");
        promise->reject(exception->scriptValue());
        return promise;
    }

    std::string candidate = init.m_candidate->toUTF8NonGCString();
    Optional<std::string> sdpMid;
    if (init.m_sdpMid) {
        sdpMid = init.m_sdpMid.value()->toUTF8NonGCString();
    }
    Optional<uint32_t> sdpMLineIndex = init.m_sdpMLineIndex;

    m_chainedPromiseManager->AddChain(
        { promise, [this, promise, candidate, sdpMid, sdpMLineIndex] {
             std::string remote;
             m_backend->GetRemoteDescription(
                 [&remote](const char* sdp, const char* type) { remote = sdp; },
                 [](const char* error) {});
             // 4.1
             if (remote.empty()) {
                 auto exception = new DOMException(
                     executionContext(), DOMException::INVALID_STATE_ERR,
                     "InvalidStateError");
                 promise->reject(exception->scriptValue());
                 return;
             }

             // 4.3-4.4: the candidate must name a media description of the
             // remote description. libwebrtc serializes SDP with CRLF.
             size_t mediaCount = 0;
             for (size_t pos = remote.find("\nm="); pos != std::string::npos;
                  pos = remote.find("\nm=", pos + 1)) {
                 mediaCount++;
             }
             if (sdpMid
                     ? remote.find("\na=mid:" + sdpMid.value() + "\r\n") ==
                           std::string::npos
                     : sdpMLineIndex && sdpMLineIndex.value() >= mediaCount) {
                 auto exception = new DOMException(
                     executionContext(),
                     String::createASCIIString("OperationError"),
                     String::createASCIIString("OperationError"));
                 promise->reject(exception->scriptValue());
                 return;
             }

             // shortcut: steps 4.5 (resolve for a stopped transceiver's
             // media description) and 4.6 (OperationError for an unknown
             // usernameFragment) are not implemented; the wrapper exposes
             // neither the transceiver of a media description nor the
             // remote ufrags. Add them with such an API.

             // An empty candidate is the end-of-candidates indication.
             // shortcut: it is not forwarded to libwebrtc, the wrapper has
             // no API for it; add one if remote ICE should end early.
             if (candidate.empty()) {
                 promise->fulfill(scriptUndefined());
                 return;
             }

             if (!hasIceCandidateFields(candidate)) {
                 auto exception = new DOMException(
                     executionContext(),
                     String::createASCIIString("OperationError"),
                     String::createASCIIString("OperationError"));
                 promise->reject(exception->scriptValue());
                 return;
             }
             // shortcut: the wrapper's AddCandidate returns void, so a
             // candidate libwebrtc still refuses resolves; needs a wrapper
             // API that reports the result.
             m_backend->AddCandidate(sdpMid ? sdpMid.value() : std::string(),
                                     sdpMLineIndex ? sdpMLineIndex.value() : 0,
                                     candidate);
             promise->fulfill(scriptUndefined());
         } });
    return promise;
}

String* RTCPeerConnection::signalingState()
{
    if (isClosed()) {
        m_signalingState = String::createASCIIString("closed");
    }
    return m_signalingState;
}

String* RTCPeerConnection::iceGatheringState()
{
    return m_iceGatheringState;
}

String* RTCPeerConnection::iceConnectionState()
{
    if (isClosed()) {
        m_iceConnectionState = String::createASCIIString("closed");
    }
    return m_iceConnectionState;
}

String* RTCPeerConnection::connectionState()
{
    if (isClosed()) {
        m_connectionState = String::createASCIIString("closed");
    }
    return m_connectionState;
}

GCVector<RTCIceServer> RTCPeerConnection::getDefaultIceServers()
{
    // FIXME: IceServer is browser specific. Update as
    // IceServers become available
    STARFISH_UNSUPPORTED("No Server for ICE");
    GCVector<RTCIceServer> iceServers;
    return std::move(iceServers);
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-restartice
// libwebrtc marks the ICE credentials for replacement and updates the
// negotiation-needed flag.
void RTCPeerConnection::restartIce()
{
    if (isClosed()) {
        return;
    }
    m_backend->RestartIce();
}

RTCConfiguration RTCPeerConnection::getConfiguration()
{
    return m_configuration;
}

// RFC 7064/7065: scheme ":" host [":" port], and only TURN may add
// "?transport=udp" or "?transport=tcp". libwebrtc refuses the whole
// configuration on any other form and leaves the connection unusable.
static bool isValidIceServerAddress(const std::string& url, bool isTurn)
{
    std::string hostPort = url.substr(url.find(':') + 1);
    size_t query = hostPort.find('?');
    if (query != std::string::npos) {
        std::string transport = hostPort.substr(query + 1);
        if (!isTurn ||
            (transport != "transport=udp" && transport != "transport=tcp")) {
            return false;
        }
        hostPort.resize(query);
    }
    // No userinfo, path or fragment.
    if (hostPort.empty() ||
        hostPort.find_first_of("/\\@#") != std::string::npos) {
        return false;
    }
    size_t hostEnd = hostPort.find(':');
    if (hostPort[0] == '[') {
        hostEnd = hostPort.find(']');
        if (hostEnd == std::string::npos || hostEnd == 1) {
            return false;
        }
        hostEnd++;
        if (hostEnd < hostPort.size() && hostPort[hostEnd] != ':') {
            return false;
        }
    }
    if (hostEnd == 0) {
        return false;
    }
    if (hostEnd >= hostPort.size()) {
        return true;
    }
    // libwebrtc also refuses an empty port and port 0.
    std::string port = hostPort.substr(hostEnd + 1);
    if (port.empty() || port.size() > 5 ||
        port.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    int value = std::stoi(port);
    return value > 0 && value <= 0xffff;
}

void RTCPeerConnection::setConfiguration(RTCConfiguration& configuration,
                                         bool checkStatus)
{
    if (checkStatus && isClosed()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    if (!configuration.isValid()) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR, "TypeError");
    }

    if (!configuration.hasIceServers()) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR, "TypeError");
    }

    // 1-3: the constructor sets the target peer identity, later calls may
    // only repeat it.
    if (checkStatus && configuration.hasPeerIdentity() &&
        !m_configuration.peerIdentity()->equals(configuration.peerIdentity())) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_MODIFICATION_ERR,
                               "InvalidModificationError");
    }

    // 4
    if (!configuration.certificates().empty()) {
        if (m_configuration.certificates().size() !=
            configuration.certificates().size()) {
            throw new DOMException(executionContext(),
                                   DOMException::INVALID_MODIFICATION_ERR,
                                   "InvalidModificationError");
        }

        for (size_t i = 0; i < configuration.certificates().size(); i++) {
            if (!configuration.certificates()[i]->equals(
                    m_configuration.certificates()[i])) {
                throw new DOMException(executionContext(),
                                       DOMException::INVALID_MODIFICATION_ERR,
                                       "InvalidModificationError");
            }
        }
    }

    // 5-6
    if (!configuration.isValid()) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR, "TypeError");
    }

    // 5
    if (m_configuration.hasBundlePolicy() &&
        (m_configuration.m_bundlePolicy != configuration.m_bundlePolicy)) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_MODIFICATION_ERR,
                               "InvalidModificationError");
    }
    // 6
    if (m_configuration.hasRtcpMuxPolicy() &&
        (m_configuration.m_rtcpMuxPolicy != configuration.m_rtcpMuxPolicy)) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_MODIFICATION_ERR,
                               "InvalidModificationError");
    }
    if (configuration.hasRtcpMuxPolicy() &&
        (configuration.m_rtcpMuxPolicy == RTCRtcpMuxPolicy::Negotiate)) {
        // TODO: Support non-muxed RTCP
        throw new DOMException(executionContext(),
                               DOMException::NOT_SUPPORTED_ERR,
                               "NotSupportedError");
    }

    // 7 - 10: TODO

    // 11
    if (configuration.hasIceServers()) {
        for (RTCIceServer& server : configuration.iceServers()) {
            if (server.m_urls.empty()) {
                throw new DOMException(executionContext(),
                                       DOMException::SYNTAX_ERR, "SyntaxError");
            }
            for (String* u : server.m_urls) {
                String* url = u->trim();
                bool isTurn = url->startsWith("turn:", false) ||
                              url->startsWith("turns:", false);
                if ((!isTurn && !url->startsWith("stun:", false) &&
                     !url->startsWith("stuns:", false)) ||
                    !isValidIceServerAddress(url->toUTF8NonGCString(),
                                             isTurn)) {
                    throw new DOMException(executionContext(),
                                           DOMException::SYNTAX_ERR,
                                           "SyntaxError");
                }
                if (!isTurn) {
                    continue;
                }
                // RFC 8489 section 14.3 limits a TURN username to 509 bytes.
                if (!server.hasUsername() ||
                    server.m_username->toUTF8NonGCString().length() > 509 ||
                    server.m_credential.isNoneValue() ||
                    (server.m_credential.isDOMStringValue() &&
                     server.m_credential.getDOMStringValue()->length() == 0)) {
                    throw new DOMException(executionContext(),
                                           DOMException::INVALID_ACCESS_ERR,
                                           "InvalidAccessError");
                }
                if ((server.m_credentialType ==
                     RTCIceCredentialType::Password) &&
                    !server.m_credential.isDOMStringValue()) {
                    throw new DOMException(executionContext(),
                                           DOMException::INVALID_ACCESS_ERR,
                                           "InvalidAccessError");
                }
                if ((server.m_credentialType == RTCIceCredentialType::OAuth) &&
                    !server.m_credential.isRTCOAuthCredentialValue()) {
                    throw new DOMException(executionContext(),
                                           DOMException::INVALID_ACCESS_ERR,
                                           "InvalidAccessError");
                }
            }
            if (!server.hasValidCredentialType()) {
                throw new DOMException(executionContext(),
                                       DOMException::SCRIPT_TYPE_ERR,
                                       "TypeError");
            }
        }
    }

    // 12
    m_configuration = configuration;
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-close
void RTCPeerConnection::close()
{
    if (isClosed()) {
        return;
    }

    m_closed = true;
    // https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-close
    // Closing fires no events, and the transceivers stop before the ICE agent
    // is destroyed.
    m_backend->DeRegisterRTCPeerConnectionObserver();
    for (auto* transceiver : m_transceivers) {
        transceiver->stopInternal();
    }
    for (auto* dataChannel : m_dataChannels) {
        dataChannel->closeWithConnection();
    }
    // Close() is a blocking call on the signaling thread, so an observer
    // callback that saw the observer before DeRegister has already posted
    // (and counted) itself when it returns.
    m_backend->Close();
    releaseIfIdle();
}

// shortcut: a callback libwebrtc never delivers (e.g. one dropped after the
// native connection is gone) keeps a closed connection rooted. Upgrade when
// those paths report completion or hold GC references.
void RTCPeerConnection::releaseIfIdle()
{
    if (m_closed && !m_nativeCallbacks) {
        m_webRtcManager->deletePeerConnection(this);
    }
}

void RTCPeerConnection::removeDataChannel(RTCDataChannel* dataChannel)
{
    auto iter =
        std::find(m_dataChannels.begin(), m_dataChannels.end(), dataChannel);
    if (iter != m_dataChannels.end()) {
        m_dataChannels.erase(iter);
    }
}

DEFINE_EVENT_LISTENER(RTCPeerConnection, negotiationneeded);
DEFINE_EVENT_LISTENER(RTCPeerConnection, icecandidate);
DEFINE_EVENT_LISTENER(RTCPeerConnection, icecandidateerror);
DEFINE_EVENT_LISTENER(RTCPeerConnection, signalingstatechange);
DEFINE_EVENT_LISTENER(RTCPeerConnection, iceconnectionstatechange);
DEFINE_EVENT_LISTENER(RTCPeerConnection, icegatheringstatechange);
DEFINE_EVENT_LISTENER(RTCPeerConnection, connectionstatechange);
DEFINE_EVENT_LISTENER(RTCPeerConnection, datachannel);
DEFINE_EVENT_LISTENER(RTCPeerConnection, track);

RTCSctpTransport* RTCPeerConnection::sctp()
{
    return nullptr;
    // TODO:FIX ME!
    // return new RTCSctpTransport(executionContext(), sctp);
}

// https://w3c.github.io/webrtc-pc/#dom-peerconnection-createdatachannel
RTCDataChannel* RTCPeerConnection::createDataChannel(
    String* label, RTCDataChannelInit dataChannelDict)
{
    // 1-4
    if (isClosed()) {
        STARFISH_LOG_ERROR("connection closed");
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "connection closed");
    }
    // 5-15
    if ((label->length() > 65535)) {
        STARFISH_LOG_ERROR("label.length() > 65535");
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "label.length() > 65535");
    }
    if (!dataChannelDict.negotiated() &&
        (dataChannelDict.protocol()->length() > 65535)) {
        STARFISH_LOG_ERROR("protocol.length() > 65535");
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "protocol.length() > 65535");
    }

    libwebrtc::RTCDataChannelInit init;
    if (dataChannelDict.hasMaxPacketLifeTime()) {
        init.maxRetransmitTime = dataChannelDict.maxPacketLifeTime();
    }
    if (dataChannelDict.hasMaxRetransmits()) {
        init.maxRetransmits = dataChannelDict.maxRetransmits();
    }
    init.ordered = dataChannelDict.ordered();
    // shortcut: the wrapper's string copies with strncpy but keeps the byte
    // count, so text after a NUL would come back uninitialized; the label
    // and protocol are cut at the first NUL instead. Upgrade when the
    // wrapper copies by length.
    init.protocol =
        std::string(dataChannelDict.protocol()->toUTF8NonGCString().data());
    init.negotiated = dataChannelDict.negotiated();
    if (dataChannelDict.hasId() && dataChannelDict.negotiated()) {
        init.id = dataChannelDict.id();
    }
    if (dataChannelDict.negotiated() && !dataChannelDict.hasId()) {
        STARFISH_LOG_ERROR("negotiated=true but id=null");
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "negotiated=true but id=null");
    }
    if (dataChannelDict.hasMaxPacketLifeTime() &&
        dataChannelDict.hasMaxRetransmits()) {
        STARFISH_LOG_ERROR(
            "both maxPacketLifeTime=true and maxRetransmits=true");
        throw new DOMException(
            executionContext(), DOMException::SCRIPT_TYPE_ERR,
            "both maxPacketLifeTime=true and maxRetransmits=true");
    }
    if (dataChannelDict.hasId() && (dataChannelDict.id() >= 65535)) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR, "id >= 65535");
    }

    libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> dataChannel =
        m_backend->CreateDataChannel(
            std::string(label->toUTF8NonGCString().data()), &init);

    if (!dataChannel) {
        STARFISH_LOG_ERROR("Invalid configuration");
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               "Invalid configuration");
    }

    RTCDataChannelObserver* observer =
        new RTCDataChannelObserver(m_peerConnectionObserver);
    dataChannel->RegisterObserver(observer);
    RTCDataChannel* rtcDataChannel = new RTCDataChannel(
        executionContext(), this, dataChannelDict, dataChannel, observer,
        RTCDataChannel::ReadyState::Connecting);
    m_dataChannels.push_back(rtcDataChannel);

    // shortcut: over an established SCTP association libwebrtc opens the
    // channel inside CreateDataChannel(), before any observer is attached,
    // and the wrapper exposes no native state, so announce it open in a
    // task. Upgrade when the wrapper reports the native state.
    if (m_sctpEstablished) {
        executionContext()->webBase()->messageLoop()->addIdler(
            executionContext()->globalScope(),
            [](size_t, void* data) {
                static_cast<RTCDataChannel*>(data)->didChangeState(
                    libwebrtc::RTCDataChannelState::RTCDataChannelOpen);
            },
            rtcDataChannel);
    }

    return rtcDataChannel;
}

GCVector<RTCRtpSender*> RTCPeerConnection::getSenders()
{
    GCVector<RTCRtpSender*> senders;

    if (!m_backend) {
        return std::move(senders);
    }

    for (auto transceiver : m_transceivers) {
        senders.push_back(transceiver->sender());
    }

    return std::move(senders);
}

GCVector<RTCRtpReceiver*> RTCPeerConnection::getReceivers()
{
    GCVector<RTCRtpReceiver*> receivers;

    if (!m_backend) {
        return std::move(receivers);
    }

    for (auto transceiver : m_transceivers) {
        receivers.push_back(transceiver->receiver());
    }

    return std::move(receivers);
}

GCVector<RTCRtpTransceiver*> RTCPeerConnection::getTransceivers()
{
    return m_transceivers;
}

// Deviation: libwebrtc sends only the tracks it captures itself. A track
// from another source (Web Audio, canvas capture) gets a transceiver of its
// kind and a sender that holds it but sends no media, so pages can still
// negotiate with it instead of failing.
static libwebrtc::RTCMediaType mediaTypeOf(MediaStreamTrack* track)
{
    return track->kind() == MediaStreamTrack::Kind::Audio
               ? libwebrtc::RTCMediaType::AUDIO
               : libwebrtc::RTCMediaType::VIDEO;
}

// stop() releases the native track of a capture track, so an ended one is
// sent like a Web Audio or canvas track.
static bool hasNativeTrack(MediaStreamTrack* track)
{
    return !track->isDisposed() &&
           (track->isAudioStreamTrack() || track->isVideoStreamTrack());
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-addtrack
RTCRtpSender* RTCPeerConnection::addTrack(MediaStreamTrack* track,
                                          GCVector<MediaStream*>& streams)
{
    // 5
    if (isClosed()) {
        STARFISH_LOG_ERROR("InvalidStateError");
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    // 1-4
    std::vector<std::string> streamIds;
    for (auto stream : streams) {
        streamIds.push_back(stream->id()->toUTF8NonGCString());
    }

    // libwebrtc's AddTrack() reuses the transceivers a remote offer created;
    // a track it cannot send does not go through it, so step 7 has to see
    // those transceivers to reuse them.
    if (!hasNativeTrack(track)) {
        for (const auto& backendTransceiver :
             m_backend->transceivers().std_vector()) {
            getOrCreateRTCRtpTransceiver(backendTransceiver);
        }
    }

    // 7
    GCVector<RTCRtpSender*> senders;
    RTCRtpSender* senderToReturn = nullptr;
    RTCRtpTransceiver* transceiverWithSender = nullptr;
    for (auto transceiver : m_transceivers) {
        if (!transceiver->stopped()) {
            senders.push_back(transceiver->sender());

            if (transceiver->sender()->track() == track) {
                throw new DOMException(executionContext(),
                                       DOMException::INVALID_ACCESS_ERR,
                                       "InvalidAccessErr");
            }

            RTCRtpSender* sender = transceiver->sender();
            if (!sender->track() &&
                (transceiver->receiver()->track()->kind() == track->kind()) &&
                !transceiver->sentBefore()) {
                senderToReturn = sender;
            }
        }
    }

    // 8
    if (senderToReturn) {
        senderToReturn->setTrack(track);
        senderToReturn->setStreams(streams);

        RTCRtpTransceiver* transceiverWithSender = nullptr;
        for (auto transceiver : m_transceivers) {
            if (transceiver->sender() == senderToReturn) {
                transceiverWithSender = transceiver;
                break;
            }
        }

        if (transceiverWithSender) {
            if (transceiverWithSender->direction() ==
                RTCRtpTransceiverDirection::Recvonly) {
                transceiverWithSender->setDirection(
                    RTCRtpTransceiverDirection::Sendrecv);
            } else if (transceiverWithSender->direction() ==
                       RTCRtpTransceiverDirection::Inactive) {
                transceiverWithSender->setDirection(
                    RTCRtpTransceiverDirection::Sendonly);
            }
        }
    } else {
        // 9 If sender is null, run the following steps:
        //  1 .Create an RTCRtpSender with track, kind and streams, and let
        //  sender 2.be the result. Create an RTCRtpReceiver with kind, and let
        //  receiver
        // 3. be the result. Create an RTCRtpTransceiver with sender, receiver
        // and an RTCRtpTransceiverDirection value of "sendrecv", and let
        // transceiver be the result.
        // 4. Add transceiver to connection's set of transceivers.
        std::vector<libwebrtc::string> stream_ids;
        for (auto id : streamIds) {
            stream_ids.push_back(id.c_str());
        }

        libwebrtc::scoped_refptr<libwebrtc::RTCRtpSender> r;
        if (!hasNativeTrack(track)) {
            auto transceiver = backend()->AddTransceiver(
                mediaTypeOf(track),
                libwebrtc::RTCRtpTransceiverInit::Create(
                    libwebrtc::RTCRtpTransceiverDirection::kSendRecv,
                    stream_ids, {}));
            if (transceiver.get()) {
                r = transceiver->sender();
            }
        } else if (track->isAudioStreamTrack()) {
            r = backend()->AddTrack(track->asAudioStreamTrack()->backend(),
                                    stream_ids);
        } else {
            r = backend()->AddTrack(track->asVideoStreamTrack()->backend(),
                                    stream_ids);
        }

        if (!r.get()) {
            STARFISH_LOG_ERROR("Failed to add an audio/video track: %s", "");
            throw new DOMException(executionContext(),
                                   DOMException::INVALID_ACCESS_ERR,
                                   "InvalidAccessErr");
        }

        senderToReturn = getOrCreateRTCRtpSender(r);
        STARFISH_ASSERT(senderToReturn);
        senderToReturn->setTrack(track);
    }
    return senderToReturn;
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-removetrack
void RTCPeerConnection::removeTrack(RTCRtpSender* sender)
{
    // 1-3
    if (isClosed()) {
        STARFISH_LOG_ERROR("InvalidStateError");
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    // 4-6
    RTCRtpSender* existingSender = nullptr;
    RTCRtpSender* aliveSender = nullptr;
    RTCRtpTransceiver* existingTransceiver = nullptr;

    for (auto transceiver : getTransceivers()) {
        if (transceiver->sender() == sender) {
            existingSender = transceiver->sender();
            if (!transceiver->stopped()) {
                aliveSender = transceiver->sender();
                existingTransceiver = transceiver;
            }
        }
    }

    if (!existingSender) {
        STARFISH_LOG_ERROR("InvalidAccessError");
        throw new DOMException(executionContext(),
                               DOMException::INVALID_ACCESS_ERR,
                               "InvalidAccessError");
    }

    if (!aliveSender) {
        return;
    }

    // 7
    if (!aliveSender->track()) {
        return;
    }

    m_backend->RemoveTrack(sender->backend());
    aliveSender->setTrack(nullptr);

    if (!existingTransceiver) {
        STARFISH_LOG_ERROR("Transceiver not exist");
        return;
    }

    if (existingTransceiver->direction() ==
        RTCRtpTransceiverDirection::Sendrecv) {
        existingTransceiver->setDirection(RTCRtpTransceiverDirection::Recvonly);
    } else if (existingTransceiver->direction() ==
               RTCRtpTransceiverDirection::Sendonly) {
        existingTransceiver->setDirection(RTCRtpTransceiverDirection::Inactive);
    }
}

// https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnection-addtransceiver
RTCRtpTransceiver* RTCPeerConnection::addTransceiver(
    DOMStringOrMediaStreamTrack trackOrKind, RTCRtpTransceiverInit init)
{
    if (isClosed()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    String* kind = nullptr;
    MediaStreamTrack* track = nullptr;
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiverInit>
        backendTransceiverInit =
            init.toLibwebrtcRtpTransceiverInit(executionContext());
    libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver> backend;
    if (trackOrKind.isDOMStringValue()) {
        kind = trackOrKind.getDOMStringValue();
        if (!kind->equals("audio") && !kind->equals("video")) {
            throw new DOMException(executionContext(),
                                   DOMException::SCRIPT_TYPE_ERR,
                                   "ScriptTypeError");
        }
        if (kind->equals("audio")) {
            backend = m_backend->AddTransceiver(libwebrtc::RTCMediaType::AUDIO,
                                                backendTransceiverInit);
        } else if (kind->equals("video")) {
            backend = m_backend->AddTransceiver(libwebrtc::RTCMediaType::VIDEO,
                                                backendTransceiverInit);
        }
    } else if (trackOrKind.isMediaStreamTrackValue()) {
        track = trackOrKind.getMediaStreamTrackValue();
        if (!hasNativeTrack(track)) {
            backend = m_backend->AddTransceiver(mediaTypeOf(track),
                                                backendTransceiverInit);
        } else if (track->isAudioStreamTrack()) {
            backend = m_backend->AddTransceiver(
                track->asAudioStreamTrack()->backend(), backendTransceiverInit);
        } else {
            backend = m_backend->AddTransceiver(
                track->asVideoStreamTrack()->backend(), backendTransceiverInit);
        }
    }

    if (!backend) {
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               "addTransceiver: internal error");
    }

    RTCRtpTransceiver* transceiver = getOrCreateRTCRtpTransceiver(backend);

    if (track) {
        transceiver->sender()->setTrack(track);
    }

    return transceiver;
}

// https://w3c.github.io/webrtc-pc/#widl-RTCPeerConnection-getStats-Promise-RTCStatsReport--MediaStreamTrack-selector
Promise* RTCPeerConnection::getStats(Optional<MediaStreamTrack*> selector)
{
    Promise* promise = new Promise(scriptBindingInstance());

    RTCRtpSender* sender = nullptr;
    RTCRtpReceiver* receiver = nullptr;
    if (selector) {
        int count = 0;
        for (auto transceiver : m_transceivers) {
            if (transceiver->sender()->track() == selector.value()) {
                count++;
                if (!sender) {
                    sender = transceiver->sender();
                }
            }
            if (transceiver->receiver()->track() == selector.value()) {
                count++;
                if (!receiver) {
                    receiver = transceiver->receiver();
                }
            }
        }
        // 4. Exactly one sender or receiver must match the selector.
        if (count != 1) {
            auto exception = new DOMException(
                executionContext(), DOMException::INVALID_ACCESS_ERR,
                count ? "More than one fit sender or receiver exists."
                      : "No fit sender or receiver exists.");
            promise->reject(exception->scriptValue());
            return promise;
        }
    }

    // The native connection is gone; there is nothing left to report.
    if (isClosed()) {
        promise->fulfill(
            (new RTCStatsReport(executionContext()))->scriptValue());
        return promise;
    }

    // Rooted until the libwebrtc callback settles it.
    m_getStatsObserver->addPromise(promise);
    auto onSuccess = [this, promise](
                         const libwebrtc::vector<
                             libwebrtc::scoped_refptr<libwebrtc::MediaRTCStats>>
                             reports) {
        m_getStatsObserver->OnSuccess(promise, reports);
    };
    auto onFailure = [this, promise](const char* error) {
        m_getStatsObserver->OnFailure(promise, error);
    };
    if (sender) {
        m_backend->GetStats(sender->backend(), onSuccess, onFailure);
    } else if (receiver) {
        m_backend->GetStats(receiver->backend(), onSuccess, onFailure);
    } else {
        m_backend->GetStats(onSuccess, onFailure);
    }

    return promise;
}

libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnection>
RTCPeerConnection::backend()
{
    return m_backend;
}

bool RTCPeerConnection::isClosed()
{
    if (m_closed) {
        return true;
    }

    if (!m_backend) {
        return true;
    }

    if (m_backend->peer_connection_state() ==
        libwebrtc::RTCPeerConnectionState::RTCPeerConnectionStateClosed) {
        return true;
    }
    return false;
}

RTCSdpType RTCPeerConnection::toRtcSdpType(std::string type)
{
    RTCSdpType result;
    if (type.compare("offer") == 0) {
        result = RTCSdpType::Offer;
    } else if (type.compare("pranswer") == 0) {
        result = RTCSdpType::Pranswer;
    } else if (type.compare("answer") == 0) {
        result = RTCSdpType::Answer;
    } else if (type.compare("rollback") == 0) {
        result = RTCSdpType::Rollback;
    }
    return result;
}

Optional<libwebrtc::RTCSessionDescription::SdpType>
RTCPeerConnection::toSdpType(Optional<RTCSdpType> type)
{
    RTCSessionDescriptionInit init(type, String::emptyString);
    return init.toSdpType();
}

DOMException* RTCPeerConnection::toDomException(std::string error)
{
    return new DOMException(m_executionContext, DOMException::DOM_EXCEPTION,
                            error.c_str());
}

bool RTCPeerConnection::isValidRemoteState(RTCSdpType type)
{
    libwebrtc::RTCSignalingState state = m_backend->signaling_state();
    if (type == RTCSdpType::Offer) {
        if ((state == libwebrtc::RTCSignalingState::RTCSignalingStateStable) ||
            (state ==
             libwebrtc::RTCSignalingState::RTCSignalingStateHaveRemoteOffer)) {
            return true;
        }
    } else if ((type == RTCSdpType::Pranswer) || (type == RTCSdpType::Answer)) {
        if ((state ==
             libwebrtc::RTCSignalingState::RTCSignalingStateHaveLocalOffer) ||
            (state == libwebrtc::RTCSignalingState::
                          RTCSignalingStateHaveRemotePrAnswer)) {
            return true;
        }
    }

    return false;
}

void RTCPeerConnection::addStream(Optional<MediaStream*> stream)
{
    // Legacy, non-standard method. Its IDL argument is nullable, but Chromium
    // (the only shipping implementation) takes a non-nullable MediaStream, so
    // null throws the TypeError its argument conversion would.
    if (!stream) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "parameter 1 is not of type 'MediaStream'.");
    }
    GCVector<MediaStream*> streams;
    streams.push_back(stream.value());
    for (const auto& track : stream->getTracks()) {
        addTrack(track, streams);
    }
}

GCVector<MediaStream*> RTCPeerConnection::getRemoteStreams()
{
    GCVector<MediaStream*> streams;
    // TODO:FIX ME!!
    STARFISH_UNSUPPORTED("Getting remote streams");
    return streams;
}

// https://w3c.github.io/webrtc-pc/#set-associated-remote-streams
// One MediaStream per stream id and connection, created empty; tracks join
// it from the track event. The wrapper hands out a new native stream object
// on every call, so match by id.
// shortcut: receivers are re-associated only when they are created and on
// their track event, so a renegotiation that drops a stream leaves its
// tracks in it (no removetrack) and one that moves a receiving track to
// another stream id is missed; the list also keeps every id until the
// connection goes. Handle all three when OnRemoveTrack is wired.
MediaStream* RTCPeerConnection::remoteStream(
    libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> backend)
{
    std::string id = backend->id().std_string();
    for (auto* stream : m_remoteStreams) {
        if (stream->id()->equals(id.data(), id.length())) {
            return stream;
        }
    }
    MediaStream* stream = new MediaStream(m_executionContext, backend);
    m_remoteStreams.push_back(stream);
    return stream;
}

} // namespace Starfish

#endif
