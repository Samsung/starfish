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

#include "StarfishConfig.h"

#if defined(PORT_FONT_BACKEND_FREETYPE)
#include "Starfish.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H

#include <fontconfig/fontconfig.h>
#include <hb.h>
#include <hb-ft.h>
#include <cstring>
#include <memory>
#include <mutex>
#include "core/modules/canvas/font/Font.h"
#include "FontImplCairo.h"
#include "core/style/UnitHelper.h"

namespace Starfish {

static std::mutex fontFaceMutex;
static FT_Library g_freeTypeInstance;

FT_Error openFontFace(const char* path, FT_Face* face)
{
    std::lock_guard<std::mutex> lock(fontFaceMutex);
    return FT_New_Face(g_freeTypeInstance, path, 0, face);
}

FT_Error openMemoryFontFace(const uint8_t* data, size_t size, FT_Face* face)
{
    std::lock_guard<std::mutex> lock(fontFaceMutex);
    return FT_New_Memory_Face(g_freeTypeInstance, data, size, 0, face);
}

static void closeFontFace(FT_Face face)
{
    std::lock_guard<std::mutex> lock(fontFaceMutex);
    FT_Done_Face(face);
}

FcConfig* cairoFontConfig()
{
#if defined(STARFISH_WINDOWS)
    // Initialize installs the embedded Windows configuration when needed.
    return FcConfigGetCurrent();
#else
    // Keep font matching independent of Fontconfig's process-global config.
    // The config belongs to this module and is released when it is unloaded.
    static const std::unique_ptr<FcConfig, decltype(&FcConfigDestroy)> config(
        FcInitLoadConfigAndFonts(), FcConfigDestroy);
    return config.get();
#endif
}

static void fontFaceImplCairoClear(void* obj, void* cd)
{
    FontFaceImplCairo* self = reinterpret_cast<FontFaceImplCairo*>(obj);
    self->clearNativeResources();
}

void* FontFaceImplCairo::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { fontFaceImplCairoClear,
                                                   nullptr };
    return GC_finalized_atomic_malloc(size, &data);
}

FontFaceImplCairo* FontFaceImplCairo::createWithPath(
    FT_Face face, hb_font_t* hbFace, const UTF8StringDataNonGCStd& path)
{
    // Store the path in the same GC allocation as the face. The collector
    // can release both even if runtime teardown skips this face's finalizer.
    void* storage = operator new(sizeof(FontFaceImplCairo) + path.size() + 1);
    auto* ownedPath = static_cast<char*>(storage) + sizeof(FontFaceImplCairo);
    std::memcpy(ownedPath, path.c_str(), path.size() + 1);
    return ::new (storage)
        FontFaceImplCairo(face, hbFace, nullptr, 0, ownedPath);
}

void FontFaceImplCairo::clearNativeResources()
{
    STARFISH_LOG_INFO("Delete FontFaceImplCairo [%p]", this);
    if (m_hbFace) {
        hb_font_destroy(m_hbFace);
        m_hbFace = nullptr;
    }
    if (m_face) {
        closeFontFace(m_face);
        m_face = nullptr;
    }
    m_dataBuffer.reset();
    GlyphIndexCache().swap(m_glyphIndexCache);
}

// The faces of the system font files, shared by every view of a thread.
// A view that opened its own made each view pay for the same file again,
// and a closed view's faces outlived it for as long as cairo held on to
// the scaled fonts drawn with them. For the same reason the map is not
// dropped with the thread's last view: cairo would still keep the faces
// open, and the next view would open every file a second time. It goes
// with the engine instance instead. The collector's heap is per thread,
// hence one map per thread.
typedef GCUnorderedMap<UTF8StringDataNonGCStd, FontFaceImplCairo*>
    SystemFontFaceMap;
// Trivially destructible, so the thread's exit has nothing to run.
static thread_local SystemFontFaceMap* g_systemFontFaces;

PlatformFontSelectorImplCairo::PlatformFontSelectorImplCairo(
    Optional<WebView*> wv)
    : PlatformFontSelector(wv)
{
    {
        std::lock_guard<std::mutex> lock(fontFaceMutex);
        if (!g_freeTypeInstance) {
            FT_Error error = FT_Init_FreeType(&g_freeTypeInstance);
            CHECK_ERROR;
        }
    }
    if (!g_systemFontFaces) {
        // NoGC keeps this thread-local map uncollectable and scanned.
        // The collector follows its GC-allocated buckets to the font faces.
        g_systemFontFaces = new (NoGC) SystemFontFaceMap();
    }
}

