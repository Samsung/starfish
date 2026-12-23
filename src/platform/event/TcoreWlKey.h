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

#ifndef __StarfishTcoreWlKey__
#define __StarfishTcoreWlKey__

#include "PlatformIntegrationData.h"

#include <cstdlib>
#include <cstring>

namespace Starfish {

// Tizen's TV layout names the physical F12 key XF86PictureSize. Restrict
// this browser shortcut to its XKB position so a separate remote key
// cannot toggle the console.
inline bool isTcoreBrowserF12(unsigned code, const char* keyname)
{
    constexpr unsigned xkbF12 = 96;
    return keyname &&
           (std::strcmp(keyname, "F12") == 0 ||
            (code == xkbF12 && std::strcmp(keyname, "XF86PictureSize") == 0));
}

// The LWE key for a tizen-core key name.
inline LWE::KeyValue keyValueFromTcoreKeyname(const char* keyname)
{
    static const struct {
        const char* name;
        LWE::KeyValue key;
    } namedKeys[] = {
        { "Left", LWE::ArrowLeftKey },
        { "Up", LWE::ArrowUpKey },
        { "Right", LWE::ArrowRightKey },
        { "Down", LWE::ArrowDownKey },
        { "Return", LWE::EnterKey },
        { "Escape", LWE::EscapeKey },
        { "BackSpace", LWE::BackspaceKey },
        { "Tab", LWE::TabKey },
        { "ISO_Left_Tab", LWE::TabKey },
        { "KP_Tab", LWE::TabKey },
        { "KP_Enter", LWE::EnterKey },
        { "KP_Left", LWE::ArrowLeftKey },
        { "KP_Up", LWE::ArrowUpKey },
        { "KP_Right", LWE::ArrowRightKey },
        { "KP_Down", LWE::ArrowDownKey },
        { "KP_Home", LWE::HomeKey },
        { "KP_End", LWE::EndKey },
        { "KP_Insert", LWE::InsertKey },
        { "KP_Delete", LWE::DeleteKey },
        { "KP_Prior", LWE::PageUpKey },
        { "KP_Next", LWE::PageDownKey },
        { "KP_Page_Up", LWE::PageUpKey },
        { "KP_Page_Down", LWE::PageDownKey },
        { "Shift_L", LWE::ShiftLeftKey },
        { "Shift_R", LWE::ShiftRightKey },
        { "Control_L", LWE::ControlLeftKey },
        { "Control_R", LWE::ControlLeftKey },
        { "Alt_L", LWE::AltLeftKey },
        { "Alt_R", LWE::AltLeftKey },
        { "Delete", LWE::DeleteKey },
        { "Home", LWE::HomeKey },
        { "End", LWE::EndKey },
        { "Page_Up", LWE::PageUpKey },
        { "Page_Down", LWE::PageDownKey },
        { "Prior", LWE::PageUpKey },
        { "Next", LWE::PageDownKey },
        { "Insert", LWE::InsertKey },
        // XKB names for the printable ASCII symbols that aren't alphanumeric.
        { "space", LWE::SpaceKey },
        { "exclam", LWE::ExclamationMarkKey },
        { "quotedbl", LWE::DoubleQuoteMarkKey },
        { "numbersign", LWE::SharpMarkKey },
        { "dollar", LWE::DollarMarkKey },
        { "percent", LWE::PercentMarkKey },
        { "ampersand", LWE::AmpersandMarkKey },
        { "apostrophe", LWE::SingleQuoteMarkKey },
        { "parenleft", LWE::LeftParenthesisMarkKey },
        { "parenright", LWE::RightParenthesisMarkKey },
        { "asterisk", LWE::AsteriskMarkKey },
        { "plus", LWE::PlusMarkKey },
        { "comma", LWE::CommaMarkKey },
        { "minus", LWE::MinusMarkKey },
        { "period", LWE::PeriodKey },
        { "slash", LWE::SlashKey },
        { "colon", LWE::ColonMarkKey },
        { "semicolon", LWE::SemiColonMarkKey },
        { "less", LWE::LessThanMarkKey },
        { "equal", LWE::EqualitySignKey },
        { "greater", LWE::GreaterThanSignKey },
        { "question", LWE::QuestionMarkKey },
        { "at", LWE::AtMarkKey },
        { "bracketleft", LWE::LeftSquareBracketKey },
        { "backslash", LWE::BackslashKey },
        { "bracketright", LWE::RightSquareBracketKey },
        { "asciicircum", LWE::CaretMarkKey },
        { "underscore", LWE::UnderScoreMarkKey },
        { "grave", LWE::AccentMarkKey },
        { "braceleft", LWE::LeftCurlyBracketMarkKey },
        { "bar", LWE::VerticalBarMarkKey },
        { "braceright", LWE::RightCurlyBracketMarkKey },
        { "asciitilde", LWE::TildeMarkKey },
        { "KP_Space", LWE::SpaceKey },
        { "KP_Multiply", LWE::AsteriskMarkKey },
        { "KP_Add", LWE::PlusMarkKey },
        { "KP_Separator", LWE::CommaMarkKey },
        { "KP_Subtract", LWE::MinusMarkKey },
        { "KP_Decimal", LWE::PeriodKey },
        { "KP_Divide", LWE::SlashKey },
        { "KP_Equal", LWE::EqualitySignKey },
    };
    if (!keyname) {
        return LWE::UnidentifiedKey;
    }
    for (const auto& entry : namedKeys) {
        if (std::strcmp(keyname, entry.name) == 0) {
            return entry.key;
        }
    }
    if (std::strlen(keyname) == 1) {
        unsigned char c = keyname[0];
        if (c >= 'A' && c <= 'Z') {
            return static_cast<LWE::KeyValue>(static_cast<int>(LWE::AKey) +
                                              (c - 'A'));
        }
        if (c >= 'a' && c <= 'z') {
            return static_cast<LWE::KeyValue>(static_cast<int>(LWE::LowerAKey) +
                                              (c - 'a'));
        }
        if (c >= '0' && c <= '9') {
            return static_cast<LWE::KeyValue>(static_cast<int>(LWE::Digit0Key) +
                                              (c - '0'));
        }
        if (c == ' ') {
            return LWE::SpaceKey;
        }
        return static_cast<LWE::KeyValue>(c);
    }
    if (std::strncmp(keyname, "F", 1) == 0 && std::strlen(keyname) <= 3) {
        int fnum = std::atoi(keyname + 1);
        if (fnum >= 1 && fnum <= 12) {
            return static_cast<LWE::KeyValue>(static_cast<int>(LWE::F1Key) +
                                              (fnum - 1));
        }
    }
    if (std::strncmp(keyname, "KP_", 3) == 0 && std::strlen(keyname) == 4 &&
        keyname[3] >= '0' && keyname[3] <= '9') {
        return static_cast<LWE::KeyValue>(LWE::Digit0Key + keyname[3] - '0');
    }
    return LWE::UnidentifiedKey;
}

} // namespace Starfish

#endif
