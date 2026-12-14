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

#ifndef __ConsoleMessageDelegate__
#define __ConsoleMessageDelegate__

#include "LWEDelegateConfig.h"
#include "PlatformIntegrationData.h"

#include <string>

namespace LWEDelegate {

// A console message as the implementation hands it to the API layer. It
// lives on the stack of the call that reports it, so neither side owns
// or deletes it. What a message can tell grows by appending a virtual.
class EXPORT_UNMANAGED_API ConsoleMessage {
public:
    ConsoleMessage() = default;
    virtual ~ConsoleMessage() = default;

    virtual ::LWE::ConsoleMessageLevel GetLevel() const = 0;
    virtual ::LWE::ConsoleMessageKind GetKind() const = 0;
    virtual std::string GetText() const = 0;
};

} // namespace LWEDelegate

#endif