void PlatformFontSelector::releaseSharedFontFaces()
{
    delete g_systemFontFaces;
    g_systemFontFaces = nullptr;
}

PlatformFontFace* PlatformFontSelectorImplCairo::loadFontFace(
    const UTF8StringDataNonGCStd& path)
{
    auto iter = g_systemFontFaces->find(path);
    if (iter != g_systemFontFaces->end()) {
        return iter->second;
    }

    FT_Face face;
    hb_font_t* hbFace;

    FT_Error error;
    error = openFontFace(path.c_str(), &face);
    CHECK_ERROR;
    FT_Set_Pixel_Sizes(face, 0, 16);
    hbFace = hb_ft_font_create(face, [](void* userData) {});
    STARFISH_LOG_INFO("load system font %s %p %p", path.data(), face, hbFace);

    auto impl = FontFaceImplCairo::createWithPath(face, hbFace, path);
    g_systemFontFaces->insert(std::make_pair(path, impl));
    return impl;
}

void PlatformFontSelectorImplCairo::clearCache()
{
    // ClearFontCache also clears glyph caches used by other views on this
    // engine thread because they share these system font faces.
    for (auto& e : *g_systemFontFaces) {
        if (e.second) {
            e.second->clearCache();
        }
    }
}

PlatformFontSelector* PlatformFontSelector::create(Optional<WebView*> webView)
{
    return new PlatformFontSelectorImplCairo(webView);
}

PlatformFontCache* PlatformFontCache::create()
{
    return new PlatformFontCacheImplCairo();
}

static std::shared_ptr<uint8_t> allocateFontData(size_t size)
{
    return std::shared_ptr<uint8_t>(new uint8_t[size],
                                    std::default_delete<uint8_t[]>());
}

PlatformFontFace* PlatformFontFace::create(const uint8_t* data, size_t dataLen)
{
    std::shared_ptr<uint8_t> newBuf = allocateFontData(dataLen);
    memcpy(newBuf.get(), data, dataLen);
    FT_Face face;
    FT_Error error = openMemoryFontFace(newBuf.get(), dataLen, &face);
    if (error) {
        return nullptr;
    }
    // FreeType unpacks a WOFF font for each face it opens, and a variable font
    // gets a face per weight, so let those share the unpacked data.
    FT_ULong unpackedLen = 0;
    if (FT_HAS_MULTIPLE_MASTERS(face) &&
        !FT_Load_Sfnt_Table(face, 0, 0, nullptr, &unpackedLen) &&
        unpackedLen != dataLen) {
        newBuf = allocateFontData(unpackedLen);
        error = FT_Load_Sfnt_Table(face, 0, 0, newBuf.get(), &unpackedLen);
        closeFontFace(face);
        dataLen = unpackedLen;
        if (error || openMemoryFontFace(newBuf.get(), dataLen, &face)) {
            return nullptr;
        }
    }
    FT_Set_Pixel_Sizes(face, 0, 16);
    auto hbFace = hb_ft_font_create(face, [](void* userData) {});
    return new FontFaceImplCairo(face, hbFace, newBuf, dataLen);
}

PlatformFontFace* FontFaceImplCairo::faceWithWeight(char weight)
{
    FT_MM_Var* axes;
    if (!m_dataBuffer || !FT_HAS_MULTIPLE_MASTERS(freetypeFace()) ||
        FT_Get_MM_Var(freetypeFace(), &axes)) {
        return this;
    }
    bool isBold = weight >= 6;
    bool needsFace = false;
    std::vector<FT_Fixed> coordinates(axes->num_axis);
    for (size_t i = 0; i < coordinates.size(); i++) {
        const FT_Var_Axis& axis = axes->axis[i];
        coordinates[i] = axis.def;
        if (axis.tag == FT_MAKE_TAG('w', 'g', 'h', 't')) {
            FT_Fixed value = static_cast<FT_Fixed>(weight * 100) << 16;
            coordinates[i] =
                std::max(axis.minimum, std::min(axis.maximum, value));
            needsFace = coordinates[i] != axis.def || isBold != m_isBold;
        }
    }
#if FREETYPE_MAJOR > 2 || (FREETYPE_MAJOR == 2 && FREETYPE_MINOR >= 9)
    FT_Done_MM_Var(g_freeTypeInstance, axes);
#else
    free(axes);
#endif

    FT_Face face;
    if (!needsFace ||
        openMemoryFontFace(m_dataBuffer.get(), m_dataBufferSize, &face)) {
        return this;
    }
    // The shaper and cairo read the axes when they first see the face.
    FT_Set_Var_Design_Coordinates(face, coordinates.size(), coordinates.data());
    FT_Set_Pixel_Sizes(face, 0, 16);
    auto hbFace = hb_ft_font_create(face, [](void* userData) {});
    auto* result =
        new FontFaceImplCairo(face, hbFace, m_dataBuffer, m_dataBufferSize);
    result->m_isBold = isBold;
    return result;
}

