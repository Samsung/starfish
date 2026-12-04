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

#include "ShellConfig.h"

#if defined(SHELL_ENABLE_BROWSER)

#include "browser/x11/XimPreedit.h"

#include <algorithm>
#include <cstdlib>

namespace StarfishShell {

// https://www.x.org/releases/current/doc/libX11/libX11/libX11.html#Preedit_Draw_Callback
bool applyPreeditDraw(std::wstring& preedit,
                      const XIMPreeditDrawCallbackStruct& draw)
{
    std::wstring inserted;
    if (const XIMText* text = draw.text) {
        // A text without a string only changes how the characters it
        // covers are highlighted; no text is the way to delete them.
        if (text->encoding_is_wchar) {
            if (!text->string.wide_char) {
                return false;
            }
            inserted.assign(text->string.wide_char, text->length);
        } else {
            if (!text->string.multi_byte) {
                return false;
            }
            inserted.resize(text->length);
            size_t length =
                mbstowcs(&inserted[0], text->string.multi_byte, text->length);
            if (length == static_cast<size_t>(-1)) {
                return false;
            }
            inserted.resize(length);
        }
    }
    size_t first =
        std::min<size_t>(std::max(draw.chg_first, 0), preedit.size());
    size_t count =
        std::min<size_t>(std::max(draw.chg_length, 0), preedit.size() - first);
    if (!count && inserted.empty()) {
        return false;
    }
    preedit.replace(first, count, inserted);
    return true;
}

} // namespace StarfishShell

#endif
