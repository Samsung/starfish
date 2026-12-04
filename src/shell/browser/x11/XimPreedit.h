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

#ifndef __StarfishShellBrowserXimPreedit__
#define __StarfishShellBrowserXimPreedit__

#include "ShellConfig.h"

#if defined(SHELL_ENABLE_BROWSER)

#include <X11/Xlib.h>

#include <string>

namespace StarfishShell {

// Applies an XIM preedit draw callback to the composition text the client
// keeps for the input method. Returns false when the text is as it was.
bool applyPreeditDraw(std::wstring& preedit,
                      const XIMPreeditDrawCallbackStruct& draw);

} // namespace StarfishShell

#endif

#endif
