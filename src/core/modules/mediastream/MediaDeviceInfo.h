/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd. All rights reserved.
 *
 * This library is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#if defined(STARFISH_ENABLE_WEBAUDIO)

#ifndef __StarfishMediaDeviceInfo__
#define __StarfishMediaDeviceInfo__

#include "binding/ScriptWrappable.h"

namespace Starfish {
class ExecutionContext;

// https://w3c.github.io/mediacapture-main/#device-info
class MediaDeviceInfo : public ScriptWrappable {
public:
    MediaDeviceInfo(ExecutionContext* executionContext, const char* kind,
                    const char* deviceId);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MediaDeviceInfo)
    DEFINE_GETTER(String*, deviceId)
    DEFINE_GETTER(String*, kind)
    // Labels and groups identify hardware; none is exposed.
    String* label() const
    {
        return String::emptyString;
    }
    String* groupId() const
    {
        return String::emptyString;
    }
    ScriptObject toJSON();

private:
    ExecutionContext* m_executionContext;
    String* m_deviceId;
    String* m_kind;
};
} // namespace Starfish
#endif
#endif
