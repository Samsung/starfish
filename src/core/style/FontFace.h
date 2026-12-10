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

#ifndef __StarfishFontFace__
#define __StarfishFontFace__

#include "binding/ScriptWrappable.h"
#include "core/style/WebFont.h"

namespace Starfish {

class Document;
class Promise;

// https://drafts.csswg.org/css-font-loading/#dictdef-fontfacedescriptors
struct FontFaceDescriptors {
    void setStyle(String* style)
    {
        m_style = style;
    }
    String* style() const
    {
        return m_style;
    }
    void setWeight(String* weight)
    {
        m_weight = weight;
    }
    String* weight() const
    {
        return m_weight;
    }
    void setUnicodeRange(String* unicodeRange)
    {
        m_unicodeRange = unicodeRange;
    }
    String* unicodeRange() const
    {
        return m_unicodeRange;
    }

    String* m_style = String::createASCIIString("normal");
    String* m_weight = String::createASCIIString("normal");
    String* m_unicodeRange = String::createASCIIString("U+0-10FFFF");
};

// https://drafts.csswg.org/css-font-loading/#fontface-interface
// Descriptor mutation is not supported.
class FontFace : public ScriptWrappable {
public:
    // A CSS-connected face, exposed by FontFaceSet.load().
    FontFace(Document* document, const WebFont& font)
        : ScriptWrappable(this)
        , m_document(document)
        , m_font(font)
        , m_isCSSConnected(true)
        , m_isValid(true)
    {
        m_family = m_font.familyName();
    }

    // https://drafts.csswg.org/css-font-loading/#dom-fontface-fontface
    FontFace(Document* document, String* family, String* source,
             const FontFaceDescriptors& descriptors = {});

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual bool isFontFace() const override;
    virtual ScriptBindingInstance* scriptBindingInstance() override;

    String* family() const
    {
        return m_family;
    }
    String* status();
    Promise* load();
    Promise* loaded();

    WebFont& font()
    {
        return m_font;
    }
    // False when the constructor arguments failed to parse.
    bool isValid() const
    {
        return m_isValid;
    }
    bool isCSSConnected() const
    {
        return m_isCSSConnected;
    }
    bool loadLocal();

private:
    Document* m_document;
    String* m_family;
    WebFont m_font;
    Promise* m_loaded{ nullptr };
    enum class LocalStatus { Unloaded, Loaded, Error };
    LocalStatus m_localStatus{ LocalStatus::Unloaded };
    bool m_isCSSConnected : 1;
    bool m_isValid : 1;
};

} // namespace Starfish

#endif
