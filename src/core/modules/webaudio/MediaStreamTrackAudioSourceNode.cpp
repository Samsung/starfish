/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/modules/webaudio/render/AudioGraph.h"
#include "core/modules/webaudio/MediaStreamTrackAudioSourceNode.h"

#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/mediastream/MediaStreamTrack.h"
#include "core/modules/webaudio/AudioContext.h"
#include "core/modules/webaudio/MediaStreamAudioSourceNode.h"

namespace Starfish {

MediaStreamTrackAudioSourceNode::MediaStreamTrackAudioSourceNode(
    ExecutionContext* executionContext, AudioContext* context,
    MediaStreamTrackAudioSourceOptions options)
    : AudioNode(executionContext, context)
{
    AudioGraphLock graphLock(context->graph());
    // 1. If the mediaStreamTrack's kind is not "audio", throw an
    // InvalidStateError.
    if (options.mediaStreamTrack()->kind() != MediaStreamTrack::Kind::Audio) {
        throw new DOMException(executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "The MediaStreamTrack is not an audio track");
    }
    m_track = options.mediaStreamTrack();
    m_numberOfInputs = 0;
    m_numberOfOutputs = 1;
    m_handler = MediaStreamAudioSourceNode::addSourceHandler(context, m_track);
}

ScriptBindingInstance* MediaStreamTrackAudioSourceNode::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

} // namespace Starfish

#endif
