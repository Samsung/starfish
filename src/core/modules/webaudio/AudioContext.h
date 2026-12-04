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

#ifndef __StarfishAudioContext__
#define __StarfishAudioContext__

#include "core/dom/EventTarget.h"
#include "binding/ScriptWrappable.h"

#include "core/modules/webaudio/BaseAudioContext.h"
#include "core/modules/message_loop/Timer.h"
#include "binding/generated/doubleOrAudioContextLatencyCategoryUnion.h"
#include "binding/generated/AudioContextRenderSizeCategoryOrunsignedlongUnion.h"
#include "core/modules/webaudio/AudioSinkInfo.h"
#include "binding/generated/DOMStringOrAudioSinkOptionsUnion.h"
#include "binding/generated/DOMStringOrAudioSinkInfoUnion.h"

namespace Starfish {
class ExecutionContext;
class AudioPlaybackStats;
class AudioSinkInfo;
class HTMLMediaElement;
class MediaElementAudioSourceNode;
class MediaStream;
class MediaStreamAudioDestinationNode;
class MediaStreamAudioSourceNode;
class MediaStreamTrack;
class MediaStreamTrackAudioSourceNode;

struct AudioContextOptions {
    DEFINE_GETTER(float, sampleRate)
    DEFINE_GETTER_SETTER(doubleOrAudioContextLatencyCategory, latencyHint,
                         LatencyHint)
    DEFINE_GETTER_SETTER(AudioContextRenderSizeCategoryOrunsignedlong,
                         renderSizeHint, RenderSizeHint)
    // None when the member is absent.
    DEFINE_GETTER_SETTER(DOMStringOrAudioSinkOptions, sinkId, SinkId)

    void setSampleRate(float value)
    {
        m_sampleRate = value;
        m_hasSampleRate = true;
    }

    bool hasSampleRate() const
    {
        return m_hasSampleRate;
    }

    float m_sampleRate{ 0 };
    bool m_hasSampleRate{ false };
    doubleOrAudioContextLatencyCategory m_latencyHint =
        doubleOrAudioContextLatencyCategory::createAudioContextLatencyCategory(
            String::createASCIIString("interactive"));
    DOMStringOrAudioSinkOptions m_sinkId;
    AudioContextRenderSizeCategoryOrunsignedlong m_renderSizeHint =
        AudioContextRenderSizeCategoryOrunsignedlong::
            createAudioContextRenderSizeCategory(
                String::createASCIIString("default"));
};

struct AudioTimestamp {
    double contextTime() const
    {
        return m_contextTime;
    }
    void setContextTime(double value)
    {
        m_contextTime = value;
    }
    double performanceTime() const
    {
        return m_performanceTime;
    }
    void setPerformanceTime(double value)
    {
        m_performanceTime = value;
    }

private:
    double m_contextTime{ 0 };
    double m_performanceTime{ 0 };
};

class AudioContext : public BaseAudioContext {
public:
    AudioContext(ExecutionContext* executionContext,
                 AudioContextOptions contextOptions = AudioContextOptions());

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(AudioContext);

    MediaElementAudioSourceNode* createMediaElementSource(
        HTMLMediaElement* mediaElement);
    MediaStreamAudioSourceNode* createMediaStreamSource(
        MediaStream* mediaStream);
    MediaStreamTrackAudioSourceNode* createMediaStreamTrackSource(
        MediaStreamTrack* mediaStreamTrack);
    MediaStreamAudioDestinationNode* createMediaStreamDestination();

    Promise* close();
    Promise* suspend();
    Promise* resume();
    // Returns whether pending promises were rejected, so the caller can run
    // their reactions before the realm is torn down.
    bool shutdownForNavigation();
    double baseLatency() const;
    double outputLatency() const;
    AudioTimestamp getOutputTimestamp() const;
    AudioPlaybackStats* playbackStats();
    DOMStringOrAudioSinkInfo sinkId() const;
    Promise* setSinkId(DOMStringOrAudioSinkOptions sinkId);

#define VIRTUAL
#define OVERRIDE
    // https://webaudio.github.io/web-audio-api/#dom-audiocontext-onerror
    // Fired only for a constructor sinkId that names no output device: a
    // context without a working output device renders on a silent clock
    // instead of failing to acquire it, and device loss is not reported.
    DECLARE_EVENT_LISTENER(error);
    DECLARE_EVENT_LISTENER(sinkchange);
#undef VIRTUAL
#undef OVERRIDE

#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    void renderOnMainThread() override;
#endif

protected:
    void didRegisterScheduledSource() override;
    void didRegisterScriptProcessor() override;

private:
    bool startRealtime();
    void stopRealtime();
    void renderRealtime();
    void updateRealtimeTimer();
    void queuePromiseMessage(Promise* promise, MessageQueueFunction message);
    bool takePendingPromise(Promise* promise);
    void resolvePendingPromise(Promise* promise);

    size_t m_realtimeTimer{ TimerInvalidID };
    // https://webaudio.github.io/web-audio-api/#dom-baseaudiocontext-pending-promises-slot
    GCVector<Promise*> m_pendingPromises;
    AudioTimestamp m_lastOutputTimestamp;
    Optional<AudioPlaybackStats*> m_playbackStats;
    // https://webaudio.github.io/web-audio-api/#dom-audiocontext-sink-id-slot
    // [[sink ID]]: the AudioSinkInfo of a context without an output device,
    // else the device identifier ("" for the default device).
    Optional<AudioSinkInfo*> m_sinkInfo;
    String* m_sinkId{ String::emptyString };
    // Whether rendering opens an output device. Follows a sink change at
    // once, ahead of [[sink ID]], which script sees change in a later task.
    bool m_outputToDevice{ true };
};
} // namespace Starfish
#endif
#endif
