/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishTextConverter__
#define __StarfishTextConverter__

#include "core/util/String.h"

namespace Starfish {

enum class WindowsCodePage { Windows1251, Windows1252 };
Optional<const char*> webEncodingName(String* label);
Optional<WindowsCodePage> windowsCodePageForLabel(String* label);
Optional<uint8_t> encodeWindowsCodePoint(WindowsCodePage page, char32_t scalar);
String* scalarValueString(String* input);
// The single-byte encodings that common ICU builds lack. |name| is one that
// webEncodingName() returns.
bool isTableEncoding(const char* name);
void decodeTableEncoding(const char* name, const uint8_t* data, size_t length,
                         UTF16StringDataNonGCStd& decoded);

class TextConverter : public gc {
public:
    TextConverter(String* charsetName);
    TextConverter(String* mimetype, Optional<String*> preferredEncoding,
                  const char* bytes, size_t len);
    ~TextConverter()
    {
        clearNativeResources();
    }
    static String* decode(String* encoding, const char* bytes, size_t length);
    String* convert(const char* bytes, size_t len, bool isEndOfStream);
    String* encoding()
    {
        return m_encoding;
    }

    void* operator new(size_t size);
    void clearNativeResources();
    // Objects allocated via GC_finalized_malloc must not be freed with
    // GC_FREE or delete. The no-op operator delete below prevents this.
    void operator delete(void*)
    {
    }
    void operator delete[](void*) = delete;

private:
    void openConverter(String* label, bool useCanonicalName = false);

protected:
    UConverter* m_converter;
    String* m_encoding;
    std::basic_string<char, std::char_traits<char>,
                      gc_allocator_ignore_off_page<char>>
        m_bufferToConvert;
};
} // namespace Starfish

#endif
