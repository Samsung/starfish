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

#ifndef __StarfishCDPBrowserClose__
#define __StarfishCDPBrowserClose__

#include <functional>

namespace Starfish {

// The standalone shell opts in through WebContainer user data. The shell
// owns the handler, which must outlive the view and run on its thread.
constexpr char CDPBrowserCloseHandlerKey[] = "__internalCDPBrowserCloseHandler";
using CDPBrowserCloseHandler = std::function<void()>;

} // namespace Starfish

#endif
