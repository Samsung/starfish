/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO) && defined(STARFISH_ENABLE_CANVAS)

#ifndef __StarfishCanvasCaptureMediaStreamTrack__
#define __StarfishCanvasCaptureMediaStreamTrack__

#include "core/modules/mediastream/MediaStreamTrack.h"

namespace Starfish {
class HTMLCanvasElement;

// https://w3c.github.io/mediacapture-fromelement/#the-canvascapturemediastreamtrack
// The video track of HTMLCanvasElement.captureStream(). Nothing in the engine
// consumes canvas frames (a media element cannot play a canvas stream, and
// WebRTC tracks need a libwebrtc source), so the track captures none: it
// exists so pages can build and inspect such a stream.
class CanvasCaptureMediaStreamTrack final : public MediaStreamTrack {
public:
    CanvasCaptureMediaStreamTrack(ExecutionContext* executionContext,
                                  HTMLCanvasElement* canvas)
        : MediaStreamTrack(executionContext, Kind::Video)
        , m_canvas(canvas)
    {
    }

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(CanvasCaptureMediaStreamTrack)
    DEFINE_GETTER(HTMLCanvasElement*, canvas)
    // No frame sink exists to hand a frame to.
    void requestFrame()
    {
    }

private:
    HTMLCanvasElement* m_canvas;
};
} // namespace Starfish
#endif
#endif
