/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#include "StarfishConfig.h"
#include "core/modules/webaudio/render/MediaStreamAudioHandlers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace Starfish {

MediaStreamAudioSource::MediaStreamAudioSource(double sampleRate)
    : m_sampleRate(sampleRate)
{
}

void MediaStreamAudioSource::retain()
{
    m_references.fetch_add(1, std::memory_order_relaxed);
}

void MediaStreamAudioSource::release()
{
    if (m_references.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        delete this;
    }
}

void MediaStreamAudioSource::setEnabled(bool enabled)
{
    m_enabled.store(enabled, std::memory_order_relaxed);
}

void MediaStreamAudioSource::setEnded()
{
    m_ended.store(true, std::memory_order_relaxed);
    // An ended track never produces audio again.
    std::lock_guard<std::mutex> lock(m_mutex);
    m_ring.reset();
    m_ringChannels = 0;
}

size_t MediaStreamAudioSource::channels() const
{
    return m_channels.load(std::memory_order_relaxed);
}

void MediaStreamAudioSource::write(const AudioBus& bus, size_t frames)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (ended()) {
        return;
    }
    const size_t channels = bus.channels();
    m_channels.store(channels, std::memory_order_relaxed);
    if (bus.isSilent() && !m_ring) {
        m_written += frames;
        return;
    }
    if (m_ringChannels < channels) {
        // Render-thread allocation, once per channel-count increase. Without
        // memory the track stays silent rather than stopping the graph.
        float* ring = new (std::nothrow) float[channels * RingFrames]();
        m_ring.reset(ring);
        m_ringChannels = ring ? channels : 0;
        if (!ring) {
            m_written += frames;
            return;
        }
    }
    // renderSizeHint allows a quantum of up to six seconds; the ring keeps
    // the newest RingFrames of one that is longer.
    // shortcut: such a quantum is not carried whole, so readers render
    // silence (read()); size the ring by the quantum if a page needs it.
    const size_t skipped = frames > RingFrames ? frames - RingFrames : 0;
    m_written += skipped;
    frames -= skipped;
    const size_t start = static_cast<size_t>(m_written % RingFrames);
    const size_t first = std::min(frames, RingFrames - start);
    for (size_t channel = 0; channel < channels; channel++) {
        float* ring = m_ring.get() + channel * RingFrames;
        if (bus.isSilent()) {
            std::fill(ring + start, ring + start + first, 0.0f);
            std::fill(ring, ring + (frames - first), 0.0f);
            continue;
        }
        const float* source = bus.channel(channel) + skipped;
        std::memcpy(ring + start, source, first * sizeof(float));
        std::memcpy(ring, source + first, (frames - first) * sizeof(float));
    }
    m_written += frames;
}

void MediaStreamAudioSource::read(Cursor& cursor, AudioBus& out, size_t frames,
                                  double outputRate)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_ring || ended() || !m_enabled.load(std::memory_order_relaxed)) {
        cursor.started = false;
        return;
    }
    const double step = m_sampleRate / outputRate;
    // Source frames this read spans, plus the neighbour interpolation reads.
    const double span = frames * step + (step == 1 ? 0 : 1);
    // A read the ring cannot hold (a long quantum, or a far higher source
    // rate) would wrap onto itself: silence instead.
    if (!(span <= RingFrames)) {
        cursor.started = false;
        return;
    }
    const double written = static_cast<double>(m_written);
    if (!cursor.started || written - cursor.position > RingFrames - span) {
        if (written < span) {
            cursor.started = false;
            return;
        }
        cursor.position = written - std::ceil(span);
        cursor.started = true;
    } else if (cursor.position + span > written) {
        // The writer has not produced these frames yet, or has stopped
        // (its context is suspended or closed, or its node is gone):
        // silence, and resume from here once it writes again. Rewinding
        // would replay the last quantum for as long as the stall lasts.
        return;
    }
    const size_t channels = std::min(out.channels(), m_ringChannels);
    for (size_t channel = 0; channel < channels; channel++) {
        const float* ring = m_ring.get() + channel * RingFrames;
        float* destination = out.channel(channel);
        for (size_t frame = 0; frame < frames; frame++) {
            const double position = cursor.position + frame * step;
            const uint64_t index = static_cast<uint64_t>(position);
            const float fraction = static_cast<float>(position - index);
            const float sample = ring[index % RingFrames];
            if (fraction == 0) {
                destination[frame] = sample;
                continue;
            }
            const float next = ring[(index + 1) % RingFrames];
            destination[frame] = sample + (next - sample) * fraction;
        }
    }
    cursor.position += frames * step;
    out.setSilent(false);
}

MediaStreamDestinationHandler::MediaStreamDestinationHandler(
    MediaStreamAudioSource* source)
    : AudioHandler(1, 0, 0)
    , m_source(source)
{
    m_source->retain();
    input(0).configure(2, AudioInputChannelMode::Explicit, true);
}

MediaStreamDestinationHandler::~MediaStreamDestinationHandler()
{
    m_source->release();
}

void MediaStreamDestinationHandler::process(uint64_t, size_t frames)
{
    m_source->write(input(0).bus(), frames);
}

MediaStreamSourceHandler::MediaStreamSourceHandler(
    double sampleRate, Optional<MediaStreamAudioSource*> source)
    : AudioHandler(0, 1, 1)
    , m_source(source)
    , m_sampleRate(sampleRate)
{
    if (m_source) {
        m_source->retain();
    }
}

MediaStreamSourceHandler::~MediaStreamSourceHandler()
{
    if (m_source) {
        m_source->release();
    }
}

void MediaStreamSourceHandler::process(uint64_t, size_t frames)
{
    // https://webaudio.github.io/web-audio-api/#MediaStreamAudioSourceNode
    // "The number of channels of the output corresponds to the number of
    // channels of the MediaStreamTrack. When the MediaStreamTrack ends, this
    // AudioNode outputs one channel of silence."
    if (!m_source || m_source->ended()) {
        output(0).configureChannels(1);
        return;
    }
    output(0).configureChannels(m_source->channels());
    m_source->read(m_cursor, output(0).bus(), frames, m_sampleRate);
}

} // namespace Starfish

#endif
