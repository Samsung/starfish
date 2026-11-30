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

#ifndef __StarfishShell__
#define __StarfishShell__

#include <string>
#include <cstdint>

#include "MiniBrowser.h"
#include "UnitTestRunner.h"

namespace StarfishShell {

class Shell {
public:
    Shell();
    ~Shell();

    int run(int argc, char* argv[]);

private:
    int runMiniBrowser(int argc, char* argv[]);
    int runUnitTest(int argc, char* argv[], UnitTestRunner::Suites suites);
    int runCreateDestroyTest(int argc, char* argv[]);
#if defined(STARFISH_ENABLE_TEST)
    int runReplay(int argc, char* argv[]);
#endif
#if defined(SHELL_ENABLE_BROWSER)
    int runBrowser(int argc, char* argv[]);
#endif

#if defined(SHELL_ENABLE_BACKTRACE)
    void setBacktraceHandler();
#endif
    void printUsage();

    void runCrashTestThread();

    int getExitCode();
};

} // namespace StarfishShell

#endif
