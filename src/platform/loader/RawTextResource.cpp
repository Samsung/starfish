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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/extra/MimeType.h"
#include "platform/loader/RawTextResource.h"
#include "platform/loader/ResourceLoader.h"

namespace Starfish {

static void rawTextResourceClear(void* obj, void* cd)
{
    RawTextResource* self = reinterpret_cast<RawTextResource*>(obj);
    self->clearNativeResources();
}

void* RawTextResource::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { rawTextResourceClear,
                                                   nullptr };
    return GC_finalized_malloc(size, &data);
}

void RawTextResource::clearNativeResources()
{
    std::string().swap(m_rawData);
}

void RawTextResource::didDataReceived(const char* buffer, size_t length)
{
    if (length != 0) {
        m_rawData.append(buffer, length);
    }
    Resource::didDataReceived(buffer, length);
}

void RawTextResource::didLoadFinished()
{
    if (m_resourceRequest) {
        auto effectiveURL = m_resourceRequest->lastEffectiveURL();
        if (!effectiveURL.empty()) {
            m_responseURL =
                String::fromUTF8(effectiveURL.data(), effectiveURL.size());
        }
    }
    TextResource::didLoadFinished();
}

void RawTextResource::setClassicScriptCharset(String* charset)
{
    auto name = webEncodingName(charset);
    if (!name) {
        name = webEncodingName(loader()->document()->characterSet());
    }
    m_preferredEncoding =
        name ? String::fromUTF8(name.value(), strlen(name.value()))
             : String::createASCIIString("UTF-8");
}

// https://html.spec.whatwg.org/multipage/webappapis.html#fetch-a-classic-script
// The BOM can span network chunks. Choose the encoding once the body is
// complete.
String* RawTextResource::sourceEncoding(size_t& bomLength)
{
    bomLength = 0;
    if (m_rawData.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        // The UTF-8 script source reader consumes this BOM.
        return String::createASCIIString("UTF-8");
    }
    // Module scripts always use UTF-8, including imports.
    if (m_isModule) {
        return String::createASCIIString("UTF-8");
    }
    if (m_rawData.compare(0, 2, "\xFF\xFE") == 0) {
        bomLength = 2;
        return String::createASCIIString("UTF-16LE");
    }
    if (m_rawData.compare(0, 2, "\xFE\xFF") == 0) {
        bomLength = 2;
        return String::createASCIIString("UTF-16BE");
    }
    auto charset = MimeType::parseFromString(responseMimeType()).charset();
    if (charset) {
        auto name = webEncodingName(charset.value());
        if (name) {
            return String::fromUTF8(name.value(), strlen(name.value()));
        }
    }
    return m_preferredEncoding;
}

} // namespace Starfish