FT_BBox FontFaceImplCairo::outlineBox(unsigned glyph)
{
    ensureFonts();
    // Color glyphs and bitmaps have no outline; take their cell in the line.
    if (FT_HAS_COLOR(m_face) ||
        FT_Load_Glyph(m_face, glyph, FT_LOAD_NO_SCALE)) {
        FT_Fixed advance = 0;
        FT_Get_Advance(m_face, glyph, FT_LOAD_NO_SCALE, &advance);
        return { 0, m_descender, advance, m_ascender };
    }
    const auto& metrics = m_face->glyph->metrics;
    return { metrics.horiBearingX, metrics.horiBearingY - metrics.height,
             metrics.horiBearingX + metrics.width, metrics.horiBearingY };
}

std::pair<std::pair<FontFaceImplCairo*, size_t>,
          std::pair<unsigned, LayoutUnit>>
FontImplCairo::loadGlyph(char32_t ch, char32_t variationSelector)
{
    std::pair<std::pair<FontFaceImplCairo*, size_t>,
              std::pair<unsigned, LayoutUnit>>
        result = std::make_pair(std::make_pair(nullptr, SIZE_MAX),
                                std::make_pair(0, 0));

    std::pair<FontFaceImplCairo*, std::pair<unsigned, LayoutUnit>> glyphResult =
        std::make_pair(nullptr, std::make_pair(0, 0));

    int intSize = int(size() + .5f);

    // UTS #51: U+FE0F asks for emoji presentation and U+FE0E for text
    // presentation of the preceding character, whatever its default.
    bool emojiPresentation =
        variationSelector == 0xFE0F ||
        (variationSelector != 0xFE0E &&
         u_hasBinaryProperty(ch, UCHAR_EMOJI_PRESENTATION));

    const auto& faceList = fontFaceList();
    m_fontSelector->loadPendingRangedFonts(m_fontFaceList, ch);
    for (size_t i = 0; i < faceList.size(); i++) {
        FontFaceImplCairo* impl = ((FontFaceImplCairo*)faceList[i]);

        if (variationSelector == 0xFE0F &&
            !FT_HAS_COLOR(impl->freetypeFace())) {
            continue;
        }
        if (faceList.mayCover(i, ch) &&
            impl->loadGlyph(intSize, ch, glyphResult)) {
            return std::make_pair(std::make_pair(impl, i), glyphResult.second);
        }
    }

    auto blockCode = ublock_getCode(ch);
    auto& fallbackFontFaceCachePerCodeBlock =
        ((PlatformFontCacheImplCairo*)(m_fontSelector->platformFontCache()))
            ->m_fallbackFontFaceCachePerCodeBlock;

    bool hasCacheItem = false;
    char fontStyle = style();
    char fontWeight = weight();
    // Emoji presentation is drawn from a color emoji font, as Blink does;
    // code blocks also hold text-presentation characters, so the cache keeps
    // the two apart.
    for (size_t i = 0; i < fallbackFontFaceCachePerCodeBlock.size(); i++) {
        auto a = fallbackFontFaceCachePerCodeBlock[i];
        if (std::get<0>(a) == blockCode && std::get<2>(a) == fontStyle &&
            std::get<3>(a) == fontWeight &&
            std::get<4>(a) == emojiPresentation) {
            hasCacheItem = true;
            auto face = std::get<1>(fallbackFontFaceCachePerCodeBlock[i]);
            if (face->loadGlyph(intSize, ch, glyphResult)) {
                return std::make_pair(std::make_pair(face, SIZE_MAX),
                                      glyphResult.second);
            }
            break;
        }
    }

    // finding fallback font
    FcPattern* pattern = FcPatternCreate();
    if (fontStyle == FontStyleItalic) {
        if (!FcPatternAddInteger(pattern, FC_SLANT, FC_SLANT_ITALIC)) {
            FcPatternDestroy(pattern);
            return result;
        }
    } else if (fontStyle == FontStyleOblique) {
        if (!FcPatternAddInteger(pattern, FC_SLANT, FC_SLANT_OBLIQUE)) {
            FcPatternDestroy(pattern);
            return result;
        }
    } else {
        if (!FcPatternAddInteger(pattern, FC_SLANT, FC_SLANT_ROMAN)) {
            FcPatternDestroy(pattern);
            return result;
        }
    }

    int fcFontWeight = FC_WEIGHT_MEDIUM;
    switch (fontWeight) {
    case 1:
        fcFontWeight = FC_WEIGHT_THIN;
        break;
    case 2:
        fcFontWeight = FC_WEIGHT_ULTRALIGHT;
        break;
    case 3:
        fcFontWeight = FC_WEIGHT_LIGHT;
        break;
    case 4:
        fcFontWeight = FC_WEIGHT_REGULAR;
        break;
    case 5:
        fcFontWeight = FC_WEIGHT_MEDIUM;
        break;
    case 6:
        fcFontWeight = FC_WEIGHT_SEMIBOLD;
        break;
    case 7:
        fcFontWeight = FC_WEIGHT_BOLD;
        break;
    case 8:
        fcFontWeight = FC_WEIGHT_ULTRABOLD;
        break;
    case 9:
        fcFontWeight = FC_WEIGHT_ULTRABLACK;
        break;
    default:
        STARFISH_ASSERT_NOT_REACHED();
    }

    if (!FcPatternAddInteger(pattern, FC_WEIGHT, fcFontWeight)) {
        FcPatternDestroy(pattern);
        return result;
    }

    FcPatternAddBool(pattern, FC_SCALABLE, FcTrue);
#if defined(FC_COLOR)
    if (emojiPresentation) {
        FcPatternAddBool(pattern, FC_COLOR, FcTrue);
    }
#endif

    FcCharSet* fontConfigCharSet = FcCharSetCreate();
    FcCharSetAddChar(fontConfigCharSet, ch);

    FcPatternAddCharSet(pattern, FC_CHARSET, fontConfigCharSet);
    FcCharSetDestroy(fontConfigCharSet);

    UTF8StringDataNonGCStd defaultFamilyName =
        m_fontSelector->platformFontSelector()
            ->defaultFamilyName()
            ->toUTF8NonGCString();
    if (!FcPatternAddString(pattern, FC_FAMILY,
                            (const FcChar8*)defaultFamilyName.data())) {
        FcPatternDestroy(pattern);
        return result;
    }

    // The strategy is originally from Skia
    // (src/ports/SkFontHost_fontconfig.cpp):
    // Allow Fontconfig to do pre-match substitution. Unless we are
    // accessing a "fallback"
    // family like "sans," this is the only time we allow Fontconfig to
    // substitute one
    // family name for another (i.e. if the fonts are aliased to each
    // other).
    auto* config = cairoFontConfig();
    if (!config || !FcConfigSubstitute(config, pattern, FcMatchPattern)) {
        FcPatternDestroy(pattern);
        return result;
    }
    FcDefaultSubstitute(pattern);

    FcResult fontConfigResult;
    FcPattern* resultPattern = FcFontMatch(config, pattern, &fontConfigResult);
    if (!resultPattern) {
        // If a font with the default font name is not found,
        // try to find a font again without using the given default font name.
        FcPatternDel(pattern, FC_FAMILY);
        resultPattern = FcFontMatch(config, pattern, &fontConfigResult);
        if (!resultPattern) {
            FcPatternDestroy(pattern);
            return result;
        }
    }

    FcChar8* filePath = NULL;
    if (!(FcPatternGetString(resultPattern, FC_FILE, 0, &filePath) ==
          FcResultMatch)) {
        FcPatternDestroy(resultPattern);
        FcPatternDestroy(pattern);
        return result;
    }

    std::string u8FilePath = (char*)filePath;

    FcPatternDestroy(resultPattern);
    FcPatternDestroy(pattern);

    FontFaceImplCairo* face =
        (FontFaceImplCairo*)m_fontSelector->platformFontSelector()
            ->loadFontFace(u8FilePath);

    if (!hasCacheItem) {
        fallbackFontFaceCachePerCodeBlock.push_back(std::make_tuple(
            blockCode, face, fontStyle, fontWeight, emojiPresentation));
    }

    face->loadGlyph(intSize, ch, glyphResult);

    return std::make_pair(std::make_pair(face, SIZE_MAX), glyphResult.second);
}

