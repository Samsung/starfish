/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/page/PluginArray.h"
#include "core/dom/Document.h"

namespace Starfish {

Plugin::Plugin(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

ScriptBindingInstance* Plugin::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

MimeType::MimeType(Document* document, Plugin* enabledPlugin)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
    , m_enabledPlugin(enabledPlugin)
{
}

ScriptBindingInstance* MimeType::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

PluginArray::PluginArray(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

ScriptBindingInstance* PluginArray::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

MimeTypeArray::MimeTypeArray(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

ScriptBindingInstance* MimeTypeArray::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}
} // namespace Starfish
