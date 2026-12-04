/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishMediaStreamAudioDestinationNode__
#define __StarfishMediaStreamAudioDestinationNode__

#include "core/modules/webaudio/AudioNode.h"
#include "core/modules/mediastream/MediaStreamTrack.h"

namespace Starfish {
class AudioContext;
class MediaStream;
class MediaStreamAudioSource;

// The audio track of a MediaStreamAudioDestinationNode's stream: it carries
// what the node renders.
class WebAudioMediaStreamTrack final : public MediaStreamTrack {
public:
    WebAudioMediaStreamTrack(ExecutionContext* executionContext,
                             MediaStreamAudioSource* source);
    ~WebAudioMediaStreamTrack() override;

    Optional<MediaStreamAudioSource*> audioSource() override
    {
        return m_source;
    }
    void setEnabled(bool enabled) override;

protected:
    void stopSource() override;

private:
    MediaStreamAudioSource* m_source;
};

class MediaStreamAudioDestinationNode : public AudioNode {
public:
    MediaStreamAudioDestinationNode(ExecutionContext* executionContext,
                                    AudioContext* context,
                                    AudioNodeOptions options = {});

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaStreamAudioDestinationNode)
    DEFINE_GETTER(MediaStream*, stream)

private:
    MediaStream* m_stream{ nullptr };
};
} // namespace Starfish
#endif
#endif