std::vector<FontCairoTextRun> generateFontCairoTextRuns(const String* text,
                                                        FontImplCairo* font)
{
    std::vector<FontCairoTextRun> result;
    auto accessData = text->bufferAccessData();
    size_t length = accessData.length;
    UErrorCode errorCode = U_ZERO_ERROR;

    for (size_t i = 0; i < length; i++) {
        if (UBLOCK_HANGUL_JAMO ==
            u_getIntPropertyValue(accessData.charAt(i), UCHAR_BLOCK)) {
            UErrorCode status = U_ZERO_ERROR;
            const UNormalizer2* normalizer = unorm2_getNFCInstance(&status);
            if (!normalizer || U_FAILURE(status)) {
                // give up
                break;
            }
            auto u16String = text->toUTF16NonGCString();
            int32_t normalizedStringLength =
                unorm2_normalize(normalizer, (const UChar*)u16String.data(),
                                 u16String.length(), nullptr, 0, &status);

            if (U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR) {
                // give up
                break;
            }
            UTF16StringDataNonGCStd result;
            result.resize(normalizedStringLength);
            status = U_ZERO_ERROR;
            unorm2_normalize(normalizer, (const UChar*)result.data(),
                             result.length(), (UChar*)result.data(),
                             normalizedStringLength, &status);

            if (U_FAILURE(status)) {
                // give up
                break;
            }

            text = String::fromUTF16(result.data(), result.length());
            break;
        }
    }

    for (size_t i = 0; i < length;) {
        size_t pos = 0;
        size_t faceIndex = SIZE_MAX;
        int lastUnicodeBlock = 0;
        FontFaceImplCairo* lastFace = nullptr;
        UScriptCode lastUnicodeScript = USCRIPT_COMMON;
        bool failedToFindFont = false;
        while (i + pos < length) {
            size_t idx = i + pos;
            char32_t ch = accessData.charAt(idx);

            UScriptCode unicodeScript =
                uscript_getScript(accessData.charAt(idx), &errorCode);
            if (!U_SUCCESS(errorCode)) {
                return result;
            }

            int unicodeBlock = u_getIntPropertyValue(ch, UCHAR_BLOCK);

            // A variation selector shapes with the character it follows.
            if (pos > 0 && (ch == 0xFE0E || ch == 0xFE0F)) {
                pos++;
                continue;
            }
            char32_t next = idx + 1 < length ? accessData.charAt(idx + 1) : 0;
            std::pair<std::pair<FontFaceImplCairo*, size_t>,
                      std::pair<unsigned, LayoutUnit>>
                glyphData = font->loadGlyph(
                    ch, (next == 0xFE0E || next == 0xFE0F) ? next : 0);

            if (pos == 0 && glyphData.first.first == nullptr) {
                failedToFindFont = true;
                break;
            }

            faceIndex = glyphData.first.second;

            if (pos == 0) {
                lastFace = glyphData.first.first;
                lastUnicodeScript = unicodeScript;
                lastUnicodeBlock = unicodeBlock;
            } else {
                if (failedToFindFont || lastFace != glyphData.first.first ||
                    lastUnicodeBlock != unicodeBlock ||
                    lastUnicodeScript != unicodeScript ||
                    ((unicodeScript != USCRIPT_INHERITED) &&
                     (!uscript_hasScript(ch, lastUnicodeScript)))) {
                    break;
                }
            }
            pos++;
        }

        if (failedToFindFont) {
            i++;
            continue;
        }

        size_t startPos = i, endPos = i + pos;

        i = i + pos;
        FontCairoTextRun run;
        run.m_script = hb_icu_script_to_script(lastUnicodeScript);
        run.m_faceIndex = faceIndex;
        run.m_fontFace = lastFace;
        run.m_unicodeBlock = lastUnicodeBlock;
        run.m_text = StringView((String*)text, startPos, endPos);
        result.push_back(run);
    }

    hb_buffer_t* hbBuffer = hb_buffer_create();
    hb_buffer_set_unicode_funcs(hbBuffer, hb_icu_get_unicode_funcs());

    const hb_tag_t kernTag = HB_TAG('k', 'e', 'r', 'n');
    hb_feature_t hbFeature = { kernTag, 0, 0, static_cast<unsigned>(-1) };

    int intSize(font->size() + .5f);

    for (size_t i = 0; i < result.size(); i++) {
        FontCairoTextRun& run = result[i];
        float totalAdvance = 0;
        hb_buffer_clear_contents(hbBuffer);

        hb_buffer_set_script(hbBuffer, run.m_script);

        auto buf = run.m_text.bufferAccessData();
        if (buf.bufferDataKind == StringBufferAccessData::ASCIIData) {
            hb_buffer_add_utf8(hbBuffer, buf.asciiData(), buf.length, 0,
                               buf.length);
        } else if (buf.bufferDataKind == StringBufferAccessData::BMPData) {
            hb_buffer_add_utf16(hbBuffer, (const uint16_t*)buf.utf16Data(),
                                buf.length, 0, buf.length);
        } else {
            hb_buffer_add_utf32(hbBuffer, (const uint32_t*)buf.utf32Data(),
                                buf.length, 0, buf.length);
        }

        hb_buffer_guess_segment_properties(hbBuffer);
        hb_buffer_set_flags(hbBuffer, HB_BUFFER_FLAG_DEFAULT);

        if (run.m_fontFace) {
            FT_Face ftFontFace = run.m_fontFace->freetypeFace();
            bool hasKerning = FT_HAS_KERNING(ftFontFace);
            int ftSize = ftFontFace->size->metrics.y_ppem;
            // A bitmap-only face (e.g. color emoji) has no size selected, so
            // harfbuzz reports zero offsets and there is nothing to scale.
            float offsetScale = ftSize ? (float)intSize / (float)ftSize : 0;
            hb_font_t* hbfont = run.m_fontFace->harfbuzzFace();

            hb_shape_full(hbfont, hbBuffer, &hbFeature, 1, NULL);

            unsigned int glyphCount;
            hb_glyph_info_t* glyphInfos =
                hb_buffer_get_glyph_infos(hbBuffer, &glyphCount);
            hb_glyph_position_t* glyphPositions =
                hb_buffer_get_glyph_positions(hbBuffer, 0);

            run.m_glyphs.reserve(glyphCount);
            run.m_glyphPositions.reserve(glyphCount);

            uint32_t lastGlyph = 0;
            for (size_t k = 0; k < glyphCount; k++) {
                uint32_t glyph = glyphInfos[k].codepoint;
                // NOTE
                // harfbuzz returns advance
                // but it looks incorrect & value seems different
                // each calling with same font & size
                // so I use freetype for computing kerning & advance

                float xOffset = glyphPositions[k].x_offset / 64.f * offsetScale;
                float yOffset = glyphPositions[k].y_offset / 64.f * offsetScale;

                if (hasKerning &&
                    font->size() >=
                        STARFISH_FONT_CAIRO_MIN_ENABLE_KERNING_SIZE &&
                    k > 0) {
                    FT_Vector kerning;
                    FT_Get_Kerning(ftFontFace, lastGlyph, glyph,
                                   FT_KERNING_UNSCALED, &kerning);
                    LayoutUnit kerningAdvance =
                        LayoutUnit((int)(kerning.x * intSize)) /
                        LayoutUnit((int)(FontFaceImplCairo::unitsPerEMFromFT(
                            ftFontFace)));
                    totalAdvance += kerningAdvance;
                }

                run.m_glyphs.push_back(glyph);
                run.m_glyphPositions.push_back(
                    LayoutLocation(xOffset + totalAdvance, yOffset));

                // Read the advance in font units without loading the glyph:
                // once cairo selects a bitmap strike on a bitmap-only face,
                // a loaded glyph reports the strike's pixel advance instead.
                FT_Fixed advance = 0;
                FT_Get_Advance(ftFontFace, glyph, FT_LOAD_NO_SCALE, &advance);

                LayoutUnit width =
                    LayoutUnit((int)(advance * intSize)) /
                    LayoutUnit(
                        (int)(FontFaceImplCairo::unitsPerEMFromFT(ftFontFace)));
                totalAdvance += width;

                lastGlyph = glyph;
            }
        } else {
            totalAdvance += font->spaceWidth() * run.m_text.length();
        }

        run.m_runWidth = totalAdvance;
    }

    hb_buffer_destroy(hbBuffer);

    return result;
}

