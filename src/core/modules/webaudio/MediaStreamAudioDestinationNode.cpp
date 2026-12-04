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
#include "core/modules/webaudio/MediaStreamAudioDestinationNode.h"

#include "core/dom/ExecutionContext.h"
#include "core/modules/mediastream/MediaStream.h"
#include "core/modules/webaudio/AudioContext.h"
#include "core/modules/webaudio/render/MediaStreamAudioHandlers.h"

namespace Starfish {

WebAudioMediaStreamTrack::WebAudioMediaStreamTrack(
    ExecutionContext* executionContext, MediaStreamAudioSource* source)
    : MediaStreamTrack(executionContext, Kind::Audio)
    , m_source(source)
{
    m_source->retain();
}

WebAudioMediaStreamTrack::~WebAudioMediaStreamTrack()
{
    m_source->release();
}

void WebAudioMediaStreamTrack::setEnabled(bool enabled)
{
    MediaStreamTrack::setEnabled(enabled);
    m_source->setEnabled(enabled);
}

void WebAudioMediaStreamTrack::stopSource()
{
    m_source->setEnded();
}

MediaStreamAudioDestinationNode::MediaStreamAudioDestinationNode(
    ExecutionContext* executionContext, AudioContext* context,
    AudioNodeOptions options)
    : AudioNode(executionContext, context)
{
    AudioGraphLock graphLock(context->graph());
    m_numberOfInputs = 1;
    m_numberOfOutputs = 0;
    m_channelCount = 2;
    m_channelCountMode = ChannelCountMode::Explicit;
    MediaStreamAudioSource* source =
        new MediaStreamAudioSource(context->sampleRate());
    // The track and the handler hold their own references.
    WebAudioMediaStreamTrack* track =
        new WebAudioMediaStreamTrack(executionContext, source);
    source->release();
    m_handler = context->addHandler(std::unique_ptr<AudioHandler>(
        new MediaStreamDestinationHandler(source)));
    // Nothing downstream pulls this node: render it every quantum, as an
    // analyser is.
    context->graph()->registerAnalysisHandler(m_handler);
    m_stream = new MediaStream(executionContext);
    m_stream->addTrack(track);
    applyOptions(options);
}

ScriptBindingInstance* MediaStreamAudioDestinationNode::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

} // namespace Starfish

#endif
