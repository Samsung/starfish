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

#ifndef __Font__
#define __Font__

#include "binding/DocumentHoldable.h"
#include "core/style/Unit.h"

namespace Starfish {

class PlatformFontFace;
class Font;
class FontSelector;
class FontResource;
class UnicodeRangeList;

enum FontStyle {
    FontStyleNormal,
    FontStyleItalic,
    FontStyleOblique,
};

enum FontWeight {
    FontWeightStart = 1,
    FontWeightNormal = 4,
    FontWeightEnd = 9,
};

enum FontKerningValue {
    FontKerningAutoValue, // Default
    FontKerningNormalValue,
    FontKerningNoneValue,
};

struct FontMetrics {
    LayoutUnit m_ascender;
    LayoutUnit m_descender;
    LayoutUnit m_fontHeight;
    float m_xheightRate;
};

// this is macro for covering difference `advance of glyph` and `actual width of
// glyph`
// we can save difference but there is no sufficient memory. I think
#define FONT_WIDTH_DIFFERENCE_GLYPH_ADVANCE_AND_ACTUAL_WIDTH_OF_GLYPH( \
    fontSizeInPlxel)                                                   \
    ((fontSizeInPlxel / 16.f) * 1.5f)

class PlatformFontFace : public gc {
    friend class Font;

public:
    virtual ~PlatformFontFace()
    {
    }
    virtual FontMetrics metrics(float size) = 0;
    // some fonts uses bigger more space than font-height when painting
    virtual std::pair<LayoutUnit, LayoutUnit> maxVerticalGlyphSize(float size)
    {
        return std::make_pair(0, 0);
    }
    virtual size_t dataSize()
    {
        return 0;
    }
    virtual void clearCache()
    {
    }
    // This font with its weight axis at a weight (1-9 for 100-900), or itself
    // when it has no such axis.
    virtual PlatformFontFace* faceWithWeight(char weight)
    {
        return this;
    }

    static PlatformFontFace* create(const uint8_t* data, size_t dataLen);

protected:
};

class FontFaceList : public GCVector<PlatformFontFace*> {
    friend class Font;
    friend class FontSelector;

public:
    FontFaceList()
    {
        m_seenUnresolvedWebFontIndex = SIZE_MAX;
        m_unicodeRanges = nullptr;
        m_pendingRangedFonts = nullptr;
        m_pendingCoverage = nullptr;
    }

    // A face from an @font-face rule with a unicode-range only supplies the
    // code points in that range (CSS Fonts 4).
    bool mayCover(size_t index, char32_t ch) const;

    bool hasPendingRangedFonts() const
    {
        return m_pendingRangedFonts && !m_pendingRangedFonts->empty();
    }

    // Whether a ranged web font not fetched yet covers ch. Binary search
    // over the merged ranges, since every glyph lookup asks.
    bool pendingRangedFontsCover(char32_t ch) const;

    struct PendingRangedFont {
        UnicodeRangeList* m_ranges;
        FontResource* m_resource;
        // Index in the face list the font takes once fetched.
        size_t m_position;
        char m_weight;
    };

protected:
    void pushRangedFace(PlatformFontFace* face, UnicodeRangeList* ranges);
    void insertRangedFace(size_t position, PlatformFontFace* face,
                          UnicodeRangeList* ranges);
    void addPendingRangedFont(UnicodeRangeList* ranges, FontResource* resource,
                              char weight);
    void rebuildPendingCoverage();

    size_t m_seenUnresolvedWebFontIndex;
    // Parallel to the faces, allocated once a ranged face is added; faces
    // past its end cover everything.
    GCVector<UnicodeRangeList*>* m_unicodeRanges;
    // Ranged web fonts not fetched yet; fetched when a character in their
    // range is needed, so unused subsets are never downloaded.
    GCVector<PendingRangedFont>* m_pendingRangedFonts;
    // Sorted, merged union of the pending fonts' ranges.
    GCAtomicVector<std::pair<char32_t, char32_t>>* m_pendingCoverage;
};

class Font : public gc {
    friend class FontSelector;

protected:
    Font()
    {
        m_weight = m_style = 0;
        m_size = 0;
        m_spaceWidth = 0;
        m_letterSpacing = 0;
        m_fontKerning = FontKerningValue::FontKerningAutoValue;
        m_fontFaceList = nullptr;
        m_fontSelector = nullptr;
    }

public:
    virtual ~Font()
    {
    }

    virtual LayoutUnit measureText(const StringView& sv) = 0;
    // The box around the outlines of the text's glyphs, from the start of its
    // baseline and with y pointing down; empty for a text without ink.
    virtual Unit::Rect inkBounds(const StringView& sv) = 0;

    float spaceWidth()
    {
        return m_spaceWidth;
    }

    char weight()
    {
        return m_weight;
    }

    float size()
    {
        return m_size;
    }

    int intSize()
    {
        return int(size() + 0.5f);
    }

    float letterSpacing()
    {
        return m_letterSpacing;
    }

    char style()
    {
        return m_style;
    }

    FontKerningValue fontKerning()
    {
        return m_fontKerning;
    }

    size_t seenUnresolvedWebFontIndex()
    {
        return m_fontFaceList->m_seenUnresolvedWebFontIndex;
    }

    FontMetrics metrics()
    {
        return m_fontFaceList->front()->metrics(m_size);
    }

