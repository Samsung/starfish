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

#ifndef __StarfishShellBrowserConsoleLog__
#define __StarfishShellBrowserConsoleLog__

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>

namespace StarfishShell {

// What the console panel shows for one tab: the messages its page wrote,
// and what was typed into the panel for it with the results. Bounded in
// entries and in bytes of text, so a page that logs without end costs a
// fixed amount of memory; the oldest entries go first.
class ConsoleLog {
public:
    enum class Kind {
        // Written by the page, by severity.
        Log,
        Info,
        Warning,
        Error,
        // An exception or promise rejection of the page that nothing
        // handled.
        UncaughtException,
        // Typed into the panel, and what running it gave: a value or an
        // exception.
        Input,
        Result,
        Exception,
    };

    struct Entry {
        // Grows by one with every entry added to this log and is never
        // reused, so "everything after sequence N" names the entries a
        // reader has not seen yet.
        uint64_t sequence;
        Kind kind;
        std::string text;
    };

    static const size_t kMaxEntries = 1000;
    // In bytes. Longer text is cut and marked.
    static const size_t kMaxTextLength = 8 * 1024;
    // In bytes, of all entries together.
    static const size_t kMaxTotalTextLength = 256 * 1024;

    void add(Kind kind, const std::string& text);
    void clear();

    // Oldest first.
    const std::deque<Entry>& entries() const
    {
        return m_entries;
    }

    // The sequence of the newest entry ever added, 0 when there was none.
    uint64_t lastSequence() const
    {
        return m_lastSequence;
    }

private:
    std::deque<Entry> m_entries;
    uint64_t m_lastSequence = 0;
    // The bytes of text m_entries holds.
    size_t m_totalTextLength = 0;
};

} // namespace StarfishShell

#endif