LayoutUnit FontImplCairo::measureText(const StringView& str)
{
    if (str.length() == 0 || size() == 0) {
        return 0;
    }
#ifdef STARFISH_ENABLE_TEST
    if (getenv("PIXEL_TEST") && strlen(getenv("PIXEL_TEST"))) {
        size_t count = 0;
        for (size_t i = str.start(); i < str.end(); i++) {
            count += Font::spaceSizeNumerator((*str.originalString())[i]);
        }
        return size() * ((float)count / SPACE_SIZE_DENOMINATOR);
    }
#endif
    LayoutUnit result;
    bool isSimpleCase = cairoBackendCanUseSimpleFontPath(this, str);

    if (isSimpleCase) {
        size_t length = str.length();
        auto accessData = str.bufferAccessData();

        for (size_t i = 0; i < length; i++) {
            char32_t ch = accessData.charAt(i);
            auto g = loadGlyph(ch);
            if (g.second.first) {
                result += g.second.second;
            } else {
                result += spaceWidth();
            }
        }
        result += m_letterSpacing * str.length();
        return result;
    }

    auto runs = generateFontCairoTextRuns(&str, this);
    for (size_t i = 0; i < runs.size(); i++) {
        FontCairoTextRun& run = runs[i];
        result += run.m_runWidth;
    }

    result += m_letterSpacing * str.length();

    return result;
}

