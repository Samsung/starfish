/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO) && defined(STARFISH_ENABLE_CANVAS)

#include "StarfishConfig.h"
#include "Starfish.h"

#include "core/modules/mediastream/CanvasCaptureMediaStreamTrack.h"

namespace Starfish {

ScriptBindingInstance* CanvasCaptureMediaStreamTrack::scriptBindingInstance()
{
    return MediaStreamTrack::scriptBindingInstance();
}

} // namespace Starfish

#endif
