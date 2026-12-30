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

#ifndef __StarfishTextDecoderCommon__
#define __StarfishTextDecoderCommon__

#include "core/util/String.h"

namespace Starfish {

class ExecutionContext;

struct TextDecoderOptions {
public:
    TextDecoderOptions()
        : m_fatal(false)
        , m_ignoreBOM(false)
    {
    }

    void setFatal(bool fatal)
    {
        m_fatal = fatal;
    }

    bool fatal() const
    {
        return m_fatal;
    }

    void setIgnoreBOM(bool ignoreBOM)
    {
        m_ignoreBOM = ignoreBOM;
    }

    bool ignoreBOM() const
    {
        return m_ignoreBOM;
    }

private:
    bool m_fatal;
    bool m_ignoreBOM;
};

// https://encoding.spec.whatwg.org/#interface-mixin-textdecodercommon
// The decoder and the state TextDecoder and TextDecoderStream share.
class TextDecoderCommon : public gc {
public:
    // Throws a RangeError for a label that names no usable encoding.
    TextDecoderCommon(ExecutionContext* executionContext, String* label,
                      TextDecoderOptions options);

    void* operator new(size_t size);
    void clearNativeResources();
    // Objects allocated via GC_finalized_malloc must not be freed with
    // GC_FREE or delete. The no-op operator delete below prevents this.
    void operator delete(void*)
    {
    }
    void operator delete[](void*) = delete;

    // Decodes the next bytes of the input; |flush| marks its end, after which
    // the next call starts a new input. Returns no value when the input is
    // malformed and the error mode is "fatal".
    Optional<String*> decode(const uint8_t* data, size_t length, bool flush);

    // The encoding's name in lowercase.
    String* encoding() const
    {
        return m_encoding;
    }

    bool fatal() const
    {
        return m_fatal;
    }

    bool ignoreBOM() const
    {
        return m_ignoreBOM;
    }

private:
    bool convert(const uint8_t* data, size_t length, bool flush,
                 UTF16StringDataNonGCStd& decoded);

    String* m_encoding;
    // Null for the encodings decodeTableEncoding() handles.
    UConverter* m_converter;
    const char* m_name;
    bool m_fatal;
    bool m_ignoreBOM;
    bool m_unicode;
    bool m_bomSeen;
};
} // namespace Starfish

#endif
