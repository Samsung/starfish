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

#include "core/modules/webaudio/AudioSinkInfo.h"

#include "core/dom/ExecutionContext.h"

namespace Starfish {

AudioSinkInfo::AudioSinkInfo(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_type(String::createASCIIString("none"))
{
}

ScriptBindingInstance* AudioSinkInfo::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

} // namespace Starfish

#endif
