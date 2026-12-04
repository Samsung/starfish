/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishAudioPlaybackStats__
#define __StarfishAudioPlaybackStats__

#include "binding/ScriptWrappable.h"

namespace Starfish {
class AudioContext;

// https://webaudio.github.io/web-audio-api/#AudioPlaybackStats
class AudioPlaybackStats : public ScriptWrappable {
public:
    explicit AudioPlaybackStats(AudioContext* context);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(AudioPlaybackStats)

    double underrunDuration();
    uint32_t underrunEvents();
    double totalDuration();
    double averageLatency();
    double minimumLatency();
    double maximumLatency();
    void resetLatency();
    ScriptObject toJSON();

private:
    void maybeUpdate();
    double currentLatency() const;

    AudioContext* m_context;
    double m_underrunDuration{ 0 };
    double m_totalDuration{ 0 };
    double m_averageLatency{ 0 };
    double m_minimumLatency{ 0 };
    double m_maximumLatency{ 0 };
    // Sum and count of the latencies sampled over the tracked interval.
    double m_latencySum{ 0 };
    uint64_t m_lastUpdateUs{ 0 };
    uint32_t m_latencySamples{ 0 };
    uint32_t m_underrunEvents{ 0 };
    // Set while the current task or microtask has read the stats.
    bool m_snapshotHeld{ false };
};
} // namespace Starfish
#endif
#endif
