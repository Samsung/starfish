/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishMediaStreamAudioSourceNode__
#define __StarfishMediaStreamAudioSourceNode__

#include "core/modules/webaudio/AudioNode.h"

namespace Starfish {
class AudioContext;
class MediaStream;
class MediaStreamTrack;

struct MediaStreamAudioSourceOptions {
    DEFINE_GETTER_SETTER(MediaStream*, mediaStream, MediaStream);

    MediaStream* m_mediaStream{ nullptr };
};

class MediaStreamAudioSourceNode : public AudioNode {
public:
    MediaStreamAudioSourceNode(ExecutionContext* executionContext,
                               AudioContext* context,
                               MediaStreamAudioSourceOptions options);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaStreamAudioSourceNode)
    DEFINE_GETTER(MediaStream*, mediaStream)

    // Shared with MediaStreamTrackAudioSourceNode: the render handler that
    // plays |track|.
    static AudioHandler* addSourceHandler(AudioContext* context,
                                          MediaStreamTrack* track);

private:
    MediaStream* m_mediaStream{ nullptr };
    // [[input track]]: kept even if it is removed from m_mediaStream.
    MediaStreamTrack* m_inputTrack{ nullptr };
};
} // namespace Starfish
#endif
#endif
