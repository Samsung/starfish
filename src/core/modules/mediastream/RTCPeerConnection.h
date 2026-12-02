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

#ifndef __StarfishRTCPeerConnection__
#define __StarfishRTCPeerConnection__

#include "core/dom/EventTarget.h"
#include "binding/ScriptWrappable.h"

#include "core/modules/mediastream/RTCConfiguration.h"
#include "core/modules/mediastream/RTCSessionDescription.h"
#include "core/modules/mediastream/RTCIceCandidate.h"
#include "core/modules/mediastream/RTCSctpTransport.h"
#include "core/modules/mediastream/RTCDataChannel.h"
#include "core/modules/mediastream/RTCRtpTransceiver.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/mediastream/MediaStreamTrack.h"

#include "binding/generated/DOMStringOrMediaStreamTrackUnion.h"

#include "rtc_types.h"
#include "rtc_ice_candidate.h"
#include "rtc_peerconnection.h"
#include "rtc_peerconnection_factory.h"

#include <EscargotPublic.h>

namespace Starfish {
class ExecutionContext;
class Event;
class RTCRtpSender;
class RTCPeerConnection;
class WebRtcManager;
class Mutex;

// FIXME: The binding generator does not generate the following code, so they
// are manually included here. They are used in RTCPeerConnectionBinding.cpp
extern DOMStringOrMediaStreamTrack toDOMStringOrMediaStreamTrackFromValueRef(
    Escargot::ExecutionStateRef* state, Escargot::ValueRef* from);
extern Escargot::ValueRef* toValueRefFromDOMStringOrMediaStreamTrack(
    Escargot::ExecutionStateRef* state,
    const DOMStringOrMediaStreamTrack& from);

enum class RTCSignalingState {
    Stable,
    HaveLocalOffer,
    HaveRemoteOffer,
    HaveLocalPranswer,
    HaveRemotePranswer,
    Closed
};

enum class RTCIceGatheringState {
    New,
    Gathering,
    Complete,
};

enum class RTCPeerConnectionState {
    Closed,
    Failed,
    Disconnected,
    New,
    Connecting,
    Connected
};

enum class RTCIceConnectionState {
    Closed,
    Failed,
    Disconnected,
    New,
    Checking,
    Completed,
    Connected
};

struct RTCOfferAnswerOptions {
    DEFINE_GETTER_SETTER(bool, voiceActivityDetection, VoiceActivityDetection)

    bool m_voiceActivityDetection = true;
};

struct RTCOfferOptions : public RTCOfferAnswerOptions {
    DEFINE_GETTER_SETTER(bool, iceRestart, IceRestart)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(bool, offerToReceiveAudio,
                                      OfferToReceiveAudio)
    DEFINE_GETTER_SETTER_WITH_HASFLAG(bool, offerToReceiveVideo,
                                      OfferToReceiveVideo)

    bool m_iceRestart = false;
    bool m_offerToReceiveAudio = false;
    bool m_offerToReceiveVideo = false;
    bool m_hasOfferToReceiveAudio = false;
    bool m_hasOfferToReceiveVideo = false;
};

struct RTCAnswerOptions : public RTCOfferAnswerOptions {};

class ObserverBase : public gc {
    friend class RTCDataChannelObserver;

public:
    ObserverBase(RTCPeerConnection* peerConnection)
        : m_peerConnection(peerConnection)
    {
    }

    void addPromise(Promise* promise);

    void removePromise(Promise* promise);

    ExecutionContext* executionContext();

protected:
    void postCallback(std::function<void()> callback)
    {
        postCallback(nullptr, std::move(callback));
    }

    // Runs |callback| on the main thread, then unroots |promise|.
    void postCallback(Promise* promise, std::function<void()> callback);

    RTCPeerConnection* m_peerConnection = nullptr;
    GCVector<Promise*> m_promises;
};

class PeerConnectionObserver;

// Registered with a native data channel and called on libwebrtc threads;
// forwards to the RTCDataChannel on the main thread. It is not GC memory, so
// OnDataChannel() can register it on the thread that announces a remote
// channel, before that channel's first message arrives.
class RTCDataChannelObserver : public libwebrtc::RTCDataChannelObserver {
public:
    explicit RTCDataChannelObserver(PeerConnectionObserver* connection)
        : m_connection(connection)
        , m_target(std::make_shared<Target>())
    {
    }

