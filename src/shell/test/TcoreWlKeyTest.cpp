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

#include "TcoreWlKey.h"
#include "gtest/gtest.h"

TEST(ShellTcoreWlKeyTest, BrowserRecognizesF12OnTizenKeymaps)
{
    using Starfish::isTcoreBrowserF12;
    EXPECT_TRUE(isTcoreBrowserF12(96, "XF86PictureSize"));
    EXPECT_TRUE(isTcoreBrowserF12(96, "F12"));
    EXPECT_FALSE(isTcoreBrowserF12(96, nullptr));
    EXPECT_FALSE(isTcoreBrowserF12(96, "XF86AudioMute"));
    EXPECT_FALSE(isTcoreBrowserF12(200, "XF86PictureSize"));
}

TEST(ShellTcoreWlKeyTest, MapsPrintableXkbNames)
{
    using Starfish::keyValueFromTcoreKeyname;
    EXPECT_EQ(LWE::SpaceKey, keyValueFromTcoreKeyname("space"));
    EXPECT_EQ(LWE::PeriodKey, keyValueFromTcoreKeyname("period"));
    EXPECT_EQ(LWE::QuestionMarkKey, keyValueFromTcoreKeyname("question"));
    EXPECT_EQ(LWE::BackslashKey, keyValueFromTcoreKeyname("backslash"));
    EXPECT_EQ(LWE::Digit7Key, keyValueFromTcoreKeyname("KP_7"));
    EXPECT_EQ(LWE::PeriodKey, keyValueFromTcoreKeyname("KP_Decimal"));
    EXPECT_EQ(LWE::UnidentifiedKey, keyValueFromTcoreKeyname("dead_acute"));
}

TEST(ShellTcoreWlKeyTest, MapsKeypadNavigation)
{
    using Starfish::keyValueFromTcoreKeyname;
    EXPECT_EQ(LWE::ArrowLeftKey, keyValueFromTcoreKeyname("KP_Left"));
    EXPECT_EQ(LWE::ArrowUpKey, keyValueFromTcoreKeyname("KP_Up"));
    EXPECT_EQ(LWE::ArrowRightKey, keyValueFromTcoreKeyname("KP_Right"));
    EXPECT_EQ(LWE::ArrowDownKey, keyValueFromTcoreKeyname("KP_Down"));
    EXPECT_EQ(LWE::HomeKey, keyValueFromTcoreKeyname("KP_Home"));
    EXPECT_EQ(LWE::EndKey, keyValueFromTcoreKeyname("KP_End"));
    EXPECT_EQ(LWE::InsertKey, keyValueFromTcoreKeyname("KP_Insert"));
    EXPECT_EQ(LWE::DeleteKey, keyValueFromTcoreKeyname("KP_Delete"));
    EXPECT_EQ(LWE::PageUpKey, keyValueFromTcoreKeyname("KP_Prior"));
    EXPECT_EQ(LWE::PageDownKey, keyValueFromTcoreKeyname("KP_Next"));
}
