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
#include "core/modules/webaudio/MediaStreamAudioSourceNode.h"

#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/webaudio/AudioContext.h"
#include "core/modules/webaudio/render/MediaStreamAudioHandlers.h"

namespace Starfish {

MediaStreamAudioSourceNode::MediaStreamAudioSourceNode(
    ExecutionContext* executionContext, AudioContext* context,
    MediaStreamAudioSourceOptions options)
    : AudioNode(executionContext, context)
{
    AudioGraphLock graphLock(context->graph());
    // 1-2. The stream's audio tracks; none is an InvalidStateError.
    GCVector<MediaStreamTrack*> tracks =
        options.mediaStream()->getAudioTracks();
    if (tracks.empty()) {
        throw new DOMException(executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "The MediaStream has no audio track");
    }
    // 3, 5. [[input track]] is the first of them ordered by id.
    MediaStreamTrack* inputTrack = tracks[0];
    for (MediaStreamTrack* track : tracks) {
        if (track->id()->compare(inputTrack->id()) < 0) {
            inputTrack = track;
        }
    }
    m_mediaStream = options.mediaStream();
    m_inputTrack = inputTrack;
    m_numberOfInputs = 0;
    m_numberOfOutputs = 1;
    m_handler = addSourceHandler(context, inputTrack);
}

AudioHandler* MediaStreamAudioSourceNode::addSourceHandler(
    AudioContext* context, MediaStreamTrack* track)
{
    return context->addHandler(
        std::unique_ptr<AudioHandler>(new MediaStreamSourceHandler(
            context->sampleRate(), track->audioSource())));
}

ScriptBindingInstance* MediaStreamAudioSourceNode::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

} // namespace Starfish

#endif
