/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)
#ifndef __StarfishMediaStreamAudioHandlers__
#define __StarfishMediaStreamAudioHandlers__

#include "core/modules/webaudio/render/AudioGraph.h"

#include <atomic>
#include <memory>
#include <mutex>

namespace Starfish {

// The PCM of a MediaStreamAudioDestinationNode's track. Its handler writes
// each rendered quantum; MediaStream(Track)AudioSourceNodes of any
// AudioContext read it on their own render threads. Native-only and
// refcounted: the track and every handler hold one reference, so neither
// side retains a GC-managed object across the render boundary.
class MediaStreamAudioSource {
public:
    explicit MediaStreamAudioSource(double sampleRate);
    void retain();
    void release();

    // https://w3c.github.io/mediacapture-main/#dom-mediastreamtrack-enabled
    // A disabled or ended track renders silence.
    void setEnabled(bool enabled);
    void setEnded();
    bool ended() const
    {
        return m_ended.load(std::memory_order_relaxed);
    }
    size_t channels() const;

    void write(const AudioBus& bus, size_t frames);

    // A reader's position in the written frames, at the source's rate.
    struct Cursor {
        double position{ 0 };
        bool started{ false };
    };
    // Reads |frames| frames at |outputRate| into |out|, resampling linearly
    // when the rates differ. A reader that falls behind the bounded buffer
    // restarts one read behind the writer; one that catches up with it
    // renders silence until the writer is ahead again.
    void read(Cursor& cursor, AudioBus& out, size_t frames, double outputRate);

private:
    ~MediaStreamAudioSource() = default;

    // About 85 ms at 48 kHz: absorbs the scheduling jitter between two
    // contexts' render threads. Allocated on the first audible quantum.
    static constexpr size_t RingFrames = 4096;

    std::atomic<unsigned> m_references{ 1 };
    std::atomic<bool> m_enabled{ true };
    std::atomic<bool> m_ended{ false };
    mutable std::mutex m_mutex;
    std::unique_ptr<float[]> m_ring;
    size_t m_ringChannels{ 0 };
    // Read without the lock: the render thread sizes its output by it.
    std::atomic<size_t> m_channels{ 1 };
    uint64_t m_written{ 0 };
    double m_sampleRate;
};

// https://webaudio.github.io/web-audio-api/#MediaStreamAudioDestinationNode
class MediaStreamDestinationHandler final : public AudioHandler {
public:
    explicit MediaStreamDestinationHandler(MediaStreamAudioSource* source);
    ~MediaStreamDestinationHandler() override;

protected:
    void process(uint64_t frameStart, size_t frames) override;

private:
    MediaStreamAudioSource* m_source;
};

// https://webaudio.github.io/web-audio-api/#MediaStreamAudioSourceNode
// https://webaudio.github.io/web-audio-api/#MediaStreamTrackAudioSourceNode
class MediaStreamSourceHandler final : public AudioHandler {
public:
    // Without a source (a track whose audio this engine cannot render) the
    // node outputs a single channel of silence.
    MediaStreamSourceHandler(double sampleRate,
                             Optional<MediaStreamAudioSource*> source);
    ~MediaStreamSourceHandler() override;
    // A live track keeps producing audio without any input.
    bool hasPendingOutput() const override
    {
        return m_source && !m_source->ended();
    }
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    bool isActivelyProcessing(uint64_t) const override
    {
        return hasPendingOutput();
    }
#endif

protected:
    void process(uint64_t frameStart, size_t frames) override;

private:
    Optional<MediaStreamAudioSource*> m_source;
    MediaStreamAudioSource::Cursor m_cursor;
    double m_sampleRate;
};

} // namespace Starfish

#endif
#endif