    void OnStateChange(libwebrtc::RTCDataChannelState state) override;
    void OnMessage(const char* buffer, int length, bool binary) override;

    // Main thread.
    void bind(RTCDataChannel* dataChannel)
    {
        m_target->channel = dataChannel;
    }
    // Main thread, only after the native channel stopped calling this
    // observer (native Close() or UnregisterObserver()): frees it, and the
    // notifications still queued are dropped.
    void detach()
    {
        m_target->channel = nullptr;
        delete this;
    }

private:
    // Shared with the queued notifications, which may run or be dropped
    // after this observer is gone. |channel| is weak and main-thread only.
    struct Target {
        RTCDataChannel* channel{ nullptr };
    };

    void post(std::function<void(RTCDataChannel*)> notification);

    PeerConnectionObserver* m_connection;
    std::shared_ptr<Target> m_target;
};

class PeerConnectionObserver : public ObserverBase,
                               public libwebrtc::RTCPeerConnectionObserver {
public:
    PeerConnectionObserver(RTCPeerConnection* peerConnection);

    virtual void OnSignalingState(libwebrtc::RTCSignalingState state) override;

    virtual void OnPeerConnectionState(
        libwebrtc::RTCPeerConnectionState state) override;

    virtual void OnIceGatheringState(
        libwebrtc::RTCIceGatheringState state) override;

    virtual void OnIceConnectionState(
        libwebrtc::RTCIceConnectionState state) override;

    virtual void OnIceCandidate(
        libwebrtc::scoped_refptr<libwebrtc::RTCIceCandidate> candidate);

    virtual void OnAddStream(
        libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> stream) override;

    virtual void OnRemoveStream(
        libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> stream) override;

    virtual void OnDataChannel(
        libwebrtc::scoped_refptr<libwebrtc::RTCDataChannel> dataChannel)
        override;

    virtual void OnRenegotiationNeeded() override;

    virtual void OnTrack(libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver>
                             transceiver) override;

    virtual void OnAddTrack(
        libwebrtc::vector<libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream>>
            streams,
        libwebrtc::scoped_refptr<libwebrtc::RTCRtpReceiver> receiver) override;

    virtual void OnRemoveTrack(
        libwebrtc::scoped_refptr<libwebrtc::RTCRtpReceiver> receiver) override;
};

class CreateOfferAnswerObserver : public ObserverBase {
    friend class RTCPeerConnection;

public:
    CreateOfferAnswerObserver(RTCPeerConnection* peerConnection);

    void OnSuccess(Promise* promise, const libwebrtc::string sdp,
                   const libwebrtc::string type);

    void OnFailure(Promise* promise, const std::string& error);

    virtual bool isCreateOffer()
    {
        return false;
    }

    virtual bool isCreateAnswer()
    {
        return false;
    }
};

class CreateOfferObserver : public CreateOfferAnswerObserver {
public:
    CreateOfferObserver(RTCPeerConnection* peerConnection)
        : CreateOfferAnswerObserver(peerConnection)
    {
    }

    bool isCreateOffer() override
    {
        return true;
    }
};

class CreateAnswerObserver : public CreateOfferAnswerObserver {
public:
    CreateAnswerObserver(RTCPeerConnection* peerConnection)
        : CreateOfferAnswerObserver(peerConnection)
    {
    }

    bool isCreateAnswer() override
    {
        return true;
    }
};

class SetLocalRemoteDescriptionObserver : public ObserverBase {
    friend class RTCPeerConnection;

public:
    SetLocalRemoteDescriptionObserver(RTCPeerConnection* peerConnection);

    void OnSuccess(Promise* promise);

    void OnFailure(Promise* promise, const std::string& error);

    virtual bool isLocalDescription()
    {
        return false;
    }

