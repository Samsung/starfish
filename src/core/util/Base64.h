/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishBase64__
#define __StarfishBase64__

#include "core/util/String.h"

namespace Starfish {
namespace Base64Utils {

    // https://infra.spec.whatwg.org/#forgiving-base64-decode
    // The decoded prefix never overtakes the encoded input. Discard it on
    // failure.
    static inline bool forgivingBase64Decode(std::string& data)
    {
        uint32_t buffer = 0;
        unsigned bits = 0;
        unsigned padding = 0;
        size_t written = 0;
        for (unsigned char ch : data) {
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\f' ||
                ch == '\r') {
                continue;
            }
            if (ch == '=') {
                if (++padding > 2) {
                    return false;
                }
                continue;
            }
            if (padding || ch >= 128 || base64Table[ch] == std::string::npos) {
                return false;
            }
            buffer = (buffer << 6) | static_cast<uint32_t>(base64Table[ch]);
            bits += 6;
            if (bits >= 8) {
                bits -= 8;
                data[written++] = static_cast<char>((buffer >> bits) & 0xff);
            }
        }
        // A lone sextet cannot form a byte. Two sextets allow two padding
        // characters, three allow one, and a complete quartet allows none.
        if (bits == 6 || (padding && bits != 2 * padding)) {
            return false;
        }
        data.resize(written);
        return true;
    }

} // namespace Base64Utils
} // namespace Starfish

#endif
