/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishUserAgent__
#define __StarfishUserAgent__

#include "StarfishInfo.h"

#define STARFISH_FIREFOX_COMPAT_VERSION "140.0"

namespace Starfish {

#if defined(STARFISH_ANDROID)
constexpr char initializeAndroidTabletUserAgent[] =
    "initializeAndroidTabletUserAgent";
const char* defaultUserAgent(bool tablet = false);
#else
inline const char* defaultUserAgent()
{
#if defined(STARFISH_TIZEN)
    return USER_AGENT(STARFISH_NAME, VERSION);
#elif defined(STARFISH_WINDOWS)
    return "Mozilla/5.0 (Windows NT 10.0; "
#if defined(_WIN64)
           "Win64; x64; "
#endif
           "rv:" STARFISH_FIREFOX_COMPAT_VERSION
           ") Gecko/20100101 Firefox/" STARFISH_FIREFOX_COMPAT_VERSION
           " " STARFISH_NAME "/" VERSION;
#elif defined(STARFISH_LINUX)
    // The compiler's target macros also describe cross-compiled builds.
    return "Mozilla/5.0 (X11; Linux"
#if defined(__x86_64__)
           " x86_64"
#elif defined(__i386__)
           " i686"
#elif defined(__aarch64__)
           " aarch64"
#elif defined(__arm__)
           " arm"
#endif
           "; rv:" STARFISH_FIREFOX_COMPAT_VERSION
           ") Gecko/20100101 Firefox/" STARFISH_FIREFOX_COMPAT_VERSION
           " " STARFISH_NAME "/" VERSION;
#else
    return USER_AGENT(STARFISH_NAME, VERSION);
#endif
}
#endif

} // namespace Starfish

#endif
