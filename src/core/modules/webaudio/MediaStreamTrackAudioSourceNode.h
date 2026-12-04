/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishMediaStreamTrackAudioSourceNode__
#define __StarfishMediaStreamTrackAudioSourceNode__

#include "core/modules/webaudio/AudioNode.h"

namespace Starfish {
class AudioContext;
class MediaStreamTrack;

struct MediaStreamTrackAudioSourceOptions {
    DEFINE_GETTER_SETTER(MediaStreamTrack*, mediaStreamTrack, MediaStreamTrack);

    MediaStreamTrack* m_mediaStreamTrack{ nullptr };
};

class MediaStreamTrackAudioSourceNode : public AudioNode {
public:
    MediaStreamTrackAudioSourceNode(ExecutionContext* executionContext,
                                    AudioContext* context,
                                    MediaStreamTrackAudioSourceOptions options);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaStreamTrackAudioSourceNode)

private:
    MediaStreamTrack* m_track{ nullptr };
};
} // namespace Starfish
#endif
#endif