    virtual bool isRemoteDescription()
    {
        return false;
    }
};

class SetLocalDescriptionObserver : public SetLocalRemoteDescriptionObserver {
public:
    SetLocalDescriptionObserver(RTCPeerConnection* peerConnection)
        : SetLocalRemoteDescriptionObserver(peerConnection)
    {
    }

    bool isLocalDescription() override
    {
        return true;
    }
};

class SetRemoteDescriptionObserver : public SetLocalRemoteDescriptionObserver {
public:
    SetRemoteDescriptionObserver(RTCPeerConnection* peerConnection)
        : SetLocalRemoteDescriptionObserver(peerConnection)
    {
    }

    bool isRemoteDescription() override
    {
        return true;
    }
};

class GetStatsObserver : public ObserverBase {
    friend class RTCPeerConnection;

public:
    GetStatsObserver(RTCPeerConnection* peerConnection);

    void OnSuccess(Promise* promise,
                   const libwebrtc::vector<
                       libwebrtc::scoped_refptr<libwebrtc::MediaRTCStats>>
                       reports);

    void OnFailure(Promise* promise, const std::string& error);

    virtual bool isLocalDescription()
    {
        return false;
    }

    virtual bool isRemoteDescription()
    {
        return false;
    }
};

// ChainedPromiseManager guarantees that the operaoins are executed one by one
// in the order in which they were added.
class ChainedPromiseManager : public gc {
public:
    using ChainedOperation = std::pair<Promise*, std::function<void()>>;

    ChainedPromiseManager(RTCPeerConnection* peerConnection)
        : m_peerConnection(peerConnection)
    {
    }

    void AddChain(ChainedOperation chainedOperation);

private:
    RTCPeerConnection* m_peerConnection = nullptr;
    GCVector<ChainedOperation> m_chainedOperations;
    Promise* m_lastExecutedPromise = nullptr;
};

class RTCPeerConnection : public EventTarget {
    friend class ObserverBase;
    friend class PeerConnectionObserver;
    friend class CreateOfferAnswerObserver;
    friend class SetLocalRemoteDescriptionObserver;

public:
    RTCPeerConnection(ExecutionContext* executionContext,
                      RTCConfiguration configuration = RTCConfiguration());
    virtual ~RTCPeerConnection();
    void dispose();

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(RTCPeerConnection)
    virtual ExecutionContext* executionContext() const override;

    Promise* createOffer(RTCOfferOptions options = RTCOfferOptions());
    Promise* createAnswer(RTCAnswerOptions options = RTCAnswerOptions());

    Promise* setLocalDescription(RTCSessionDescriptionInit& description);
    Promise* setRemoteDescription(RTCSessionDescriptionInit& description);

    NULLABLE RTCSessionDescription* localDescription();
    NULLABLE RTCSessionDescription* currentLocalDescription();
    NULLABLE RTCSessionDescription* pendingLocalDescription();

    NULLABLE RTCSessionDescription* remoteDescription();
    NULLABLE RTCSessionDescription* currentRemoteDescription();
    NULLABLE RTCSessionDescription* pendingRemoteDescription();

    Promise* addIceCandidate(
        RTCIceCandidateInit candidate = RTCIceCandidateInit());

    String* signalingState();
    String* iceGatheringState();
    String* iceConnectionState();
    String* connectionState();

    static GCVector<RTCIceServer> getDefaultIceServers();

    void restartIce();
    RTCConfiguration getConfiguration();
    void setConfiguration(RTCConfiguration& configuration,
                          bool checkStatus = true);

    void close();

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(negotiationneeded);
    DECLARE_EVENT_LISTENER(icecandidate);
    DECLARE_EVENT_LISTENER(icecandidateerror);
    DECLARE_EVENT_LISTENER(signalingstatechange);
    DECLARE_EVENT_LISTENER(iceconnectionstatechange);
    DECLARE_EVENT_LISTENER(icegatheringstatechange);
    DECLARE_EVENT_LISTENER(connectionstatechange);
    DECLARE_EVENT_LISTENER(datachannel);
    DECLARE_EVENT_LISTENER(track);
#undef VIRTUAL
#undef OVERRIDE

    RTCSctpTransport* sctp();
    RTCDataChannel* createDataChannel(
        String* label,
        RTCDataChannelInit dataChannelDict = RTCDataChannelInit());

