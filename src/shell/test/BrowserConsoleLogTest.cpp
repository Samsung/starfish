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

#include "gtest/gtest.h"

#include "browser/ConsoleLog.h"

namespace StarfishShell {

TEST(ShellBrowserConsoleLogTest, KeepsEntriesInOrder)
{
    ConsoleLog log;
    EXPECT_TRUE(log.entries().empty());
    EXPECT_EQ(0u, log.lastSequence());

    log.add(ConsoleLog::Kind::Log, "first");
    log.add(ConsoleLog::Kind::Error, "second");
    ASSERT_EQ(2u, log.entries().size());
    EXPECT_EQ(ConsoleLog::Kind::Log, log.entries()[0].kind);
    EXPECT_EQ("first", log.entries()[0].text);
    EXPECT_EQ(1u, log.entries()[0].sequence);
    EXPECT_EQ(ConsoleLog::Kind::Error, log.entries()[1].kind);
    EXPECT_EQ("second", log.entries()[1].text);
    EXPECT_EQ(2u, log.lastSequence());
}

TEST(ShellBrowserConsoleLogTest, DropsTheOldestEntriesWhenFull)
{
    ConsoleLog log;
    for (size_t i = 0; i < ConsoleLog::kMaxEntries + 5; i++) {
        log.add(ConsoleLog::Kind::Log, std::to_string(i));
    }
    ASSERT_EQ(size_t(ConsoleLog::kMaxEntries), log.entries().size());
    EXPECT_EQ("5", log.entries().front().text);
    EXPECT_EQ(6u, log.entries().front().sequence);
    EXPECT_EQ(ConsoleLog::kMaxEntries + 5, log.lastSequence());
}

TEST(ShellBrowserConsoleLogTest, DropsTheOldestEntriesOverTheTextLimit)
{
    ConsoleLog log;
    std::string text(ConsoleLog::kMaxTextLength, 'x');
    size_t fitting = ConsoleLog::kMaxTotalTextLength / text.length();
    ASSERT_LT(fitting, size_t(ConsoleLog::kMaxEntries));
    for (size_t i = 0; i < fitting + 3; i++) {
        log.add(ConsoleLog::Kind::Log, text);
    }
    EXPECT_EQ(fitting, log.entries().size());
    EXPECT_EQ(4u, log.entries().front().sequence);

    // Room again once the log is emptied.
    log.clear();
    for (size_t i = 0; i < fitting; i++) {
        log.add(ConsoleLog::Kind::Log, text);
    }
    EXPECT_EQ(fitting, log.entries().size());
}

TEST(ShellBrowserConsoleLogTest, CutTextDoesNotKeepTheWholeStorage)
{
    ConsoleLog log;
    log.add(ConsoleLog::Kind::Log, std::string(1024 * 1024, 'x'));
    EXPECT_LT(log.entries().front().text.capacity(),
              2 * ConsoleLog::kMaxTextLength);
}

TEST(ShellBrowserConsoleLogTest, SequenceGoesOnAfterClear)
{
    ConsoleLog log;
    log.add(ConsoleLog::Kind::Log, "a");
    log.add(ConsoleLog::Kind::Log, "b");
    log.clear();
    EXPECT_TRUE(log.entries().empty());

    // A reader that saw up to 2 must find the next entry new.
    log.add(ConsoleLog::Kind::Log, "c");
    EXPECT_EQ(3u, log.entries().front().sequence);
}

TEST(ShellBrowserConsoleLogTest, CutsLongTextBetweenCharacters)
{
    ConsoleLog log;
    // Three bytes each, so the limit falls inside a character.
    std::string text;
    while (text.length() <= ConsoleLog::kMaxTextLength + 16) {
        text += "\xea\xb0\x80"; // U+AC00
    }
    ASSERT_NE(0u, ConsoleLog::kMaxTextLength % 3);
    log.add(ConsoleLog::Kind::Log, text);

    const std::string& kept = log.entries().front().text;
    const std::string ellipsis = "\xe2\x80\xa6";
    ASSERT_GT(kept.length(), ellipsis.length());
    EXPECT_LE(kept.length(), ConsoleLog::kMaxTextLength + ellipsis.length());
    EXPECT_EQ(ellipsis, kept.substr(kept.length() - ellipsis.length()));
    // Whole characters only before the mark.
    EXPECT_EQ(0u, (kept.length() - ellipsis.length()) % 3);
}

} // namespace StarfishShell

#endif
