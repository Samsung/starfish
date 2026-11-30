/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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
#include "UnitTestRunner.h"

#if defined(STARFISH_LINUX) || defined(STARFISH_TIZEN)
#include "gtest/gtest.h"

#include <string>
#endif

namespace StarfishShell {

#if defined(STARFISH_LINUX) || defined(STARFISH_TIZEN)
// The negative patterns of a filter follow its first '-'.
static void excludeFromFilter(std::string& filter, const std::string& pattern)
{
    filter += filter.find('-') == std::string::npos ? "-" : ":";
    filter += pattern;
}
#endif

UnitTestRunner::UnitTestRunner()
{
}

UnitTestRunner::~UnitTestRunner()
{
}

void UnitTestRunner::initialize(int argc, char* argv[], Suites suites)
{
#if defined(STARFISH_LINUX) || defined(STARFISH_TIZEN)
    testing::InitGoogleTest(&argc, argv);
    std::string filter = GTEST_FLAG_GET(filter);
    if (suites == Suites::PublicAPI) {
        excludeFromFilter(filter, "Shell*");
    } else {
        // A filter cannot require two patterns at once, so every other
        // suite is excluded by name; a filter given on the command line
        // then selects among the shell's suites only.
        const testing::UnitTest* unitTest = testing::UnitTest::GetInstance();
        for (int i = 0; i < unitTest->total_test_suite_count(); i++) {
            std::string name = unitTest->GetTestSuite(i)->name();
            if (name.compare(0, 5, "Shell") != 0) {
                excludeFromFilter(filter, name + ".*");
            }
        }
    }
    GTEST_FLAG_SET(filter, filter);
#endif
}

int UnitTestRunner::runAllTests()
{
#if defined(STARFISH_LINUX) || defined(STARFISH_TIZEN)
    return testing::UnitTest::GetInstance()->Run();
#else
    return 0;
#endif
}
} // namespace StarfishShell
