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

#include "browser/ConsoleLog.h"

#include <cstring>

namespace StarfishShell {

const size_t ConsoleLog::kMaxEntries;
const size_t ConsoleLog::kMaxTextLength;
const size_t ConsoleLog::kMaxTotalTextLength;

void ConsoleLog::add(Kind kind, const std::string& text)
{
    static const char kCutMark[] = "\xe2\x80\xa6"; // U+2026
    size_t length = text.length();
    bool isCut = length > kMaxTextLength;
    if (isCut) {
        // Cut between characters: a UTF-8 continuation byte is 10xxxxxx.
        length = kMaxTextLength;
        while (length > 0 && (text[length] & 0xC0) == 0x80) {
            length--;
        }
    }
    // Copies only what is kept: a string that is cut after copying still
    // holds the storage of the whole text.
    std::string kept;
    kept.reserve(length + (isCut ? strlen(kCutMark) : 0));
    kept.append(text, 0, length);
    if (isCut) {
        kept += kCutMark;
    }
    Entry entry{ ++m_lastSequence, kind, std::move(kept) };
    m_totalTextLength += entry.text.length();
    m_entries.push_back(std::move(entry));
    // The entry just added always stays.
    while (m_entries.size() > kMaxEntries ||
           (m_totalTextLength > kMaxTotalTextLength && m_entries.size() > 1)) {
        m_totalTextLength -= m_entries.front().text.length();
        m_entries.pop_front();
    }
}

void ConsoleLog::clear()
{
    m_entries.clear();
    m_totalTextLength = 0;
}

} // namespace StarfishShell

#endif
