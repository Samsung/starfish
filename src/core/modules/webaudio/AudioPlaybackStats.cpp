/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/modules/webaudio/AudioPlaybackStats.h"

#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/profiling/Profiling.h"
#include "core/modules/webaudio/AudioContext.h"
#include "core/modules/webaudio/render/AudioGraph.h"

#include <algorithm>

namespace Starfish {

AudioPlaybackStats::AudioPlaybackStats(AudioContext* context)
    : ScriptWrappable(this)
    , m_context(context)
{
}

ScriptBindingInstance* AudioPlaybackStats::scriptBindingInstance()
{
    return m_context->scriptBindingInstance();
}

// The latency of the frame playing now: the context's processing delay plus
// the output device's.
double AudioPlaybackStats::currentLatency() const
{
    return m_context->baseLatency() + m_context->outputLatency();
}

// https://webaudio.github.io/web-audio-api/#update-audio-stats
// Run lazily on access rather than from a timer: "The values returned by the
// API MUST not be updated more than once per second", and script must not see
// them change within one execution cycle, so a read holds the snapshot until
// the next microtask checkpoint.
void AudioPlaybackStats::maybeUpdate()
{
    if (m_snapshotHeld) {
        return;
    }
    m_snapshotHeld = true;
    enqueueMicrotask(
        scriptBindingInstance(),
        [](void* data) {
            static_cast<AudioPlaybackStats*>(data)->m_snapshotHeld = false;
        },
        this);

    const uint64_t nowUs = longTickCount();
    if (m_lastUpdateUs && nowUs - m_lastUpdateUs < 1000000) {
        return;
    }
    if (m_context->renderingQueue()->state() != AudioContextState::Running) {
        return;
    }
    // "If document is fully active and document's visibility state is
    // "visible", set canUpdate to true." Microphone permission, the other
    // way to enable updates, cannot be granted without getUserMedia().
    Document* document = m_context->executionContext()->document();
    if (!document->isFullyActive() || document->hidden()) {
        return;
    }
    m_lastUpdateUs = nowUs;
    AudioGraph* graph = m_context->graph();
    m_underrunDuration = graph->underrunDuration();
    m_underrunEvents = graph->underrunEvents();
    m_totalDuration = m_underrunDuration + m_context->currentTime();
    const double latency = currentLatency();
    if (!m_latencySamples) {
        m_minimumLatency = latency;
        m_maximumLatency = latency;
    } else {
        m_minimumLatency = std::min(m_minimumLatency, latency);
        m_maximumLatency = std::max(m_maximumLatency, latency);
    }
    m_latencySum += latency;
    m_latencySamples++;
    m_averageLatency = m_latencySum / m_latencySamples;
}

double AudioPlaybackStats::underrunDuration()
{
    maybeUpdate();
    return m_underrunDuration;
}

uint32_t AudioPlaybackStats::underrunEvents()
{
    maybeUpdate();
    return m_underrunEvents;
}

double AudioPlaybackStats::totalDuration()
{
    maybeUpdate();
    return m_totalDuration;
}

double AudioPlaybackStats::averageLatency()
{
    maybeUpdate();
    return m_averageLatency;
}

double AudioPlaybackStats::minimumLatency()
{
    maybeUpdate();
    return m_minimumLatency;
}

double AudioPlaybackStats::maximumLatency()
{
    maybeUpdate();
    return m_maximumLatency;
}

// https://webaudio.github.io/web-audio-api/#dom-audioplaybackstats-resetlatency
void AudioPlaybackStats::resetLatency()
{
    maybeUpdate();
    // "the playback latency of the last frame played by [[audio context]],
    // or 0 if no frames have been played out yet."
    const double latency =
        m_context->graph()->renderedFrames() ? currentLatency() : 0;
    m_averageLatency = latency;
    m_minimumLatency = latency;
    m_maximumLatency = latency;
    m_latencySum = latency;
    m_latencySamples = 1;
}

ScriptObject AudioPlaybackStats::toJSON()
{
    maybeUpdate();
    ScriptBindingInstance* instance = scriptBindingInstance();
    ScriptObject result = createEmptyScriptObject(instance);
    auto set = [&](String* name, double value) {
        setScriptObjectProperty(instance, result, createScriptValue(name),
                                createScriptValue(value));
    };
    set(String::createASCIIString("underrunDuration"), m_underrunDuration);
    set(String::createASCIIString("underrunEvents"), m_underrunEvents);
    set(String::createASCIIString("totalDuration"), m_totalDuration);
    set(String::createASCIIString("averageLatency"), m_averageLatency);
    set(String::createASCIIString("minimumLatency"), m_minimumLatency);
    set(String::createASCIIString("maximumLatency"), m_maximumLatency);
    return result;
}

} // namespace Starfish

#endif
