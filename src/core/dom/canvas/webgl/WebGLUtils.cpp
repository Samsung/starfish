/*
 * Copyright (c) 2023-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "StarfishConfig.h"
#include "WebGLUtils.h"
#include "platform/canvas/gl/IncludeGL.h"
#include "core/util/debug/Trace.h"
#include "core/util/String.h"
#include <cstring>
#include <unordered_map>

static bool isInternalFormatValidWebGL1(GLint internalFormat, GLenum format)
{
    return static_cast<GLenum>(internalFormat) == format;
}

static size_t getBytesPerPixelWebGL1(GLenum format, GLenum type)
{
    // Format      Type                Bytes per Pixel
    // ------------------------------------------------
    // RGBA        UNSIGNED_BYTE            4
    // RGB         UNSIGNED_BYTE            3
    // RGBA        UNSIGNED_SHORT_4_4_4_4   2
    // RGBA        UNSIGNED_SHORT_5_5_5_1   2
    // RGB         UNSIGNED_SHORT_5_6_5     2
    // LUMINANCE_ALPHA  UNSIGNED_BYTE       2
    // LUMINANCE   UNSIGNED_BYTE            1
    // ALPHA       UNSIGNED_BYTE            1
    //
    // Refs: Table 3.4: Valid pixel format and type combinations.
    // https://registry.khronos.org/OpenGL/specs/es/2.0/es_full_spec_2.0.pdf

    // FLOAT comes from OES_texture_float (4 bytes per channel) and
    // HALF_FLOAT_OES from OES_texture_half_float (2 bytes per channel).

    if (type == GL_UNSIGNED_BYTE || type == GL_FLOAT ||
        type == GL_HALF_FLOAT_OES) {
        size_t bytesPerChannel = type == GL_FLOAT            ? 4
                                 : type == GL_HALF_FLOAT_OES ? 2
                                                             : 1;
        if (format == GL_RGBA || format == GL_BGRA_EXT) {
            return 4 * bytesPerChannel;
        } else if (format == GL_RGB) {
            return 3 * bytesPerChannel;
        } else if (format == GL_LUMINANCE_ALPHA) {
            return 2 * bytesPerChannel;
        } else if (format == GL_LUMINANCE || format == GL_ALPHA) {
            return 1 * bytesPerChannel;
        }
    } else if (type == GL_UNSIGNED_SHORT_4_4_4_4) {
        if (format == GL_RGBA || format == GL_BGRA_EXT) {
            return 2;
        }
    } else if (type == GL_UNSIGNED_SHORT_5_5_5_1) {
        if (format == GL_RGBA || format == GL_BGRA_EXT) {
            return 2;
        }
    } else if (type == GL_UNSIGNED_SHORT_5_6_5) {
        if (format == GL_RGB) {
            return 2;
        }
    }

    STARFISH_UNIMPLEMENTED("format: 0x%04X, type: 0x%04X", format, type);
    return 0;
}

struct Combination {
    GLenum format;
    GLenum type;
    size_t bytesPerPixel;
    GLint internalFormat;
};

// https://registry.khronos.org/OpenGL/specs/es/3.0/es_spec_3.0.pdf
static const Combination combinationsWebGL2[] = {
    // Table 3.2: Valid combinations of format, type, and sized internalformat.
    { GL_RGBA, GL_UNSIGNED_BYTE, 4, GL_RGBA8 },
    { GL_RGBA, GL_UNSIGNED_BYTE, 4, GL_RGB5_A1 },
    { GL_RGBA, GL_UNSIGNED_BYTE, 4, GL_RGBA4 },
    { GL_RGBA, GL_UNSIGNED_BYTE, 4, GL_SRGB8_ALPHA8 },
    { GL_RGBA, GL_BYTE, 4, GL_RGBA8_SNORM },
    { GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, 2, GL_RGBA4 },
    { GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2, GL_RGB5_A1 },
    { GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, 4, GL_RGB10_A2 },
    { GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, 4, GL_RGB5_A1 },
    { GL_RGBA, GL_HALF_FLOAT, 8, GL_RGBA16F },
    { GL_RGBA, GL_FLOAT, 16, GL_RGBA32F },
    { GL_RGBA, GL_FLOAT, 16, GL_RGBA16F },
    { GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, 4, GL_RGBA8UI },
    { GL_RGBA_INTEGER, GL_BYTE, 4, GL_RGBA8I },
    { GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, 8, GL_RGBA16UI },
    { GL_RGBA_INTEGER, GL_SHORT, 8, GL_RGBA16I },
    { GL_RGBA_INTEGER, GL_UNSIGNED_INT, 16, GL_RGBA32UI },
    { GL_RGBA_INTEGER, GL_INT, 16, GL_RGBA32I },
    { GL_RGBA_INTEGER, GL_UNSIGNED_INT_2_10_10_10_REV, 4, GL_RGB10_A2UI },
    { GL_RGB, GL_UNSIGNED_BYTE, 3, GL_RGB8 },
    { GL_RGB, GL_UNSIGNED_BYTE, 3, GL_RGB565 },
    { GL_RGB, GL_UNSIGNED_BYTE, 3, GL_SRGB8 },
    { GL_RGB, GL_BYTE, 3, GL_RGB8_SNORM },
    { GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2, GL_RGB565 },
    { GL_RGB, GL_UNSIGNED_INT_10F_11F_11F_REV, 4, GL_R11F_G11F_B10F },
    { GL_RGB, GL_UNSIGNED_INT_5_9_9_9_REV, 4, GL_RGB9_E5 },
    { GL_RGB, GL_HALF_FLOAT, 6, GL_RGB16F },
    { GL_RGB, GL_HALF_FLOAT, 6, GL_R11F_G11F_B10F },
    { GL_RGB, GL_HALF_FLOAT, 6, GL_RGB9_E5 },
    { GL_RGB, GL_FLOAT, 12, GL_RGB32F },
    { GL_RGB, GL_FLOAT, 12, GL_RGB16F },
    { GL_RGB, GL_FLOAT, 12, GL_R11F_G11F_B10F },
    { GL_RGB, GL_FLOAT, 12, GL_RGB9_E5 },
    { GL_RGB_INTEGER, GL_UNSIGNED_BYTE, 3, GL_RGB8UI },
    { GL_RGB_INTEGER, GL_BYTE, 3, GL_RGB8I },
    { GL_RGB_INTEGER, GL_UNSIGNED_SHORT, 6, GL_RGB16UI },
    { GL_RGB_INTEGER, GL_SHORT, 6, GL_RGB16I },
    { GL_RGB_INTEGER, GL_UNSIGNED_INT, 12, GL_RGB32UI },
    { GL_RGB_INTEGER, GL_INT, 12, GL_RGB32I },
    { GL_RG, GL_UNSIGNED_BYTE, 2, GL_RG8 },
    { GL_RG, GL_BYTE, 2, GL_RG8_SNORM },
    { GL_RG, GL_HALF_FLOAT, 4, GL_RG16F },
    { GL_RG, GL_FLOAT, 8, GL_RG32F },
    { GL_RG, GL_FLOAT, 8, GL_RG16F },
    { GL_RG_INTEGER, GL_UNSIGNED_BYTE, 2, GL_RG8UI },
    { GL_RG_INTEGER, GL_BYTE, 2, GL_RG8I },
    { GL_RG_INTEGER, GL_UNSIGNED_SHORT, 4, GL_RG16UI },
    { GL_RG_INTEGER, GL_SHORT, 4, GL_RG16I },
    { GL_RG_INTEGER, GL_UNSIGNED_INT, 8, GL_RG32UI },
    { GL_RG_INTEGER, GL_INT, 8, GL_RG32I },
    { GL_RED, GL_UNSIGNED_BYTE, 1, GL_R8 },
    { GL_RED, GL_BYTE, 1, GL_R8_SNORM },
    { GL_RED, GL_HALF_FLOAT, 2, GL_R16F },
    { GL_RED, GL_FLOAT, 4, GL_R32F },
    { GL_RED, GL_FLOAT, 4, GL_R16F },
    { GL_RED_INTEGER, GL_UNSIGNED_BYTE, 1, GL_R8UI },
    { GL_RED_INTEGER, GL_BYTE, 1, GL_R8I },
    { GL_RED_INTEGER, GL_UNSIGNED_SHORT, 2, GL_R16UI },
    { GL_RED_INTEGER, GL_SHORT, 2, GL_R16I },
    { GL_RED_INTEGER, GL_UNSIGNED_INT, 4, GL_R32UI },
    { GL_RED_INTEGER, GL_INT, 4, GL_R32I },
    { GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, 2, GL_DEPTH_COMPONENT16 },
    { GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 4, GL_DEPTH_COMPONENT24 },
    { GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, 4, GL_DEPTH_COMPONENT16 },
    { GL_DEPTH_COMPONENT, GL_FLOAT, 4, GL_DEPTH_COMPONENT32F },
    { GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, 4, GL_DEPTH24_STENCIL8 },
    { GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, 8,
      GL_DEPTH32F_STENCIL8 },
    // Table 3.3: Valid combinations of format, type, and unsized
    // internalformat.
    { GL_RGBA, GL_UNSIGNED_BYTE, 4, GL_RGBA },
    { GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, 2, GL_RGBA },
    { GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2, GL_RGBA },
    { GL_RGB, GL_UNSIGNED_BYTE, 3, GL_RGB },
    { GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2, GL_RGB },
    { GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, 2, GL_LUMINANCE_ALPHA },
    { GL_LUMINANCE, GL_UNSIGNED_BYTE, 1, GL_LUMINANCE },
    { GL_ALPHA, GL_UNSIGNED_BYTE, 1, GL_ALPHA },
};

static bool isInternalFormatValidWebGL2(GLint internalFormat, GLenum format,
                                        GLenum type)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.internalFormat == internalFormat &&
            combination.format == format && combination.type == type) {
            return true;
        }
    }
    return false;
}

static size_t getBytesPerPixelWebGL2(GLenum format, GLenum type)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.format == format && combination.type == type) {
            return combination.bytesPerPixel;
        }
    }

    STARFISH_UNIMPLEMENTED("format: 0x%04X, type: 0x%04X", format, type);
    return 0;
}

namespace Starfish {
bool Pixel::isInternalFormatValid(GLint internalFormat, GLenum format,
                                  GLenum type, int webGLVersion)
{
    if (webGLVersion == 1) {
        return isInternalFormatValidWebGL1(internalFormat, format);
    }
    if (webGLVersion == 2) {
        return isInternalFormatValidWebGL2(internalFormat, format, type);
    }
    return false;
}

bool Pixel::isKnownInternalFormatWebGL2(GLint internalFormat)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.internalFormat == internalFormat) {
            return true;
        }
    }
    return false;
}

bool Pixel::isTexImageSourceInternalFormat(GLint internalFormat)
{
    switch (internalFormat) {
    case GL_RGB:
    case GL_RGBA:
    case GL_LUMINANCE_ALPHA:
    case GL_LUMINANCE:
    case GL_ALPHA:
    case GL_R8:
    case GL_R16F:
    case GL_R32F:
    case GL_R8UI:
    case GL_RG8:
    case GL_RG16F:
    case GL_RG32F:
    case GL_RG8UI:
    case GL_RGB8:
    case GL_SRGB8:
    case GL_RGB565:
    case GL_R11F_G11F_B10F:
    case GL_RGB9_E5:
    case GL_RGB16F:
    case GL_RGB32F:
    case GL_RGB8UI:
    case GL_RGBA8:
    case GL_SRGB8_ALPHA8:
    case GL_RGB5_A1:
    case GL_RGB10_A2:
    case GL_RGBA4:
    case GL_RGBA16F:
    case GL_RGBA32F:
    case GL_RGBA8UI:
        return true;
    default:
        return false;
    }
}

bool Pixel::formatAndTypeOf(GLint internalFormat, GLenum& format, GLenum& type)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.internalFormat == internalFormat) {
            format = combination.format;
            type = combination.type;
            return true;
        }
    }
    return false;
}

bool Pixel::isKnownFormatWebGL2(GLenum format)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.format == format) {
            return true;
        }
    }
    return false;
}

bool Pixel::isKnownTypeWebGL2(GLenum type)
{
    for (const Combination& combination : combinationsWebGL2) {
        if (combination.type == type) {
            return true;
        }
    }
    return false;
}

Optional<CompressedFormatInfo> Pixel::compressedFormatInfo(GLenum format)
{
    // https://registry.khronos.org/webgl/extensions/WEBGL_compressed_texture_s3tc/
    // COMPRESSED_RGB_S3TC_DXT1_EXT (0x83F0) .. COMPRESSED_RGBA_S3TC_DXT5_EXT
    // (0x83F3): the two DXT1 formats use 8 bytes per 4x4 block, DXT3 and
    // DXT5 16.
    if (format >= 0x83F0 && format <= 0x83F3) {
        return CompressedFormatInfo{ "WEBGL_compressed_texture_s3tc", 4, 4,
                                     static_cast<uint8_t>(
                                         format <= 0x83F1 ? 8 : 16) };
    }

    // https://registry.khronos.org/webgl/extensions/WEBGL_compressed_texture_etc1/
    // COMPRESSED_RGB_ETC1_WEBGL (0x8D64), 8 bytes per 4x4 block
    if (format == 0x8D64) {
        return CompressedFormatInfo{ "WEBGL_compressed_texture_etc1", 4, 4, 8 };
    }

    // https://registry.khronos.org/webgl/extensions/WEBGL_compressed_texture_etc/
    // COMPRESSED_R11_EAC (0x9270) .. COMPRESSED_SRGB8_ALPHA8_ETC2_EAC (0x9279)
    if (format >= 0x9270 && format <= 0x9279) {
        // The two-channel EAC and the RGBA8 formats use 16 bytes per 4x4
        // block, the rest 8.
        const bool isWide = format == 0x9272 || format == 0x9273 ||
                            format == 0x9278 || format == 0x9279;
        return CompressedFormatInfo{ "WEBGL_compressed_texture_etc", 4, 4,
                                     static_cast<uint8_t>(isWide ? 16 : 8) };
    }

    // https://registry.khronos.org/webgl/extensions/WEBGL_compressed_texture_astc/
    // COMPRESSED_RGBA_ASTC_4x4_KHR (0x93B0) and
    // COMPRESSED_SRGB8_ALPHA8_ASTC_4x4_KHR (0x93D0) each start a run of the
    // same 14 block footprints; every ASTC block is 16 bytes.
    static const uint8_t astcFootprints[][2] = {
        { 4, 4 },  { 5, 4 },   { 5, 5 },   { 6, 5 },   { 6, 6 },
        { 8, 5 },  { 8, 6 },   { 8, 8 },   { 10, 5 },  { 10, 6 },
        { 10, 8 }, { 10, 10 }, { 12, 10 }, { 12, 12 },
    };
    const size_t astcCount = sizeof(astcFootprints) / sizeof(astcFootprints[0]);
    for (GLenum first : { 0x93B0u, 0x93D0u }) {
        if (format >= first && format < first + astcCount) {
            const uint8_t* footprint = astcFootprints[format - first];
            return CompressedFormatInfo{ "WEBGL_compressed_texture_astc",
                                         footprint[0], footprint[1], 16 };
        }
    }
    return Optional<CompressedFormatInfo>();
}

bool Pixel::isSizedInternalFormat(GLenum internalformat)
{
    if (internalformat == GL_RGBA || internalformat == GL_RGB ||
        internalformat == GL_ALPHA || internalformat == GL_LUMINANCE ||
        internalformat == GL_LUMINANCE_ALPHA) {
        return false;
    }

    for (const Combination& combination : combinationsWebGL2) {
        if (combination.internalFormat == static_cast<GLint>(internalformat)) {
            return true;
        }
    }
    switch (internalformat) {
    case GL_DEPTH_COMPONENT16:
    case GL_DEPTH_COMPONENT24:
    case GL_DEPTH_COMPONENT32F:
    case GL_DEPTH24_STENCIL8:
    case GL_DEPTH32F_STENCIL8:
    case GL_STENCIL_INDEX8:
        return true;
    default:
        return false;
    }
}

size_t Pixel::getBytesPerPixel(GLenum format, GLenum type, int webGLVersion)
{
    if (webGLVersion == 1) {
        return getBytesPerPixelWebGL1(format, type);
    }
    if (webGLVersion == 2) {
        return getBytesPerPixelWebGL2(format, type);
    }
    STARFISH_ASSERT_NOT_REACHED();
    return 0;
}

GLushort Pixel::makePixel5551(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return (((r >> 3) & 0x1F) << 11) | (((g >> 3) & 0x1F) << 6) |
           (((b >> 3) & 0x1F) << 1) | ((a >> 7) & 0x01);
}

GLushort Pixel::makePixel4444(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return (((r >> 4) & 0xF) << 12) | (((g >> 4) & 0xF) << 8) |
           (((b >> 4) & 0xF) << 4) | ((a >> 4) & 0xF);
}

GLushort Pixel::makePixel565(uint8_t r, uint8_t g, uint8_t b)
{
    return (((r >> 3) & 0x1F) << 11) | (((g >> 2) & 0x3F) << 5) |
           ((b >> 3) & 0x1F);
}

GLushort Pixel::makeHalfFloat(float value)
{
    STARFISH_ASSERT(value >= 0 && value <= 1);
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    int exponent = static_cast<int>((bits >> 23) & 0xFF) - 127 + 15;
    uint32_t mantissa = bits & 0x7FFFFF;
    if (exponent <= 0) {
        // Below 2^-14 the half is denormal: the implicit leading one moves
        // into the mantissa.
        if (exponent < -10) {
            return 0;
        }
        uint32_t shift = 14 - exponent;
        return ((mantissa | 0x800000) + (1u << (shift - 1))) >> shift;
    }
    // Round to nearest; a carry out of the mantissa bumps the exponent.
    return ((exponent << 10) | (mantissa >> 13)) + ((mantissa >> 12) & 1);
}

uint32_t Pixel::makePixel10F11F11F(float r, float g, float b)
{
    // The unsigned 11- and 10-bit floats are a half float without its sign
    // and with 6 or 5 mantissa bits, rounded to nearest. Rounding through the
    // half float can land one unit in the last place off a direct rounding.
    uint32_t red = (makeHalfFloat(r) + 0x8) >> 4;
    uint32_t green = (makeHalfFloat(g) + 0x8) >> 4;
    uint32_t blue = (makeHalfFloat(b) + 0x10) >> 5;
    return red | (green << 11) | (blue << 22);
}

uint32_t Pixel::makePixel2101010(float r, float g, float b, float a)
{
    auto unorm = [](float value, float max) -> uint32_t {
        return static_cast<uint32_t>(value * max + 0.5f);
    };
    return unorm(r, 1023) | (unorm(g, 1023) << 10) | (unorm(b, 1023) << 20) |
           (unorm(a, 3) << 30);
}

#if !defined(NDEBUG)
// Known encodings, checked once when a debug build loads.
static const bool s_pixelEncodingsChecked = [] {
    STARFISH_ASSERT(Pixel::makeHalfFloat(0) == 0);
    STARFISH_ASSERT(Pixel::makeHalfFloat(1) == 0x3C00);
    STARFISH_ASSERT(Pixel::makeHalfFloat(0.5f) == 0x3800);
    STARFISH_ASSERT(Pixel::makeHalfFloat(1 / 255.f) == 0x1C04);
    STARFISH_ASSERT(Pixel::makeHalfFloat(1 / 16777216.f) == 0x0001);
    STARFISH_ASSERT(Pixel::makePixel10F11F11F(1, 0.5f, 0) == 0x1C03C0);
    STARFISH_ASSERT(Pixel::makePixel10F11F11F(0, 0, 1) == 0x78000000);
    STARFISH_ASSERT(Pixel::makePixel2101010(1, 0, 1, 1) == 0xFFF003FF);
    return true;
}();
#endif

std::string glValueString(uint32_t value)
{
#if defined(ENABLE_TRACE)
#define V(n) \
    case n:  \
        return StringUtils::formatString("0x%04X ", value) + #n;

    switch (value) {
        V(GL_DEPTH_BUFFER_BIT)
        V(GL_STENCIL_BUFFER_BIT)
        V(GL_COLOR_BUFFER_BIT)
        V(GL_SRC_COLOR)
        V(GL_ONE_MINUS_SRC_COLOR)
        V(GL_SRC_ALPHA)
        V(GL_ONE_MINUS_SRC_ALPHA)
        V(GL_DST_ALPHA)
        V(GL_ONE_MINUS_DST_ALPHA)
        V(GL_DST_COLOR)
        V(GL_ONE_MINUS_DST_COLOR)
        V(GL_SRC_ALPHA_SATURATE)
        V(GL_FUNC_ADD)
        V(GL_BLEND_EQUATION_ALPHA)
        V(GL_FUNC_SUBTRACT)
        V(GL_FUNC_REVERSE_SUBTRACT)
        V(GL_BLEND_DST_RGB)
        V(GL_BLEND_SRC_RGB)
        V(GL_BLEND_DST_ALPHA)
        V(GL_BLEND_SRC_ALPHA)
        V(GL_CONSTANT_COLOR)
        V(GL_ONE_MINUS_CONSTANT_COLOR)
        V(GL_CONSTANT_ALPHA)
        V(GL_ONE_MINUS_CONSTANT_ALPHA)
        V(GL_BLEND_COLOR)
        V(GL_ARRAY_BUFFER)
        V(GL_ELEMENT_ARRAY_BUFFER)
        V(GL_ARRAY_BUFFER_BINDING)
        V(GL_ELEMENT_ARRAY_BUFFER_BINDING)
        V(GL_STREAM_DRAW)
        V(GL_STATIC_DRAW)
        V(GL_DYNAMIC_DRAW)
        V(GL_BUFFER_SIZE)
        V(GL_BUFFER_USAGE)
        V(GL_CURRENT_VERTEX_ATTRIB)
        V(GL_FRONT)
        V(GL_BACK)
        V(GL_FRONT_AND_BACK)
        V(GL_TEXTURE_2D)
        V(GL_CULL_FACE)
        V(GL_BLEND)
        V(GL_DITHER)
        V(GL_STENCIL_TEST)
        V(GL_DEPTH_TEST)
        V(GL_SCISSOR_TEST)
        V(GL_POLYGON_OFFSET_FILL)
        V(GL_SAMPLE_ALPHA_TO_COVERAGE)
        V(GL_SAMPLE_COVERAGE)
        V(GL_INVALID_ENUM)
        V(GL_INVALID_VALUE)
        V(GL_INVALID_OPERATION)
        V(GL_OUT_OF_MEMORY)
        V(GL_CW)
        V(GL_CCW)
        V(GL_LINE_WIDTH)
        V(GL_ALIASED_POINT_SIZE_RANGE)
        V(GL_ALIASED_LINE_WIDTH_RANGE)
        V(GL_CULL_FACE_MODE)
        V(GL_FRONT_FACE)
        V(GL_DEPTH_RANGE)
        V(GL_DEPTH_WRITEMASK)
        V(GL_DEPTH_CLEAR_VALUE)
        V(GL_DEPTH_FUNC)
        V(GL_STENCIL_CLEAR_VALUE)
        V(GL_STENCIL_FUNC)
        V(GL_STENCIL_FAIL)
        V(GL_STENCIL_PASS_DEPTH_FAIL)
        V(GL_STENCIL_PASS_DEPTH_PASS)
        V(GL_STENCIL_REF)
        V(GL_STENCIL_VALUE_MASK)
        V(GL_STENCIL_WRITEMASK)
        V(GL_STENCIL_BACK_FUNC)
        V(GL_STENCIL_BACK_FAIL)
        V(GL_STENCIL_BACK_PASS_DEPTH_FAIL)
        V(GL_STENCIL_BACK_PASS_DEPTH_PASS)
        V(GL_STENCIL_BACK_REF)
        V(GL_STENCIL_BACK_VALUE_MASK)
        V(GL_STENCIL_BACK_WRITEMASK)
        V(GL_VIEWPORT)
        V(GL_SCISSOR_BOX)
        V(GL_COLOR_CLEAR_VALUE)
        V(GL_COLOR_WRITEMASK)
        V(GL_UNPACK_ALIGNMENT)
        V(GL_PACK_ALIGNMENT)
        V(GL_MAX_TEXTURE_SIZE)
        V(GL_MAX_VIEWPORT_DIMS)
        V(GL_SUBPIXEL_BITS)
        V(GL_RED_BITS)
        V(GL_GREEN_BITS)
        V(GL_BLUE_BITS)
        V(GL_ALPHA_BITS)
        V(GL_DEPTH_BITS)
        V(GL_STENCIL_BITS)
        V(GL_POLYGON_OFFSET_UNITS)
        V(GL_POLYGON_OFFSET_FACTOR)
        V(GL_TEXTURE_BINDING_2D)
        V(GL_SAMPLE_BUFFERS)
        V(GL_SAMPLES)
        V(GL_SAMPLE_COVERAGE_VALUE)
        V(GL_SAMPLE_COVERAGE_INVERT)
        V(GL_NUM_COMPRESSED_TEXTURE_FORMATS)
        V(GL_COMPRESSED_TEXTURE_FORMATS)
        V(GL_DONT_CARE)
        V(GL_FASTEST)
        V(GL_NICEST)
        V(GL_GENERATE_MIPMAP_HINT)
        V(GL_BYTE)
        V(GL_UNSIGNED_BYTE)
        V(GL_SHORT)
        V(GL_UNSIGNED_SHORT)
        V(GL_INT)
        V(GL_UNSIGNED_INT)
        V(GL_FLOAT)
        V(GL_FIXED)
        V(GL_DEPTH_COMPONENT)
        V(GL_ALPHA)
        V(GL_RGB)
        V(GL_RGBA)
        V(GL_LUMINANCE)
        V(GL_LUMINANCE_ALPHA)
        V(GL_UNSIGNED_SHORT_4_4_4_4)
        V(GL_UNSIGNED_SHORT_5_5_5_1)
        V(GL_UNSIGNED_SHORT_5_6_5)
        V(GL_FRAGMENT_SHADER)
        V(GL_VERTEX_SHADER)
        V(GL_MAX_VERTEX_ATTRIBS)
        V(GL_MAX_VERTEX_UNIFORM_VECTORS)
        V(GL_MAX_VARYING_VECTORS)
        V(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS)
        V(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS)
        V(GL_MAX_TEXTURE_IMAGE_UNITS)
        V(GL_MAX_FRAGMENT_UNIFORM_VECTORS)
        V(GL_SHADER_TYPE)
        V(GL_DELETE_STATUS)
        V(GL_LINK_STATUS)
        V(GL_VALIDATE_STATUS)
        V(GL_ATTACHED_SHADERS)
        V(GL_ACTIVE_UNIFORMS)
        V(GL_ACTIVE_UNIFORM_MAX_LENGTH)
        V(GL_ACTIVE_ATTRIBUTES)
        V(GL_ACTIVE_ATTRIBUTE_MAX_LENGTH)
        V(GL_SHADING_LANGUAGE_VERSION)
        V(GL_CURRENT_PROGRAM)
        V(GL_NEVER)
        V(GL_LESS)
        V(GL_EQUAL)
        V(GL_LEQUAL)
        V(GL_GREATER)
        V(GL_NOTEQUAL)
        V(GL_GEQUAL)
        V(GL_ALWAYS)
        V(GL_KEEP)
        V(GL_REPLACE)
        V(GL_INCR)
        V(GL_DECR)
        V(GL_INVERT)
        V(GL_INCR_WRAP)
        V(GL_DECR_WRAP)
        V(GL_VENDOR)
        V(GL_RENDERER)
        V(GL_VERSION)
        V(GL_EXTENSIONS)
        V(GL_NEAREST)
        V(GL_LINEAR)
        V(GL_NEAREST_MIPMAP_NEAREST)
        V(GL_LINEAR_MIPMAP_NEAREST)
        V(GL_NEAREST_MIPMAP_LINEAR)
        V(GL_LINEAR_MIPMAP_LINEAR)
        V(GL_TEXTURE_MAG_FILTER)
        V(GL_TEXTURE_MIN_FILTER)
        V(GL_TEXTURE_WRAP_S)
        V(GL_TEXTURE_WRAP_T)
        V(GL_TEXTURE)
        V(GL_TEXTURE_CUBE_MAP)
        V(GL_TEXTURE_BINDING_CUBE_MAP)
        V(GL_TEXTURE_CUBE_MAP_POSITIVE_X)
        V(GL_TEXTURE_CUBE_MAP_NEGATIVE_X)
        V(GL_TEXTURE_CUBE_MAP_POSITIVE_Y)
        V(GL_TEXTURE_CUBE_MAP_NEGATIVE_Y)
        V(GL_TEXTURE_CUBE_MAP_POSITIVE_Z)
        V(GL_TEXTURE_CUBE_MAP_NEGATIVE_Z)
        V(GL_MAX_CUBE_MAP_TEXTURE_SIZE)
        V(GL_TEXTURE0)
        V(GL_TEXTURE1)
        V(GL_TEXTURE2)
        V(GL_TEXTURE3)
        V(GL_TEXTURE4)
        V(GL_TEXTURE5)
        V(GL_TEXTURE6)
        V(GL_TEXTURE7)
        V(GL_TEXTURE8)
        V(GL_TEXTURE9)
        V(GL_TEXTURE10)
        V(GL_TEXTURE11)
        V(GL_TEXTURE12)
        V(GL_TEXTURE13)
        V(GL_TEXTURE14)
        V(GL_TEXTURE15)
        V(GL_TEXTURE16)
        V(GL_TEXTURE17)
        V(GL_TEXTURE18)
        V(GL_TEXTURE19)
        V(GL_TEXTURE20)
        V(GL_TEXTURE21)
        V(GL_TEXTURE22)
        V(GL_TEXTURE23)
        V(GL_TEXTURE24)
        V(GL_TEXTURE25)
        V(GL_TEXTURE26)
        V(GL_TEXTURE27)
        V(GL_TEXTURE28)
        V(GL_TEXTURE29)
        V(GL_TEXTURE30)
        V(GL_TEXTURE31)
        V(GL_ACTIVE_TEXTURE)
        V(GL_REPEAT)
        V(GL_CLAMP_TO_EDGE)
        V(GL_MIRRORED_REPEAT)
        V(GL_FLOAT_VEC2)
        V(GL_FLOAT_VEC3)
        V(GL_FLOAT_VEC4)
        V(GL_INT_VEC2)
        V(GL_INT_VEC3)
        V(GL_INT_VEC4)
        V(GL_BOOL)
        V(GL_BOOL_VEC2)
        V(GL_BOOL_VEC3)
        V(GL_BOOL_VEC4)
        V(GL_FLOAT_MAT2)
        V(GL_FLOAT_MAT3)
        V(GL_FLOAT_MAT4)
        V(GL_SAMPLER_2D)
        V(GL_SAMPLER_CUBE)
        V(GL_VERTEX_ATTRIB_ARRAY_ENABLED)
        V(GL_VERTEX_ATTRIB_ARRAY_SIZE)
        V(GL_VERTEX_ATTRIB_ARRAY_STRIDE)
        V(GL_VERTEX_ATTRIB_ARRAY_TYPE)
        V(GL_VERTEX_ATTRIB_ARRAY_NORMALIZED)
        V(GL_VERTEX_ATTRIB_ARRAY_POINTER)
        V(GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING)
        V(GL_IMPLEMENTATION_COLOR_READ_TYPE)
        V(GL_IMPLEMENTATION_COLOR_READ_FORMAT)
        V(GL_COMPILE_STATUS)
        V(GL_INFO_LOG_LENGTH)
        V(GL_SHADER_SOURCE_LENGTH)
        V(GL_SHADER_COMPILER)
        V(GL_SHADER_BINARY_FORMATS)
        V(GL_NUM_SHADER_BINARY_FORMATS)
        V(GL_LOW_FLOAT)
        V(GL_MEDIUM_FLOAT)
        V(GL_HIGH_FLOAT)
        V(GL_LOW_INT)
        V(GL_MEDIUM_INT)
        V(GL_HIGH_INT)
        V(GL_FRAMEBUFFER)
        V(GL_RENDERBUFFER)
        V(GL_RGBA4)
        V(GL_RGB5_A1)
        V(GL_RGB565)
        V(GL_DEPTH_COMPONENT16)
        V(GL_STENCIL_INDEX8)
        V(GL_RENDERBUFFER_WIDTH)
        V(GL_RENDERBUFFER_HEIGHT)
        V(GL_RENDERBUFFER_INTERNAL_FORMAT)
        V(GL_RENDERBUFFER_RED_SIZE)
        V(GL_RENDERBUFFER_GREEN_SIZE)
        V(GL_RENDERBUFFER_BLUE_SIZE)
        V(GL_RENDERBUFFER_ALPHA_SIZE)
        V(GL_RENDERBUFFER_DEPTH_SIZE)
        V(GL_RENDERBUFFER_STENCIL_SIZE)
        V(GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE)
        V(GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME)
        V(GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL)
        V(GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE)
        V(GL_COLOR_ATTACHMENT0)
        V(GL_DEPTH_ATTACHMENT)
        V(GL_STENCIL_ATTACHMENT)
        V(GL_FRAMEBUFFER_COMPLETE)
        V(GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT)
        V(GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT)
        V(GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS)
        V(GL_FRAMEBUFFER_UNSUPPORTED)
        V(GL_FRAMEBUFFER_BINDING)
        V(GL_RENDERBUFFER_BINDING)
        V(GL_MAX_RENDERBUFFER_SIZE)
        V(GL_INVALID_FRAMEBUFFER_OPERATION)
        // gl2ext
        V(GL_BGRA_EXT)
    default:
        break;
    };
#undef V
#endif
    return StringUtils::formatString("0x%04X", value);
}

} // namespace Starfish

#endif