    // some fonts uses bigger more space than font-height when painting
    std::pair<LayoutUnit, LayoutUnit> maxVerticalGlyphSize()
    {
        return m_fontFaceList->front()->maxVerticalGlyphSize(m_size);
    }

    const FontFaceList& fontFaceList()
    {
        return *m_fontFaceList;
    }

    FontSelector* fontSelector()
    {
        return m_fontSelector;
    }

#ifdef STARFISH_ENABLE_TEST
#define SPACE_SIZE_DENOMINATOR 60
    static inline size_t spaceSizeNumerator(char32_t c)
    {
        size_t count = 60;
        if (c == 0x2000 || c == 0x2002) {
            count = 30;
        } else if (c == 0x2004) {
            count = 20;
        } else if (c == 0x2005) {
            count = 15;
        } else if (c == 0x205F) {
            count = 13;
        } else if (c == 0x2009) {
            count = 12;
        } else if (c == 0x2006) {
            count = 10;
        } else if (c == 0x200A) {
            count = 6;
        } else if (String::isZeroWidthChar(c)) {
            count = 0;
        }
        return count;
    }
#endif

protected:
    static Font* createEmptyFont(FontSelector* s);

    FontFaceList* m_fontFaceList;
    FontSelector* m_fontSelector;
    char m_weight;
    char m_style;
    FontKerningValue m_fontKerning;
    float m_size;
    float m_spaceWidth;
    float m_letterSpacing;
};

class PlatformFontSelector : public gc {
public:
    PlatformFontSelector(Optional<WebView*> wv)
    {
        m_webView = wv;
    }
    virtual ~PlatformFontSelector()
    {
    }
    static PlatformFontSelector* create(Optional<WebView*> webView);
    // Font faces may be shared by the selectors of a thread and outlive
    // them. This lets go of them; no selector of the thread is left.
    static void releaseSharedFontFaces();
    virtual UTF8StringDataNonGCStd findFont(
        const UTF8StringDataNonGCStd& familyName, bool isGenericName,
        char style = 0, char weight = 4)
    {
        return UTF8StringDataNonGCStd();
    }

    virtual PlatformFontFace* loadFontFace(const UTF8StringDataNonGCStd& path)
    {
        return nullptr;
    }

    virtual void clearCache()
    {
    }

    String* defaultFamilyName() const;

protected:
    Optional<WebView*> m_webView;
};

class PlatformFontCache : public gc {
    friend class FontSelector;

public:
    static PlatformFontCache* create();
    virtual ~PlatformFontCache()
    {
    }

    PlatformFontFace* lookupFaceCache(
        const UTF8StringDataNonGCStd& mergredFamilyName, bool& exist);
    void insertFaceCache(const UTF8StringDataNonGCStd& mergredFamilyName,
                         PlatformFontFace* face);
    void clearFaceCache()
    {
        for (auto& e : m_loadedPlatformFonts) {
            if (e.second) {
                e.second->clearCache();
            }
        }
    }

protected:
    std::unordered_set<UTF8StringDataNonGCStd> m_absencePlatformFontNames;
    GCUnorderedMap<UTF8StringDataNonGCStd, PlatformFontFace*>
        m_loadedPlatformFonts;
};

class FontSelector : public gc {
    friend class Starfish;
    friend class Font;

public:
    Font* loadFont(
        String* familyNameArray[], size_t familyNameArraySize, float size,
        char style = 0, char weight = 4, float letterSpacing = 0,
        FontKerningValue fontKerning = FontKerningValue::FontKerningAutoValue);

    PlatformFontSelector* platformFontSelector()
    {
        return m_platformFontSelector;
    }

    PlatformFontCache* platformFontCache()
    {
        return m_platformFontCache;
    }

    PlatformFontFace* loadLocalWebFont(String* localFontName, char style,
                                       char weight);

    // Fetches the pending ranged web fonts covering ch; those already
    // available join the face list at their place.
    void loadPendingRangedFonts(FontFaceList* list, char32_t ch);

    // Returns whether any cached selection for the family was dropped.
    bool clearCache(String* relatedFamilyName);
    void clearWholeCache()
    {
        m_fontFaceListCache.clear();
        m_fontCache.clear();
        m_webFontLocalSrcCache.clear();
    }

    static FontSelector* create(Optional<Document*> document,
                                PlatformFontSelector* platformFontSelector,
                                PlatformFontCache* platformFontCache);

protected:
    Optional<Document*> m_document;
    PlatformFontSelector* m_platformFontSelector;
    PlatformFontCache* m_platformFontCache;

    GCUnorderedMap<UTF8StringDataNonGCStd, FontFaceList*> m_fontFaceListCache;
    GCUnorderedMap<UTF8StringDataNonGCStd, Font*> m_fontCache;
    GCUnorderedMap<UTF8StringDataNonGCStd, PlatformFontFace*>
        m_webFontLocalSrcCache;

    FontSelector(Optional<Document*> document,
                 PlatformFontSelector* platformFontSelector,
                 PlatformFontCache* platformFontCache)
        : m_document(document)
    {
        m_platformFontSelector = platformFontSelector;
        m_platformFontCache = platformFontCache;
    }
    virtual ~FontSelector()
    {
    }

    virtual PlatformFontFace* loadFromPlatform(const UTF8StringDataNonGCStd& fm,
                                               bool isGenericName, char style,
                                               char weight);
};
}; // namespace Starfish
#endif