    GCVector<RTCRtpSender*> getSenders();
    GCVector<RTCRtpReceiver*> getReceivers();
    GCVector<RTCRtpTransceiver*> getTransceivers();

    RTCRtpSender* addTrack(MediaStreamTrack* track,
                           GCVector<MediaStream*>& streams);
    void removeTrack(RTCRtpSender* sender);
    RTCRtpTransceiver* addTransceiver(
        DOMStringOrMediaStreamTrack trackOrKind,
        RTCRtpTransceiverInit init = RTCRtpTransceiverInit());

    Promise* getStats(Optional<MediaStreamTrack*> selector = nullptr);

    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnection> backend();
    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory> factory()
    {
        return m_factory;
    }
    bool initializePeerConnection();
    bool initializePeerConnection(RTCConfiguration& configuration);

    ScriptObject createSessionDescriptionInitObject(RTCSdpType type,
                                                    String* sdp);
    RTCSdpType toRtcSdpType(std::string type);
    Optional<libwebrtc::RTCSessionDescription::SdpType> toSdpType(
        Optional<RTCSdpType> type);
    DOMException* toDomException(std::string type);

    bool isClosed();
    void removeDataChannel(RTCDataChannel* dataChannel);
    void didOpenDataChannel()
    {
        m_sctpEstablished = true;
    }
    void addStream(Optional<MediaStream*> stream);
    GCVector<MediaStream*> getRemoteStreams();
    MediaStream* remoteStream(
        libwebrtc::scoped_refptr<libwebrtc::RTCMediaStream> backend);

private:
    bool isDisposed()
    {
        return m_backend.get() == nullptr;
    }

    bool isValidRemoteState(RTCSdpType type);

    void releaseIfIdle();

    void setRtcSessionDescription(RTCSdpType type, const std::string& sdp,
                                  Promise* promise, bool isRemote);
    RTCRtpTransceiver* getOrCreateRTCRtpTransceiver(
        libwebrtc::scoped_refptr<libwebrtc::RTCRtpTransceiver>
            backendTransceiver);

    RTCRtpSender* getOrCreateRTCRtpSender(
        libwebrtc::scoped_refptr<libwebrtc::RTCRtpSender> sender);

    ExecutionContext* m_executionContext = nullptr;
    WebRtcManager* m_webRtcManager = nullptr;
    RTCConfiguration m_configuration;
    PeerConnectionObserver* m_peerConnectionObserver = nullptr;
    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnection> m_backend;
    // Keeps libwebrtc's threads alive until dispose() has released the
    // native objects this connection and its transceivers own, which can
    // happen in a finalizer after the window has dropped its factory.
    libwebrtc::scoped_refptr<libwebrtc::RTCPeerConnectionFactory> m_factory;
    CreateOfferObserver* m_createOfferObserver = nullptr;
    CreateAnswerObserver* m_createAnswerObserver = nullptr;
    SetLocalDescriptionObserver* m_setLocalDescriptionObserver = nullptr;
    SetRemoteDescriptionObserver* m_setRemoteDescriptionObserver = nullptr;
    GetStatsObserver* m_getStatsObserver = nullptr;
    String* m_lastCreatedOffer = String::emptyString;
    String* m_lastCreatedAnswer = String::emptyString;
    GCVector<RTCRtpTransceiver*> m_transceivers;
    GCVector<RTCDataChannel*> m_dataChannels;
    GCVector<MediaStream*> m_remoteStreams;
    bool m_closed = false;
    // A data channel has opened, so the SCTP association is up.
    bool m_sctpEstablished = false;
    // Promises handed to libwebrtc plus callbacks posted from its threads;
    // both hold raw pointers to this connection and its observers.
    std::atomic<size_t> m_nativeCallbacks{ 0 };

    String* m_signalingState = String::emptyString;
    String* m_iceGatheringState = String::emptyString;
    String* m_iceConnectionState = String::emptyString;
    String* m_connectionState = String::emptyString;

    ChainedPromiseManager* m_chainedPromiseManager = nullptr;
};
} // namespace Starfish

#endif
#endif