// This follows how CanvasCairo.cpp's drawGlyphsCairo() places the glyphs.
Unit::Rect FontImplCairo::inkBounds(const StringView& str)
{
    Unit::Rect bounds;
    if (str.length() == 0 || size() == 0) {
        return bounds;
    }

    auto unite = [&](FontFaceImplCairo* face, unsigned glyph, float x,
                     float y) {
        auto box = face->outlineBox(glyph);
        if (box.xMin == box.xMax) {
            return;
        }
        if (face->needsEmboldening(weight())) {
            // FT_GlyphSlot_Embolden() adds this to the right and the top.
            box.xMax += face->m_unitsPerEM / 24;
            box.yMax += face->m_unitsPerEM / 24;
        }
        const float scale = size() / face->m_unitsPerEM;
        bounds.unite(Unit::Rect(x + box.xMin * scale, y - box.yMax * scale,
                                (box.xMax - box.xMin) * scale,
                                (box.yMax - box.yMin) * scale));
    };

    float x = 0;
    if (cairoBackendCanUseSimpleFontPath(this, str)) {
        auto accessData = str.bufferAccessData();
        for (size_t i = 0; i < accessData.length; i++) {
            auto glyph = loadGlyph(accessData.charAt(i));
            if (glyph.second.first) {
                unite(glyph.first.first, glyph.second.first, x, 0);
                x += glyph.second.second.toFloat();
            } else {
                // A character that no font has is painted as a box.
                bounds.unite(Unit::Rect(x, -metrics().m_ascender.toFloat(),
                                        spaceWidth(),
                                        metrics().m_fontHeight.toFloat()));
                x += spaceWidth();
            }
            x += m_letterSpacing;
        }
        return bounds;
    }

    for (const auto& run : generateFontCairoTextRuns(&str, this)) {
        for (size_t i = 0; i < run.m_glyphs.size(); i++) {
            const auto& position = run.m_glyphPositions[i];
            unite(run.m_fontFace, run.m_glyphs[i],
                  x + position.x().toFloat() + i * m_letterSpacing,
                  position.y().toFloat());
        }
        x += run.m_runWidth.toFloat() + run.m_glyphs.size() * m_letterSpacing;
    }
    return bounds;
}

