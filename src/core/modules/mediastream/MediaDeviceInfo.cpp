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

#include "core/modules/mediastream/MediaDeviceInfo.h"

#include "core/dom/ExecutionContext.h"

namespace Starfish {

MediaDeviceInfo::MediaDeviceInfo(ExecutionContext* executionContext,
                                 const char* kind, const char* deviceId)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_deviceId(String::createASCIIString(deviceId, strlen(deviceId)))
    , m_kind(String::createASCIIString(kind, strlen(kind)))
{
}

ScriptBindingInstance* MediaDeviceInfo::scriptBindingInstance()
{
    return m_executionContext->scriptBindingInstance();
}

ScriptObject MediaDeviceInfo::toJSON()
{
    ScriptBindingInstance* instance = scriptBindingInstance();
    ScriptObject result = createEmptyScriptObject(instance);
    auto set = [&](const char* name, String* value) {
        setScriptObjectProperty(
            instance, result,
            createScriptValue(String::createASCIIString(name, strlen(name))),
            createScriptValue(value));
    };
    set("deviceId", m_deviceId);
    set("kind", m_kind);
    set("label", label());
    set("groupId", groupId());
    return result;
}

} // namespace Starfish

#endif
