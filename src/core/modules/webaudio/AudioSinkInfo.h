/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishAudioSinkInfo__
#define __StarfishAudioSinkInfo__

#include "binding/ScriptWrappable.h"

namespace Starfish {
class ExecutionContext;

struct AudioSinkOptions {
    DEFINE_GETTER_SETTER(String*, type, Type)
    String* m_type{ String::emptyString };
};

// https://webaudio.github.io/web-audio-api/#AudioSinkInfo
// The sink of a context that renders without an output device.
class AudioSinkInfo : public ScriptWrappable {
public:
    explicit AudioSinkInfo(ExecutionContext* executionContext);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(AudioSinkInfo)
    String* type() const
    {
        return m_type;
    }

private:
    ExecutionContext* m_executionContext;
    // AudioSinkType has the single value "none".
    String* m_type;
};
} // namespace Starfish
#endif
#endif
