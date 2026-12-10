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
#include "core/style/FontFace.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/FontFaceSet.h"

namespace Starfish {

// The arguments stand for an @font-face block, resolved as the document's
// own rules are. A descriptor left at its initial value is left out, as in
// such a block; one that does not parse is ignored rather than failing the
// face, so a face using a descriptor value this engine lacks (a weight
// range, say) still renders.
FontFace::FontFace(Document* document, String* family, String* source,
                   const FontFaceDescriptors& descriptors)
    : ScriptWrappable(this)
    , m_document(document)
    , m_family(family)
    , m_isCSSConnected(false)
    , m_isValid(false)
{
    auto* decl = new CSSStyleDeclaration(document);
    CSSStyleValuePair familyValue;
    familyValue.setKeyKind(CSSStyleValuePair::KeyKind::FontFamily);
    familyValue.setKeywordValue(family);
    decl->addCSSValuePair(CSSStyleValuePair::KeyKind::FontFamily, familyValue);
    decl->setProperty(String::createASCIIString("src"), source, false, true);
    if (!descriptors.style()->equals("normal")) {
        decl->setProperty(String::createASCIIString("font-style"),
                          descriptors.style(), false, false);
    }
    if (!descriptors.weight()->equals("normal")) {
        decl->setProperty(String::createASCIIString("font-weight"),
                          descriptors.weight(), false, false);
    }
    if (!descriptors.unicodeRange()->equals("U+0-10FFFF")) {
        auto range = descriptors.unicodeRange()->toUTF8NonGCString();
        decl->setUnicodeRange(range.data(), range.length(), false);
    }

    // A source that does not parse is a syntax error: the face is "error".
    if (!decl->hasCSSValuePair(CSSStyleValuePair::KeyKind::Src) ||
        decl->getCSSValuePair(CSSStyleValuePair::KeyKind::Src).valueKind() !=
            CSSStyleValuePair::ValueKind::FontFaceSrcDataValueKind) {
        return;
    }
    // Untracked: the download lives only as long as the face, and counts
    // toward document.fonts only while the face is in it.
    if (auto font = document->styleResolver().resolveWebFont(
            decl, document->baseURL(), false)) {
        m_font = font.value();
        m_isValid = true;
    }
}

ScriptBindingInstance* FontFace::scriptBindingInstance()
{
    return m_document->executionContext()->scriptBindingInstance();
}

String* FontFace::status()
{
    if (!m_isValid) {
        return String::createASCIIString("error");
    }
    if (m_font.fromLocal()) {
        switch (m_localStatus) {
        case LocalStatus::Loaded:
            return String::createASCIIString("loaded");
        case LocalStatus::Error:
            return String::createASCIIString("error");
        case LocalStatus::Unloaded:
            return String::createASCIIString("unloaded");
        }
    }

    auto* resource = m_font.fontResource();
    switch (resource->state()) {
    case Resource::Finished:
        return String::createASCIIString("loaded");
    case Resource::Failed:
    case Resource::Canceled:
        return String::createASCIIString("error");
    default:
        return resource->isRequested() ? String::createASCIIString("loading")
                                       : String::createASCIIString("unloaded");
    }
}

// https://drafts.csswg.org/css-font-loading/#dom-fontface-loaded
// The promise settles with whichever load finishes the face, its own or the
// renderer's. A local() face is looked up as soon as the promise exists.
Promise* FontFace::loaded()
{
    if (!m_loaded) {
        m_loaded = new Promise(scriptBindingInstance());
        if (!m_isValid) {
            auto* error = new DOMException(m_document->executionContext(),
                                           DOMException::SYNTAX_ERR);
            m_loaded->reject(error->scriptValue());
        } else {
            GCVector<FontFace*> faces;
            faces.push_back(this);
            FontFaceSet::loadFaces(m_document, m_loaded, std::move(faces), true,
                                   false);
        }
    }
    return m_loaded;
}

// https://drafts.csswg.org/css-font-loading/#dom-fontface-load
Promise* FontFace::load()
{
    auto* promise = loaded();
    if (m_isValid && !m_font.fromLocal()) {
        m_font.fontResource()->requestIfNeeded();
    }
    return promise;
}

bool FontFace::loadLocal()
{
    if (m_localStatus == LocalStatus::Unloaded) {
        m_localStatus = m_document->fontSelector()->loadLocalWebFont(
                            m_font.localFontName(), m_font.fontStyleValue(),
                            m_font.fontWeightValue())
                            ? LocalStatus::Loaded
                            : LocalStatus::Error;
    }
    return m_localStatus == LocalStatus::Loaded;
}

} // namespace Starfish