std::pair<std::pair<FontFaceImplCairo*, size_t>,
          std::pair<unsigned, LayoutUnit>>
cairoBackendInternalLoadGlyph(Font* f, char32_t ch)
{
    FontImplCairo* cairoF = (FontImplCairo*)f;
    return cairoF->loadGlyph(ch);
}

bool cairoBackendCanUseSimpleFontPath(Font* f, const StringView& sv)
{
    if (sv.length() == 1) {
        return !charMayContainsGraphicSymbol(sv.charAt(0));
    }

    size_t length = sv.length();
    char32_t prev = UCHAR_INVALID_CODE;
    auto accessData = sv.bufferAccessData();
    for (size_t i = 0; i < length; i++) {
        char32_t ch = accessData.charAt(i);

        auto property = u_getIntPropertyValue(ch, UCHAR_BIDI_CLASS);
        if ((property == U_RIGHT_TO_LEFT) ||
            (property == U_RIGHT_TO_LEFT_ARABIC) ||
            (property == U_RIGHT_TO_LEFT_EMBEDDING) ||
            (property == U_RIGHT_TO_LEFT_OVERRIDE) ||
            (property == U_DIR_NON_SPACING_MARK)) {
            return false;
        }

        if (UBLOCK_HANGUL_JAMO == u_getIntPropertyValue(ch, UCHAR_BLOCK)) {
            return false;
        }

        if (i == 0) {
            prev = ch;
        } else {
            auto c1 = u_getIntPropertyValue(ch, UCHAR_GRAPHEME_CLUSTER_BREAK);
            auto c2 = u_getIntPropertyValue(prev, UCHAR_GRAPHEME_CLUSTER_BREAK);

            // Rule GB9, x (Extend | ZWJ)
            // Rule GB9a, x SpacingMark
            if (c1 == U_GCB_EXTEND || c1 == U_GCB_SPACING_MARK ||
                ch == 0x200D) {
                return false;
            }

            // Rule GB9b, Prepend x
            if (c2 == U_GCB_PREPEND) {
                return false;
            }
        }

        if (charMayContainsGraphicSymbol(ch)) {
            return false;
        }
    }

    if (f->fontKerning() == FontKerningAutoValue) {
        if (((FontFaceImplCairo*)(FontImplCairo*)f->fontFaceList()[0])
                ->m_supportsKerning) {
            if (f->size() >= STARFISH_FONT_CAIRO_MIN_ENABLE_KERNING_SIZE) {
                return false;
            }
        }
        return true;
    } else if (f->fontKerning() == FontKerningNormalValue) {
        return ((FontFaceImplCairo*)(FontImplCairo*)f->fontFaceList()[0])
            ->m_supportsKerning;
    } else {
        STARFISH_ASSERT(f->fontKerning() == FontKerningNoneValue);
        return true;
    }
}

bool unicodeBlockContainsGraphicSymbol(int unicodeBlock)
{
    switch (unicodeBlock) {
    case UBLOCK_LETTERLIKE_SYMBOLS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS_AND_ARROWS:
    case UBLOCK_MISCELLANEOUS_SYMBOLS_AND_PICTOGRAPHS:
    case UBLOCK_EMOTICONS:
    case UBLOCK_TRANSPORT_AND_MAP_SYMBOLS:
    case UBLOCK_SUPPLEMENTAL_SYMBOLS_AND_PICTOGRAPHS:
#ifndef UBLOCK_SUPPLEMENTAL_SYMBOLS_AND_PICTOGRAPHS // defined in ICU 64
#define UBLOCK_SUPPLEMENTAL_SYMBOLS_AND_PICTOGRAPHS 298
#endif
        return true;

    default:
        return false;
    }
}

bool charMayContainsGraphicSymbol(char32_t ch)
{
    // first symbol
    // U+2100..U+214F  Letterlike Symbols
    if (ch < 0x2100) {
        return false;
    }

    // cairo_glyph_path cannot process colored glyhs
    // but some symbol has color(like emoji)
    int ublock = u_getIntPropertyValue(ch, UCHAR_BLOCK);
    return unicodeBlockContainsGraphicSymbol(ublock);
}

FontSelector* FontSelector::create(Optional<Document*> document,
                                   PlatformFontSelector* platformFontSelector,
                                   PlatformFontCache* platformFontCache)
{
    return new FontSelectorImplCairo(document, platformFontSelector,
                                     platformFontCache);
}

Font* Font::createEmptyFont(FontSelector* s)
{
    return new FontImplCairo((FontSelectorImplCairo*)s);
}
} // namespace Starfish

#endif
