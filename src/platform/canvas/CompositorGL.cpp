/*
 *  Copyright (C) 2011 Google Inc. All rights reserved.
 *  Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
 *  Copyright (C) 2012 Igalia S.L.
 *  Copyright (c) 2018-present Samsung Electronics Co., Ltd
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
#include "LWEWebView.h"

#if !defined(STARFISH_HEADLESS)

#include "core/style/Style.h"
#include "core/modules/canvas/Canvas.h"
#include "core/modules/canvas/Compositor.h"
#include "core/modules/canvas/ShadowBlur.h"
#include "core/modules/canvas/image/NativeImageData.h"
#include "core/page/WebView.h"
#include "core/modules/renderer/Renderer.h"
#include "core/modules/canvas/CompositorFactory.h"
#include "core/dom/canvas/webgl/gl/SurfaceCreationScope.h"

#if defined(STARFISH_ENABLE_WEBGL)
#include "core/dom/canvas/webgl/gl/GLContext.h"
#endif

#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
#include "platform/multimedia/MediaPlayerFFmpeg.h"
#endif

#include <array>
#include <atomic>
#include <cstdio>
#include <list>
#include <clipper2/clipper.h>
#include <stdlib.h>

#if defined(STARFISH_ENABLE_TEST)
#include <dlfcn.h>
#endif

namespace std {
template <>
struct tuple_size<Clipper2Lib::PointD> : integral_constant<size_t, 2> {};

template <>
struct tuple_element<0, Clipper2Lib::PointD> {
    typedef double type;
};

template <>
struct tuple_element<1, Clipper2Lib::PointD> {
    typedef double type;
};

template <std::size_t N>
const typename std::tuple_element<N, Clipper2Lib::PointD>::type& get(
    const Clipper2Lib::PointD& p);

template <>
inline const double& get<0>(const Clipper2Lib::PointD& p)
{
    return p.x;
}

template <>
inline const double& get<1>(const Clipper2Lib::PointD& p)
{
    return p.y;
}
} // namespace std

#include <earcut.hpp>
// The number type to use for tessellation
using Coord = double;
// The index type. Defaults to uint32_t, but you can also pass uint16_t if you
// know that your
// data won't have more than 65536 vertices.
using N = uint16_t;
// Create array
using Point = std::array<Coord, 2>;

#include "platform/canvas/gl/IncludeGL.h"
#include "platform/canvas/gl/GL.h"

#if defined(STARFISH_ENABLE_TEST) && defined(PORT_CANVAS_BACKEND_CAIRO)
#include <cairo.h>
namespace Starfish {

void dumpTextureToPNG(GL* gl, GLuint textureId, int width, int height,
                      const char* path, GLenum textureTarget = GL_TEXTURE_2D);
}
#endif

#if defined(STARFISH_ANDROID)
static void logEglError(const char* name) noexcept
{
    const char* err;
    switch (eglGetError()) {
    case EGL_NOT_INITIALIZED:
        err = "EGL_NOT_INITIALIZED";
        break;
    case EGL_BAD_ACCESS:
        err = "EGL_BAD_ACCESS";
        break;
    case EGL_BAD_ALLOC:
        err = "EGL_BAD_ALLOC";
        break;
    case EGL_BAD_ATTRIBUTE:
        err = "EGL_BAD_ATTRIBUTE";
        break;
    case EGL_BAD_CONTEXT:
        err = "EGL_BAD_CONTEXT";
        break;
    case EGL_BAD_CONFIG:
        err = "EGL_BAD_CONFIG";
        break;
    case EGL_BAD_CURRENT_SURFACE:
        err = "EGL_BAD_CURRENT_SURFACE";
        break;
    case EGL_BAD_DISPLAY:
        err = "EGL_BAD_DISPLAY";
        break;
    case EGL_BAD_SURFACE:
        err = "EGL_BAD_SURFACE";
        break;
    case EGL_BAD_MATCH:
        err = "EGL_BAD_MATCH";
        break;
    case EGL_BAD_PARAMETER:
        err = "EGL_BAD_PARAMETER";
        break;
    case EGL_BAD_NATIVE_PIXMAP:
        err = "EGL_BAD_NATIVE_PIXMAP";
        break;
    case EGL_BAD_NATIVE_WINDOW:
        err = "EGL_BAD_NATIVE_WINDOW";
        break;
    case EGL_CONTEXT_LOST:
        err = "EGL_CONTEXT_LOST";
        break;
    default:
        err = "unknown";
        break;
    }
    STARFISH_LOG_ERROR("%s failed with %s", name, err);
}
#endif

#if defined(STARFISH_TIZEN)
#define EVAS_GL_IMAGE_PRESERVED 0x30D2
#define EVAS_GL_NATIVE_SURFACE_TIZEN 0x32A1
#if defined(STARFISH_SHELL_EFL) && defined(STARFISH_GLIB_CAIRO_GL)
#include <tbm_surface.h>
typedef GLint EGLint;
#define EGL_TRUE 1
#define EGL_NONE 0x3038
#define EGL_IMAGE_PRESERVED_KHR 0x30D2
#define EGL_NATIVE_SURFACE_TIZEN 0x32A1
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>

#include <tbm_bufmgr.h>
#include <tbm_surface.h>
#include <tbm_surface_internal.h>

#ifndef EGL_DMA_BUF_PLANE3_FD_EXT
#define EGL_DMA_BUF_PLANE3_FD_EXT 0x3440
#endif
#ifndef EGL_DMA_BUF_PLANE3_OFFSET_EXT
#define EGL_DMA_BUF_PLANE3_OFFSET_EXT 0x3441
#endif
#ifndef EGL_DMA_BUF_PLANE3_PITCH_EXT
#define EGL_DMA_BUF_PLANE3_PITCH_EXT 0x3442
#endif
#define EGL_ATTRIBUTE_MAX 50

#define EGL_NATIVE_SURFACE_TIZEN 0x32A1

#define RETURN_IF_INVALID_INDEX(atti, attrib_max) \
    if ((atti) >= (attrib_max)) {                 \
        return false;                             \
    }

static bool prepareEglAttributeList(EGLint* attribs, int attrib_max,
                                    tbm_surface_h tbm_surface)
{
    int atti = 0;
    tbm_bo tbo = nullptr;
    int bo_idx, num_planes, i;
    int plane_fd_ext[] = { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
                           EGL_DMA_BUF_PLANE2_FD_EXT,
                           EGL_DMA_BUF_PLANE3_FD_EXT };
    int plane_offset_ext[] = { EGL_DMA_BUF_PLANE0_OFFSET_EXT,
                               EGL_DMA_BUF_PLANE1_OFFSET_EXT,
                               EGL_DMA_BUF_PLANE2_OFFSET_EXT,
                               EGL_DMA_BUF_PLANE3_OFFSET_EXT };
    int plane_pitch_ext[] = { EGL_DMA_BUF_PLANE0_PITCH_EXT,
                              EGL_DMA_BUF_PLANE1_PITCH_EXT,
                              EGL_DMA_BUF_PLANE2_PITCH_EXT,
                              EGL_DMA_BUF_PLANE3_PITCH_EXT };

    tbm_surface_info_s info;
    if (tbm_surface_get_info(tbm_surface, &info) != TBM_SURFACE_ERROR_NONE) {
        return false;
    }

    attribs[atti++] = EGL_WIDTH;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    attribs[atti++] = info.width;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    attribs[atti++] = EGL_HEIGHT;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    attribs[atti++] = info.height;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    attribs[atti++] = EGL_LINUX_DRM_FOURCC_EXT;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    attribs[atti++] = info.format;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    num_planes = tbm_surface_internal_get_num_planes(info.format);
    for (i = 0; i < num_planes; i++) {
        bo_idx = tbm_surface_internal_get_plane_bo_idx(tbm_surface, i);
        tbo = tbm_surface_internal_get_bo(tbm_surface, bo_idx);
        attribs[atti++] = plane_fd_ext[i];
        RETURN_IF_INVALID_INDEX(atti, attrib_max);

        attribs[atti++] =
            (int)(size_t)tbm_bo_get_handle(tbo, TBM_DEVICE_3D).ptr;
        RETURN_IF_INVALID_INDEX(atti, attrib_max);

        attribs[atti++] = plane_offset_ext[i];
        RETURN_IF_INVALID_INDEX(atti, attrib_max);

        attribs[atti++] = info.planes[i].offset;
        RETURN_IF_INVALID_INDEX(atti, attrib_max);

        attribs[atti++] = plane_pitch_ext[i];
        RETURN_IF_INVALID_INDEX(atti, attrib_max);

        attribs[atti++] = info.planes[i].stride;
        RETURN_IF_INVALID_INDEX(atti, attrib_max);
    }
    attribs[atti++] = EGL_NONE;
    RETURN_IF_INVALID_INDEX(atti, attrib_max);

    return true;
}
#undef RETURN_IF_INVALID_INDEX
#endif

#endif

namespace Starfish {

#if defined(STARFISH_MEDIA_PLAYBACK_TEST)
static void traceFFmpegVideoFrame(FFmpegMediaPacket* packet)
{
    // Sample the uploaded pixels so CI can distinguish changing video from
    // a clock advancing over one frozen frame, without copying frame storage.
    uint32_t signature = 2166136261u;
    for (size_t y = 0; y < 8; ++y) {
        for (size_t x = 0; x < 8; ++x) {
            const uint8_t* pixel =
                packet->buffer() +
                (y * packet->height() / 8) * packet->stride() +
                (x * packet->width() / 8) * 4;
            for (size_t channel = 0; channel < 3; ++channel) {
                signature = (signature ^ pixel[channel]) * 16777619u;
            }
        }
    }
    std::fprintf(stderr, "FFMPEG_VIDEO_PRESENT width=%d height=%d hash=%u\n",
                 packet->width(), packet->height(), signature);
    std::fflush(stderr);
}
#endif

static bool g_needsCheckCompatibility = true;
static bool g_isOpenGLES3 = false;
static bool g_isSupportExtensionEGLImageExternal = false;
static bool g_isSupportBGRATexture = false;
static bool g_isSupportTextureSwizzle = false;
static bool g_shouldUseEGLImageOnPlainSurface = true;
static bool g_needsRGBShuffle = true;
static bool g_isSupported_EGL_NATIVE_SURFACE_TIZEN = false;

#if defined(STARFISH_TIZEN)
// Same image creation as CanvasSurfaceGL's external video buffer path, for
// callers outside the compositor (WebGL video uploads).
void* createVideoFrameImage(GL* gl, void* tbmSurface)
{
    if (!gl->isGeneric()) {
        int eglImgAttr[] = { EVAS_GL_IMAGE_PRESERVED, GL_TRUE, 0 };
        return gl->xglCreateImage(EVAS_GL_NATIVE_SURFACE_TIZEN, tbmSurface,
                                  eglImgAttr);
    }
#if defined(STARFISH_SHELL_EFL) && defined(STARFISH_GLIB_CAIRO_GL)
    EGLint attribs[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE };
    return gl->xglCreateImage(EGL_NATIVE_SURFACE_TIZEN, tbmSurface, attribs);
#else
    if (g_isSupported_EGL_NATIVE_SURFACE_TIZEN) {
        EGLint attribs[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE };
        return gl->xglCreateImage(EGL_NATIVE_SURFACE_TIZEN, tbmSurface,
                                  attribs);
    }
    EGLint attribs[EGL_ATTRIBUTE_MAX];
    if (!prepareEglAttributeList(attribs, EGL_ATTRIBUTE_MAX,
                                 static_cast<tbm_surface_h>(tbmSurface))) {
        return nullptr;
    }
    return gl->xglCreateImage(EGL_LINUX_DMA_BUF_EXT, nullptr, attribs);
#endif
}
#endif

// Generic canvas textures use immutable storage (glTexStorage2D) instead of
// glTexImage2D, so the driver never has to re-validate/reallocate storage on
// later updates. Always allocates as plain GL_RGBA8 (core ES3, no BGRA
// extension dependency) and corrects channel order at sample time via the
// fixed-function GL_TEXTURE_SWIZZLE_R/G/B/A state (core since ES 3.0) instead
// of relying on GL_EXT_texture_format_BGRA8888 having a matching sized
// internalformat for texStorage2D
static bool immutableTextureUpload()
{
    return g_isOpenGLES3;
}

#ifndef MIN_MAX_TEXTURE_SIZE
#define MIN_MAX_TEXTURE_SIZE 2048
#endif
static size_t g_maxTextureSize = MIN_MAX_TEXTURE_SIZE;

static GLint currentGLMajorVersion(GL* gl)
{
    GLint major = 2;
    gl->getIntegerv(GL_MAJOR_VERSION, &major);
    // ES 2 does not recognize GL_MAJOR_VERSION.
    return gl->getError() == GL_NO_ERROR ? major : 2;
}

static void checkError(GL* gl)
{
#if !defined(NDEBUG)
    volatile auto error = gl->getError();
    if (error != 0) {
        STARFISH_LOG_ERROR("OpenGL error.. 0x%04x", error);
        STARFISH_ASSERT_NOT_REACHED();
    }
#endif
}

static GLuint loadShader(GL* gl, GLenum type, const GLchar* shaderSrc)
{
    GLuint shader;
    GLint compiled;

    checkError(gl);
    LongTaskFinder t("loadShader");

    // Create the shader object
    shader = gl->createShader(type);

    // Root color belongs to the embedding view, not to intermediate FBOs.
    std::string source;
    if (type == GL_FRAGMENT_SHADER) {
        source = shaderSrc;
        auto main = source.find("void main");
        STARFISH_RELEASE_ASSERT(main != std::string::npos);
        source.replace(main, 9, "void starfishMain");
        source +=
            "\nuniform vec3 uHostColor;\n"
            "void main(void) { starfishMain(); "
            "gl_FragColor.rgb *= uHostColor; }\n";
        shaderSrc = source.c_str();
    }
    // Load the shader source
    gl->shaderSource(shader, 1, &shaderSrc, NULL);

    // Compile the shader
    gl->compileShader(shader);

    // Check the compile status
    gl->getShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    checkError(gl);

    if (!compiled) {
        GLint maxLength = 0;
        gl->getShaderiv(shader, GL_INFO_LOG_LENGTH, &maxLength);

        // The maxLength includes the NULL character
        std::vector<GLchar> errorLog(maxLength);
        gl->getShaderInfoLog(shader, maxLength, &maxLength, &errorLog[0]);

        STARFISH_LOG_ERROR("loadShader error.. shader source -> %s", shaderSrc);
        STARFISH_LOG_ERROR("loadShader error.. error desc -> %s",
                           errorLog.data());
        // Provide the infolog in whatever manor you deem best.
        // Exit with failure.
        gl->deleteShader(shader); // Don't leak the shader.
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    return shader;
}

inline static GLenum textureFormat()
{
    GLenum kind = GL_RGBA;
#if defined(PORT_PIXEL_ORDER_BGRA)
    if (g_isSupportBGRATexture) {
        kind = GL_BGRA_EXT;
    }
#endif

    if (g_needsCheckCompatibility) {
        STARFISH_LOG_ERROR("Read textureFormat before check compatibility");
        STARFISH_ASSERT_NOT_REACHED();
    }

    return kind;
}

template <typename T, typename D = double>
static Unit::Rect toRect(const T& path)
{
    D minX = std::get<0>(path[0]);
    D minY = std::get<1>(path[0]);
    D maxX = std::get<0>(path[0]);
    D maxY = std::get<1>(path[0]);

    for (size_t j = 1; j < 4; j++) {
        minX = std::min(std::get<0>(path[j]), minX);
        minY = std::min(std::get<1>(path[j]), minY);
        maxX = std::max(std::get<0>(path[j]), maxX);
        maxY = std::max(std::get<1>(path[j]), maxY);
    }
    return Unit::Rect(minX, minY, maxX - minX, maxY - minY);
}

static Unit::Rect toRect(float (&path)[4][2])
{
    float minX = path[0][0];
    float minY = path[0][1];
    float maxX = path[0][0];
    float maxY = path[0][1];

    for (size_t j = 1; j < 4; j++) {
        minX = std::min(path[j][0], minX);
        minY = std::min(path[j][1], minY);
        maxX = std::max(path[j][0], maxX);
        maxY = std::max(path[j][1], maxY);
    }
    return Unit::Rect(minX, minY, maxX - minX, maxY - minY);
}

static Clipper2Lib::PathD toPath(const Unit::Rect& rect)
{
    Clipper2Lib::PathD path;
    path.reserve(4);
    path.emplace_back(rect.x(), rect.y());
    path.emplace_back(rect.maxX(), rect.y());
    path.emplace_back(rect.maxX(), rect.maxY());
    path.emplace_back(rect.x(), rect.maxY());
    return path;
}

static Clipper2Lib::PathsD toPaths(const Unit::Rect& rect)
{
    if (rect.isEmpty()) {
        return {};
    }
    return { toPath(rect) };
}

static bool isRectangleClipPath(const Clipper2Lib::PathsD& paths)
{
    if (paths.size() != 1) {
        return false;
    }

    const auto& p = paths[0];
    if (p.size() != 4) {
        return false;
    }

    auto x1 = p[0].x, x2 = p[0].x;
    auto y1 = p[0].y, y2 = p[0].y;

    for (size_t i = 1; i < 4; i++) {
        if (p[i].x != x1) {
            x2 = p[i].x;
        }
        if (p[i].y != y1) {
            y2 = p[i].y;
        }
    }

    int xcnt = (x1 == x2) ? 1 : 2;
    int ycnt = (y1 == y2) ? 1 : 2;

    return (xcnt == 2 && ycnt == 2);
}

static size_t roundUpToPowerOfTwo(size_t n)
{
    if (n <= 0) {
        return 1;
    }

    n--;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
#if defined(STARFISH_64)
    n |= n >> 32; // 64-bit size_t
#endif
    return n + 1;
}

struct GLClipGeometry {
    struct PathCommand {
        // EvenOdd draws nothing: it heads a path filled by the even-odd rule,
        // which the clip path cache then tells from the same nonzero path.
        enum class Command { MoveTo, LineTo, ArcNegative, EvenOdd };
        Command command;
        float x;
        float y;
        float data[3];
        SkMatrix matrix;

        bool operator==(const PathCommand& src) const
        {
            return command == src.command && x == src.x && y == src.y &&
                   data[0] == src.data[0] && data[1] == src.data[1] &&
                   data[2] == src.data[2] && matrix == src.matrix;
        }
    };
    std::vector<std::vector<PathCommand>> pathCommands;
    Clipper2Lib::PathsD abbreviatedClipPaths;

    // Analytic rounded-rectangle clip (logical-screen space).
    // Up to kMaxAnalyticRoundedClips rounded-rect clips are tracked; the
    // fragment shader evaluates all of their SDFs and multiplies coverage.
    // Nested clips are compressed (outer discarded, inner kept) to save slots.
    // If the chain exceeds the limit, roundedClipChainOk is cleared and the
    // mask-FBO path is used instead.
    static constexpr int kMaxAnalyticRoundedClips = 4;
    struct RoundedRectClip {
        float cx = 0, cy = 0; // center
        float hx = 0, hy = 0; // half-size
        float radius = 0;
    };
    RoundedRectClip roundedRectClips[kMaxAnalyticRoundedClips];
    int roundedRectClipCount = 0;
    // True while the clip chain so far stays analytic-representable.
    // A non-rounded or overflow clip sets it false and forces the mask path.
    bool roundedClipChainOk = true;
};

struct GLDrawState {
    bool matrixStaysInRect;
    SkMatrix matrix;
    float opacity;
    Unit::Color color;
    Unit::Rect clipRect;

    const GLClipGeometry& clip() const
    {
        static const GLClipGeometry empty;
        return m_clip ? *m_clip : empty;
    }

    // Saved states and recorded draws retain the geometry they observed.
    // Detach only when a later clip operation changes that geometry.
    GLClipGeometry& editClip()
    {
        if (!m_clip) {
            m_clip = std::make_shared<GLClipGeometry>();
        } else if (!m_clip.unique()) {
            m_clip = std::make_shared<GLClipGeometry>(*m_clip);
        }
        return *m_clip;
    }

    void clearClip()
    {
        m_clip.reset();
    }

    BlendMode blendMode;

    // CSS filter functions for the next draws, in list order: a range of
    // CompositorImplGL::m_filterOperations, so save() copies no list; see
    // Compositor::enableFilterEffect.
    size_t filterBegin = 0;
    size_t filterCount = 0;

private:
    std::shared_ptr<GLClipGeometry> m_clip;
};

// Computed intersections belong to the compositor executing the draw.
struct CompositorImplGLState : GLDrawState {
    Optional<Clipper2Lib::PathsD> computedPathCommands;
};

struct CanvasSurfaceTextureInfo {
    struct CanvasSurfaceTextureInfoFragment {
        size_t textureID = 0;
        size_t textureWidth = 0;
        size_t textureHeight = 0;
        float srcX = 0;      // [0~1]
        float srcY = 0;      // [0~1]
        float srcWidth = 0;  // [0~1]
        float srcHeight = 0; // [0~1]
        bool sharedTexture = false;
    };

    std::vector<CanvasSurfaceTextureInfoFragment> fragments;
};

// The second mask slot holds two masks, so a clip-path mask in the primary
// slot still leaves room for two nested CSS masks (Compositor::
// maxMaskSurfaces). GLSL ES 1.0 indexes sampler arrays by constants only.
#define SECOND_MASK_COUNT 2
#define SECOND_MASK_UNIFORMS                                              \
    "uniform sampler2D uSecondMaskTexture[2];\n"                          \
    "uniform vec4 uSecondMaskUV[2];\n"                                    \
    "uniform vec2 uSecondMaskShear[2];\n"                                 \
    "uniform float uSecondMaskEnabled[2];\n"                              \
    "float secondMaskSample(sampler2D tex, vec4 uv, vec2 shear, vec2 p) " \
    "{\n"                                                                 \
    "  vec2 coord = vec2(p.x * uv.z + uv.x + p.y * shear.x, "             \
    "1.0 - (p.y * uv.w + uv.y + p.x * shear.y));\n"                       \
    "  if (coord.x >= 0.0 && coord.x <= 1.0 && coord.y >= 0.0 && "        \
    "coord.y <= 1.0) {\n"                                                 \
    "    return texture2D(tex, coord).a;\n"                               \
    "  }\n"                                                               \
    "  return 0.0;\n"                                                     \
    "}\n"

#define SECOND_MASK_ALPHA                                             \
    "  float secondMaskAlpha = 1.0;\n"                                \
    "  if (uSecondMaskEnabled[0] > 0.5) {\n"                          \
    "    secondMaskAlpha *= secondMaskSample(uSecondMaskTexture[0], " \
    "uSecondMaskUV[0], uSecondMaskShear[0], vTexPos);\n"              \
    "  }\n"                                                           \
    "  if (uSecondMaskEnabled[1] > 0.5) {\n"                          \
    "    secondMaskAlpha *= secondMaskSample(uSecondMaskTexture[1], " \
    "uSecondMaskUV[1], uSecondMaskShear[1], vTexPos);\n"              \
    "  }\n"

#define PRIMARY_MASK_ALPHA                                    \
    "  float maskAlpha = 0.0;\n"                              \
    "  if (maskCoord.x >= 0.0 && maskCoord.x <= 1.0 && "      \
    "maskCoord.y >= 0.0 && maskCoord.y <= 1.0) {\n"           \
    "    maskAlpha = texture2D(uMaskTexture, maskCoord).a;\n" \
    "  }\n"

class CompositorContextGL : public CompositorContext {
public:
    GLuint m_polygonVertexShader;
    GLuint m_polygonFragmentShader;
    GLuint m_polygonShaderProgram;
    GLint m_polygonShaderProgramPosition;
    GLint m_polygonShaderProgramCoverage;
    GLint m_polygonShaderProgramColor;

    // Streaming VBO for polygon fill + AA outline (avoid client-side arrays)
    GLuint m_polygonPosBuffer;
    size_t m_polygonPosBufferCapacity;

    GLuint m_rectVertexShader;
    GLuint m_pixelFragmentShader;
    GLuint m_rectShaderProgram;
    GLint m_rectShaderProgramPosition;
    GLint m_rectShaderProgramColor;
    GLint m_rectShaderProgramTexIdx;

    GLuint m_overlayFragmentShader;
    GLuint m_overlayShaderProgram;
    GLint m_overlayShaderProgramPosition;
    GLint m_overlayShaderProgramColor;
    GLint m_overlayShaderProgramTexIdx;
    GLint m_overlayShaderProgramBackdropOrigin;
    GLint m_overlayShaderProgramBackdropSize;

    GLuint m_texVertexShader;
    GLuint m_texFragmentShader;
    GLuint m_texShaderProgram; // Without mask
    GLint m_texShaderProgramTexPos;
    GLint m_texShaderProgramTexIdx;
    GLint m_texShaderProgramPosition;
    GLint m_texShaderProgramTexture;
    GLint m_texShaderProgramAlpha;

    // Analytic rounded-rect clip: clips the textured quad with up to
    // kMaxAnalyticRoundedClips rounded-box SDFs in the fragment shader. Both
    // the GL_TEXTURE_2D and EGLImageExternal (video) variants share one
    // vertex shader (texVertexShaderRoundedClip); only the fragment sampler
    // type differs.
    GLuint m_texVertexShaderRoundedClip;
    GLuint m_texFragmentShaderRoundedClip;
    GLuint m_texShaderProgramRoundedClip;
    GLint m_texShaderProgramRoundedClipTexPos;
    GLint m_texShaderProgramRoundedClipTexIdx;
    GLint m_texShaderProgramRoundedClipPosition;
    GLint m_texShaderProgramRoundedClipClipPos;
    GLint m_texShaderProgramRoundedClipTexture;
    GLint m_texShaderProgramRoundedClipAlpha;
    GLint m_texShaderProgramRoundedClipRef;    // uClipRef: reference center
                                               // (vertex, highp)
    GLint m_texShaderProgramRoundedClipOffset; // uClipOffset[N]: center - ref
                                               // (fragment)
    GLint m_texShaderProgramRoundedClipHalf;   // uClipHalf[N]
    GLint m_texShaderProgramRoundedClipRadius; // uClipRadius[N]
    GLint m_texShaderProgramRoundedClipCount;  // uClipCount

    // Same analytic rounded-rect clip, for GL_TEXTURE_EXTERNAL_OES (video).
    GLuint m_texFragmentShaderRoundedClipEGLImageExternal;
    GLuint m_texShaderProgramRoundedClipEGLImageExternal;
    GLint m_texShaderProgramRoundedClipEGLImageExternalTexPos;
    GLint m_texShaderProgramRoundedClipEGLImageExternalTexIdx;
    GLint m_texShaderProgramRoundedClipEGLImageExternalPosition;
    GLint m_texShaderProgramRoundedClipEGLImageExternalClipPos;
    GLint m_texShaderProgramRoundedClipEGLImageExternalTexture;
    GLint m_texShaderProgramRoundedClipEGLImageExternalAlpha;
    GLint m_texShaderProgramRoundedClipEGLImageExternalRef;
    GLint m_texShaderProgramRoundedClipEGLImageExternalOffset;
    GLint m_texShaderProgramRoundedClipEGLImageExternalHalf;
    GLint m_texShaderProgramRoundedClipEGLImageExternalRadius;
    GLint m_texShaderProgramRoundedClipEGLImageExternalCount;

    GLuint m_texFragmentShaderWithMask;
    GLuint m_texShaderProgramWithMask; // With mask
    GLint m_texShaderProgramWithMaskTexPos;
    GLint m_texShaderProgramWithMaskTexIdx;
    GLint m_texShaderProgramWithMaskPosition;
    GLint m_texShaderProgramWithMaskTexture;
    GLint m_texShaderProgramWithMaskAlpha;
    GLint m_texShaderProgramWithMaskMaskTexture;
    GLint m_texShaderProgramWithMaskMaskUV;
    GLint m_texShaderProgramWithMaskMaskShear;
    GLint m_texShaderProgramWithMaskSecondMaskTexture;
    GLint m_texShaderProgramWithMaskSecondMaskUV;
    GLint m_texShaderProgramWithMaskSecondMaskShear;
    GLint m_texShaderProgramWithMaskSecondMaskEnabled;

    GLuint m_texFragmentShaderEGLImageExternal;
    GLuint m_texShaderProgramEGLImageExternal; // Without mask
    GLint m_texShaderProgramEGLImageExternalTexPos;
    GLint m_texShaderProgramEGLImageExternalTexIdx;
    GLint m_texShaderProgramEGLImageExternalPosition;
    GLint m_texShaderProgramEGLImageExternalTexture;
    GLint m_texShaderProgramEGLImageExternalAlpha;

    GLuint m_texFragmentShaderEGLImageExternalWithMask;
    GLuint m_texShaderProgramEGLImageExternalWithMask; // With mask
    GLint m_texShaderProgramEGLImageExternalWithMaskTexPos;
    GLint m_texShaderProgramEGLImageExternalWithMaskTexIdx;
    GLint m_texShaderProgramEGLImageExternalWithMaskPosition;
    GLint m_texShaderProgramEGLImageExternalWithMaskTexture;
    GLint m_texShaderProgramEGLImageExternalWithMaskAlpha;
    GLint m_texShaderProgramEGLImageExternalWithMaskMaskTexture;
    GLint m_texShaderProgramEGLImageExternalWithMaskMaskUV;
    GLint m_texShaderProgramEGLImageExternalWithMaskMaskShear;
    GLint m_texShaderProgramEGLImageExternalWithMaskSecondMaskTexture;
    GLint m_texShaderProgramEGLImageExternalWithMaskSecondMaskUV;
    GLint m_texShaderProgramEGLImageExternalWithMaskSecondMaskShear;
    GLint m_texShaderProgramEGLImageExternalWithMaskSecondMaskEnabled;

    GLuint m_texFragmentBlurShaderW;
    GLuint m_texFragmentBlurShaderEGLImageExternalW;
    GLuint m_texFragmentBlurShaderH;

    GLuint m_texBlurShaderProgramW;
    GLint m_texBlurShaderProgramWTexPos;
    GLint m_texBlurShaderProgramWTexIdx;
    GLint m_texBlurShaderProgramWPosition;
    GLint m_texBlurShaderProgramWTexture;
    GLint m_texBlurShaderProgramWBlurRadius;
    GLint m_texBlurShaderProgramWTextureWidth;
    GLint m_texBlurShaderProgramWTextureHeight;
    GLint m_texBlurShaderProgramWAlphaMask;
    GLuint m_texBlurShaderProgramEGLImageExternalW;
    GLint m_texBlurShaderProgramEGLImageExternalWTexPos;
    GLint m_texBlurShaderProgramEGLImageExternalWTexIdx;
    GLint m_texBlurShaderProgramEGLImageExternalWPosition;
    GLint m_texBlurShaderProgramEGLImageExternalWTexture;
    GLint m_texBlurShaderProgramEGLImageExternalWBlurRadius;
    GLint m_texBlurShaderProgramEGLImageExternalWTextureWidth;
    GLint m_texBlurShaderProgramEGLImageExternalWTextureHeight;
    GLint m_texBlurShaderProgramEGLImageExternalWAlphaMask;

    GLuint m_texBlurShaderProgramH; // Without mask
    GLint m_texBlurShaderProgramHTexPos;
    GLint m_texBlurShaderProgramHTexIdx;
    GLint m_texBlurShaderProgramHPosition;
    GLint m_texBlurShaderProgramHTexture;
    GLint m_texBlurShaderProgramHBlurRadius;
    GLint m_texBlurShaderProgramHTextureWidth;
    GLint m_texBlurShaderProgramHTextureHeight;
    GLint m_texBlurShaderProgramHAlpha;

    GLuint m_texTexPosBuffer;

    // Color matrices one pass applies, few enough for the 16 fragment
    // uniform vectors GLES 2 guarantees; [0] sampler2D, [1]
    // samplerExternalOES.
    static const size_t kMaxColorMatrices = 2;
    struct ColorMatrixProgram {
        GLuint program = 0;
        GLuint fragmentShader = 0;
        GLint texPos = 0, texIdx = 0, position = 0, matrix = 0, offset = 0,
              count = 0, alpha = 0;
        // The values last given, so draws with the same skip the upload.
        float values[kMaxColorMatrices * 20 + 2] = {};
    };
    ColorMatrixProgram m_colorMatrixPrograms[2];

    ColorMatrixProgram& texColorMatrixProgram(bool isEGLImage)
    {
        ColorMatrixProgram& p = m_colorMatrixPrograms[isEGLImage];
        if (p.program) {
            if (m_lastProgram != p.program) {
                m_lastProgram = p.program;
                useProgram(p.program);
                bindTexPos(p.texPos);
                bindTexIdx(p.texIdx);
            }
            return p;
        }
        std::string n = std::to_string(kMaxColorMatrices);
        std::string src;
        if (isEGLImage) {
            src += "#extension GL_OES_EGL_image_external : require\n";
        }
        src += "#ifdef GL_ES\n  precision mediump float;\n#endif\n";
        src += isEGLImage ? "uniform samplerExternalOES uTexture;\n"
                          : "uniform sampler2D uTexture;\n";
        // Filter primitives work on unpremultiplied colors and clamp.
        src +=
            "varying vec2 vTexPos;\n"
            "uniform mat4 uColorMatrix[" +
            n +
            "];\n"
            "uniform vec4 uColorOffset[" +
            n +
            "];\n"
            "uniform int uColorMatrixCount;\n"
            "uniform float uAlpha;\n"
            "void main(void)\n{\n"
            "  vec4 c = texture2D(uTexture, vTexPos);\n"
            "  if (uColorMatrixCount > 0) {\n"
            "    c.rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);\n"
            "    for (int i = 0; i < " +
            n +
            "; i++) {\n"
            "      if (i >= uColorMatrixCount) break;\n"
            "      c = clamp(uColorMatrix[i] * c + uColorOffset[i], 0.0, "
            "1.0);\n"
            "    }\n"
            "    c.rgb *= c.a;\n"
            "  }\n"
            "  gl_FragColor = c * uAlpha;\n"
            "}\n";
        p.fragmentShader = loadShader(gl(), GL_FRAGMENT_SHADER, src.data());
        p.program = gl()->createProgram();
        gl()->attachShader(p.program, texVertexShader());
        gl()->attachShader(p.program, p.fragmentShader);
        gl()->linkProgram(p.program);
        checkError(gl());

        m_lastProgram = p.program;
        useProgram(p.program);
        p.position = gl()->getUniformLocation(p.program, "uPosition");
        p.texPos = gl()->getAttribLocation(p.program, "aTexPos");
        p.texIdx = gl()->getAttribLocation(p.program, "aTexIdx");
        p.matrix = gl()->getUniformLocation(p.program, "uColorMatrix");
        p.offset = gl()->getUniformLocation(p.program, "uColorOffset");
        p.count = gl()->getUniformLocation(p.program, "uColorMatrixCount");
        p.alpha = gl()->getUniformLocation(p.program, "uAlpha");
        gl()->uniform1i(gl()->getUniformLocation(p.program, "uTexture"), 0);

        bindTexPos(p.texPos);
        bindTexIdx(p.texIdx);
        return p;
    }

    GLuint m_texIdxBuffer;

    GLuint m_lastProgram;

    // Tracks the GL_BLEND enable state so we can lazily toggle blending
    // (skipping it for fully opaque fills) without issuing redundant calls.
    // Blending is enabled when the GL context is set up, so this starts true.
    bool m_blendEnabled;

    std::vector<std::tuple<size_t, size_t, GLuint, GLenum>> m_cachedTextures;

    struct FBOCacheEntry {
        GLuint fboId = 0;
        GLuint textureId = 0;
        size_t width = 0;
        size_t height = 0;
        GLenum format = GL_RGBA;
    };
    std::vector<FBOCacheEntry> m_cachedFBOs;

    // A layer's filtered image, kept until the layer is repainted or its
    // filter, scale or shown part changes.
    struct FilterResult {
        uint64_t surfaceId = 0;
        uint64_t version = 0;
        std::vector<Compositor::FilterOperation> operations;
        bool shadowOnly = false;
        float scaleX = 0;
        float scaleY = 0;
        // In the units the layer is drawn in, from its origin.
        Unit::Rect region;
        GLuint fboId = 0;
        GLuint textureId = 0;
        size_t width = 0;
        size_t height = 0;
        uint64_t frame = 0;
        // The pass targets that made it, dropped from the FBO cache when it
        // is drawn again: a layer that does not change needs them no more.
        std::vector<GLuint> passes;
    };
    std::vector<FilterResult> m_filterResults;
    // Counts composite passes, so a full cache keeps what this one draws.
    uint64_t m_frame = 0;
    // Adjacent passes usually have similar command counts; avoid repeated
    // buffer growth without retaining a frame or its surface references.
    size_t m_previousDrawCount = 0;
    size_t m_previousSourceCount = 0;

    struct ClipPathCacheKey {
        Unit::Rect clipRect;
        size_t pathCommandsHash;
        std::vector<std::vector<GLClipGeometry::PathCommand>> pathCommands;
    };

    struct ClipPathCacheKeyHash {
        size_t operator()(const ClipPathCacheKey& key) const
        {
            size_t h1 = std::hash<double>{}(key.clipRect.x());
            size_t h2 = std::hash<double>{}(key.clipRect.y());
            size_t h3 = std::hash<double>{}(key.clipRect.width());
            size_t h4 = std::hash<double>{}(key.clipRect.height());
            return h1 ^ (h2 << 1) ^ (h3 << 2) ^ (h4 << 3) ^
                   (key.pathCommandsHash << 4);
        }
    };

    struct MaskTextureCacheKey {
        Clipper2Lib::PathsD clipPaths;
        Unit::Rect clipRect;
        size_t width;
        size_t height;
        GLenum format;

        bool operator==(const MaskTextureCacheKey& other) const
        {
            if (clipRect != other.clipRect || width != other.width ||
                height != other.height || format != other.format) {
                return false;
            }
            if (clipPaths.size() != other.clipPaths.size()) {
                return false;
            }
            for (size_t i = 0; i < clipPaths.size(); i++) {
                if (clipPaths[i].size() != other.clipPaths[i].size()) {
                    return false;
                }
                for (size_t j = 0; j < clipPaths[i].size(); j++) {
                    if (clipPaths[i][j] != other.clipPaths[i][j]) {
                        return false;
                    }
                }
            }
            return true;
        }
    };

    struct MaskTextureCacheKeyHash {
        size_t operator()(const MaskTextureCacheKey& key) const
        {
            size_t h = std::hash<double>{}(key.clipRect.x());
            h ^= std::hash<double>{}(key.clipRect.y()) + 0x9e3779b9 + (h << 6) +
                 (h >> 2);
            h ^= std::hash<double>{}(key.clipRect.width()) + 0x9e3779b9 +
                 (h << 6) + (h >> 2);
            h ^= std::hash<double>{}(key.clipRect.height()) + 0x9e3779b9 +
                 (h << 6) + (h >> 2);
            h ^= std::hash<size_t>{}(key.width) + 0x9e3779b9 + (h << 6) +
                 (h >> 2);
            h ^= std::hash<size_t>{}(key.height) + 0x9e3779b9 + (h << 6) +
                 (h >> 2);

            // Hash clipPaths
            for (const auto& path : key.clipPaths) {
                for (const auto& point : path) {
                    h ^= std::hash<double>{}(point.x) + 0x9e3779b9 + (h << 6) +
                         (h >> 2);
                    h ^= std::hash<double>{}(point.y) + 0x9e3779b9 + (h << 6) +
                         (h >> 2);
                }
            }

            return h;
        }
    };

    struct MaskTextureCacheEntry {
        GLuint textureId = 0;
        size_t width = 0;
        size_t height = 0;
        GLenum format = GL_RGBA;
    };

    std::unordered_map<MaskTextureCacheKey, MaskTextureCacheEntry,
                       MaskTextureCacheKeyHash>
        m_maskTextureCache;
    std::deque<MaskTextureCacheKey> m_maskTextureCacheOrder;
    size_t m_maskTextureCacheBytes = 0;
    static constexpr size_t kMaxMaskTextureCacheBytesMultiplier =
        2; // screenWidth * screenHeight * 2

    static size_t hashPathCommand(const GLClipGeometry::PathCommand& cmd)
    {
        size_t h = std::hash<int>{}(static_cast<int>(cmd.command));
        h ^= std::hash<float>{}(cmd.x) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<float>{}(cmd.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
        for (int i = 0; i < 3; i++) {
            h ^= std::hash<float>{}(cmd.data[i]) + 0x9e3779b9 + (h << 6) +
                 (h >> 2);
        }
        return h;
    }

    static size_t hashPathCommands(
        const std::vector<std::vector<GLClipGeometry::PathCommand>>&
            pathCommands)
    {
        size_t h = 0;
        for (const auto& pathCmds : pathCommands) {
            for (const auto& cmd : pathCmds) {
                h ^= hashPathCommand(cmd) + 0x9e3779b9 + (h << 6) + (h >> 2);
            }
        }
        return h;
    }

    std::vector<
        std::unique_ptr<std::pair<ClipPathCacheKey, Clipper2Lib::PathsD>>>
        m_clipPathCache;

    GL* m_gl;
    GLint m_maxTextureSize = 0;
    bool m_useSingleChannelMasks = false;
    size_t m_screenPixels = 0;
    Optional<GLRenderTarget> m_target;
    bool m_needsSync = false;
    // Fence after the last composited frame. Work that would race with that
    // frame waits on it only when it is about to touch shared resources,
    // instead of every frame start stalling until the GPU is idle.
    GLsync m_lastFrameFence = nullptr;

    explicit CompositorContextGL(GL* api)
    {
        m_gl = api;
        clearGLProgramVariables();

        m_texIdxBuffer = m_texTexPosBuffer = 0;
        // Generated once by the factory and kept across program rebuilds, so
        // (like the tex buffers) zero the handle only here, not in
        // clearGLProgramVariables().
        m_polygonPosBuffer = 0;
        m_polygonPosBufferCapacity = 0;
    }

    GL* gl()
    {
        return m_gl;
    }

    void initializeDrawState()
    {
        m_lastProgram = 0;
        m_blendEnabled = true;
        gl()->enable(GL_BLEND);
        gl()->blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl()->activeTexture(GL_TEXTURE0);
    }

    void initializeBuffers()
    {
        initializeDrawState();
        ensureDrawBuffers();
    }

    void ensureDrawBuffers()
    {
        if (m_texIdxBuffer) {
            return;
        }
        static constexpr float texPositions[] = {
            0, 0, 0, 1, 1, 0, 1, 1, // Regular UVs.
            0, 1, 0, 0, 1, 1, 1, 0, // Vertically flipped UVs.
        };
        static constexpr float texIndices[] = { 0, 1, 2, 3 };

        gl()->genBuffers(1, &m_texTexPosBuffer);
        gl()->bindBuffer(GL_ARRAY_BUFFER, m_texTexPosBuffer);
        gl()->bufferData(GL_ARRAY_BUFFER, sizeof(texPositions), texPositions,
                         GL_STATIC_DRAW);
        gl()->genBuffers(1, &m_texIdxBuffer);
        gl()->bindBuffer(GL_ARRAY_BUFFER, m_texIdxBuffer);
        gl()->bufferData(GL_ARRAY_BUFFER, sizeof(texIndices), texIndices,
                         GL_STATIC_DRAW);
        gl()->bindBuffer(GL_ARRAY_BUFFER, 0);

        gl()->genBuffers(1, &m_polygonPosBuffer);
    }

    void updateHostColor(GLuint program = 0)
    {
        if (!program) {
            GLint current = 0;
            gl()->getIntegerv(GL_CURRENT_PROGRAM, &current);
            program = static_cast<GLuint>(current);
        }
        if (!program) {
            return;
        }
        GLint location = gl()->getUniformLocation(program, "uHostColor");
        if (location < 0) {
            return;
        }
        GLint framebuffer = 0;
        gl()->getIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
        const auto& target = m_target;
        if (target &&
            static_cast<unsigned>(framebuffer) == target.value().framebuffer) {
            gl()->uniform3fv(location, 1, target.value().color);
        } else {
            gl()->uniform3f(location, 1, 1, 1);
        }
    }

    void useProgram(GLuint program)
    {
        gl()->useProgram(program);
        if (program) {
            updateHostColor(program);
        }
    }

    void clearGLProgramVariables()
    {
        m_polygonVertexShader = m_polygonShaderProgram = m_texShaderProgram = 0;
        m_texVertexShaderRoundedClip = 0;
        m_texFragmentShaderRoundedClip = 0;
        m_texShaderProgramRoundedClip = 0;
        m_texFragmentShaderRoundedClipEGLImageExternal = 0;
        m_texShaderProgramRoundedClipEGLImageExternal = 0;
        m_polygonFragmentShader = 0;
        m_polygonShaderProgramPosition = 0;
        m_polygonShaderProgramCoverage = 0;
        m_polygonShaderProgramColor = 0;

        m_rectVertexShader = m_pixelFragmentShader = m_rectShaderProgram = 0;
        m_rectShaderProgramPosition = 0;
        m_rectShaderProgramColor = 0;
        m_rectShaderProgramTexIdx = 0;

        m_overlayFragmentShader = m_overlayShaderProgram = 0;
        m_overlayShaderProgramPosition = m_overlayShaderProgramColor = 0;
        m_overlayShaderProgramTexIdx = 0;
        m_overlayShaderProgramBackdropOrigin = 0;
        m_overlayShaderProgramBackdropSize = 0;

        // texShaderProgram (without mask)
        m_texShaderProgramPosition = 0;
        m_texShaderProgramTexture = 0;
        m_texShaderProgramAlpha = 0;

        // texShaderProgramWithMask
        m_texShaderProgramWithMask = 0;
        m_texShaderProgramWithMaskPosition = 0;
        m_texShaderProgramWithMaskTexture = 0;
        m_texShaderProgramWithMaskAlpha = 0;
        m_texShaderProgramWithMaskMaskTexture = 0;
        m_texShaderProgramWithMaskMaskUV = 0;
        m_texShaderProgramWithMaskMaskShear = 0;
        m_texFragmentShaderWithMask = 0;

        // texShaderProgramEGLImageExternal (without mask)
        m_texShaderProgramEGLImageExternalPosition = 0;
        m_texShaderProgramEGLImageExternalTexture = 0;
        m_texShaderProgramEGLImageExternalAlpha = 0;

        // texShaderProgramEGLImageExternalWithMask
        m_texShaderProgramEGLImageExternalWithMask = 0;
        m_texShaderProgramEGLImageExternalWithMaskPosition = 0;
        m_texShaderProgramEGLImageExternalWithMaskTexture = 0;
        m_texShaderProgramEGLImageExternalWithMaskAlpha = 0;
        m_texShaderProgramEGLImageExternalWithMaskMaskTexture = 0;
        m_texShaderProgramEGLImageExternalWithMaskMaskUV = 0;
        m_texShaderProgramEGLImageExternalWithMaskMaskShear = 0;
        m_texFragmentShaderEGLImageExternalWithMask = 0;

        m_texVertexShader = m_texFragmentShader = 0;
        m_texShaderProgramEGLImageExternal =
            m_texFragmentShaderEGLImageExternal = 0;
        m_texFragmentBlurShaderH = m_texFragmentBlurShaderW =
            m_texFragmentBlurShaderEGLImageExternalW = 0;
        m_texBlurShaderProgramW = m_texBlurShaderProgramEGLImageExternalW =
            m_texBlurShaderProgramH = 0;

        m_texBlurShaderProgramWPosition = 0;
        m_texBlurShaderProgramWTexture = 0;
        m_texBlurShaderProgramWBlurRadius = 0;
        m_texBlurShaderProgramWTextureWidth = 0;
        m_texBlurShaderProgramWTextureHeight = 0;
        m_texBlurShaderProgramWAlphaMask = 0;

        m_texBlurShaderProgramEGLImageExternalWPosition = 0;
        m_texBlurShaderProgramEGLImageExternalWTexture = 0;
        m_texBlurShaderProgramEGLImageExternalWBlurRadius = 0;
        m_texBlurShaderProgramEGLImageExternalWTextureWidth = 0;
        m_texBlurShaderProgramEGLImageExternalWTextureHeight = 0;
        m_texBlurShaderProgramEGLImageExternalWAlphaMask = 0;

        m_texBlurShaderProgramHPosition = 0;
        m_texBlurShaderProgramHTexture = 0;
        m_texBlurShaderProgramHBlurRadius = 0;
        m_texBlurShaderProgramHTextureWidth = 0;
        m_texBlurShaderProgramHTextureHeight = 0;
        m_texBlurShaderProgramHAlpha = 0;

        m_texShaderProgramTexPos = 0;
        m_texShaderProgramEGLImageExternalTexPos = 0;
        m_texBlurShaderProgramWTexPos = 0;
        m_texBlurShaderProgramEGLImageExternalWTexPos = 0;
        m_texBlurShaderProgramHTexPos = 0;

        m_texShaderProgramTexIdx = 0;
        m_texShaderProgramEGLImageExternalTexIdx = 0;
        m_texBlurShaderProgramWTexIdx = 0;
        m_texBlurShaderProgramEGLImageExternalWTexIdx = 0;
        m_texBlurShaderProgramHTexIdx = 0;

        m_lastProgram = 0;
        m_blendEnabled = true;
    }

    void abandonGLResources()
    {
        m_gl = nullptr;
    }

    ~CompositorContextGL()
    {
        if (!m_gl) {
            return;
        }
        useProgram(0);

        cleanUpTextureCache();
        cleanUpFBOCache();
        cleanUpMaskTextureCache();
        cleanUpGLPrograms();

        if (m_lastFrameFence) {
            gl()->deleteSync(m_lastFrameFence);
        }

        cleanUpDrawBuffers();
    }

    void cleanUpDrawBuffers()
    {
        if (m_texIdxBuffer) {
            const GLuint buffers[] = { m_texTexPosBuffer, m_texIdxBuffer,
                                       m_polygonPosBuffer };
            gl()->deleteBuffers(3, buffers);
            m_texTexPosBuffer = 0;
            m_texIdxBuffer = 0;
            m_polygonPosBuffer = 0;
            m_polygonPosBufferCapacity = 0;
        }
    }

    void cleanUpTextureCache()
    {
        for (size_t i = 0; i < m_cachedTextures.size(); i++) {
            gl()->deleteTextures(1, &std::get<2>(m_cachedTextures[i]));
        }
        std::vector<std::tuple<size_t, size_t, GLuint, GLenum>>().swap(
            m_cachedTextures);
    }

    void cleanUpGLPrograms()
    {
        for (auto& p : m_colorMatrixPrograms) {
            if (p.program) {
                gl()->deleteProgram(p.program);
                gl()->deleteShader(p.fragmentShader);
            }
            p = ColorMatrixProgram();
        }

        if (m_texBlurShaderProgramW) {
            gl()->detachShader(m_texBlurShaderProgramW, m_texVertexShader);
            gl()->detachShader(m_texBlurShaderProgramW,
                               m_texFragmentBlurShaderW);
            gl()->deleteProgram(m_texBlurShaderProgramW);
        }

        if (m_texBlurShaderProgramEGLImageExternalW) {
            gl()->detachShader(m_texBlurShaderProgramEGLImageExternalW,
                               m_texVertexShader);
            gl()->detachShader(m_texBlurShaderProgramEGLImageExternalW,
                               m_texFragmentBlurShaderEGLImageExternalW);
            gl()->deleteProgram(m_texBlurShaderProgramEGLImageExternalW);
        }

        if (m_texBlurShaderProgramH) {
            gl()->detachShader(m_texBlurShaderProgramH, m_texVertexShader);
            gl()->detachShader(m_texBlurShaderProgramH,
                               m_texFragmentBlurShaderH);
            gl()->deleteProgram(m_texBlurShaderProgramH);
        }

        if (m_texFragmentBlurShaderW) {
            gl()->deleteShader(m_texFragmentBlurShaderW);
        }

        if (m_texFragmentBlurShaderH) {
            gl()->deleteShader(m_texFragmentBlurShaderH);
        }

        if (m_texFragmentBlurShaderEGLImageExternalW) {
            gl()->deleteShader(m_texFragmentBlurShaderEGLImageExternalW);
        }

        if (m_polygonShaderProgram) {
            gl()->detachShader(m_polygonShaderProgram, m_polygonVertexShader);
            gl()->detachShader(m_polygonShaderProgram, m_polygonFragmentShader);
            gl()->deleteProgram(m_polygonShaderProgram);
            gl()->deleteShader(m_polygonVertexShader);
            gl()->deleteShader(m_polygonFragmentShader);
        }

        if (m_overlayShaderProgram) {
            gl()->detachShader(m_overlayShaderProgram, m_rectVertexShader);
            gl()->detachShader(m_overlayShaderProgram, m_overlayFragmentShader);
            gl()->deleteProgram(m_overlayShaderProgram);
            gl()->deleteShader(m_overlayFragmentShader);
        }

        if (m_rectShaderProgram) {
            gl()->detachShader(m_rectShaderProgram, m_rectVertexShader);
            gl()->detachShader(m_rectShaderProgram, m_pixelFragmentShader);
            gl()->deleteProgram(m_rectShaderProgram);
            gl()->deleteShader(m_rectVertexShader);
        }

        if (m_pixelFragmentShader) {
            gl()->deleteShader(m_pixelFragmentShader);
        }

        if (m_texShaderProgramEGLImageExternal) {
            gl()->detachShader(m_texShaderProgramEGLImageExternal,
                               m_texVertexShader);
            gl()->detachShader(m_texShaderProgramEGLImageExternal,
                               m_texFragmentShaderEGLImageExternal);
            gl()->deleteProgram(m_texShaderProgramEGLImageExternal);
            gl()->deleteShader(m_texFragmentShaderEGLImageExternal);
        }

        if (m_texShaderProgramRoundedClip) {
            gl()->detachShader(m_texShaderProgramRoundedClip,
                               m_texVertexShaderRoundedClip);
            gl()->detachShader(m_texShaderProgramRoundedClip,
                               m_texFragmentShaderRoundedClip);
            gl()->deleteProgram(m_texShaderProgramRoundedClip);
            gl()->deleteShader(m_texFragmentShaderRoundedClip);
        }

        if (m_texShaderProgramRoundedClipEGLImageExternal) {
            gl()->detachShader(m_texShaderProgramRoundedClipEGLImageExternal,
                               m_texVertexShaderRoundedClip);
            gl()->detachShader(m_texShaderProgramRoundedClipEGLImageExternal,
                               m_texFragmentShaderRoundedClipEGLImageExternal);
            gl()->deleteProgram(m_texShaderProgramRoundedClipEGLImageExternal);
            gl()->deleteShader(m_texFragmentShaderRoundedClipEGLImageExternal);
        }

        if (m_texVertexShaderRoundedClip) {
            gl()->deleteShader(m_texVertexShaderRoundedClip);
        }

        if (m_texShaderProgram) {
            gl()->detachShader(m_texShaderProgram, m_texVertexShader);
            gl()->detachShader(m_texShaderProgram, m_texFragmentShader);
            gl()->deleteProgram(m_texShaderProgram);
        }

        if (m_texShaderProgramWithMask) {
            gl()->detachShader(m_texShaderProgramWithMask, m_texVertexShader);
            gl()->detachShader(m_texShaderProgramWithMask,
                               m_texFragmentShaderWithMask);
            gl()->deleteProgram(m_texShaderProgramWithMask);
        }

        if (m_texVertexShader) {
            gl()->deleteShader(m_texVertexShader);
        }

        if (m_texFragmentShader) {
            gl()->deleteShader(m_texFragmentShader);
        }

        if (m_texFragmentShaderWithMask) {
            gl()->deleteShader(m_texFragmentShaderWithMask);
        }

        if (m_texShaderProgramEGLImageExternalWithMask) {
            gl()->detachShader(m_texShaderProgramEGLImageExternalWithMask,
                               m_texVertexShader);
            gl()->detachShader(m_texShaderProgramEGLImageExternalWithMask,
                               m_texFragmentShaderEGLImageExternalWithMask);
            gl()->deleteProgram(m_texShaderProgramEGLImageExternalWithMask);
        }

        if (m_texFragmentShaderEGLImageExternalWithMask) {
            gl()->deleteShader(m_texFragmentShaderEGLImageExternalWithMask);
        }

        clearGLProgramVariables();
    }

    void putGenericTextureToCache(GLuint textureID, size_t textureDataWidth,
                                  size_t textureDataHeight,
                                  GLenum textureFormat = GL_RGBA)
    {
        m_cachedTextures.push_back(std::make_tuple(
            textureDataWidth, textureDataHeight, textureID, textureFormat));
    }

    GLuint takeGenericTextureFromCache(size_t textureDataWidth,
                                       size_t textureDataHeight,
                                       GLenum textureFormat = GL_RGBA)
    {
        for (size_t i = 0; i < m_cachedTextures.size(); i++) {
            if (std::get<0>(m_cachedTextures[i]) == textureDataWidth &&
                std::get<1>(m_cachedTextures[i]) == textureDataHeight &&
                std::get<3>(m_cachedTextures[i]) == textureFormat) {
                GLuint textureID = std::get<2>(m_cachedTextures[i]);
                m_cachedTextures.erase(m_cachedTextures.begin() + i);
                return textureID;
            }
        }
        return 0;
    }

    // The FBO cache may hold a screen's pixels, or one target up to
    // filterBudget() alone.
    size_t cacheBudget()
    {
        return m_screenPixels;
    }

    // The pixels the filter results may hold, and the most one filter pass
    // target holds: a layer as large as the screen with its blurs' reach,
    // or the shadows of the many small layers a screen shows.
    size_t filterBudget()
    {
        return cacheBudget() * 3 / 2;
    }

    void putFBOToCache(GLuint fboId, GLuint textureId, size_t width,
                       size_t height, GLenum format)
    {
        size_t maxCacheSize = cacheBudget();
        size_t newEntrySize = width * height;
        // One past the budget stays alone, so the next pass of its size
        // reuses it; one past any filter pass would stay for nothing.
        if (newEntrySize > filterBudget()) {
            gl()->deleteFramebuffers(1, &fboId);
            gl()->deleteTextures(1, &textureId);
            return;
        }
        size_t currentCacheSize = 0;
        for (const auto& e : m_cachedFBOs) {
            currentCacheSize += e.width * e.height;
        }
        while (!m_cachedFBOs.empty() &&
               currentCacheSize + newEntrySize > maxCacheSize) {
            FBOCacheEntry& oldest = m_cachedFBOs.front();
            currentCacheSize -= oldest.width * oldest.height;
            gl()->deleteFramebuffers(1, &oldest.fboId);
            gl()->deleteTextures(1, &oldest.textureId);
            m_cachedFBOs.erase(m_cachedFBOs.begin());
        }
        FBOCacheEntry entry;
        entry.fboId = fboId;
        entry.textureId = textureId;
        entry.width = width;
        entry.height = height;
        entry.format = format;
        m_cachedFBOs.push_back(entry);
    }

    // Whether a result was made by these functions; a shadow drawn apart
    // is the same image wherever it is moved.
    static bool sameOperations(const FilterResult& e,
                               const Compositor::FilterOperation* ops,
                               size_t count)
    {
        if (e.operations.size() != count) {
            return false;
        }
        const size_t whole = e.shadowOnly ? count - 1 : count;
        const auto* a = e.operations.data();
        if (memcmp(a, ops, sizeof(*ops) * whole)) {
            return false;
        }
        return !e.shadowOnly ||
               (a[whole].kind == ops[whole].kind &&
                !memcmp(a[whole].values + 2, ops[whole].values + 2,
                        sizeof(ops->values) - sizeof(float) * 2));
    }

    // key without its operations, which are ops.
    Optional<FilterResult*> findFilterResult(
        const FilterResult& key, const Compositor::FilterOperation* ops,
        size_t count)
    {
        for (auto& e : m_filterResults) {
            if (e.surfaceId == key.surfaceId && e.version == key.version &&
                e.shadowOnly == key.shadowOnly && e.scaleX == key.scaleX &&
                e.scaleY == key.scaleY && sameOperations(e, ops, count) &&
                e.region.contains(key.region)) {
                e.frame = m_frame;
                return &e;
            }
        }
        return nullptr;
    }

    // Takes over the FBO when the budget has room for it. Results the last
    // two passes drew stay: a full budget leaves the rest uncached rather
    // than taking turns.
    bool storeFilterResult(FilterResult&& result)
    {
        // The one it replaces had its content: a pass of the new one reuses
        // its target.
        dropFilterResults(result.surfaceId, result.shadowOnly, true);
        size_t budget = filterBudget();
        size_t pixels = result.width * result.height;
        for (const auto& e : m_filterResults) {
            pixels += e.width * e.height;
        }
        for (size_t i = 0; i < m_filterResults.size() && pixels > budget;) {
            FilterResult& e = m_filterResults[i];
            if (e.frame + 1 >= m_frame) {
                i++;
                continue;
            }
            pixels -= e.width * e.height;
            gl()->deleteFramebuffers(1, &e.fboId);
            gl()->deleteTextures(1, &e.textureId);
            m_filterResults.erase(m_filterResults.begin() + i);
        }
        if (pixels > budget) {
            return false;
        }
        result.frame = m_frame;
        m_filterResults.push_back(std::move(result));
        return true;
    }

    void dropFilterResults(uint64_t surfaceId, Optional<bool> shadowOnly,
                           bool toFBOCache = false)
    {
        for (size_t i = 0; i < m_filterResults.size();) {
            FilterResult& e = m_filterResults[i];
            if (e.surfaceId != surfaceId ||
                (shadowOnly && e.shadowOnly != shadowOnly.value())) {
                i++;
                continue;
            }
            if (toFBOCache) {
                putFBOToCache(e.fboId, e.textureId, e.width, e.height, GL_RGBA);
            } else {
                gl()->deleteFramebuffers(1, &e.fboId);
                gl()->deleteTextures(1, &e.textureId);
            }
            m_filterResults.erase(m_filterResults.begin() + i);
        }
    }

    // Whether the surface's filtered image was made of an older content:
    // one that changes is made again each frame.
    bool hasOutdatedFilterResult(uint64_t surfaceId, uint64_t version)
    {
        return std::any_of(m_filterResults.begin(), m_filterResults.end(),
                           [&](const FilterResult& e) {
                               return e.surfaceId == surfaceId &&
                                      e.version != version;
                           });
    }

    void dropCachedFBOs(const std::vector<GLuint>& fboIds)
    {
        for (size_t i = 0; i < m_cachedFBOs.size();) {
            FBOCacheEntry& e = m_cachedFBOs[i];
            if (std::find(fboIds.begin(), fboIds.end(), e.fboId) ==
                fboIds.end()) {
                i++;
                continue;
            }
            gl()->deleteFramebuffers(1, &e.fboId);
            gl()->deleteTextures(1, &e.textureId);
            m_cachedFBOs.erase(m_cachedFBOs.begin() + i);
        }
    }

    bool takeFBOFromCache(size_t width, size_t height, GLenum format,
                          FBOCacheEntry& outEntry)
    {
        for (size_t i = 0; i < m_cachedFBOs.size(); i++) {
            auto& entry = m_cachedFBOs[i];
            if (entry.width == width && entry.height == height &&
                entry.format == format) {
                outEntry = entry;
                m_cachedFBOs.erase(m_cachedFBOs.begin() + i);
                return true;
            }
        }
        return false;
    }

    void cleanUpFBOCache()
    {
        for (auto& entry : m_cachedFBOs) {
            gl()->deleteTextures(1, &entry.textureId);
            gl()->deleteFramebuffers(1, &entry.fboId);
        }
        m_cachedFBOs.clear();
        for (auto& entry : m_filterResults) {
            gl()->deleteTextures(1, &entry.textureId);
            gl()->deleteFramebuffers(1, &entry.fboId);
        }
        m_filterResults.clear();
    }

    void putMaskTextureToCache(GLuint textureId, size_t width, size_t height,
                               GLenum format,
                               const Clipper2Lib::PathsD& clipPaths,
                               const Unit::Rect& clipRect)
    {
        if (textureId == 0) {
            return;
        }

        MaskTextureCacheKey key;
        key.clipPaths = clipPaths;
        key.clipRect = clipRect;
        key.width = width;
        key.height = height;
        key.format = format;

        size_t textureBytes = width * height * (format == GL_RED ? 1 : 4);
        size_t maxCacheBytes =
            m_screenPixels * kMaxMaskTextureCacheBytesMultiplier;

        while (m_maskTextureCacheBytes + textureBytes > maxCacheBytes &&
               !m_maskTextureCacheOrder.empty()) {
            MaskTextureCacheKey oldestKey = m_maskTextureCacheOrder.front();
            m_maskTextureCacheOrder.pop_front();
            auto it = m_maskTextureCache.find(oldestKey);
            if (it != m_maskTextureCache.end()) {
                size_t oldBytes = it->second.width * it->second.height *
                                  (it->second.format == GL_RED ? 1 : 4);
                m_maskTextureCacheBytes -= oldBytes;
                gl()->deleteTextures(1, &it->second.textureId);
                m_maskTextureCache.erase(it);
            }
        }

        MaskTextureCacheEntry entry;
        entry.textureId = textureId;
        entry.width = width;
        entry.height = height;
        entry.format = format;

        STARFISH_ASSERT(m_maskTextureCache.find(key) ==
                        m_maskTextureCache.end());

        auto orderIt = std::find(m_maskTextureCacheOrder.begin(),
                                 m_maskTextureCacheOrder.end(), key);
        if (orderIt != m_maskTextureCacheOrder.end()) {
            m_maskTextureCacheOrder.erase(orderIt);
        }

        m_maskTextureCache[key] = entry;
        m_maskTextureCacheOrder.push_back(key);
        m_maskTextureCacheBytes += textureBytes;
    }

    GLuint takeMaskTextureFromCache(size_t width, size_t height, GLenum format,
                                    const Clipper2Lib::PathsD& clipPaths,
                                    const Unit::Rect& clipRect)
    {
        MaskTextureCacheKey key;
        key.clipPaths = clipPaths;
        key.clipRect = clipRect;
        key.width = width;
        key.height = height;
        key.format = format;

        auto it = m_maskTextureCache.find(key);
        if (it != m_maskTextureCache.end()) {
            GLuint textureId = it->second.textureId;
            auto orderIt = std::find(m_maskTextureCacheOrder.begin(),
                                     m_maskTextureCacheOrder.end(), key);
            if (orderIt != m_maskTextureCacheOrder.end()) {
                m_maskTextureCacheOrder.erase(orderIt);
            }
            m_maskTextureCacheOrder.push_back(key);

            return textureId;
        }
        return 0;
    }

    void cleanUpMaskTextureCache()
    {
        for (auto& entry : m_maskTextureCache) {
            gl()->deleteTextures(1, &entry.second.textureId);
        }
        m_maskTextureCache.clear();
        m_maskTextureCacheOrder.clear();
        m_maskTextureCacheBytes = 0;
    }

    virtual void willRendering() override
    {
        m_lastProgram = 0;
    }

    bool takeNeedsSync() override
    {
        bool needed = m_needsSync;
        m_needsSync = false;
        return needed;
    }

    virtual void didRendering() override
    {
        cleanUpTextureCache();

        if (g_isOpenGLES3) {
            if (m_lastFrameFence) {
                gl()->deleteSync(m_lastFrameFence);
            }
            m_lastFrameFence =
                gl()->fenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        } else {
#if defined(STARFISH_TIZEN_MAJOR_VERSION) && STARFISH_TIZEN_MAJOR_VERSION >= 9
            // Without sync objects the embedder's per-frame wait is the only
            // thing keeping WebGL from overwriting what this frame samples.
            m_needsSync = true;
#endif
        }
    }

    // Blocks until the GPU has finished the last composited frame. Needed
    // before the CPU writes into a buffer that frame may still be sampling.
    void waitForLastFrameOnCPU()
    {
        if (!m_lastFrameFence) {
            return;
        }
        LongTaskFinder t("waitForLastFrameOnCPU", 1);
        gl()->clientWaitSync(m_lastFrameFence, GL_SYNC_FLUSH_COMMANDS_BIT,
                             GL_TIMEOUT_IGNORED);
        gl()->deleteSync(m_lastFrameFence);
        m_lastFrameFence = nullptr;
    }

    virtual void waitForLastFrameOnGPU() override
    {
        if (m_lastFrameFence) {
            gl()->waitSync(m_lastFrameFence, 0, GL_TIMEOUT_IGNORED);
        }
    }

    bool hasPendingFrame() const
    {
        return m_lastFrameFence != nullptr;
    }

    virtual void onIdle() override
    {
        cleanUpTextureCache();
        cleanUpFBOCache();
        cleanUpMaskTextureCache();
        cleanUpGLPrograms();
        cleanUpDrawBuffers();
    }

    void ensurePixelFragmentShader()
    {
        if (m_pixelFragmentShader) {
            return;
        }
        const GLchar* pixelFragmentSource =
            "#ifdef GL_ES\n"
            "  precision mediump float;\n"
            "#endif\n"
            "uniform vec4 uColor;\n"
            "void main(void)\n"
            "{\n"
            "  gl_FragColor = uColor;\n"
            "}";

        if (g_needsRGBShuffle) {
            pixelFragmentSource =
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform vec4 uColor;\n"
                "void main(void)\n"
                "{\n"
                "  gl_FragColor.r = uColor[2];\n"
                "  gl_FragColor.g = uColor[1];\n"
                "  gl_FragColor.b = uColor[0];\n"
                "  gl_FragColor.a = uColor[3];\n"
                "}";
        }
        m_pixelFragmentShader =
            loadShader(gl(), GL_FRAGMENT_SHADER, pixelFragmentSource);
        checkError(gl());
    }

    GLuint polygonProgram()
    {
        if (!m_polygonShaderProgram) {
            // Per-vertex coverage drives both the solid fill (coverage == 1)
            // and the anti-aliased outline ring (coverage fades 1 -> 0
            // outward), so fill and AA are rendered in a single pass.
            GLchar polygonVertexSource[] =
                "attribute vec2 aPosition;\n"
                "attribute float aCoverage;\n"
                "varying float vCoverage;\n"
                "void main() {\n"
                "  gl_Position = vec4(aPosition.xy, 0.0, 1.0);\n"
                "  vCoverage = aCoverage;\n"
                "}";

            m_polygonVertexShader =
                loadShader(gl(), GL_VERTEX_SHADER, polygonVertexSource);
            checkError(gl());

            // Premultiplied output (matches GL_ONE / GL_ONE_MINUS_SRC_ALPHA):
            // scaling all four channels by coverage keeps it premultiplied.
            const GLchar* polygonFragmentSource =
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform vec4 uColor;\n"
                "varying float vCoverage;\n"
                "void main(void)\n"
                "{\n"
                "  gl_FragColor = uColor * vCoverage;\n"
                "}";

            if (g_needsRGBShuffle) {
                polygonFragmentSource =
                    "#ifdef GL_ES\n"
                    "  precision mediump float;\n"
                    "#endif\n"
                    "uniform vec4 uColor;\n"
                    "varying float vCoverage;\n"
                    "void main(void)\n"
                    "{\n"
                    "  gl_FragColor.r = uColor[2] * vCoverage;\n"
                    "  gl_FragColor.g = uColor[1] * vCoverage;\n"
                    "  gl_FragColor.b = uColor[0] * vCoverage;\n"
                    "  gl_FragColor.a = uColor[3] * vCoverage;\n"
                    "}";
            }

            m_polygonFragmentShader =
                loadShader(gl(), GL_FRAGMENT_SHADER, polygonFragmentSource);
            checkError(gl());

            m_polygonShaderProgram = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_polygonShaderProgram, m_polygonVertexShader);
            checkError(gl());
            gl()->attachShader(m_polygonShaderProgram, m_polygonFragmentShader);
            checkError(gl());

            gl()->linkProgram(m_polygonShaderProgram);
            checkError(gl());

            m_lastProgram = m_polygonShaderProgram;
            useProgram(m_polygonShaderProgram);

            m_polygonShaderProgramPosition =
                gl()->getAttribLocation(m_polygonShaderProgram, "aPosition");
            m_polygonShaderProgramCoverage =
                gl()->getAttribLocation(m_polygonShaderProgram, "aCoverage");
            m_polygonShaderProgramColor =
                gl()->getUniformLocation(m_polygonShaderProgram, "uColor");
        } else {
            if (m_lastProgram != m_polygonShaderProgram) {
                m_lastProgram = m_polygonShaderProgram;
                useProgram(m_polygonShaderProgram);
            }
        }

        return m_polygonShaderProgram;
    }

    GLuint rectProgram()
    {
        if (!m_rectShaderProgram) {
            GLchar rectVertexSource[] =
                "uniform vec2 uPosition[4];\n"
                "attribute float aTexIdx;\n"
                "void main() {\n"
                "  vec2 data = uPosition[int(aTexIdx)];\n"
                "  gl_Position = vec4(data.xy, 0.0, 1.0);\n"
                "}";

            m_rectVertexShader =
                loadShader(gl(), GL_VERTEX_SHADER, rectVertexSource);
            checkError(gl());

            ensurePixelFragmentShader();

            m_rectShaderProgram = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_rectShaderProgram, m_rectVertexShader);
            checkError(gl());
            gl()->attachShader(m_rectShaderProgram, m_pixelFragmentShader);
            checkError(gl());

            gl()->linkProgram(m_rectShaderProgram);
            checkError(gl());

            m_lastProgram = m_rectShaderProgram;
            useProgram(m_rectShaderProgram);

            m_rectShaderProgramPosition =
                gl()->getUniformLocation(m_rectShaderProgram, "uPosition");
            m_rectShaderProgramColor =
                gl()->getUniformLocation(m_rectShaderProgram, "uColor");
            m_rectShaderProgramTexIdx =
                gl()->getAttribLocation(m_rectShaderProgram, "aTexIdx");

            bindTexIdx(m_rectShaderProgramTexIdx);
        } else {
            if (m_lastProgram != m_rectShaderProgram) {
                m_lastProgram = m_rectShaderProgram;
                useProgram(m_rectShaderProgram);

                bindTexIdx(m_rectShaderProgramTexIdx);
            }
        }

        return m_rectShaderProgram;
    }

    // Rect fill composited with mix-blend-mode overlay against a copy of the
    // backdrop bound to texture unit 0.
    // https://drafts.fxtf.org/compositing-1/#blendingoverlay
    GLuint overlayProgram()
    {
        if (!m_overlayShaderProgram) {
            rectProgram(); // creates the shared m_rectVertexShader
            std::string source =
                "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
                "  precision highp float;\n"
                "#elif defined(GL_ES)\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform vec4 uColor;\n"
                "uniform sampler2D uBackdrop;\n"
                "uniform vec2 uBackdropOrigin;\n"
                "uniform vec2 uBackdropSize;\n"
                "void main(void)\n"
                "{\n";
            // The backdrop is read back in framebuffer channel order.
            source += g_needsRGBShuffle ? "  vec4 s = uColor.bgra;\n"
                                        : "  vec4 s = uColor;\n";
            source +=
                "  vec4 b = texture2D(uBackdrop, (gl_FragCoord.xy - "
                "uBackdropOrigin) / uBackdropSize);\n"
                "  vec3 cs = s.a > 0.0 ? s.rgb / s.a : vec3(0.0);\n"
                "  vec3 cb = b.a > 0.0 ? b.rgb / b.a : vec3(0.0);\n"
                "  vec3 mixed = mix(2.0 * cs * cb,\n"
                "      1.0 - 2.0 * (1.0 - cs) * (1.0 - cb), step(0.5, cb));\n"
                "  gl_FragColor = vec4((1.0 - s.a) * b.rgb + (1.0 - b.a) * "
                "s.rgb + s.a * b.a * mixed, s.a + b.a * (1.0 - s.a));\n"
                "}";
            m_overlayFragmentShader =
                loadShader(gl(), GL_FRAGMENT_SHADER, source.c_str());
            m_overlayShaderProgram = gl()->createProgram();
            gl()->attachShader(m_overlayShaderProgram, m_rectVertexShader);
            gl()->attachShader(m_overlayShaderProgram, m_overlayFragmentShader);
            gl()->linkProgram(m_overlayShaderProgram);
            checkError(gl());

            m_lastProgram = m_overlayShaderProgram;
            useProgram(m_overlayShaderProgram);
            m_overlayShaderProgramPosition =
                gl()->getUniformLocation(m_overlayShaderProgram, "uPosition");
            m_overlayShaderProgramColor =
                gl()->getUniformLocation(m_overlayShaderProgram, "uColor");
            m_overlayShaderProgramTexIdx =
                gl()->getAttribLocation(m_overlayShaderProgram, "aTexIdx");
            m_overlayShaderProgramBackdropOrigin = gl()->getUniformLocation(
                m_overlayShaderProgram, "uBackdropOrigin");
            m_overlayShaderProgramBackdropSize = gl()->getUniformLocation(
                m_overlayShaderProgram, "uBackdropSize");
            gl()->uniform1i(
                gl()->getUniformLocation(m_overlayShaderProgram, "uBackdrop"),
                0);
            bindTexIdx(m_overlayShaderProgramTexIdx);
        } else if (m_lastProgram != m_overlayShaderProgram) {
            m_lastProgram = m_overlayShaderProgram;
            useProgram(m_overlayShaderProgram);
            bindTexIdx(m_overlayShaderProgramTexIdx);
        }
        return m_overlayShaderProgram;
    }

    void bindTexIdx(GLint texIdx)
    {
        ensureDrawBuffers();
        gl()->bindBuffer(GL_ARRAY_BUFFER, m_texIdxBuffer);
        gl()->vertexAttribPointer(texIdx, 1, GL_FLOAT, false, 0, nullptr);
        gl()->bindBuffer(GL_ARRAY_BUFFER, 0);
    }

    void bindTexPos(GLint texPos, bool flipY = false)
    {
        ensureDrawBuffers();
        gl()->bindBuffer(GL_ARRAY_BUFFER, m_texTexPosBuffer);
        const uintptr_t offset = flipY ? sizeof(float) * 8 : 0;
        gl()->vertexAttribPointer(texPos, 2, GL_FLOAT, false, 0,
                                  reinterpret_cast<const void*>(offset));
        gl()->bindBuffer(GL_ARRAY_BUFFER, 0);
    }

    // Stream-upload vertex data into a GL_STREAM_DRAW VBO. Orphans the previous
    // allocation (buffer respecification) to avoid CPU/GPU sync stalls when the
    // same buffer is reused many times per frame. Leaves the buffer bound.
    void streamArrayBuffer(GLuint buffer, size_t& capacity, const void* data,
                           size_t bytes)
    {
        gl()->bindBuffer(GL_ARRAY_BUFFER, buffer);
        capacity = std::max(capacity, bytes);
        gl()->bufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity),
                         nullptr, GL_STREAM_DRAW);
        gl()->bufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(bytes),
                            data);
    }

    GLuint texVertexShader()
    {
        if (!m_texVertexShader) {
            GLchar texVertexSource[] = R"(
            uniform vec2 uPosition[4];
            attribute vec2 aTexPos;
            attribute float aTexIdx;
            varying vec2 vTexPos;
            void main() {
              vTexPos = vec2(aTexPos.x, aTexPos.y);
              vec2 data = uPosition[int(aTexIdx)];
              gl_Position = vec4(data.xy, 0.0, 1.0);
            })";
            m_texVertexShader =
                loadShader(gl(), GL_VERTEX_SHADER, texVertexSource);
        }
        return m_texVertexShader;
    }

    // EGLImageExternal shader program without mask support (simpler, faster)
    GLuint texShaderProgramEGLImageExternal()
    {
        if (!m_texShaderProgramEGLImageExternal) {
            // Simple version without mask support
            const GLchar* texFragmentSourceEGLImageExternal =
                "#extension GL_OES_EGL_image_external : require\n"
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform samplerExternalOES uTexture;\n"
                "varying vec2 vTexPos;\n"
                "uniform float uAlpha;\n"
                "void main(void)\n"
                "{\n"
                "  gl_FragColor = texture2D(uTexture, vTexPos) * uAlpha;\n"
                "}";
            if (g_needsRGBShuffle) {
                texFragmentSourceEGLImageExternal =
                    "#extension GL_OES_EGL_image_external : require\n"
                    "#ifdef GL_ES\n"
                    "  precision mediump float;\n"
                    "#endif\n"
                    "uniform samplerExternalOES uTexture;\n"
                    "varying vec2 vTexPos;\n"
                    "uniform float uAlpha;\n"
                    "void main(void)\n"
                    "{\n"
                    "  vec4 texData = texture2D(uTexture, vTexPos) * uAlpha;\n"
                    "  gl_FragColor.r = texData[2];\n"
                    "  gl_FragColor.g = texData[1];\n"
                    "  gl_FragColor.b = texData[0];\n"
                    "  gl_FragColor.a = texData[3];\n"
                    "}";
            }

            m_texFragmentShaderEGLImageExternal = loadShader(
                gl(), GL_FRAGMENT_SHADER, texFragmentSourceEGLImageExternal);
            checkError(gl());

            m_texShaderProgramEGLImageExternal = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_texShaderProgramEGLImageExternal,
                               texVertexShader());
            checkError(gl());
            gl()->attachShader(m_texShaderProgramEGLImageExternal,
                               m_texFragmentShaderEGLImageExternal);
            checkError(gl());

            gl()->linkProgram(m_texShaderProgramEGLImageExternal);
            checkError(gl());

            m_lastProgram = m_texShaderProgramEGLImageExternal;
            useProgram(m_texShaderProgramEGLImageExternal);
            checkError(gl());

            m_texShaderProgramEGLImageExternalPosition =
                gl()->getUniformLocation(m_texShaderProgramEGLImageExternal,
                                         "uPosition");
            m_texShaderProgramEGLImageExternalTexPos = gl()->getAttribLocation(
                m_texShaderProgramEGLImageExternal, "aTexPos");
            m_texShaderProgramEGLImageExternalTexIdx = gl()->getAttribLocation(
                m_texShaderProgramEGLImageExternal, "aTexIdx");
            m_texShaderProgramEGLImageExternalTexture =
                gl()->getUniformLocation(m_texShaderProgramEGLImageExternal,
                                         "uTexture");
            m_texShaderProgramEGLImageExternalAlpha = gl()->getUniformLocation(
                m_texShaderProgramEGLImageExternal, "uAlpha");

            gl()->uniform1i(m_texShaderProgramEGLImageExternalTexture, 0);
            gl()->uniform1f(m_texShaderProgramEGLImageExternalAlpha, 1);

            bindTexPos(m_texShaderProgramEGLImageExternalTexPos);
            bindTexIdx(m_texShaderProgramEGLImageExternalTexIdx);
        } else {
            if (m_lastProgram != m_texShaderProgramEGLImageExternal) {
                m_lastProgram = m_texShaderProgramEGLImageExternal;
                useProgram(m_texShaderProgramEGLImageExternal);

                bindTexPos(m_texShaderProgramEGLImageExternalTexPos);
                bindTexIdx(m_texShaderProgramEGLImageExternalTexIdx);
            }
        }

        return m_texShaderProgramEGLImageExternal;
    }

    void initSecondMaskUniforms(GLint textures, GLint enabled)
    {
        const GLint units[SECOND_MASK_COUNT] = { 2, 3 };
        const GLfloat disabled[SECOND_MASK_COUNT] = { 0, 0 };
        gl()->uniform1iv(textures, SECOND_MASK_COUNT, units);
        gl()->uniform1fv(enabled, SECOND_MASK_COUNT, disabled);
    }

    // EGLImageExternal shader program with mask support
    GLuint texShaderProgramEGLImageExternalWithMask()
    {
        if (!m_texShaderProgramEGLImageExternalWithMask) {
            const GLchar* texFragmentSourceEGLImageExternalWithMask =
                "#extension GL_OES_EGL_image_external : require\n"
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform samplerExternalOES uTexture;\n"
                "uniform sampler2D uMaskTexture;\n" SECOND_MASK_UNIFORMS
                "varying vec2 vTexPos;\n"
                "uniform float uAlpha;\n"
                "uniform vec4 uMaskUV;\n"
                "uniform vec2 uMaskShear;\n"
                "void main(void)\n"
                "{\n"
                "  vec4 texColor = texture2D(uTexture, vTexPos);\n"
                "  vec2 maskCoord = vec2(vTexPos.x * uMaskUV.z + uMaskUV.x + "
                "vTexPos.y * uMaskShear.x, 1.0 - (vTexPos.y * uMaskUV.w + "
                "uMaskUV.y + vTexPos.x * "
                "uMaskShear.y));\n" PRIMARY_MASK_ALPHA SECOND_MASK_ALPHA
                "  gl_FragColor = texColor * uAlpha * maskAlpha * "
                "secondMaskAlpha;\n"
                "}";
            if (g_needsRGBShuffle) {
                texFragmentSourceEGLImageExternalWithMask =
                    "#extension GL_OES_EGL_image_external : require\n"
                    "#ifdef GL_ES\n"
                    "  precision mediump float;\n"
                    "#endif\n"
                    "uniform samplerExternalOES uTexture;\n"
                    "uniform sampler2D uMaskTexture;\n" SECOND_MASK_UNIFORMS
                    "varying vec2 vTexPos;\n"
                    "uniform float uAlpha;\n"
                    "uniform vec4 uMaskUV;\n"
                    "uniform vec2 uMaskShear;\n"
                    "void main(void)\n"
                    "{\n"
                    "  vec4 texData = texture2D(uTexture, vTexPos);\n"
                    "  vec2 maskCoord = vec2(vTexPos.x * uMaskUV.z + "
                    "uMaskUV.x + vTexPos.y * uMaskShear.x, 1.0 - (vTexPos.y "
                    "* uMaskUV.w + uMaskUV.y + vTexPos.x * "
                    "uMaskShear.y));\n" PRIMARY_MASK_ALPHA SECOND_MASK_ALPHA
                    "  texData = texData * uAlpha * maskAlpha * "
                    "secondMaskAlpha;\n"
                    "  gl_FragColor.r = texData[2];\n"
                    "  gl_FragColor.g = texData[1];\n"
                    "  gl_FragColor.b = texData[0];\n"
                    "  gl_FragColor.a = texData[3];\n"
                    "}";
            }

            m_texFragmentShaderEGLImageExternalWithMask =
                loadShader(gl(), GL_FRAGMENT_SHADER,
                           texFragmentSourceEGLImageExternalWithMask);
            checkError(gl());

            m_texShaderProgramEGLImageExternalWithMask = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_texShaderProgramEGLImageExternalWithMask,
                               texVertexShader());
            checkError(gl());
            gl()->attachShader(m_texShaderProgramEGLImageExternalWithMask,
                               m_texFragmentShaderEGLImageExternalWithMask);
            checkError(gl());

            gl()->linkProgram(m_texShaderProgramEGLImageExternalWithMask);
            checkError(gl());

            m_lastProgram = m_texShaderProgramEGLImageExternalWithMask;
            useProgram(m_texShaderProgramEGLImageExternalWithMask);
            checkError(gl());

            m_texShaderProgramEGLImageExternalWithMaskPosition =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uPosition");
            m_texShaderProgramEGLImageExternalWithMaskTexPos =
                gl()->getAttribLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "aTexPos");
            m_texShaderProgramEGLImageExternalWithMaskTexIdx =
                gl()->getAttribLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "aTexIdx");
            m_texShaderProgramEGLImageExternalWithMaskTexture =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uTexture");
            m_texShaderProgramEGLImageExternalWithMaskAlpha =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uAlpha");
            m_texShaderProgramEGLImageExternalWithMaskMaskTexture =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uMaskTexture");
            m_texShaderProgramEGLImageExternalWithMaskMaskUV =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uMaskUV");
            m_texShaderProgramEGLImageExternalWithMaskMaskShear =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask, "uMaskShear");
            m_texShaderProgramEGLImageExternalWithMaskSecondMaskTexture =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask,
                    "uSecondMaskTexture");
            m_texShaderProgramEGLImageExternalWithMaskSecondMaskUV =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask,
                    "uSecondMaskUV");
            m_texShaderProgramEGLImageExternalWithMaskSecondMaskShear =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask,
                    "uSecondMaskShear");
            m_texShaderProgramEGLImageExternalWithMaskSecondMaskEnabled =
                gl()->getUniformLocation(
                    m_texShaderProgramEGLImageExternalWithMask,
                    "uSecondMaskEnabled");

            gl()->uniform1i(m_texShaderProgramEGLImageExternalWithMaskTexture,
                            0);
            gl()->uniform1i(
                m_texShaderProgramEGLImageExternalWithMaskMaskTexture, 1);
            initSecondMaskUniforms(
                m_texShaderProgramEGLImageExternalWithMaskSecondMaskTexture,
                m_texShaderProgramEGLImageExternalWithMaskSecondMaskEnabled);
            gl()->uniform1f(m_texShaderProgramEGLImageExternalWithMaskAlpha, 1);
            gl()->uniform4f(m_texShaderProgramEGLImageExternalWithMaskMaskUV, 0,
                            0, 1, 1);

            bindTexPos(m_texShaderProgramEGLImageExternalWithMaskTexPos);
            bindTexIdx(m_texShaderProgramEGLImageExternalWithMaskTexIdx);
        } else {
            if (m_lastProgram != m_texShaderProgramEGLImageExternalWithMask) {
                m_lastProgram = m_texShaderProgramEGLImageExternalWithMask;
                useProgram(m_texShaderProgramEGLImageExternalWithMask);

                bindTexPos(m_texShaderProgramEGLImageExternalWithMaskTexPos);
                bindTexIdx(m_texShaderProgramEGLImageExternalWithMaskTexIdx);
            }
        }

        return m_texShaderProgramEGLImageExternalWithMask;
    }

    // Shader program without mask support (simpler, faster)
    GLuint texShaderProgram()
    {
        if (!m_texShaderProgram) {
            // We only Support OpenGL ES 2.0+ context
            // but some develoment environment only support desktop context
            // so we add `#ifdef GL_ES` for debug purpose
            // This is the simple version without mask support
            const GLchar* texFragmentSource =
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform sampler2D uTexture;\n"
                "varying vec2 vTexPos;\n"
                "uniform float uAlpha;\n"
                "void main(void)\n"
                "{\n"
                "  gl_FragColor = texture2D(uTexture, vTexPos) * uAlpha;\n"
                "}";
            if (g_needsRGBShuffle) {
                texFragmentSource =
                    "#ifdef GL_ES\n"
                    "  precision mediump float;\n"
                    "#endif\n"
                    "uniform sampler2D uTexture;\n"
                    "varying vec2 vTexPos;\n"
                    "uniform float uAlpha;\n"
                    "void main(void)\n"
                    "{\n"
                    "  vec4 texData = texture2D(uTexture, vTexPos) * uAlpha;\n"
                    "  gl_FragColor.r = texData[2];\n"
                    "  gl_FragColor.g = texData[1];\n"
                    "  gl_FragColor.b = texData[0];\n"
                    "  gl_FragColor.a = texData[3];\n"
                    "}";
            }

            m_texFragmentShader =
                loadShader(gl(), GL_FRAGMENT_SHADER, texFragmentSource);
            checkError(gl());

            m_texShaderProgram = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_texShaderProgram, texVertexShader());
            checkError(gl());
            gl()->attachShader(m_texShaderProgram, m_texFragmentShader);
            checkError(gl());

            gl()->linkProgram(m_texShaderProgram);
            checkError(gl());

            m_lastProgram = m_texShaderProgram;
            useProgram(m_texShaderProgram);
            checkError(gl());

            m_texShaderProgramPosition =
                gl()->getUniformLocation(m_texShaderProgram, "uPosition");
            m_texShaderProgramTexPos =
                gl()->getAttribLocation(m_texShaderProgram, "aTexPos");
            m_texShaderProgramTexIdx =
                gl()->getAttribLocation(m_texShaderProgram, "aTexIdx");
            m_texShaderProgramTexture =
                gl()->getUniformLocation(m_texShaderProgram, "uTexture");
            m_texShaderProgramAlpha =
                gl()->getUniformLocation(m_texShaderProgram, "uAlpha");

            gl()->uniform1i(m_texShaderProgramTexture, 0);
            gl()->uniform1f(m_texShaderProgramAlpha, 1);

            bindTexPos(m_texShaderProgramTexPos);
            bindTexIdx(m_texShaderProgramTexIdx);
        } else {
            if (m_lastProgram != m_texShaderProgram) {
                m_lastProgram = m_texShaderProgram;
                useProgram(m_texShaderProgram);

                bindTexPos(m_texShaderProgramTexPos);
                bindTexIdx(m_texShaderProgramTexIdx);
            }
        }

        return m_texShaderProgram;
    }

    // Vertex shader shared by both analytic rounded-clip fragment programs
    // (GL_TEXTURE_2D and EGLImageExternal) - only the fragment sampler type
    // differs between them.
    GLuint texVertexShaderRoundedClip()
    {
        if (!m_texVertexShaderRoundedClip) {
            const GLchar* vertexSource =
                "uniform vec2 uPosition[4];\n"
                "uniform vec2 uClipPos[4];\n"
                "uniform vec2 uClipRef;\n"
                "attribute vec2 aTexPos;\n"
                "attribute float aTexIdx;\n"
                "varying vec2 vTexPos;\n"
                "varying vec2 vClipPos;\n"
                "void main() {\n"
                "  vTexPos = vec2(aTexPos.x, aTexPos.y);\n"
                "  int idx = int(aTexIdx);\n"
                "  gl_Position = vec4(uPosition[idx].xy, 0.0, 1.0);\n"
                "  vClipPos = uClipPos[idx] - uClipRef;\n"
                "}";
            m_texVertexShaderRoundedClip =
                loadShader(gl(), GL_VERTEX_SHADER, vertexSource);
        }
        return m_texVertexShaderRoundedClip;
    }

    // Unrolled N=4 SDF loop (GLSL ES 1.00 safe), shared by the GL_TEXTURE_2D
    // and EGLImageExternal rounded-clip fragment shaders.
    // uClipOffset[i] = clips[i].center - uClipRef (so [0] == vec2(0)).
    // coverage = product of per-clip clamp(0.5 - sdf, 0, 1) ramps.
#define RRCLIP_FRAG_BODY(SAMPLER_PREAMBLE, RGB_SHUFFLE)                        \
    SAMPLER_PREAMBLE                                                           \
    "#ifdef GL_ES\n"                                                           \
    "  precision mediump float;\n"                                             \
    "#endif\n"                                                                 \
    "uniform float uAlpha;\n"                                                  \
    "uniform vec2 uClipOffset[4];\n"                                           \
    "uniform vec2 uClipHalf[4];\n"                                             \
    "uniform float uClipRadius[4];\n"                                          \
    "uniform int uClipCount;\n"                                                \
    "varying vec2 vTexPos;\n"                                                  \
    "varying vec2 vClipPos;\n"                                                 \
    "void main(void)\n"                                                        \
    "{\n"                                                                      \
    "  vec2 pos, q;\n"                                                         \
    "  float d;\n"                                                             \
    "  pos = vClipPos - uClipOffset[0];\n"                                     \
    "  q = abs(pos) - uClipHalf[0] + vec2(uClipRadius[0]);\n"                  \
    "  d = min(max(q.x,q.y),0.0)+length(max(q,vec2(0.0)))-uClipRadius[0];\n"   \
    "  float coverage = clamp(0.5 - d, 0.0, 1.0);\n"                           \
    "  if (uClipCount > 1) {\n"                                                \
    "    pos = vClipPos - uClipOffset[1];\n"                                   \
    "    q = abs(pos) - uClipHalf[1] + vec2(uClipRadius[1]);\n"                \
    "    d = min(max(q.x,q.y),0.0)+length(max(q,vec2(0.0)))-uClipRadius[1];\n" \
    "    coverage *= clamp(0.5 - d, 0.0, 1.0);\n"                              \
    "  }\n"                                                                    \
    "  if (uClipCount > 2) {\n"                                                \
    "    pos = vClipPos - uClipOffset[2];\n"                                   \
    "    q = abs(pos) - uClipHalf[2] + vec2(uClipRadius[2]);\n"                \
    "    d = min(max(q.x,q.y),0.0)+length(max(q,vec2(0.0)))-uClipRadius[2];\n" \
    "    coverage *= clamp(0.5 - d, 0.0, 1.0);\n"                              \
    "  }\n"                                                                    \
    "  if (uClipCount > 3) {\n"                                                \
    "    pos = vClipPos - uClipOffset[3];\n"                                   \
    "    q = abs(pos) - uClipHalf[3] + vec2(uClipRadius[3]);\n"                \
    "    d = min(max(q.x,q.y),0.0)+length(max(q,vec2(0.0)))-uClipRadius[3];\n" \
    "    coverage *= clamp(0.5 - d, 0.0, 1.0);\n"                              \
    "  }\n"                                                                    \
    "  vec4 texData = texture2D(uTexture, vTexPos) * uAlpha;\n" RGB_SHUFFLE    \
    "}\n"

    // Shader program that clips a GL_TEXTURE_2D quad to the intersection of up
    // to kMaxAnalyticRoundedClips rounded rectangles via per-fragment SDFs,
    // replacing the mask-FBO path. vClipPos carries the per-vertex position
    // relative to uClipRef (subtracted in the highp vertex stage for mediump
    // accuracy in the fragment stage). Each additional clip's center offset is
    // passed as uClipOffset[i]; coverage = product of per-clip 1px ramps.
    GLuint texShaderProgramRoundedClip()
    {
        if (!m_texShaderProgramRoundedClip) {
            const GLchar* fragmentSource =
                RRCLIP_FRAG_BODY("uniform sampler2D uTexture;\n",
                                 "  gl_FragColor = texData * coverage;\n");
            if (g_needsRGBShuffle) {
                fragmentSource = RRCLIP_FRAG_BODY(
                    "uniform sampler2D uTexture;\n",
                    "  gl_FragColor.r = texData[2] * coverage;\n"
                    "  gl_FragColor.g = texData[1] * coverage;\n"
                    "  gl_FragColor.b = texData[0] * coverage;\n"
                    "  gl_FragColor.a = texData[3] * coverage;\n");
            }

            m_texFragmentShaderRoundedClip =
                loadShader(gl(), GL_FRAGMENT_SHADER, fragmentSource);
            checkError(gl());

            m_texShaderProgramRoundedClip = gl()->createProgram();
            gl()->attachShader(m_texShaderProgramRoundedClip,
                               texVertexShaderRoundedClip());
            gl()->attachShader(m_texShaderProgramRoundedClip,
                               m_texFragmentShaderRoundedClip);
            gl()->linkProgram(m_texShaderProgramRoundedClip);
            checkError(gl());

            m_lastProgram = m_texShaderProgramRoundedClip;
            useProgram(m_texShaderProgramRoundedClip);
            checkError(gl());

            GLuint p = m_texShaderProgramRoundedClip;
            m_texShaderProgramRoundedClipPosition =
                gl()->getUniformLocation(p, "uPosition");
            m_texShaderProgramRoundedClipClipPos =
                gl()->getUniformLocation(p, "uClipPos");
            m_texShaderProgramRoundedClipTexPos =
                gl()->getAttribLocation(p, "aTexPos");
            m_texShaderProgramRoundedClipTexIdx =
                gl()->getAttribLocation(p, "aTexIdx");
            m_texShaderProgramRoundedClipTexture =
                gl()->getUniformLocation(p, "uTexture");
            m_texShaderProgramRoundedClipAlpha =
                gl()->getUniformLocation(p, "uAlpha");
            m_texShaderProgramRoundedClipRef =
                gl()->getUniformLocation(p, "uClipRef");
            m_texShaderProgramRoundedClipOffset =
                gl()->getUniformLocation(p, "uClipOffset");
            m_texShaderProgramRoundedClipHalf =
                gl()->getUniformLocation(p, "uClipHalf");
            m_texShaderProgramRoundedClipRadius =
                gl()->getUniformLocation(p, "uClipRadius");
            m_texShaderProgramRoundedClipCount =
                gl()->getUniformLocation(p, "uClipCount");

            gl()->uniform1i(m_texShaderProgramRoundedClipTexture, 0);
            gl()->uniform1f(m_texShaderProgramRoundedClipAlpha, 1);

            bindTexPos(m_texShaderProgramRoundedClipTexPos);
            bindTexIdx(m_texShaderProgramRoundedClipTexIdx);
        } else {
            if (m_lastProgram != m_texShaderProgramRoundedClip) {
                m_lastProgram = m_texShaderProgramRoundedClip;
                useProgram(m_texShaderProgramRoundedClip);

                bindTexPos(m_texShaderProgramRoundedClipTexPos);
                bindTexIdx(m_texShaderProgramRoundedClipTexIdx);
            }
        }

        return m_texShaderProgramRoundedClip;
    }

    // Same analytic rounded-clip SDF, for GL_TEXTURE_EXTERNAL_OES (video via
    // EGLImage). Identical math; only the sampler type differs.
    GLuint texShaderProgramRoundedClipEGLImageExternal()
    {
        if (!m_texShaderProgramRoundedClipEGLImageExternal) {
#define RRCLIP_EGL_SAMPLER_PREAMBLE                    \
    "#extension GL_OES_EGL_image_external : require\n" \
    "uniform samplerExternalOES uTexture;\n"
            const GLchar* fragmentSource =
                RRCLIP_FRAG_BODY(RRCLIP_EGL_SAMPLER_PREAMBLE,
                                 "  gl_FragColor = texData * coverage;\n");
            if (g_needsRGBShuffle) {
                fragmentSource = RRCLIP_FRAG_BODY(
                    RRCLIP_EGL_SAMPLER_PREAMBLE,
                    "  gl_FragColor.r = texData[2] * coverage;\n"
                    "  gl_FragColor.g = texData[1] * coverage;\n"
                    "  gl_FragColor.b = texData[0] * coverage;\n"
                    "  gl_FragColor.a = texData[3] * coverage;\n");
            }
#undef RRCLIP_EGL_SAMPLER_PREAMBLE

            m_texFragmentShaderRoundedClipEGLImageExternal =
                loadShader(gl(), GL_FRAGMENT_SHADER, fragmentSource);
            checkError(gl());

            m_texShaderProgramRoundedClipEGLImageExternal =
                gl()->createProgram();
            gl()->attachShader(m_texShaderProgramRoundedClipEGLImageExternal,
                               texVertexShaderRoundedClip());
            gl()->attachShader(m_texShaderProgramRoundedClipEGLImageExternal,
                               m_texFragmentShaderRoundedClipEGLImageExternal);
            gl()->linkProgram(m_texShaderProgramRoundedClipEGLImageExternal);
            checkError(gl());

            m_lastProgram = m_texShaderProgramRoundedClipEGLImageExternal;
            useProgram(m_texShaderProgramRoundedClipEGLImageExternal);
            checkError(gl());

            GLuint p = m_texShaderProgramRoundedClipEGLImageExternal;
            m_texShaderProgramRoundedClipEGLImageExternalPosition =
                gl()->getUniformLocation(p, "uPosition");
            m_texShaderProgramRoundedClipEGLImageExternalClipPos =
                gl()->getUniformLocation(p, "uClipPos");
            m_texShaderProgramRoundedClipEGLImageExternalTexPos =
                gl()->getAttribLocation(p, "aTexPos");
            m_texShaderProgramRoundedClipEGLImageExternalTexIdx =
                gl()->getAttribLocation(p, "aTexIdx");
            m_texShaderProgramRoundedClipEGLImageExternalTexture =
                gl()->getUniformLocation(p, "uTexture");
            m_texShaderProgramRoundedClipEGLImageExternalAlpha =
                gl()->getUniformLocation(p, "uAlpha");
            m_texShaderProgramRoundedClipEGLImageExternalRef =
                gl()->getUniformLocation(p, "uClipRef");
            m_texShaderProgramRoundedClipEGLImageExternalOffset =
                gl()->getUniformLocation(p, "uClipOffset");
            m_texShaderProgramRoundedClipEGLImageExternalHalf =
                gl()->getUniformLocation(p, "uClipHalf");
            m_texShaderProgramRoundedClipEGLImageExternalRadius =
                gl()->getUniformLocation(p, "uClipRadius");
            m_texShaderProgramRoundedClipEGLImageExternalCount =
                gl()->getUniformLocation(p, "uClipCount");

            gl()->uniform1i(
                m_texShaderProgramRoundedClipEGLImageExternalTexture, 0);
            gl()->uniform1f(m_texShaderProgramRoundedClipEGLImageExternalAlpha,
                            1);

            bindTexPos(m_texShaderProgramRoundedClipEGLImageExternalTexPos);
            bindTexIdx(m_texShaderProgramRoundedClipEGLImageExternalTexIdx);
        } else {
            if (m_lastProgram !=
                m_texShaderProgramRoundedClipEGLImageExternal) {
                m_lastProgram = m_texShaderProgramRoundedClipEGLImageExternal;
                useProgram(m_texShaderProgramRoundedClipEGLImageExternal);

                bindTexPos(m_texShaderProgramRoundedClipEGLImageExternalTexPos);
                bindTexIdx(m_texShaderProgramRoundedClipEGLImageExternalTexIdx);
            }
        }

        return m_texShaderProgramRoundedClipEGLImageExternal;
    }
#undef RRCLIP_FRAG_BODY

    // Shader program with mask support
    GLuint texShaderProgramWithMask()
    {
        if (!m_texShaderProgramWithMask) {
            const GLchar* texFragmentSourceWithMask =
                "#ifdef GL_ES\n"
                "  precision mediump float;\n"
                "#endif\n"
                "uniform sampler2D uTexture;\n"
                "uniform sampler2D uMaskTexture;\n" SECOND_MASK_UNIFORMS
                "varying vec2 vTexPos;\n"
                "uniform float uAlpha;\n"
                "uniform vec4 uMaskUV;\n"
                "uniform vec2 uMaskShear;\n"
                "void main(void)\n"
                "{\n"
                "  vec4 texColor = texture2D(uTexture, vTexPos);\n"
                "  vec2 maskCoord = vec2(vTexPos.x * uMaskUV.z + uMaskUV.x + "
                "vTexPos.y * uMaskShear.x, 1.0 - (vTexPos.y * uMaskUV.w + "
                "uMaskUV.y + vTexPos.x * "
                "uMaskShear.y));\n" PRIMARY_MASK_ALPHA SECOND_MASK_ALPHA
                "  gl_FragColor = texColor * uAlpha * maskAlpha * "
                "secondMaskAlpha;\n"
                "}";
            if (g_needsRGBShuffle) {
                texFragmentSourceWithMask =
                    "#ifdef GL_ES\n"
                    "  precision mediump float;\n"
                    "#endif\n"
                    "uniform sampler2D uTexture;\n"
                    "uniform sampler2D uMaskTexture;\n" SECOND_MASK_UNIFORMS
                    "varying vec2 vTexPos;\n"
                    "uniform float uAlpha;\n"
                    "uniform vec4 uMaskUV;\n"
                    "uniform vec2 uMaskShear;\n"
                    "void main(void)\n"
                    "{\n"
                    "  vec4 texData = texture2D(uTexture, vTexPos);\n"
                    "  vec2 maskCoord = vec2(vTexPos.x * uMaskUV.z + "
                    "uMaskUV.x + vTexPos.y * uMaskShear.x, 1.0 - (vTexPos.y "
                    "* uMaskUV.w + uMaskUV.y + vTexPos.x * "
                    "uMaskShear.y));\n" PRIMARY_MASK_ALPHA SECOND_MASK_ALPHA
                    "  texData = texData * uAlpha * maskAlpha * "
                    "secondMaskAlpha;\n"
                    "  gl_FragColor.r = texData[2];\n"
                    "  gl_FragColor.g = texData[1];\n"
                    "  gl_FragColor.b = texData[0];\n"
                    "  gl_FragColor.a = texData[3];\n"
                    "}";
            }

            m_texFragmentShaderWithMask =
                loadShader(gl(), GL_FRAGMENT_SHADER, texFragmentSourceWithMask);
            checkError(gl());

            m_texShaderProgramWithMask = gl()->createProgram();
            checkError(gl());

            gl()->attachShader(m_texShaderProgramWithMask, texVertexShader());
            checkError(gl());
            gl()->attachShader(m_texShaderProgramWithMask,
                               m_texFragmentShaderWithMask);
            checkError(gl());

            gl()->linkProgram(m_texShaderProgramWithMask);
            checkError(gl());

            m_lastProgram = m_texShaderProgramWithMask;
            useProgram(m_texShaderProgramWithMask);
            checkError(gl());

            m_texShaderProgramWithMaskPosition = gl()->getUniformLocation(
                m_texShaderProgramWithMask, "uPosition");
            m_texShaderProgramWithMaskTexPos =
                gl()->getAttribLocation(m_texShaderProgramWithMask, "aTexPos");
            m_texShaderProgramWithMaskTexIdx =
                gl()->getAttribLocation(m_texShaderProgramWithMask, "aTexIdx");
            m_texShaderProgramWithMaskTexture = gl()->getUniformLocation(
                m_texShaderProgramWithMask, "uTexture");
            m_texShaderProgramWithMaskAlpha =
                gl()->getUniformLocation(m_texShaderProgramWithMask, "uAlpha");
            m_texShaderProgramWithMaskMaskTexture = gl()->getUniformLocation(
                m_texShaderProgramWithMask, "uMaskTexture");
            m_texShaderProgramWithMaskMaskUV =
                gl()->getUniformLocation(m_texShaderProgramWithMask, "uMaskUV");
            m_texShaderProgramWithMaskMaskShear = gl()->getUniformLocation(
                m_texShaderProgramWithMask, "uMaskShear");
            m_texShaderProgramWithMaskSecondMaskTexture =
                gl()->getUniformLocation(m_texShaderProgramWithMask,
                                         "uSecondMaskTexture");
            m_texShaderProgramWithMaskSecondMaskUV = gl()->getUniformLocation(
                m_texShaderProgramWithMask, "uSecondMaskUV");
            m_texShaderProgramWithMaskSecondMaskShear =
                gl()->getUniformLocation(m_texShaderProgramWithMask,
                                         "uSecondMaskShear");
            m_texShaderProgramWithMaskSecondMaskEnabled =
                gl()->getUniformLocation(m_texShaderProgramWithMask,
                                         "uSecondMaskEnabled");

            gl()->uniform1i(m_texShaderProgramWithMaskTexture, 0);
            gl()->uniform1i(m_texShaderProgramWithMaskMaskTexture, 1);
            initSecondMaskUniforms(m_texShaderProgramWithMaskSecondMaskTexture,
                                   m_texShaderProgramWithMaskSecondMaskEnabled);
            gl()->uniform1f(m_texShaderProgramWithMaskAlpha, 1);
            gl()->uniform4f(m_texShaderProgramWithMaskMaskUV, 0, 0, 1, 1);

            bindTexPos(m_texShaderProgramWithMaskTexPos);
            bindTexIdx(m_texShaderProgramWithMaskTexIdx);
        } else {
            if (m_lastProgram != m_texShaderProgramWithMask) {
                m_lastProgram = m_texShaderProgramWithMask;
                useProgram(m_texShaderProgramWithMask);

                bindTexPos(m_texShaderProgramWithMaskTexPos);
                bindTexIdx(m_texShaderProgramWithMaskTexIdx);
            }
        }

        return m_texShaderProgramWithMask;
    }

// I take blur shader source from WebKit
// https://github.com/WebKit/webkit/blob/master/Source/WebCore/platform/graphics/texmap/TextureMapperShaderProgram.cpp(6f9b511a115311b13c06eb58038ddc2c78da5531)
#define GAUSSIAN_KERNEL_HALF_WIDTH 11
#define GAUSSIAN_KERNEL_STEP 0.2

    static inline float gauss(float x)
    {
        return exp(-(x * x) / 2.);
    }

    static std::vector<float> computeGaussianKernel()
    {
        std::vector<float> kernel;
        kernel.resize(GAUSSIAN_KERNEL_HALF_WIDTH);

        kernel[0] = gauss(0);
        float sum = kernel[0];
        for (unsigned i = 1; i < GAUSSIAN_KERNEL_HALF_WIDTH; ++i) {
            kernel[i] = gauss(i * GAUSSIAN_KERNEL_STEP);
            sum += 2 * kernel[i];
        }

        // Normalize the kernel.
        float scale = 1 / sum;
        for (unsigned i = 0; i < GAUSSIAN_KERNEL_HALF_WIDTH; ++i)
            kernel[i] *= scale;

        return kernel;
    }

    static std::string generateBlurEffectFragmentShader(
        bool isEGLImage, bool addColorAlign = false)
    {
        // Don't support when needsRGBShuffle is true.
        STARFISH_ASSERT(!g_needsRGBShuffle);

        std::vector<float> gaussianKernel = computeGaussianKernel();
        std::stringstream ss;

        if (isEGLImage) {
            ss << "#extension GL_OES_EGL_image_external : require\n";
        }
        ss << "#ifdef GL_ES\n";
        ss << "  precision mediump float;\n";
        ss << "#endif\n";
        if (isEGLImage) {
            ss << "uniform samplerExternalOES uTexture;\n";
        } else {
            ss << "uniform sampler2D uTexture;\n";
        }

        ss << "uniform float uTextureWidth;\n";
        ss << "uniform float uTextureHeight;\n";
        if (addColorAlign) {
            ss << "uniform float uAlpha;\n";
        }
        ss << "uniform vec2 uBlurRadius;\n";
        ss << "varying vec2 vTexPos;\n";
        ss << "vec4 sampleColorAtRadius(float radius, vec2 texCoord, float sx, "
              "float sy) {\n";
        ss << "  vec2 coord = texCoord + vec2(radius * sx, radius * sy) * "
              "uBlurRadius;\n";
        ss << "  return texture2D(uTexture, coord);\n";
        ss << "}\n";
        ss << "void main(void) {\n";
        ss << "  float sy = 1.0;\n";
        ss << "  sy /= uTextureHeight;\n";
        ss << "  float sx = 1.0;\n";
        ss << "  sx /= uTextureWidth;\n";

        ss << "  vec4 total = sampleColorAtRadius(0., vTexPos, sx, sy) * "
           << gaussianKernel[0] << ";\n";
        for (int i = 1; i < GAUSSIAN_KERNEL_HALF_WIDTH; i++) {
            ss << "  total += sampleColorAtRadius(float("
               << i * GAUSSIAN_KERNEL_STEP << "), vTexPos, sx, sy) * "
               << gaussianKernel[i] << ";\n";
            ss << "  total += sampleColorAtRadius(float("
               << -i * GAUSSIAN_KERNEL_STEP << "), vTexPos, sx, sy) * "
               << gaussianKernel[i] << ";\n";
        }

        if (addColorAlign) {
            ss << "  gl_FragColor = total * uAlpha;\n";
        } else {
            ss << "  gl_FragColor = total;\n";
        }

        ss << "}\n";
        return ss.str();
    }

    GLuint texFragmentBlurShaderW()
    {
        if (m_texFragmentBlurShaderW) {
            return m_texFragmentBlurShaderW;
        }
        m_texFragmentBlurShaderW =
            loadShader(gl(), GL_FRAGMENT_SHADER,
                       generateBlurEffectFragmentShader(false).data());
        checkError(gl());
        return m_texFragmentBlurShaderW;
    }

    GLuint texFragmentBlurShaderEGLImageExternalW()
    {
        if (m_texFragmentBlurShaderEGLImageExternalW) {
            return m_texFragmentBlurShaderEGLImageExternalW;
        }
        m_texFragmentBlurShaderEGLImageExternalW =
            loadShader(gl(), GL_FRAGMENT_SHADER,
                       generateBlurEffectFragmentShader(true).data());
        checkError(gl());
        return m_texFragmentBlurShaderEGLImageExternalW;
    }

    GLuint texFragmentBlurShaderH()
    {
        if (m_texFragmentBlurShaderH) {
            return m_texFragmentBlurShaderH;
        }
        m_texFragmentBlurShaderH =
            loadShader(gl(), GL_FRAGMENT_SHADER,
                       generateBlurEffectFragmentShader(false, true).data());
        checkError(gl());
        return m_texFragmentBlurShaderH;
    }

    GLuint texBlurShaderProgramW()
    {
        if (m_texBlurShaderProgramW) {
            if (m_lastProgram != m_texBlurShaderProgramW) {
                m_lastProgram = m_texBlurShaderProgramW;
                useProgram(m_texBlurShaderProgramW);
                bindTexPos(m_texBlurShaderProgramWTexPos);
                bindTexIdx(m_texBlurShaderProgramWTexIdx);
            }
            return m_texBlurShaderProgramW;
        }
        m_texBlurShaderProgramW = gl()->createProgram();

        gl()->attachShader(m_texBlurShaderProgramW, texVertexShader());
        gl()->attachShader(m_texBlurShaderProgramW, texFragmentBlurShaderW());
        gl()->linkProgram(m_texBlurShaderProgramW);
        checkError(gl());

        m_lastProgram = m_texBlurShaderProgramW;
        useProgram(m_texBlurShaderProgramW);

        m_texBlurShaderProgramWPosition =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uPosition");
        m_texBlurShaderProgramWTexPos =
            gl()->getAttribLocation(m_texBlurShaderProgramW, "aTexPos");
        m_texBlurShaderProgramWTexIdx =
            gl()->getAttribLocation(m_texBlurShaderProgramW, "aTexIdx");
        m_texBlurShaderProgramWTexture =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uTexture");
        m_texBlurShaderProgramWBlurRadius =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uBlurRadius");
        m_texBlurShaderProgramWTextureWidth =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uTextureWidth");
        m_texBlurShaderProgramWTextureHeight =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uTextureHeight");
        m_texBlurShaderProgramWAlphaMask =
            gl()->getUniformLocation(m_texBlurShaderProgramW, "uAlphaMask");

        gl()->uniform1i(m_texBlurShaderProgramWTexture, 0);
        gl()->uniform1i(m_texBlurShaderProgramWAlphaMask, 1);

        bindTexPos(m_texBlurShaderProgramWTexPos);
        bindTexIdx(m_texBlurShaderProgramWTexIdx);

        return m_texBlurShaderProgramW;
    }

    GLuint texBlurShaderProgramEGLImageExternalW()
    {
        if (m_texBlurShaderProgramEGLImageExternalW) {
            if (m_lastProgram != m_texBlurShaderProgramEGLImageExternalW) {
                m_lastProgram = m_texBlurShaderProgramEGLImageExternalW;
                useProgram(m_texBlurShaderProgramEGLImageExternalW);
                bindTexPos(m_texBlurShaderProgramEGLImageExternalWTexPos);
                bindTexIdx(m_texBlurShaderProgramEGLImageExternalWTexIdx);
            }
            return m_texBlurShaderProgramEGLImageExternalW;
        }
        m_texBlurShaderProgramEGLImageExternalW = gl()->createProgram();

        gl()->attachShader(m_texBlurShaderProgramEGLImageExternalW,
                           texVertexShader());
        gl()->attachShader(m_texBlurShaderProgramEGLImageExternalW,
                           texFragmentBlurShaderEGLImageExternalW());
        gl()->linkProgram(m_texBlurShaderProgramEGLImageExternalW);
        checkError(gl());

        m_lastProgram = m_texBlurShaderProgramEGLImageExternalW;
        useProgram(m_texBlurShaderProgramEGLImageExternalW);

        m_texBlurShaderProgramEGLImageExternalWPosition =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uPosition");
        m_texBlurShaderProgramEGLImageExternalWTexPos = gl()->getAttribLocation(
            m_texBlurShaderProgramEGLImageExternalW, "aTexPos");
        m_texBlurShaderProgramEGLImageExternalWTexIdx = gl()->getAttribLocation(
            m_texBlurShaderProgramEGLImageExternalW, "aTexIdx");
        m_texBlurShaderProgramEGLImageExternalWTexture =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uTexture");
        m_texBlurShaderProgramEGLImageExternalWBlurRadius =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uBlurRadius");
        m_texBlurShaderProgramEGLImageExternalWTextureWidth =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uTextureWidth");
        m_texBlurShaderProgramEGLImageExternalWTextureHeight =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uTextureHeight");
        m_texBlurShaderProgramEGLImageExternalWAlphaMask =
            gl()->getUniformLocation(m_texBlurShaderProgramEGLImageExternalW,
                                     "uAlphaMask");

        gl()->uniform1i(m_texBlurShaderProgramEGLImageExternalWTexture, 0);
        gl()->uniform1i(m_texBlurShaderProgramEGLImageExternalWAlphaMask, 1);

        bindTexPos(m_texBlurShaderProgramEGLImageExternalWTexPos);
        bindTexIdx(m_texBlurShaderProgramEGLImageExternalWTexIdx);
        return m_texBlurShaderProgramEGLImageExternalW;
    }

    GLuint texBlurShaderProgramH()
    {
        if (m_texBlurShaderProgramH) {
            if (m_lastProgram != m_texBlurShaderProgramH) {
                m_lastProgram = m_texBlurShaderProgramH;
                useProgram(m_texBlurShaderProgramH);
                bindTexPos(m_texBlurShaderProgramHTexPos);
                bindTexIdx(m_texBlurShaderProgramHTexIdx);
            }
            return m_texBlurShaderProgramH;
        }
        m_texBlurShaderProgramH = gl()->createProgram();

        gl()->attachShader(m_texBlurShaderProgramH, texVertexShader());
        gl()->attachShader(m_texBlurShaderProgramH, texFragmentBlurShaderH());
        gl()->linkProgram(m_texBlurShaderProgramH);
        checkError(gl());

        m_lastProgram = m_texBlurShaderProgramH;
        useProgram(m_texBlurShaderProgramH);

        m_texBlurShaderProgramHPosition =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uPosition");
        m_texBlurShaderProgramHTexPos =
            gl()->getAttribLocation(m_texBlurShaderProgramH, "aTexPos");
        m_texBlurShaderProgramHTexIdx =
            gl()->getAttribLocation(m_texBlurShaderProgramH, "aTexIdx");
        m_texBlurShaderProgramHTexture =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uTexture");
        m_texBlurShaderProgramHBlurRadius =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uBlurRadius");
        m_texBlurShaderProgramHTextureWidth =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uTextureWidth");
        m_texBlurShaderProgramHTextureHeight =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uTextureHeight");
        m_texBlurShaderProgramHAlpha =
            gl()->getUniformLocation(m_texBlurShaderProgramH, "uAlpha");

        gl()->uniform1i(m_texBlurShaderProgramHTexture, 0);
        gl()->uniform1f(m_texBlurShaderProgramHAlpha, 1);

        bindTexPos(m_texBlurShaderProgramHTexPos);
        bindTexIdx(m_texBlurShaderProgramHTexIdx);
        return m_texBlurShaderProgramH;
    }
};

void CompositorFactory::destroyCompositorContextGl(Renderer* renderer,
                                                   CompositorContext* ctxInput)
{
    if (ctxInput) {
        STARFISH_LOG_INFO("Destroy renderer compositor context");
        CompositorContextGL* ctx = (CompositorContextGL*)ctxInput;
        delete ctx;
    }
}

#if defined(STARFISH_ENABLE_TEST)
typedef void (*GLDEBUGPROC)(GLenum source, GLenum type, GLuint id,
                            GLenum severity, GLsizei length,
                            const GLchar* message, const void* userParam);
typedef void (*PFNGLDEBUGMESSAGECALLBACKPROC)(GLDEBUGPROC callback,
                                              const void* userParam);

void debugCallback(GLenum source, GLenum type, GLuint id, GLenum severity,
                   GLsizei length, const GLchar* message, const void* userParam)
{
    STARFISH_LOG_ERROR("GL Debug: %s", message);
}

void setupDebugCallback(GL* gl)
{
    PFNGLDEBUGMESSAGECALLBACKPROC glDebugMessageCallback =
        (PFNGLDEBUGMESSAGECALLBACKPROC)dlsym(RTLD_DEFAULT,
                                             "glDebugMessageCallback");

    if (glDebugMessageCallback) {
#ifndef GL_DEBUG_OUTPUT
#define GL_DEBUG_OUTPUT 0x92E0
#endif
#ifndef GL_DEBUG_OUTPUT_SYNCHRONOUS
#define GL_DEBUG_OUTPUT_SYNCHRONOUS 0x8242
#endif
        gl->enable(GL_DEBUG_OUTPUT);
        gl->enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(debugCallback, NULL);
    } else {
        STARFISH_LOG_ERROR("glDebugMessageCallback not supported");
    }
}
#endif

CompositorContext* CompositorFactory::initCompositorContextGl(
    Renderer* renderer)
{
    STARFISH_LOG_INFO("Create renderer compositor context");
    CompositorContextGL* compositorContext =
        new CompositorContextGL(renderer->gl());
    GL* gl = renderer->gl();

    if (g_needsCheckCompatibility) {
        GLint siz;
        gl->getIntegerv(GL_MAX_TEXTURE_SIZE, &siz);
        checkError(gl);
        g_maxTextureSize = siz;

        STARFISH_RELEASE_ASSERT(CanvasSurface::g_canvasSurfaceTileSize <=
                                g_maxTextureSize);
        STARFISH_RELEASE_ASSERT(MIN_MAX_TEXTURE_SIZE <= siz);

#if defined(STARFISH_ENABLE_TEST)
        setupDebugCallback(gl);
#endif

        const GLint major = currentGLMajorVersion(gl);
        STARFISH_LOG_INFO("GL_MAJOR_VERSION %d", (int)major);
        g_isOpenGLES3 = major >= 3;

        const char* ex = (const char*)gl->getString(GL_EXTENSIONS);

        if (ex) {
            // STARFISH_LOG_INFO("GL_EXTENSIONS -> %s", ex);
            g_isSupportExtensionEGLImageExternal =
                strstr(ex, "GL_OES_EGL_image_external") != nullptr;
            g_isSupportBGRATexture =
                strstr(ex, "GL_EXT_texture_format_BGRA8888") != nullptr;
            g_isSupportTextureSwizzle =
                strstr(ex, "GL_ARB_texture_swizzle") != nullptr;
        } else {
            STARFISH_LOG_INFO("GL_EXTENSIONS -> returns null...");
        }

#if (!defined(STARFISH_TIZEN) && !defined(STARFISH_ANDROID)) || \
    (defined(STARFISH_ANDROID) && !defined(USE_EGLIMAGE_EXT_ANDROID))
        g_isSupportExtensionEGLImageExternal = false;
#endif

#if defined(STARFISH_TIZEN)
        if (g_isOpenGLES3) {
            g_shouldUseEGLImageOnPlainSurface = false;
        }
#endif

        // if efl enabled, there is no way to support egl image with evasgl
#if defined(STARFISH_SHELL_EFL) && defined(STARFISH_GLIB_CAIRO_GL)
        g_shouldUseEGLImageOnPlainSurface = false;
#endif

        if (g_isSupportExtensionEGLImageExternal) {
            STARFISH_LOG_INFO("support EGLImageExternal!");
        }

        if (g_isSupportBGRATexture) {
            STARFISH_LOG_INFO("support BGRA texture!");
        }

        if (g_isSupportTextureSwizzle) {
            STARFISH_LOG_INFO("support Texture Swizzle!");
            g_isSupportBGRATexture = false;
        }

#if defined(PORT_PIXEL_ORDER_BGRA)
        if (g_isSupportTextureSwizzle || g_isSupportBGRATexture) {
            g_needsRGBShuffle = false;
        }
#endif
        const char* nativeSurfaceExtensionStr;
        if (gl->isGeneric()) {
            nativeSurfaceExtensionStr = "EGL_TIZEN_image_native_surface";
        } else {
            nativeSurfaceExtensionStr = "EVAS_GL_TIZEN_image_native_surface";
        }
        g_isSupported_EGL_NATIVE_SURFACE_TIZEN =
            renderer->isSupportedExtension(nativeSurfaceExtensionStr);
        g_needsCheckCompatibility = false;
        checkError(gl);
    }

    compositorContext->m_maxTextureSize = g_maxTextureSize;
    compositorContext->m_useSingleChannelMasks = g_isOpenGLES3;
    compositorContext->initializeBuffers();

    return compositorContext;
}

uint32_t CompositorFactory::maximumTextureSizeGl()
{
    return g_maxTextureSize;
}

static std::atomic<uint64_t> g_canvasSurfaceId{ 0 };

class CanvasSurfaceGL;
struct CanvasSurfaceGLListEntry;
using CanvasSurfaceGLList = std::list<CanvasSurfaceGLListEntry>;

// Debug iterators link to each other, so keep them in the non-GC list nodes.
// The node's destructor also unlinks its iterator when the entry is erased.
struct CanvasSurfaceGLListEntry {
    CanvasSurfaceGL* surface;
    CanvasSurfaceGLList::iterator position;
};

// Surface creation, reclaim and renderer teardown share the render thread.
// Keep TLS trivially destructible so it does not pin the implementation DSO.
static thread_local CanvasSurfaceGLList* g_canvasSurfaces;

struct CompositeLayerGL {
    size_t m_bufferWidth = 0;
    size_t m_bufferHeight = 0;
    bool m_isEGLImageExternal = false;
    bool m_isEGLBufferOwner = false;
    bool flipY = false;
    uintptr_t nativeImage = 0;
    // Replay copies the identity without retaining the producer surface.
    uint64_t m_surfaceId = 0;
    uint64_t m_contentVersion = 0;
    size_t m_wTextureCount;
    size_t m_hTextureCount;
    size_t m_textureTileSize;
    std::vector<CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment>
        m_textureFragments;
};

class CanvasSurfaceGL : public CanvasSurface, private CompositeLayerGL {
public:
    void* operator new(size_t size);
    void clearNativeResources();
    static void detachSurfacesForRenderer(Renderer* renderer,
                                          bool idleOnly = false);
    // Objects allocated via GC_finalized_malloc must not be freed with
    // GC_FREE or delete. The no-op operator delete below prevents this.
    void operator delete(void*)
    {
    }
    void operator delete[](void*) = delete;

    CanvasSurfaceGL(Renderer* renderer, size_t w, size_t h,
                    float additionalPixelRatio, CanvasSurfaceFlag flag)
        : CanvasSurface(additionalPixelRatio)
        , m_renderer(renderer)
    {
        m_width = w;
        m_height = h;
        m_bufferWidth = m_width = -1;
        m_bufferHeight = m_height = -1;
        m_bufferStride = 0;
        m_buffer = nullptr;
        m_lastDevicePixelRatio = -1;
        m_isEGLImageExternal = false;
        m_isEGLBufferOwner = false;
        m_flag = flag;
        m_surfaceId =
            g_canvasSurfaceId.fetch_add(1, std::memory_order_relaxed) + 1;
        m_wTextureCount = 0;
        m_hTextureCount = 0;
        m_textureTileSize = 0;
#if defined(STARFISH_TIZEN)
        m_tbmSurface = nullptr;
        m_eglImage = nullptr;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
        m_aHardwareBuffer = nullptr;
        m_eglImage = nullptr;
#endif

        attachNativeBuffer(w, h, flag);
        checkError(gl());
        if (!g_canvasSurfaces) {
            g_canvasSurfaces = new CanvasSurfaceGLList();
        }
        auto entry =
            g_canvasSurfaces->insert(g_canvasSurfaces->end(), { this, {} });
        m_surfaceEntry = &*entry;
        m_surfaceEntry->position = entry;
    }

    GL* gl()
    {
        return m_renderer->gl();
    }

#if defined(STARFISH_ENABLE_TEST) && defined(PORT_CANVAS_BACKEND_CAIRO)
    virtual void dump(const char* path)
    {
        STARFISH_ASSERT(m_buffer);
        auto surface = cairo_image_surface_create_for_data(
            m_buffer, CAIRO_FORMAT_ARGB32, bufferWidth(), bufferHeight(),
            bufferStride());
        cairo_surface_write_to_png(surface, path);
        cairo_surface_destroy(surface);
    }
#endif

    // The previous frame may still be sampling this native buffer on the GPU.
    void waitForLastFrame()
    {
        CompositorContextGL* ctx =
            (CompositorContextGL*)m_renderer->compositorContext();
        if (!ctx || !ctx->hasPendingFrame()) {
            return;
        }
#if defined(STARFISH_ENABLE_WEBGL)
        // A WebGL context shares the fence, so it can wait in place.
        if (GLContextScope::getCurrentGLContext().isValid()) {
            ctx->waitForLastFrameOnCPU();
            return;
        }
#endif
        if (m_renderer->makeCurrent()) {
            ctx->waitForLastFrameOnCPU();
        }
    }

    void recycleTexture(
        CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment& fragment,
        Optional<CompositorContextGL*> ctx)
    {
        GLuint id = fragment.textureID;
        if (!id) {
            return;
        }
        auto* state = m_renderer->replayState();
        if (!m_isEGLImageExternal && state && state->retiringTextures) {
            // Only the consumer may delete a texture it is still reading.
            state->retiringTextures.value()->push_back(id);
        } else if (ctx) {
            ctx.value()->putGenericTextureToCache(id, fragment.textureWidth,
                                                  fragment.textureHeight,
                                                  textureFormat());
        } else {
            gl()->deleteTextures(1, &id);
        }
        fragment.textureID = 0;
    }

    virtual void detachNativeBuffer() override
    {
        if (m_textureFragments.size()) {
            m_renderer->waitForReplayReads();
            m_contentVersion++;
            if (m_isEGLImageExternal && !m_isEGLBufferOwner) {
            } else {
                g_totalAllocatedCanvasSurfaceSize -=
                    m_bufferWidth * m_bufferHeight * sizeof(uint32_t);
            }

#if defined(STARFISH_ENABLE_WEBGL)
            // A GC finalizer can reach here while a WebGL API call's
            // GLContextScope is active. Preserve that context because the
            // compositor context selected below would otherwise leak back into
            // the interrupted WebGL call.
            GLContext contextToRestore = GLContextScope::getCurrentGLContext();
#endif
            bool ret = m_renderer->makeCurrent();
            if (m_isEGLImageExternal) {
#if defined(STARFISH_TIZEN) || \
    (defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID))
                if (ret) {
                    gl()->xglDestroyImage(m_eglImage);
                }
                m_eglImage = nullptr;
#endif
#if defined(STARFISH_TIZEN)
                if (m_isEGLBufferOwner) {
                    LongTaskFinder t("tbm_surface_destroy", 1);
                    tbm_surface_destroy(m_tbmSurface);
                }
                m_tbmSurface = nullptr;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
                if (m_isEGLBufferOwner) {
                    AHardwareBuffer_release(m_aHardwareBuffer);
                }
                m_aHardwareBuffer = nullptr;
#endif
            }

            if (m_isEGLImageExternal) {
            } else {
                free(m_buffer);
            }

            if (ret) {
                CompositorContextGL* ctx =
                    (CompositorContextGL*)m_renderer->compositorContext();
                if (ctx) {
                    ctx->dropFilterResults(m_surfaceId, Optional<bool>());
                }
                for (size_t i = 0; i < m_textureFragments.size(); i++) {
                    if (m_textureFragments[i].sharedTexture) {
                        // The lifetime of externally created shared textures is
                        // managed by the module that created them, not the
                        // Compositor. For example, the FramebufferTexture of
                        // WebGL is created in `WebGLRenderingContextBaseMixIn`
                        // and destroyed in its `finalize()`. If required, make
                        // the `CanvasSurfaceTextureInfoFragment` free its
                        // resource by itself and share it via std::shared_ptr.
                        continue;
                    }
                    recycleTexture(m_textureFragments[i], ctx);
                }
            }

            m_textureFragments.clear();
            m_textureFragments.shrink_to_fit();

            m_buffer = nullptr;
            m_width = 0;
            m_height = 0;
            m_bufferStride = m_bufferWidth = m_width = 0;
            m_bufferHeight = m_height = 0;

            m_isEGLBufferOwner = m_isEGLImageExternal = false;
#if defined(STARFISH_ENABLE_WEBGL)
            if (contextToRestore.isValid() && !contextToRestore.setCurrent()) {
                STARFISH_LOG_WARN("Failed to restore WebGL context.");
            }
#endif
        }
    }

    bool attachNativeBuffer(size_t w, size_t h, CanvasSurfaceFlag flag) override
    {
        float devicePixelRatio =
            m_renderer->webView()->screenInfo().devicePixelRatio;
        if (m_width != w || m_height != h ||
            m_lastDevicePixelRatio != devicePixelRatio) {
            detachNativeBuffer();
            m_width = w;
            m_height = h;
            m_lastDevicePixelRatio = devicePixelRatio;
            m_flag = flag;

            m_bufferWidth = std::max((size_t)1, (size_t)(w * devicePixelRatio));
            m_bufferHeight =
                std::max((size_t)1, (size_t)(h * devicePixelRatio));

            if (g_isSupportExtensionEGLImageExternal &&
                (g_shouldUseEGLImageOnPlainSurface ||
                 (m_flag & CanvasSurfaceFlag::PreferEGLImage)) &&
                m_bufferWidth <= g_maxTextureSize &&
                m_bufferHeight <= g_maxTextureSize) {
                m_isEGLBufferOwner = m_isEGLImageExternal = true;
#if defined(STARFISH_TIZEN)
                tbm_surface_info_s surfaceInfo;
                {
                    LongTaskFinder t("tbm_surface_create", 1);
#if defined(PORT_PIXEL_ORDER_BGRA)
                    m_tbmSurface = tbm_surface_create(
                        m_bufferWidth, m_bufferHeight, TBM_FORMAT_ARGB8888);
#else
                    m_tbmSurface = tbm_surface_create(
                        m_bufferWidth, m_bufferHeight, TBM_FORMAT_ABGR8888);
#endif
                }
                if (m_tbmSurface &&
                    tbm_surface_map(m_tbmSurface, TBM_SURF_OPTION_WRITE,
                                    &surfaceInfo) == TBM_SURFACE_ERROR_NONE) {
                    STARFISH_RELEASE_ASSERT(surfaceInfo.num_planes == 1);
                    {
                        LongTaskFinder t("tbm_surface_create_clear", 1);
                        memset(surfaceInfo.planes[0].ptr, 0,
                               surfaceInfo.planes[0].stride * m_bufferHeight);
                    }
                    tbm_surface_unmap(m_tbmSurface);
                    m_bufferStride = surfaceInfo.planes[0].stride;
                } else {
                    // TBM memory is a shared, limited pool that web content
                    // can use up; keep the canvas on a CPU buffer instead.
                    if (m_tbmSurface) {
                        tbm_surface_destroy(m_tbmSurface);
                        m_tbmSurface = nullptr;
                    }
                    m_isEGLBufferOwner = m_isEGLImageExternal = false;
                    m_bufferStride = m_bufferWidth * sizeof(uint32_t);
                }
                m_buffer = nullptr;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
                AHardwareBuffer_Desc desc{
                    m_bufferWidth,
                    m_bufferHeight,
                    1,
                    AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM,
                    AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN |
                        AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN |
                        AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT |
                        AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE,
                    0,
                    0,
                    0
                };

                AHardwareBuffer_allocate(&desc, &m_aHardwareBuffer);
                STARFISH_RELEASE_ASSERT(m_aHardwareBuffer);
                AHardwareBuffer_Desc outDesc;
                AHardwareBuffer_describe(m_aHardwareBuffer, &outDesc);
                m_bufferStride = outDesc.stride * 4;
                m_buffer = nullptr;
#endif
            } else if (SurfaceCreationScope::hasDelegate()) {
                if (SurfaceCreationScope::delegate()->type() ==
                    TextureCreationDelegate::Type::FrameBuffer) {
                    m_isFrameBuffer = true;
                } else {
                    STARFISH_UNIMPLEMENTED();
                }

                m_isEGLImageExternal = false;
                m_isEGLBufferOwner = false;
                m_bufferStride = m_bufferWidth * sizeof(uint32_t);
                m_buffer = nullptr;
            } else {
                m_isEGLImageExternal = false;
                m_isEGLBufferOwner = false;
                m_bufferStride = m_bufferWidth * sizeof(uint32_t);
                m_buffer = nullptr;
            }

            g_totalAllocatedCanvasSurfaceSize +=
                m_bufferWidth * m_bufferHeight * sizeof(uint32_t);

            ensureGenerateTexture();
            return true;
        }
        return false;
    }

    void ensureGenerateTexture()
    {
        m_renderer->makeCurrent();

        STARFISH_RELEASE_ASSERT(m_textureFragments.size() == 0);

        if (m_isFrameBuffer && SurfaceCreationScope::hasDelegate()) {
            GLuint textureId = 0;

            // 1. Create a texture.
            if (!SurfaceCreationScope::delegate()->create(
                    m_bufferWidth, m_bufferHeight, textureId)) {
                STARFISH_RELEASE_ASSERT(false);
            }

            // 2. Add the texture info newly created to the fragement list.
            CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment fragment;
            fragment.textureWidth = m_bufferWidth;
            fragment.textureHeight = m_bufferHeight;
            fragment.textureID = textureId;
            fragment.srcX = 0;
            fragment.srcY = 0;
            fragment.srcWidth = 1;
            fragment.srcHeight = 1;
            fragment.sharedTexture = true;
            m_textureFragments.push_back(fragment);

            // 3. Set the dimension of the fragment list.
            m_wTextureCount = m_hTextureCount = 1;

            return;
        }

        if (m_isEGLImageExternal) {
#if defined(STARFISH_TIZEN) || defined(STARFISH_ANDROID)
            CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment fragment;
#if defined(STARFISH_TIZEN)
            {
                STARFISH_RELEASE_ASSERT(m_tbmSurface);
                STARFISH_RELEASE_ASSERT(m_eglImage == nullptr);

                if (gl()->isGeneric()) {
#if defined(STARFISH_SHELL_EFL) && defined(STARFISH_GLIB_CAIRO_GL)
                    EGLint attribs[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE,
                                         EGL_NONE };
                    m_eglImage = gl()->xglCreateImage(
                        EGL_NATIVE_SURFACE_TIZEN, (void*)(intptr_t)m_tbmSurface,
                        attribs);
#else
                    if (g_isSupported_EGL_NATIVE_SURFACE_TIZEN) {
                        EGLint attribs[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE,
                                             EGL_NONE };
                        m_eglImage = gl()->xglCreateImage(
                            EGL_NATIVE_SURFACE_TIZEN,
                            (void*)(intptr_t)m_tbmSurface, attribs);
                    } else {
                        EGLint attribs[EGL_ATTRIBUTE_MAX];
                        if (!prepareEglAttributeList(attribs, EGL_ATTRIBUTE_MAX,
                                                     m_tbmSurface)) {
                            return;
                        }
                        m_eglImage = gl()->xglCreateImage(EGL_LINUX_DMA_BUF_EXT,
                                                          nullptr, attribs);
                    }
#endif
                    checkError(gl());
                } else {
                    STARFISH_RELEASE_ASSERT(m_tbmSurface);
                    STARFISH_RELEASE_ASSERT(m_eglImage == nullptr);
                    int eglImgAttr[] = { EVAS_GL_IMAGE_PRESERVED, GL_TRUE, 0 };
                    m_eglImage = gl()->xglCreateImage(
                        EVAS_GL_NATIVE_SURFACE_TIZEN,
                        (void*)(intptr_t)m_tbmSurface, eglImgAttr);
                    checkError(gl());
                }
            }
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
            {
                STARFISH_RELEASE_ASSERT(m_aHardwareBuffer);
                STARFISH_RELEASE_ASSERT(m_eglImage == nullptr);

                EGLClientBuffer clientBuffer =
                    eglGetNativeClientBufferANDROID(m_aHardwareBuffer);
                if (UNLIKELY(!clientBuffer)) {
                    logEglError("eglGetNativeClientBufferANDROID");
                    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                }
                EGLint attribs[] = { EGL_IMAGE_PRESERVED_KHR, EGL_TRUE,
                                     EGL_NONE };
                // eglCreateImageKHR will add a ref to the AHardwareBuffer
                m_eglImage = gl()->xglCreateImage(EGL_NATIVE_BUFFER_ANDROID,
                                                  clientBuffer, attribs);
                if (UNLIKELY(!m_eglImage)) {
                    logEglError("eglCreateImageKHR");
                    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                }
            }
#endif

#if defined(USE_EGLIMAGE_EXT_ANDROID) || !defined(STARFISH_ANDROID)
            if (nullptr == m_eglImage) {
                STARFISH_LOG_INFO("result of eglCreateImageKHR is fail");
            }
#endif
            {
                GLuint textureID;
                gl()->genTextures(1, &textureID);

                gl()->bindTexture(GL_TEXTURE_EXTERNAL_OES, textureID);
                checkError(gl());

                gl()->texParameteri(GL_TEXTURE_EXTERNAL_OES,
                                    GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                gl()->texParameteri(GL_TEXTURE_EXTERNAL_OES,
                                    GL_TEXTURE_MAG_FILTER, GL_LINEAR);

                gl()->texParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S,
                                    GL_CLAMP_TO_EDGE);
                gl()->texParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T,
                                    GL_CLAMP_TO_EDGE);

                checkError(gl());
#if defined(STARFISH_TIZEN)
                gl()->xglImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES,
                                                 m_eglImage);
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
                gl()->xglImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES,
                                                 m_eglImage);
#endif
                checkError(gl());

                gl()->bindTexture(GL_TEXTURE_EXTERNAL_OES, 0);
                checkError(gl());

                fragment.textureWidth = m_bufferWidth;
                fragment.textureHeight = m_bufferHeight;
                fragment.textureID = textureID;
                fragment.srcX = 0;
                fragment.srcY = 0;
                fragment.srcWidth = 1;
                fragment.srcHeight = 1;

                m_textureFragments.push_back(fragment);
            }
#endif
            {
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
                CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment
                    fragment;

                GLuint textureID;
                gl()->genTextures(1, &textureID);
                checkError(gl());
                fragment.textureID = static_cast<size_t>(textureID);

                gl()->bindTexture(GL_TEXTURE_2D, textureID);
                checkError(gl());
                gl()->texImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m_bufferWidth,
                                 m_bufferHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                                 m_buffer);
                checkError(gl());
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                    GL_LINEAR);
                checkError(gl());
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                                    GL_LINEAR);
                checkError(gl());
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                                    GL_CLAMP_TO_EDGE);
                checkError(gl());
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                                    GL_CLAMP_TO_EDGE);
                checkError(gl());
                gl()->bindTexture(GL_TEXTURE_2D, 0);
                checkError(gl());

                fragment.textureWidth = m_bufferWidth;
                fragment.textureHeight = m_bufferHeight;
                fragment.srcX = 0;
                fragment.srcY = 0;
                fragment.srcWidth = 1;
                fragment.srcHeight = 1;
                m_textureFragments.push_back(fragment);
#endif
            }
            return;
        }

        m_textureTileSize = CanvasSurface::g_canvasSurfaceTileSize;
        m_wTextureCount = ceil((float)m_bufferWidth / m_textureTileSize);
        m_hTextureCount = ceil((float)m_bufferHeight / m_textureTileSize);

        if (m_flag & CanvasSurfaceFlag::PreferUnitedTexture) {
            m_wTextureCount = m_hTextureCount = 1;
        }

        size_t coveredRowsCount = 0;
        for (size_t y = 0; y < m_hTextureCount; y++) {
            size_t coveredColsCount = 0;
            for (size_t x = 0; x < m_wTextureCount; x++) {
                size_t texureDataX = coveredColsCount;
                size_t texureDataY = coveredRowsCount;
                size_t texureDataWidth = std::max(
                    (size_t)1, std::min((size_t)m_textureTileSize,
                                        m_bufferWidth - coveredColsCount));
                size_t texureDataHeight = std::max(
                    (size_t)1, std::min((size_t)m_textureTileSize,
                                        m_bufferHeight - coveredRowsCount));

                if (m_flag & CanvasSurfaceFlag::PreferUnitedTexture) {
                    texureDataWidth = m_bufferWidth;
                    texureDataHeight = m_bufferHeight;
                }

                CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment
                    fragment;
                fragment.textureID = 0;
                fragment.textureWidth = texureDataWidth;
                fragment.textureHeight = texureDataHeight;
                fragment.srcX = texureDataX / (float)m_bufferWidth;
                fragment.srcY = texureDataY / (float)m_bufferHeight;
                fragment.srcWidth = texureDataWidth / (float)m_bufferWidth;
                fragment.srcHeight = texureDataHeight / (float)m_bufferHeight;

                m_textureFragments.push_back(fragment);
                coveredColsCount += m_textureTileSize;
            }

            coveredRowsCount += m_textureTileSize;
        }
    }

    virtual MappedNativeBuffer mapBuffer(size_t bufferX, size_t bufferY,
                                         size_t bufferWidth,
                                         size_t bufferHeight) override
    {
        if (m_isEGLImageExternal) {
            if (!m_buffer) {
                waitForLastFrame();
#if defined(STARFISH_TIZEN)
                tbm_surface_info_s surfaceInfo;
                int mapResult;
                {
                    LongTaskFinder t("tbm_surface_map", 1);
                    mapResult = tbm_surface_map(
                        m_tbmSurface, TBM_SURF_OPTION_WRITE, &surfaceInfo);
                }
                // surfaceInfo is left unset on failure; stop rather than
                // draw through it.
                STARFISH_RELEASE_ASSERT(mapResult == TBM_SURFACE_ERROR_NONE);
                STARFISH_RELEASE_ASSERT(surfaceInfo.num_planes == 1);
                STARFISH_RELEASE_ASSERT(surfaceInfo.planes[0].stride ==
                                        m_bufferStride);
                m_buffer = surfaceInfo.planes[0].ptr;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
                AHardwareBuffer_lock(m_aHardwareBuffer,
                                     AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN |
                                         AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN,
                                     1, NULL, (void**)&m_buffer);
#endif
            }
        } else {
            if (!m_buffer) {
                m_buffer =
                    (unsigned char*)calloc(1, m_bufferStride * m_bufferHeight);
                STARFISH_RELEASE_ASSERT(m_buffer);
            }
        }

        CanvasSurface::MappedNativeBuffer b;
        b.m_bufferAddress = m_buffer;
        b.m_mappedBufferX = 0;
        b.m_mappedBufferY = 0;
        b.m_mappedBufferWidth = m_bufferWidth;
        b.m_mappedBufferHeight = m_bufferHeight;
        b.m_mappedBufferStride = m_bufferStride;
        return b;
    }

    virtual size_t width() override
    {
        return m_width;
    }

    virtual size_t height() override
    {
        return m_height;
    }

    virtual size_t bufferWidth() override
    {
        return m_bufferWidth;
    }

    virtual size_t bufferHeight() override
    {
        return m_bufferHeight;
    }

    virtual size_t bufferStride() override
    {
        return m_bufferStride;
    }

    size_t wTextureCount()
    {
        return m_wTextureCount;
    }

    size_t hTextureCount()
    {
        return m_hTextureCount;
    }

    size_t textureTileSize()
    {
        return m_textureTileSize;
    }
    virtual void unmapBufferAndNotifyUpdatedRegion(size_t dirtyX, size_t dirtyY,
                                                   size_t dirtyWidth,
                                                   size_t dirtyHeight) override
    {
        STARFISH_ASSERT(m_wTextureCount != 0);
        STARFISH_ASSERT(m_hTextureCount != 0);
        STARFISH_ASSERT(m_textureTileSize != 0);
        if (m_textureFragments.size() == 0) {
            return;
        }
        m_contentVersion++;

        if (m_isEGLImageExternal) {
#if defined(STARFISH_TIZEN)
            {
                LongTaskFinder t("tbm_surface_unmap", 1);
                tbm_surface_unmap(m_tbmSurface);
            }
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
            int32_t fence = -1;
            AHardwareBuffer_unlock(m_aHardwareBuffer, &fence);
#endif
            m_buffer = nullptr;
            return;
        }

        STARFISH_RELEASE_ASSERT(m_buffer);

        if (dirtyWidth && dirtyHeight) {
            m_renderer->waitForReplayReads();
            m_renderer->makeCurrent();
            if (m_flag & CompactRepeatedRows) {
                // CSS masks repaint the whole surface. Compare all channels
                // because a scrolling mask can also supply background color.
                // Normalized UVs still cover the full box with one clamped row.
                STARFISH_ASSERT(m_textureFragments.size() == 1);
                STARFISH_ASSERT(!dirtyX && !dirtyY &&
                                dirtyWidth == m_bufferWidth &&
                                dirtyHeight == m_bufferHeight);
                auto& fragment = m_textureFragments.front();
                size_t height = memcmp(m_buffer, m_buffer + m_bufferStride,
                                       m_bufferStride * (m_bufferHeight - 1))
                                    ? m_bufferHeight
                                    : 1;
                if (fragment.textureHeight != height) {
                    recycleTexture(fragment,
                                   static_cast<CompositorContextGL*>(
                                       m_renderer->compositorContext()));
                    fragment.textureHeight = height;
                }
            }
            size_t fragmentIndex = 0;

            Unit::Rect dRect(dirtyX, dirtyY, dirtyWidth, dirtyHeight);

            size_t coveredRowsCount = 0;
            for (size_t y = 0; y < m_hTextureCount; y++) {
                size_t coveredColsCount = 0;
                for (size_t x = 0; x < m_wTextureCount; x++) {
                    GLuint textureID;

                    CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment&
                        fragment = m_textureFragments[fragmentIndex];

                    size_t textureDataX = coveredColsCount;
                    size_t textureDataY = coveredRowsCount;
                    size_t textureDataWidth = fragment.textureWidth;
                    size_t textureDataHeight = fragment.textureHeight;

                    Unit::Rect tRect(textureDataX, textureDataY,
                                     textureDataWidth, textureDataHeight);

                    if (tRect.intersects(dRect)) {
                        auto left = std::max(tRect.x(), dRect.x());
                        auto right = std::min(tRect.maxX(), dRect.maxX());
                        auto bottom = std::min(tRect.maxY(), dRect.maxY());
                        auto top = std::max(tRect.y(), dRect.y());

                        left -= textureDataX;
                        right -= textureDataX;
                        bottom -= textureDataY;
                        top -= textureDataY;

                        size_t xx = left;
                        size_t xxEnd = right;
                        size_t yy = top;
                        size_t yyEnd = bottom;

                        if (((xxEnd - xx) > 0) && ((yyEnd - yy) > 0)) {
                            LongTaskFinder t("update texture tile..", 1);

                            if (fragment.textureID == 0) {
                                CompositorContextGL* ctx =
                                    (CompositorContextGL*)
                                        m_renderer->compositorContext();
                                if (ctx) {
                                    fragment.textureID =
                                        ctx->takeGenericTextureFromCache(
                                            fragment.textureWidth,
                                            fragment.textureHeight);
                                }
                            }

                            gl()->pixelStorei(GL_UNPACK_ALIGNMENT, 1);

                            bool useImmutableTex = immutableTextureUpload();

                            bool textureJustCreated = false;
                            if (fragment.textureID == 0) {
                                textureJustCreated = true;
                                gl()->genTextures(1,
                                                  (GLuint*)&fragment.textureID);
                                gl()->bindTexture(GL_TEXTURE_2D,
                                                  fragment.textureID);
                                checkError(gl());

                                gl()->texParameteri(GL_TEXTURE_2D,
                                                    GL_TEXTURE_MIN_FILTER,
                                                    GL_LINEAR);
                                gl()->texParameteri(GL_TEXTURE_2D,
                                                    GL_TEXTURE_MAG_FILTER,
                                                    GL_LINEAR);

                                gl()->texParameteri(GL_TEXTURE_2D,
                                                    GL_TEXTURE_WRAP_S,
                                                    GL_CLAMP_TO_EDGE);
                                gl()->texParameteri(GL_TEXTURE_2D,
                                                    GL_TEXTURE_WRAP_T,
                                                    GL_CLAMP_TO_EDGE);

                                if (useImmutableTex) {
                                    // Always plain GL_RGBA8 (core, no BGRA
                                    // sized-format guessing); correct channel
                                    // order at sample time via the swizzle
                                    // below instead of relying on native BGRA
                                    // storage.
                                    gl()->texStorage2D(GL_TEXTURE_2D, 1,
                                                       GL_RGBA8,
                                                       fragment.textureWidth,
                                                       fragment.textureHeight);
                                }

#if defined(PORT_PIXEL_ORDER_BGRA)
                                // g_needsRGBShuffle means the fragment shader
                                // itself already swaps R/B when sampling
                                // (picked independently of texture storage
                                // type - see g_needsRGBShuffle's shader
                                // variants). Swizzling the texture on top of
                                // that would swap R/B twice, cancelling out
                                // back to the wrong (unfixed) order.
                                if (!g_needsRGBShuffle &&
                                    (useImmutableTex ||
                                     g_isSupportTextureSwizzle)) {
                                    // GL_TEXTURE_SWIZZLE_RGBA (the combined
                                    // 4-at-once pname) is desktop-GL only
                                    // (GL_ARB_texture_swizzle); it isn't valid
                                    // on GLES3 core, which only has the
                                    // per-channel R/G/B/A pnames (as used
                                    // elsewhere in this file, e.g. the mask
                                    // texture's alpha-from-red swizzle) - set
                                    // each individually instead.
                                    gl()->texParameteri(GL_TEXTURE_2D,
                                                        GL_TEXTURE_SWIZZLE_R,
                                                        GL_BLUE);
                                    gl()->texParameteri(GL_TEXTURE_2D,
                                                        GL_TEXTURE_SWIZZLE_G,
                                                        GL_GREEN);
                                    gl()->texParameteri(GL_TEXTURE_2D,
                                                        GL_TEXTURE_SWIZZLE_B,
                                                        GL_RED);
                                    gl()->texParameteri(GL_TEXTURE_2D,
                                                        GL_TEXTURE_SWIZZLE_A,
                                                        GL_ALPHA);
                                }
#endif
                            }

                            auto bData = m_buffer;
                            auto bStride = bufferStride();
                            // With immutable storage the texture is always
                            // plain RGBA8 (see above); the true BGRA channel
                            // order (if any) is corrected by the swizzle
                            // state, not by the upload's declared format.
                            auto kind =
                                useImmutableTex ? GL_RGBA : textureFormat();

                            // Fix (unconditional, not part of any
                            // experiment): only (re)allocate storage
                            // (texImage2D) at true first creation. A REUSED
                            // texture whose whole tile happens to be dirty
                            // must still go through texSubImage2D -- calling
                            // texImage2D again here needlessly reallocates
                            // storage every time the tile is fully repainted
                            // (e.g. every frame on a full-viewport repaint),
                            // not just once. With immutable storage
                            // (texStorage2D, already allocated above) it must
                            // NEVER be called again at all.
                            bool needsTexImageAlloc =
                                textureJustCreated && !useImmutableTex;

                            gl()->bindTexture(GL_TEXTURE_2D,
                                              fragment.textureID);
                            checkError(gl());

                            if (g_isOpenGLES3) {
                                gl()->pixelStorei(GL_UNPACK_ROW_LENGTH,
                                                  bufferWidth());
                                gl()->pixelStorei(GL_UNPACK_SKIP_PIXELS, xx);
                                gl()->pixelStorei(GL_UNPACK_SKIP_ROWS, yy);

                                auto data = bData;
                                data += textureDataY * bStride;
                                data += textureDataX * 4;
                                if (needsTexImageAlloc) {
                                    gl()->texImage2D(GL_TEXTURE_2D, 0, kind,
                                                     fragment.textureWidth,
                                                     fragment.textureHeight, 0,
                                                     kind, GL_UNSIGNED_BYTE,
                                                     data);
                                } else {
                                    gl()->texSubImage2D(GL_TEXTURE_2D, 0, xx,
                                                        yy, xxEnd - xx,
                                                        yyEnd - yy, kind,
                                                        GL_UNSIGNED_BYTE, data);
                                }

                                gl()->pixelStorei(GL_UNPACK_ROW_LENGTH, 0);
                                gl()->pixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
                                gl()->pixelStorei(GL_UNPACK_SKIP_ROWS, 0);
                            } else {
                                if (needsTexImageAlloc) {
                                    gl()->texImage2D(GL_TEXTURE_2D, 0, kind,
                                                     fragment.textureWidth,
                                                     fragment.textureHeight, 0,
                                                     kind, GL_UNSIGNED_BYTE,
                                                     nullptr);
                                }
                                for (; yy < yyEnd; yy++) {
                                    auto data = bData;
                                    data += ((yy + textureDataY) * bStride);
                                    data += ((textureDataX + xx) * 4);
                                    gl()->texSubImage2D(GL_TEXTURE_2D, 0, xx,
                                                        yy, xxEnd - xx, 1, kind,
                                                        GL_UNSIGNED_BYTE, data);
                                    checkError(gl());
                                }
                            }

                            gl()->pixelStorei(GL_UNPACK_ALIGNMENT, 4);
                            checkError(gl());
                        }
                    }

                    fragmentIndex++;
                    coveredColsCount += m_textureTileSize;
                }

                coveredRowsCount += m_textureTileSize;
            }
        }

        if (!(m_flag & (CanvasSurface::PreferEGLImage |
                        CanvasSurface::PreferRetainCPUBufferWhenUnmap))) {
            free(m_buffer);
            m_buffer = nullptr;
        }
    }

#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
    // The decoder hands over a new frame of the same geometry on every
    // composite. Dropping the texture into the texture cache and allocating a
    // fresh one per frame would keep a playback-long trail of same-sized
    // textures alive, so upload into the storage that already holds the
    // previous frame instead. Returns false when there is no such storage yet
    // or the frame geometry changed, leaving the caller on the full path.
    bool uploadVideoFrameToAttachedTexture(FFmpegMediaPacket* packet)
    {
        if (!m_isEGLImageExternal || m_isEGLBufferOwner ||
            m_textureFragments.size() != 1 ||
            m_textureFragments[0].sharedTexture) {
            return false;
        }

        size_t w = packet->width();
        size_t h = packet->height();
        if (w != m_bufferWidth || h != m_bufferHeight) {
            return false;
        }

        if (!m_renderer->makeCurrent()) {
            return false;
        }

        m_width = w;
        m_height = h;
        m_bufferStride = packet->stride();
        m_buffer = reinterpret_cast<unsigned char*>(packet->buffer());

        gl()->bindTexture(GL_TEXTURE_2D,
                          static_cast<GLuint>(m_textureFragments[0].textureID));
        checkError(gl());
        gl()->texSubImage2D(GL_TEXTURE_2D, 0, 0, 0, m_bufferWidth,
                            m_bufferHeight, GL_RGBA, GL_UNSIGNED_BYTE,
                            m_buffer);
        checkError(gl());
        gl()->bindTexture(GL_TEXTURE_2D, 0);
        checkError(gl());
#if defined(STARFISH_MEDIA_PLAYBACK_TEST)
        traceFFmpegVideoFrame(packet);
#endif
        return true;
    }
#endif

    virtual void attachPlatformExternalBuffer(void* buffer) override
    {
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
        if (uploadVideoFrameToAttachedTexture(
                static_cast<FFmpegMediaPacket*>(buffer))) {
            return;
        }
#endif
        detachNativeBuffer();

        m_isEGLBufferOwner = false;
        m_isEGLImageExternal = true;

        size_t w = 0, h = 0;
#if defined(STARFISH_TIZEN)
        m_tbmSurface = (tbm_surface_h)buffer;
        m_buffer = nullptr;
        tbm_surface_info_s surfaceInfo;
        tbm_surface_get_info(m_tbmSurface, &surfaceInfo);
        w = surfaceInfo.width;
        h = surfaceInfo.height;
        m_bufferStride = surfaceInfo.planes[0].stride;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
        m_aHardwareBuffer = (AHardwareBuffer*)buffer;
        AHardwareBuffer_Desc outDesc;
        AHardwareBuffer_describe(m_aHardwareBuffer, &outDesc);
        m_bufferStride = outDesc.stride * 4;
        w = outDesc.width;
        h = outDesc.height;
        m_buffer = nullptr;
#elif defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
        FFmpegMediaPacket* packet = static_cast<FFmpegMediaPacket*>(buffer);
        uint8_t* pixelData = packet->buffer();
        w = packet->width();
        h = packet->height();
        m_bufferStride = packet->stride();
        m_buffer = reinterpret_cast<unsigned char*>(pixelData);
#endif

        m_width = w;
        m_height = h;

        float devicePixelRatio =
            m_renderer->webView()->screenInfo().devicePixelRatio;

#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
        // Decoder storage is already measured in pixels. Scaling its upload
        // dimensions by the display DPI reads beyond the supplied RGBA frame.
        m_bufferWidth = w;
        m_bufferHeight = h;
#else
        m_bufferWidth = std::max((size_t)1, (size_t)(w * devicePixelRatio));
        m_bufferHeight = std::max((size_t)1, (size_t)(h * devicePixelRatio));
#endif

        ensureGenerateTexture();
    }

protected:
    friend class CompositorImplGL;
    friend class RecordedGLFrame;
    CompositeLayerGL& layer()
    {
        flipY = isFlipYNeeded();
#if defined(STARFISH_TIZEN) || \
    (defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID))
        nativeImage = reinterpret_cast<uintptr_t>(m_eglImage);
#endif
        return *this;
    }
    Optional<Renderer*> m_renderer;
    CanvasSurfaceGLListEntry* m_surfaceEntry;
    unsigned char* m_buffer;
    size_t m_width;
    size_t m_height;
    size_t m_bufferStride;
    float m_lastDevicePixelRatio;
    bool m_isFrameBuffer{ false };
#if defined(STARFISH_TIZEN) && defined(STARFISH_SHELL_EFL) && \
    defined(STARFISH_GLIB_CAIRO_GL)
    tbm_surface_h m_tbmSurface;
    void* m_eglImage;
#elif defined(STARFISH_TIZEN)
    tbm_surface_h m_tbmSurface;
    EGLImageKHR m_eglImage;
#elif defined(STARFISH_ANDROID) && defined(USE_EGLIMAGE_EXT_ANDROID)
    AHardwareBuffer* m_aHardwareBuffer;
    EGLImageKHR m_eglImage;

#endif
};

static void canvasSurfaceGLClear(void* obj, void* cd)
{
    CanvasSurfaceGL* self = reinterpret_cast<CanvasSurfaceGL*>(obj);
    self->clearNativeResources();
}

void* CanvasSurfaceGL::operator new(size_t size)
{
    constexpr static GC_finalizer_closure data = { canvasSurfaceGLClear,
                                                   nullptr };
    return GC_finalized_malloc(size, &data);
}

void CanvasSurfaceGL::clearNativeResources()
{
    // Renderer teardown already detached this surface and removed its entry.
    if (!m_renderer) {
        return;
    }
    detachNativeBuffer();
    m_renderer.reset();
    g_canvasSurfaces->erase(m_surfaceEntry->position);
    m_surfaceEntry = nullptr;
    if (g_canvasSurfaces->empty()) {
        delete g_canvasSurfaces;
        g_canvasSurfaces = nullptr;
    }
}

void CanvasSurfaceGL::detachSurfacesForRenderer(Renderer* renderer,
                                                bool idleOnly)
{
    if (!g_canvasSurfaces) {
        return;
    }
    // Detach runs on the render thread and is also used under the GC allocator
    // lock, so it cannot allocate GC objects that would reclaim another entry.
    for (auto it = g_canvasSurfaces->begin();
         g_canvasSurfaces && it != g_canvasSurfaces->end();) {
        auto* surface = (it++)->surface;
        if (surface->m_renderer.value() != renderer) {
            continue;
        }
        if (!idleOnly) {
            surface->clearNativeResources();
        } else if (surface->m_flag & ReleaseNativeBufferOnIdle) {
            surface->detachNativeBuffer();
        }
    }
}

CanvasSurface* CanvasSurfaceFactory::createGL(
    Renderer* renderer, size_t w, size_t h, float additionalPixelRatio,
    CanvasSurface::CanvasSurfaceFlag flag)
{
    return new CanvasSurfaceGL(renderer, w, h, additionalPixelRatio, flag);
}

void CanvasSurfaceFactory::detachGLSurfaces(Renderer* renderer)
{
    CanvasSurfaceGL::detachSurfacesForRenderer(renderer);
}

void CanvasSurfaceFactory::releaseIdleGLBuffers(Renderer* renderer)
{
    CanvasSurfaceGL::detachSurfacesForRenderer(renderer, true);
}

struct GLPass {
    GL* api;
    size_t width;
    size_t height;
    float pixelRatio;
    float scale;
    TransformationMatrix matrix;
    Optional<GLRenderTarget> target;
};

struct LayerMask {
    CompositeLayerGL* surface;
    SkMatrix drawToMask;
    float width, height;
};

enum class GLOperation { Clear, Rect, Hole, Surface };

// Retain the producer surfaces through the pass. Only visible descriptors
// and imported texture names cross into a consumer context.
class RecordedGLFrame : public gc {
public:
    RecordedGLFrame(const GLPass& pass, const CompositorContextGL& context)
        : m_pass(pass)
    {
        m_draws.reserve(context.m_previousDrawCount);
        m_sources.reserve(context.m_previousSourceCount);
    }

    void rememberSizes(CompositorContextGL& context) const
    {
        context.m_previousDrawCount = m_draws.size();
        context.m_previousSourceCount = m_sources.size();
    }

    void record(GLOperation op, const Unit::Rect& rect,
                const CompositorImplGLState& state, Unit::Color color = {})
    {
        m_draws.push_back({ op, rect, color, state, {}, {}, false });
    }

    void recordSurface(const Unit::Rect& rect,
                       const CompositorImplGLState& state,
                       CompositeLayerGL& layer, const LayerMask* masks,
                       size_t count)
    {
        record(GLOperation::Surface, rect, state);
        auto& draw = m_draws.back();
        draw.layer = retain(layer);
        for (size_t i = 0; i < count; ++i) {
            draw.masks.push_back({ retain(*masks[i].surface),
                                   masks[i].drawToMask, masks[i].width,
                                   masks[i].height });
        }
    }

    void play(CompositorContextGL& context,
              std::vector<Compositor::FilterOperation>&& filters);

    void setCapturePixels(std::vector<uint8_t>* pixels)
    {
        m_capturePixels = pixels;
    }

    void cullCoveredDraws()
    {
        if (m_pass.target && m_pass.target.value().opacity != 1) {
            return;
        }
        SkRect cover = SkRect::MakeEmpty();
        for (auto it = m_draws.rbegin(); it != m_draws.rend(); ++it) {
            auto& draw = *it;
            const auto& state = draw.state;
            if ((draw.operation != GLOperation::Rect &&
                 draw.operation != GLOperation::Surface) ||
                !state.matrixStaysInRect || !state.matrix.rectStaysRect() ||
                state.filterCount || state.blendMode != BlendMode::Normal ||
                !state.clip().abbreviatedClipPaths.empty() ||
                !draw.masks.empty()) {
                cover.setEmpty();
                continue;
            }
            const bool opaque = draw.operation == GLOperation::Rect &&
                                state.color.a() == 255 && state.opacity == 1;
            if (!opaque && cover.isEmpty()) {
                continue;
            }
            SkRect bounds =
                SkRect::MakeXYWH(draw.rect.x(), draw.rect.y(),
                                 draw.rect.width(), draw.rect.height());
            state.matrix.mapRect(&bounds);
            // A surface scissor can round outwards. Use its entire unclipped
            // destination as the bound, and the clipped fill as the occluder.
            if (cover.contains(bounds)) {
                draw.covered = true;
            } else if (opaque &&
                       bounds.intersect(SkRect::MakeXYWH(
                           state.clipRect.x(), state.clipRect.y(),
                           state.clipRect.width(), state.clipRect.height()))) {
                cover = bounds;
            }
        }
    }

    void submit(Renderer& renderer,
                std::vector<Compositor::FilterOperation> filters)
    {
        renderer.waitForReplayReads();
        auto* cached = renderer.replayState();
        const bool shared = cached && m_pass.target &&
                            m_pass.target.value().sharedLayerTextures;
        const auto& prepareTexture =
            cached ? cached->callbacks.prepareTexture
                   : renderer.compositorCommandCallbacks().prepareTexture;
        for (auto& draw : m_draws) {
            if (draw.covered || draw.operation != GLOperation::Surface) {
                continue;
            }
            prepareLayer(draw.layer, prepareTexture, shared);
            for (auto& mask : draw.masks) {
                prepareLayer(mask.layer, prepareTexture, shared);
            }
        }
        if (m_draws.empty()) {
            return;
        }
        auto replayPass = [&](GLReplayStorage* resources) {
            if (!m_draws.empty()) {
                replay(std::move(filters), renderer, resources);
                m_draws.clear();
            }
        };
        if (cached) {
            const bool finalOutput = renderer.isFinalRecordedOutput();
            cached->wait = cached->callbacks.submit(
                [&](GLReplayStorage& resources) { replayPass(&resources); },
                finalOutput);
            // Borrowed buffers can be modified outside CanvasSurfaceGL.
            if (!finalOutput || !m_ownsTextures) {
                renderer.waitForReplayReads();
            }
        } else {
            renderer.compositorCommandCallbacks().submit(
                [&] { replayPass(nullptr); });
        }
    }

private:
    struct RecordedMask {
        size_t layer;
        SkMatrix matrix;
        float width, height;
    };
    struct Draw {
        GLOperation operation;
        Unit::Rect rect;
        Unit::Color color;
        GLDrawState state;
        size_t layer;
        std::vector<RecordedMask> masks;
        bool covered;
    };

    size_t retain(CompositeLayerGL& layer)
    {
        m_sources.push_back(static_cast<CanvasSurfaceGL*>(&layer));
        return m_sources.size() - 1;
    }

    CompositeLayerGL& layerAt(size_t index)
    {
        return m_layers.empty() ? m_sources[index]->layer() : m_layers[index];
    }

    void prepareLayer(size_t& index,
                      const LWE::WebContainer::PrepareGLTexture& prepareTexture,
                      bool shared)
    {
        m_layers.push_back(m_sources[index]->layer());
        index = m_layers.size() - 1;
        const auto& source = m_layers.back();
        for (const auto& fragment : source.m_textureFragments) {
            if (source.m_isEGLImageExternal || fragment.sharedTexture) {
                m_ownsTextures = false;
            }
            // Retain the ownership check above even when no import is needed.
            if (shared) {
                continue;
            }
            unsigned id = fragment.textureID;
            if (id && !m_textures.count(id)) {
                uintptr_t image =
                    source.m_isEGLImageExternal ? source.nativeImage : 0;
                Texture texture{ prepareTexture(id, image),
                                 0,
                                 { GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA } };
                if (!image && currentGLMajorVersion(m_pass.api) >= 3) {
                    GLint previous = 0;
                    m_pass.api->getIntegerv(GL_TEXTURE_BINDING_2D, &previous);
                    m_pass.api->bindTexture(GL_TEXTURE_2D, id);
                    const GLenum channels[] = { GL_TEXTURE_SWIZZLE_R,
                                                GL_TEXTURE_SWIZZLE_G,
                                                GL_TEXTURE_SWIZZLE_B,
                                                GL_TEXTURE_SWIZZLE_A };
                    for (size_t i = 0; i < texture.swizzle.size(); ++i) {
                        m_pass.api->getTexParameteriv(
                            GL_TEXTURE_2D, channels[i], &texture.swizzle[i]);
                    }
                    m_pass.api->bindTexture(GL_TEXTURE_2D, previous);
                }
                m_textures.emplace(id, std::move(texture));
            }
        }
    }

    void replay(std::vector<Compositor::FilterOperation>&& filters,
                Renderer& renderer, GLReplayStorage* resources);

    void drawPass(const GLPass& pass, CompositorContextGL& context,
                  std::vector<Compositor::FilterOperation>& filters);
    void capturePage(CompositorContextGL& context,
                     std::vector<Compositor::FilterOperation>& filters);
    void readPixels();

    GLPass m_pass;
    std::vector<uint8_t>* m_capturePixels = nullptr;
    std::vector<Draw> m_draws;
    bool m_ownsTextures = true;
    GCVector<CanvasSurfaceGL*> m_sources;
    std::vector<CompositeLayerGL> m_layers;
    struct Texture {
        std::function<unsigned()> import;
        unsigned name;
        std::array<GLint, 4> swizzle;
    };
    std::map<unsigned, Texture> m_textures;
};

class CompositorImplGL : public Compositor {
public:
    GL* gl()
    {
        return m_pass.api;
    }

    void applyDevicePixelRatio()
    {
        m_state.back().matrix.preScale(m_pass.pixelRatio * m_globalScale,
                                       m_pass.pixelRatio * m_globalScale);
    }

    void setViewport()
    {
        gl()->viewport(0, 0, screenWidth(), screenHeight());
        m_compositorContext->updateHostColor();
    }

    void setTargetScissor()
    {
        const auto& target = m_pass.target.value();
        gl()->enable(GL_SCISSOR_TEST);
        gl()->scissor(target.clipX, target.clipY, target.clipWidth,
                      target.clipHeight);
    }

    size_t screenWidth()
    {
        return m_screenWidth * m_globalScale;
    }

    size_t screenHeight()
    {
        return m_screenHeight * m_globalScale;
    }

    void scissor(float x, float y, float width, float height)
    {
        const auto& externalTarget = m_pass.target;
        if (externalTarget && m_fboState.empty()) {
            const auto& target = externalTarget.value();
            SkPoint corners[4] = { { x, y },
                                   { x + width, y },
                                   { x, y + height },
                                   { x + width, y + height } };
            m_screenMatrix.mapPoints(corners, 4);
            float minX = corners[0].x(), maxX = minX;
            float minY = corners[0].y(), maxY = minY;
            for (size_t i = 1; i < 4; ++i) {
                minX = std::min(minX, corners[i].x());
                maxX = std::max(maxX, corners[i].x());
                minY = std::min(minY, corners[i].y());
                maxY = std::max(maxY, corners[i].y());
            }
            int left = std::max(static_cast<int>(floor(minX)), target.clipX);
            int bottom = std::max(static_cast<int>(screenHeight() - ceil(maxY)),
                                  target.clipY);
            int right =
                std::min(static_cast<int>(ceil(maxX)),
                         target.clipX + static_cast<int>(target.clipWidth));
            int top =
                std::min(static_cast<int>(screenHeight() - floor(minY)),
                         target.clipY + static_cast<int>(target.clipHeight));
            gl()->scissor(left, bottom, std::max(right - left, 0),
                          std::max(top - bottom, 0));
            return;
        }
        float maxX = x + width;
        float maxY = y + height;

        x = floor(x);
        y = floor(y);
        maxX = ceil(maxX);
        maxY = ceil(maxY);

        if (m_screenMatrix.isIdentity()) {
            gl()->scissor(x, (float)screenHeight() - maxY, maxX - x, maxY - y);
            return;
        }
        // TODO implement cases when m_screenMatrix is not 9, 90, 180, 270
        // degree rotate transform

        if (gl()->isGeneric()) {
            mapPointsByMatrix(x, y, m_screenMatrix);
            mapPointsByMatrix(maxX, maxY, m_screenMatrix);
        }

        float newX = std::min(x, maxX);
        float newWidth = std::abs(x - maxX);
        float newY = std::min(y, maxY);
        float newHeight = std::abs(y - maxY);

        gl()->scissor(newX, (float)screenHeight() - (newY + newHeight),
                      newWidth, newHeight);
    }

    void mapPointsByMatrix(float& x, float& y, const SkMatrix& m)
    {
        SkPoint pt;
        pt = SkPoint::Make(x, y);
        m.mapPoints(&pt, 1);
        x = pt.x();
        y = pt.y();
    }

    void mapPointsToScreen(float& x, float& y)
    {
        auto& lastState = m_state.back();
        mapPointsByMatrix(x, y, lastState.matrix);
        mapPointsByMatrix(x, y, m_screenMatrix);
    }

    void mapPointsToLogicalScreen(float& x, float& y)
    {
        auto& lastState = m_state.back();
        mapPointsByMatrix(x, y, lastState.matrix);
    }

    void mapLogicalScreenPointsToScreen(float& x, float& y)
    {
        auto& lastState = m_state.back();
        mapPointsByMatrix(x, y, m_screenMatrix);
    }

    CompositorImplGL(const GLPass& pass, CompositorContextGL* context,
                     Optional<Renderer*> recordingRenderer = nullptr)
        : m_pass(pass)
        , m_recording(recordingRenderer ? new(NoGC)
                                              RecordedGLFrame(pass, *context)
                                        : nullptr)
        , m_recordingRenderer(recordingRenderer)
    {
        m_seenFBOUsage = false;
        m_gotBaseFBORBOId = false;
        m_pendingClear = false;
        m_baseFBOId = 0;
        m_baseRBOId = 0;
        m_maskCount = 0;
        m_globalScale = m_pass.scale;
        m_screenWidth = m_pass.width;
        m_screenHeight = m_pass.height;
        const auto& externalTarget = m_pass.target;
        if (externalTarget) {
            m_screenWidth = externalTarget.value().width;
            m_screenHeight = externalTarget.value().height;
        }
        m_compositorContext = context;
        if (!m_recording) {
            context->m_screenPixels = pass.width * pass.height;
            context->m_target = pass.target;
            context->m_frame++;
        }
        TransformationMatrix m = m_pass.matrix;
        m_screenMatrix.setAll(m.scaleX, m.skewX, m.translateX, m.skewY,
                              m.scaleY, m.translateY, m.perspectiveX,
                              m.perspectiveY, m.perspectiveScale);
        if (externalTarget) {
            const auto& target = externalTarget.value();
            m_screenMatrix.setAll(
                target.matrix[0], target.matrix[1], target.matrix[2],
                target.matrix[3], target.matrix[4], target.matrix[5],
                target.matrix[6], target.matrix[7], target.matrix[8]);
        }
        if (!m_recording) {
            setViewport();
            if (externalTarget) {
                setTargetScissor();
            }
            gl()->disable(GL_CULL_FACE);
            gl()->disable(GL_DEPTH_TEST);
        }

        if (m_recording) {
            m_state.reserve(8);
        }
        m_state.push_back(CompositorImplGLState());
        auto& lastState = m_state.back();
        lastState.matrixStaysInRect = true;
        lastState.matrix = SkMatrix::I();
        lastState.opacity = 1;
        lastState.blendMode = BlendMode::Normal;
        lastState.clipRect = Unit::Rect(0, 0, m_pass.width, m_pass.height);

        applyDevicePixelRatio();
    }

    ~CompositorImplGL()
    {
        if (m_recording) {
            m_recording->rememberSizes(*m_compositorContext);
            m_recording->setCapturePixels(
                m_recordingRenderer->outputCapturePixels());
            m_recording->cullCoveredDraws();
            if (!m_pass.target ||
                !m_recordingRenderer->recordsCompositorCommands()) {
                if (m_pass.target) {
                    gl()->bindFramebuffer(GL_FRAMEBUFFER,
                                          m_pass.target.value().framebuffer);
                }
                m_recording->play(*m_compositorContext,
                                  std::move(m_filterOperations));
                return;
            }
            m_recording->submit(*m_recordingRenderer.value(),
                                std::move(m_filterOperations));
            // A same-thread submission may have made the consumer current.
            // Resume on the producer before its frame fence or any WebGL work.
            m_recordingRenderer->makeCurrent();
            return;
        }
        // Commit any clear that was deferred and never overwritten (e.g. a
        // blank frame), so the screen is still cleared at pass end.
        flushPendingClear();

        restore();
        STARFISH_ASSERT(m_state.size() == 0);
        STARFISH_ASSERT(m_fboState.size() == 0);

        setViewport();

        gl()->bindTexture(GL_TEXTURE_2D, 0);
        if (g_isSupportExtensionEGLImageExternal) {
            gl()->bindTexture(GL_TEXTURE_EXTERNAL_OES, 0);
        }

        gl()->useProgram(0);
        m_compositorContext->m_lastProgram = 0;
        if (m_pass.target) {
            gl()->disable(GL_SCISSOR_TEST);
            m_compositorContext->m_target.reset();
        }
    }

    virtual void clearColor(const Unit::Color& clr) override
    {
        if (m_recording) {
            m_recording->record(GLOperation::Clear, {}, m_state.back(), clr);
            return;
        }
        const auto& externalTarget = m_pass.target;
        if (externalTarget && m_fboState.empty()) {
            if (!externalTarget.value().preserveContents) {
                gl()->clearColor(0, 0, 0, 0);
                gl()->clear(GL_COLOR_BUFFER_BIT);
            }
            // The background covers the physical view, including when the
            // document has scrolled. Apply its host transform and modulation.
            save();
            m_state.back().matrix = SkMatrix::I();
            m_state.back().matrixStaysInRect = true;
            m_state.back().color = clr;
            drawRect(Unit::Rect(0, 0, m_pass.width, m_pass.height));
            restore();
            return;
        }
        // A clear targeting a bound FBO must happen now (deferral only applies
        // to the default framebuffer).
        if (m_fboState.size() != 0) {
            gl()->clearColor(clr.R(), clr.G(), clr.B(), clr.A());
            gl()->clear(GL_COLOR_BUFFER_BIT);
            return;
        }
        // Defer the clear. A later clearColor supersedes a pending one, and a
        // following full-screen Normal(SrcOver) drawRect folds into it (its
        // result is a constant color) instead of being drawn (a leading clear
        // before a full cover is not free, and skipping it has no load-op
        // penalty).
        m_pendingClear = true;
        m_pendingClearColor = clr;
    }

    void emitPendingClear()
    {
        gl()->clearColor(m_pendingClearColor.R(), m_pendingClearColor.G(),
                         m_pendingClearColor.B(), m_pendingClearColor.A());
        gl()->clear(GL_COLOR_BUFFER_BIT);
        m_pendingClear = false;
    }

    // Commit a pending clear before an op that does not provably overwrite it.
    // Only acts on the default framebuffer (m_pendingClear is screen-only); a
    // pending clear is left untouched while an FBO is bound and committed by
    // the next screen op.
    void flushPendingClear()
    {
        if (m_pendingClear && m_fboState.size() == 0) {
            emitPendingClear();
        }
    }

    // state
    virtual void save() override
    {
        m_state.push_back(m_state.back());
    }

    // pop state stack and restore state
    virtual void restore() override
    {
        BlendMode previousBlendMode = m_state.back().blendMode;
        m_state.pop_back();
        if (!m_state.empty() && previousBlendMode != m_state.back().blendMode) {
            updateBlendMode();
        }
    }

    // Lazily toggles GL_BLEND, skipping the call when already in the
    // requested state. Used to disable blending for fully opaque fills, which
    // lets the GPU skip the destination read/blend in the ROP stage - a win on
    // fill-rate bound low-end ARM GPUs.
    void setBlendEnabled(bool enabled)
    {
        if (m_compositorContext->m_blendEnabled == enabled) {
            return;
        }
        m_compositorContext->m_blendEnabled = enabled;
        if (enabled) {
            gl()->enable(GL_BLEND);
        } else {
            gl()->disable(GL_BLEND);
        }
    }

    // A fill is safe to draw with blending disabled only when its effective
    // alpha is exactly 1.0 and it uses the default SrcOver blend mode. Under
    // premultiplied SrcOver (src + dst*(1-srcAlpha)), srcAlpha == 1 makes the
    // dst term vanish, so the result is identical to blending turned off.
    bool isOpaqueFill(const Unit::Color& color, float opacity)
    {
        return m_state.back().blendMode == BlendMode::Normal &&
               opacity >= 1.0f && color.a() == 255;
    }

    // Fills blend as premultiplied SrcOver, but Unit::Color holds straight
    // alpha, so the color channels must be scaled by alpha before upload.
    void uploadFillColor(GLint uniform, const Unit::Color& color, float opacity)
    {
        float a = opacity * color.A();
        gl()->uniform4f(uniform, a * color.R(), a * color.G(), a * color.B(),
                        a);
    }

    void updateBlendMode()
    {
        if (m_recording) {
            return;
        }
        BlendMode blendMode = m_state.back().blendMode;

        GLenum srcFactor = GL_ONE, dstFactor = GL_ONE_MINUS_SRC_ALPHA;
        GLenum equation = GL_FUNC_ADD;
        bool sourceOverAlpha = false;

        switch (blendMode) {
        case BlendMode::Normal:
            break;
        case BlendMode::Multiply:
            // Cs * Cb + Cb * (1 - As) on premultiplied colors: source-over
            // with the multiply blend (Compositing and Blending), exact on an
            // opaque backdrop. A transparent source leaves the backdrop.
            srcFactor = GL_DST_COLOR;
            dstFactor = GL_ONE_MINUS_SRC_ALPHA;
            equation = GL_FUNC_ADD;
            sourceOverAlpha = true;
            break;
        case BlendMode::Darken:
            srcFactor = GL_ONE;
            dstFactor = GL_ONE;
            equation = GL_MIN;
            break;
        case BlendMode::Lighten:
            srcFactor = GL_ONE;
            dstFactor = GL_ONE;
            equation = GL_MAX;
            break;
        case BlendMode::Difference:
            // Fixed-function GL cannot express abs(backdrop - source). This
            // matches difference at channel extrema and, unlike subtraction,
            // keeps a fully transparent masked source from changing the
            // backdrop. Other channel values need backdrop sampling.
            srcFactor = GL_ONE_MINUS_DST_COLOR;
            dstFactor = GL_ONE_MINUS_SRC_COLOR;
            sourceOverAlpha = true;
            break;
        case BlendMode::Screen:
            // Cs + Cb * (1 - Cs) on premultiplied colors; the alpha channel
            // reduces to source-over since 1 - Cs is 1 - As there.
            srcFactor = GL_ONE;
            dstFactor = GL_ONE_MINUS_SRC_COLOR;
            equation = GL_FUNC_ADD;
            break;
        case BlendMode::Overlay:
            // Needs the backdrop color; rect fills take drawRectOverlay.
            break;
        case BlendMode::ColorDodge:
        case BlendMode::ColorBurn:
        case BlendMode::HardLight:
        case BlendMode::SoftLight:
        case BlendMode::Exclusion:
        case BlendMode::Hue:
        case BlendMode::Color:
        case BlendMode::Luminosity:
        default:
            STARFISH_UNSUPPORTED("Unsupported BlendMode %d", (int)blendMode);
        }

        if (sourceOverAlpha) {
            // The color factors would not composite alpha: As + Ab * (1 - As).
            gl()->blendFuncSeparate(srcFactor, dstFactor, GL_ONE,
                                    GL_ONE_MINUS_SRC_ALPHA);
        } else {
            gl()->blendFunc(srcFactor, dstFactor);
        }
        gl()->blendEquation(equation);
    }

    virtual void setBlendMode(BlendMode blendMode) override
    {
        m_state.back().blendMode = blendMode;
        updateBlendMode();
    }

    // transformations (default transform is the identity matrix)
    virtual void scale(double x, double y) override
    {
        m_state.back().matrix.preScale(x, y);
    }

    virtual void rotate(double angle) override
    {
        m_state.back().matrix.preRotate(angle);

        if (!m_state.back().matrix.rectStaysRect()) {
            m_state.back().matrixStaysInRect = false;
        }
    }

    virtual void translate(double x, double y) override
    {
        m_state.back().matrix.preTranslate(x, y);
    }

    virtual void translate(LayoutUnit x, LayoutUnit y) override
    {
        m_state.back().matrix.preTranslate((double)x, (double)y);
    }

    virtual void beginOpacityLayer(float c, const Unit::Rect& rt) override
    {
        save();
        clip(rt);
        m_state.back().opacity *= c;
    }

    virtual void endOpacityLayer() override
    {
        restore();
    }

    virtual void clip(const Unit::Rect& rt) override
    {
        auto& lastState = m_state.back();
        // fast path
        if (lastState.matrixStaysInRect) {
            float dest[4][2];
            dest[0][0] = rt.x();
            dest[0][1] = rt.y();
            mapPointsToLogicalScreen(dest[0][0], dest[0][1]);

            dest[1][0] = rt.x();
            dest[1][1] = rt.maxY();
            mapPointsToLogicalScreen(dest[1][0], dest[1][1]);

            dest[2][0] = rt.maxX();
            dest[2][1] = rt.y();
            mapPointsToLogicalScreen(dest[2][0], dest[2][1]);

            dest[3][0] = rt.maxX();
            dest[3][1] = rt.maxY();
            mapPointsToLogicalScreen(dest[3][0], dest[3][1]);

            lastState.clipRect.intersect(toRect(dest));
            lastState.computedPathCommands.reset();
            return;
        }
        Clipper2Lib::PathD path;
        SkPoint pt;
        pt = SkPoint::Make(rt.x(), rt.y());
        lastState.matrix.mapPoints(&pt, 1);
        path.emplace_back(Clipper2Lib::PointD(pt.x(), pt.y()));

        pt = SkPoint::Make(rt.x() + rt.width(), rt.y());
        lastState.matrix.mapPoints(&pt, 1);
        path.emplace_back(Clipper2Lib::PointD(pt.x(), pt.y()));

        pt = SkPoint::Make(rt.x() + rt.width(), rt.y() + rt.height());
        lastState.matrix.mapPoints(&pt, 1);
        path.emplace_back(Clipper2Lib::PointD(pt.x(), pt.y()));

        pt = SkPoint::Make(rt.x(), rt.y() + rt.height());
        lastState.matrix.mapPoints(&pt, 1);
        path.emplace_back(Clipper2Lib::PointD(pt.x(), pt.y()));
        lastState.editClip().abbreviatedClipPaths.push_back(std::move(path));
    }

    virtual Optional<Unit::Rect> currentClipRect() override
    {
        return m_state.back().clipRect;
    }

    virtual void setFillColor(const Unit::Color& clr) override
    {
        m_state.back().color = clr;
    }

    virtual void punchHole(const Unit::Rect& rt) override
    {
        if (m_recording) {
            m_recording->record(GLOperation::Hole, rt, m_state.back());
            return;
        }
        save();
        setFillColor(Unit::Color(0, 0, 0, 0));
        auto& lastState = m_state.back();
        auto lastBlendMode = lastState.blendMode;
        // set random blend mode other than Normal to avoid
        // drawCall ignre check when opactiy is 0
        lastState.blendMode = BlendMode::Saturation;
        gl()->blendFunc(GL_ONE, GL_ZERO);
        drawRect(rt);
        lastState.blendMode = lastBlendMode;
        updateBlendMode();
        restore();
    }

    struct PolygonBatch {
        struct Draw {
            size_t firstIndex;
            GLsizei count;
            Unit::Color color;
            float opacity;
        };
        // This also keeps all batched vertex offsets within GLushort.
        static constexpr size_t maxBytes = 256 * 1024;
        std::vector<float> vertices;
        std::vector<GLushort> indices;
        size_t bytes() const
        {
            return vertices.size() * sizeof(float) +
                   indices.size() * sizeof(GLushort);
        }
        std::vector<Draw> draws;
    };
    virtual void drawRect(const Unit::Rect& rt) override
    {
        drawRect(rt, nullptr);
    }
    void drawRect(const Unit::Rect& rt, Optional<PolygonBatch*> batch)
    {
        if (m_recording) {
            m_recording->record(GLOperation::Rect, rt, m_state.back());
            return;
        }
        INSTALL_PROFILE_TIMER("CompositorGL::drawRect");
        auto& lastState = m_state.back();
        auto currentColor = lastState.color;
        if (lastState.blendMode == BlendMode::Normal &&
            (currentColor.isTransparent() || lastState.opacity == 0)) {
            return;
        }
        float dest[4][2]; // 0(LT) 1(LB) 2(RT) 3(RB)

        dest[0][0] = rt.x();
        dest[0][1] = rt.y();
        mapPointsToLogicalScreen(dest[0][0], dest[0][1]);

        dest[1][0] = rt.x();
        dest[1][1] = rt.maxY();
        mapPointsToLogicalScreen(dest[1][0], dest[1][1]);

        dest[2][0] = rt.maxX();
        dest[2][1] = rt.y();
        mapPointsToLogicalScreen(dest[2][0], dest[2][1]);

        dest[3][0] = rt.maxX();
        dest[3][1] = rt.maxY();
        mapPointsToLogicalScreen(dest[3][0], dest[3][1]);

        if (lastState.matrixStaysInRect &&
            lastState.clip().abbreviatedClipPaths.size() == 0) {
            m_compositorContext->rectProgram();
            Unit::Rect drawRect = lastState.clipRect;
            drawRect.intersect(toRect(dest));

            // Lazy clear: if this rect fully covers the screen with a Normal
            // (SrcOver) fill, the whole framebuffer becomes a constant, so fold
            // the fill into the deferred clear color and skip the draw entirely
            // (opaque is just the a==1 case). Otherwise commit the clear first.
            // drawRect is already in logical screen coords and clipped to
            // clipRect, which starts as the full logical viewport
            // (0,0,screenWidth,screenHeight). The screen matrix maps that whole
            // viewport onto the whole framebuffer, so covering it in logical
            // space == covering the device framebuffer regardless of screen
            // rotation/scale — no need to map through the screen matrix.
            if (m_pendingClear && m_fboState.size() == 0) {
                const float eps = 0.5f; // absorb sub-pixel rounding
                bool fullCover =
                    drawRect.x() <= eps && drawRect.y() <= eps &&
                    drawRect.maxX() >= (float)screenWidth() - eps &&
                    drawRect.maxY() >= (float)screenHeight() - eps;
                if (fullCover && lastState.blendMode == BlendMode::Normal) {
                    // Premultiplied SrcOver (GL_ONE, GL_ONE_MINUS_SRC_ALPHA),
                    // src = premultiplied color (matches uploadFillColor):
                    //   sa = opacity*color.a
                    //   out = sa*color.rgb + clear*(1 - sa)
                    // Round each fold to 8-bit to match the GPU's per-op write.
                    double sa = lastState.opacity * currentColor.A();
                    double inv = 1.0 - sa;
                    auto q = [](double v) -> unsigned char {
                        v = v * 255.0 + 0.5;
                        if (v < 0.0)
                            v = 0.0;
                        if (v > 255.0)
                            v = 255.0;
                        return (unsigned char)v;
                    };
                    m_pendingClearColor =
                        Unit::Color(q(sa * currentColor.R() +
                                      m_pendingClearColor.R() * inv),
                                    q(sa * currentColor.G() +
                                      m_pendingClearColor.G() * inv),
                                    q(sa * currentColor.B() +
                                      m_pendingClearColor.B() * inv),
                                    q(sa + m_pendingClearColor.A() * inv));
                    return; // fill absorbed into the deferred clear
                }
                emitPendingClear();
            }

            float position[8];
            computeTexturePosition(drawRect, SkMatrix::I(), m_screenMatrix,
                                   screenWidth(), screenHeight(), position);

            if (lastState.blendMode == BlendMode::Overlay) {
                drawRectOverlay(position, currentColor, lastState.opacity);
                return;
            }

            gl()->uniform2fv(m_compositorContext->m_rectShaderProgramPosition,
                             4, position);

            uploadFillColor(m_compositorContext->m_rectShaderProgramColor,
                            currentColor, lastState.opacity);

            gl()->enableVertexAttribArray(
                m_compositorContext->m_rectShaderProgramTexIdx);
            setBlendEnabled(!isOpaqueFill(currentColor, lastState.opacity));
            gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
            checkError(gl());
            setBlendEnabled(true);
        } else {
            flushPendingClear(); // clipped/transformed: cannot prove full cover
            auto result = computeClippath(dest);
            if (result.size()) {
                if (lastState.matrixStaysInRect &&
                    isRectangleClipPath(result)) {
                    m_compositorContext->rectProgram();

                    auto drawRect = toRect(result[0]);
                    float position[8];
                    computeTexturePosition(drawRect, SkMatrix::I(),
                                           m_screenMatrix, screenWidth(),
                                           screenHeight(), position);

                    if (lastState.blendMode == BlendMode::Overlay) {
                        drawRectOverlay(position, currentColor,
                                        lastState.opacity);
                        return;
                    }

                    gl()->uniform2fv(
                        m_compositorContext->m_rectShaderProgramPosition, 4,
                        position);

                    uploadFillColor(
                        m_compositorContext->m_rectShaderProgramColor,
                        currentColor, lastState.opacity);

                    gl()->enableVertexAttribArray(
                        m_compositorContext->m_rectShaderProgramTexIdx);
                    setBlendEnabled(
                        !isOpaqueFill(currentColor, lastState.opacity));
                    gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
                    checkError(gl());
                    setBlendEnabled(true);
                } else {
                    if (lastState.blendMode == BlendMode::Overlay) {
                        STARFISH_UNSUPPORTED("Overlay on a clipped polygon");
                    }
                    drawTessellatedPolygon(result, currentColor,
                                           lastState.opacity, true, nullptr, 0,
                                           0, batch);
                }
            }
        }
    }

    // Composites a rect fill (NDC corners as uploaded to uPosition) with
    // overlay, which depends on the backdrop color per channel and so cannot
    // be expressed with fixed-function blending: the backdrop under the rect
    // is copied to a texture and the shader writes the composited result.
    void drawRectOverlay(const float (&position)[8], const Unit::Color& color,
                         float opacity)
    {
        float vx = 0, vy = 0;
        float vw = screenWidth(), vh = screenHeight();
        int fbWidth = screenWidth(), fbHeight = screenHeight();
        if (m_fboState.size()) {
            auto& fbo = m_fboState.back();
            vx = (float)fbo.viewport.x();
            vy = (float)fbo.viewport.y();
            vw = (float)fbo.viewport.width();
            vh = (float)fbo.viewport.height();
            fbWidth = fbo.textureSize.width();
            fbHeight = fbo.textureSize.height();
        }
        // Window coordinates, the space gl_FragCoord is in.
        float nx0 =
            std::min({ position[0], position[2], position[4], position[6] });
        float nx1 =
            std::max({ position[0], position[2], position[4], position[6] });
        float ny0 =
            std::min({ position[1], position[3], position[5], position[7] });
        float ny1 =
            std::max({ position[1], position[3], position[5], position[7] });
        int x0 = std::max(0, (int)floor(vx + (nx0 + 1) * vw / 2));
        int x1 = std::min(fbWidth, (int)ceil(vx + (nx1 + 1) * vw / 2));
        int y0 = std::max(0, (int)floor(vy + (ny0 + 1) * vh / 2));
        int y1 = std::min(fbHeight, (int)ceil(vy + (ny1 + 1) * vh / 2));
        if (x0 >= x1 || y0 >= y1) {
            return;
        }

        // Dropped right after the draw so no screen-sized copy stays alive.
        GLuint backdrop;
        gl()->genTextures(1, &backdrop);
        gl()->bindTexture(GL_TEXTURE_2D, backdrop);
        gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        // A copy may not add components the framebuffer lacks; an RGB
        // backdrop samples as opaque.
        GLint alphaBits = 0;
        gl()->getIntegerv(GL_ALPHA_BITS, &alphaBits);
        gl()->copyTexImage2D(GL_TEXTURE_2D, 0, alphaBits ? GL_RGBA : GL_RGB, x0,
                             y0, x1 - x0, y1 - y0, 0);

        auto* ctx = m_compositorContext;
        ctx->overlayProgram();
        gl()->uniform2fv(ctx->m_overlayShaderProgramPosition, 4, position);
        uploadFillColor(ctx->m_overlayShaderProgramColor, color, opacity);
        gl()->uniform2f(ctx->m_overlayShaderProgramBackdropOrigin, x0, y0);
        gl()->uniform2f(ctx->m_overlayShaderProgramBackdropSize, x1 - x0,
                        y1 - y0);
        gl()->enableVertexAttribArray(ctx->m_overlayShaderProgramTexIdx);
        setBlendEnabled(false);
        gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        checkError(gl());
        setBlendEnabled(true);
        gl()->bindTexture(GL_TEXTURE_2D, 0);
        gl()->deleteTextures(1, &backdrop);
    }

    // Orders Clipper's output as pieces earcut can fill, each an outer contour
    // and its holes, and notes where each piece ends.
    static void splitIntoPieces(const Clipper2Lib::PathsD& paths,
                                Clipper2Lib::PathsD& pieces,
                                std::vector<size_t>& pieceEnds)
    {
        Clipper2Lib::PolyTreeD tree;
        Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union,
                               Clipper2Lib::FillRule::NonZero, paths, {}, tree);
        std::vector<const Clipper2Lib::PolyPathD*> outers;
        for (const auto& outer : tree) {
            outers.push_back(outer.get());
        }
        while (!outers.empty()) {
            const Clipper2Lib::PolyPathD* outer = outers.back();
            outers.pop_back();
            pieces.push_back(outer->Polygon());
            for (const auto& hole : *outer) {
                pieces.push_back(hole->Polygon());
                // An island in a hole is a piece of its own.
                for (const auto& island : *hole) {
                    outers.push_back(island.get());
                }
            }
            pieceEnds.push_back(pieces.size());
        }
    }

    void drawTessellatedPolygon(const Clipper2Lib::PathsD& input,
                                const Unit::Color& color, float opacity,
                                bool drawOutline,
                                const SkMatrix* customScreenMatrix = nullptr,
                                size_t customScreenWidth = 0,
                                size_t customScreenHeight = 0,
                                Optional<PolygonBatch*> batch = nullptr)
    {
        // earcut fills one outer contour less its holes, but a clip can come
        // in pieces: an even-odd one does around each part wound twice.
        const bool inPieces =
            std::count_if(input.begin(), input.end(),
                          [](const Clipper2Lib::PathD& path) {
                              return Clipper2Lib::IsPositive(path);
                          }) > 1;
        Clipper2Lib::PathsD pieces;
        std::vector<size_t> pieceEnds;
        if (inPieces) {
            splitIntoPieces(input, pieces, pieceEnds);
        }
        const Clipper2Lib::PathsD& paths = inPieces ? pieces : input;

        size_t count = 0;
        for (size_t i = 0; i < paths.size(); i++) {
            count += paths[i].size();
        }

        if (sizeof(N) != sizeof(size_t) &&
            count > std::numeric_limits<N>::max()) {
            STARFISH_LOG_ERROR("Too many vertices for drawTessellatedPolygon");
            return;
        }

        std::vector<N> indices;
        if (!inPieces) {
            indices = mapbox::earcut<N>(paths);
        } else {
            size_t first = 0;
            N base = 0;
            for (size_t end : pieceEnds) {
                Clipper2Lib::PathsD piece(paths.begin() + first,
                                          paths.begin() + end);
                for (N i : mapbox::earcut<N>(piece)) {
                    indices.push_back(base + i);
                }
                for (; first < end; first++) {
                    base += paths[first].size();
                }
            }
        }

        // Use custom parameters if provided, otherwise use defaults
        const SkMatrix& screenMatrix =
            customScreenMatrix ? *customScreenMatrix : m_screenMatrix;
        size_t sw = customScreenWidth ? customScreenWidth : screenWidth();
        size_t sh = customScreenHeight ? customScreenHeight : screenHeight();

        const float hw = 2.f / sw;
        const float hh = -2.f / sh;

        // Map every path point to screen space once (shared by the fill and
        // the AA outline ring), remembering where each contour starts.
        std::vector<float> screenX(count), screenY(count);
        std::vector<size_t> pathOffset(paths.size());
        {
            size_t k = 0;
            for (size_t i = 0; i < paths.size(); i++) {
                pathOffset[i] = k;
                for (size_t j = 0; j < paths[i].size(); j++) {
                    float x = (float)paths[i][j].x;
                    float y = (float)paths[i][j].y;
                    mapPointsByMatrix(x, y, screenMatrix);
                    screenX[k] = x;
                    screenY[k] = y;
                    k++;
                }
            }
        }

        // Interleaved vertex stream: x, y, coverage. The fill (coverage 1) and
        // the AA outline ring (coverage 1 -> 0 outward) are drawn together in a
        // single pass.
        if (indices.empty() && !drawOutline) {
            return;
        }
        const size_t maxIndices =
            indices.size() + (drawOutline ? count * 6 : 0);
        const size_t maxVertices = count * (drawOutline ? 2 : 1);
        const size_t drawBytes =
            maxVertices * 3 * sizeof(float) + maxIndices * sizeof(GLushort);
        if (batch &&
            drawBytes > PolygonBatch::maxBytes - batch.value()->bytes()) {
            flushPolygonBatch(*batch.value());
            if (drawBytes > PolygonBatch::maxBytes) {
                batch = nullptr;
            }
        }
        std::vector<float> singleDraw;
        auto& verts = batch ? batch.value()->vertices : singleDraw;
        const size_t firstVertex = verts.size() / 3;
        const size_t firstIndex = batch ? batch.value()->indices.size() : 0;
        auto emit = [&](float sx, float sy, float coverage) {
            verts.push_back(sx * hw - 1.f);
            verts.push_back(sy * hh + 1.f);
            verts.push_back(coverage);
        };
        auto indexVertex = [&](size_t index) {
            batch.value()->indices.push_back(static_cast<GLushort>(index));
        };
        // Solid fill: coverage == 1 everywhere.
        if (batch) {
            for (size_t vertex = 0; vertex < count; ++vertex) {
                emit(screenX[vertex], screenY[vertex], 1.f);
            }
            for (auto index : indices) {
                indexVertex(firstVertex + index);
            }
        } else {
            singleDraw.reserve(maxIndices * 3);
            for (auto index : indices) {
                emit(screenX[index], screenY[index], 1.f);
            }
        }
        // Anti-aliased outline: a 1px ring extruded outward from each contour
        // edge, coverage 1 (on the boundary) -> 0 (outer edge). Extruding only
        // outward (instead of straddling the edge) avoids blending the feather
        // over the already-filled interior, which previously darkened edges
        // when opacity < 1.
        if (drawOutline) {
            const float feather = 1.0f;    // ring width in screen pixels
            const float miterLimit = 4.0f; // clamp spikes at sharp corners
            for (size_t i = 0; i < paths.size(); i++) {
                size_t len = paths[i].size();
                if (len < 3)
                    continue;
                size_t base = pathOffset[i];

                // Signed area in screen space -> winding sign, so the outward
                // normal is consistent for outer contours and holes alike.
                double area2 = 0.0;
                for (size_t v = 0; v < len; v++) {
                    size_t w = (v + 1) % len;
                    area2 += (double)screenX[base + v] * screenY[base + w] -
                             (double)screenX[base + w] * screenY[base + v];
                }
                if (area2 == 0.0)
                    continue;
                float s = area2 > 0.0 ? 1.f : -1.f;

                // Outward unit normal of each edge v -> v+1.
                std::vector<float> enx(len), eny(len);
                for (size_t v = 0; v < len; v++) {
                    size_t w = (v + 1) % len;
                    float dx = screenX[base + w] - screenX[base + v];
                    float dy = screenY[base + w] - screenY[base + v];
                    float l = sqrt(dx * dx + dy * dy);
                    if (l < 1e-4f) {
                        enx[v] = eny[v] = 0.f;
                        continue;
                    }
                    dx /= l;
                    dy /= l;
                    enx[v] = s * dy;
                    eny[v] = s * -dx;
                }

                // Per-vertex outward miter offset (joins edges without gaps).
                std::vector<float> ox(len), oy(len);
                for (size_t v = 0; v < len; v++) {
                    size_t pe = (v + len - 1) % len; // incoming edge
                    float mx = enx[pe] + enx[v];
                    float my = eny[pe] + eny[v];
                    float ml = sqrt(mx * mx + my * my);
                    if (ml < 1e-4f) {
                        // ~180deg reversal: fall back to a valid edge normal.
                        if (enx[v] != 0.f || eny[v] != 0.f) {
                            mx = enx[v];
                            my = eny[v];
                        } else {
                            mx = enx[pe];
                            my = eny[pe];
                        }
                        ml = sqrt(mx * mx + my * my);
                        if (ml < 1e-4f) {
                            ox[v] = oy[v] = 0.f;
                            continue;
                        }
                    }
                    mx /= ml;
                    my /= ml;
                    // Distance along the miter that reaches `feather` of
                    // perpendicular offset.
                    float cosHalf = mx * enx[v] + my * eny[v];
                    if (fabs(cosHalf) < 1e-3f)
                        cosHalf = cosHalf < 0.f ? -1e-3f : 1e-3f;
                    float scale = feather / cosHalf;
                    float maxScale = feather * miterLimit;
                    if (scale > maxScale)
                        scale = maxScale;
                    else if (scale < -maxScale)
                        scale = -maxScale;
                    ox[v] = mx * scale;
                    oy[v] = my * scale;
                }

                // Adjacent edges share these extruded vertices.
                const size_t outer = verts.size() / 3;
                if (batch) {
                    for (size_t v = 0; v < len; ++v) {
                        emit(screenX[base + v] + ox[v],
                             screenY[base + v] + oy[v], 0.f);
                    }
                }
                // Extrude each edge into two triangles.
                for (size_t v = 0; v < len; v++) {
                    size_t w = (v + 1) % len;
                    if (batch) {
                        size_t inner = firstVertex + base;
                        indexVertex(inner + v);
                        indexVertex(outer + v);
                        indexVertex(inner + w);
                        indexVertex(outer + v);
                        indexVertex(outer + w);
                        indexVertex(inner + w);
                        continue;
                    }
                    float ivx = screenX[base + v], ivy = screenY[base + v];
                    float iwx = screenX[base + w], iwy = screenY[base + w];
                    float ovx = ivx + ox[v], ovy = ivy + oy[v];
                    float owx = iwx + ox[w], owy = iwy + oy[w];

                    emit(ivx, ivy, 1.f);
                    emit(ovx, ovy, 0.f);
                    emit(iwx, iwy, 1.f);

                    emit(ovx, ovy, 0.f);
                    emit(owx, owy, 0.f);
                    emit(iwx, iwy, 1.f);
                }
            }
        }

        if (batch) {
            const size_t indexCount =
                batch.value()->indices.size() - firstIndex;
            if (indexCount) {
                batch.value()->draws.push_back(
                    { firstIndex, static_cast<GLsizei>(indexCount), color,
                      opacity });
            } else {
                verts.resize(firstVertex * 3);
            }
            return;
        }
        const size_t vertexCount = verts.size() / 3;
        if (!vertexCount) {
            return;
        }
        bindPolygonVertices(verts);
        std::vector<float>().swap(singleDraw);
        uploadFillColor(m_compositorContext->m_polygonShaderProgramColor, color,
                        opacity);
        gl()->drawArrays(GL_TRIANGLES, 0, vertexCount);
        endPolygonDraw();
    }
    void flushPolygonBatch(PolygonBatch& batch)
    {
        if (batch.draws.empty()) {
            return;
        }
        // Pack the index stream after the vertex data so one upload can
        // supply both GL bindings. No vertex attribute reads this trailer.
        const size_t indexOffset = batch.vertices.size() * sizeof(float);
        const size_t indexBytes = batch.indices.size() * sizeof(GLushort);
        batch.vertices.resize(batch.vertices.size() +
                              (indexBytes + sizeof(float) - 1) / sizeof(float));
        memcpy(reinterpret_cast<unsigned char*>(batch.vertices.data()) +
                   indexOffset,
               batch.indices.data(), indexBytes);
        bindPolygonVertices(batch.vertices);

        GLint previous = 0;
        gl()->getIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &previous);
        gl()->bindBuffer(GL_ELEMENT_ARRAY_BUFFER,
                         m_compositorContext->m_polygonPosBuffer);
        for (const auto& draw : batch.draws) {
            uploadFillColor(m_compositorContext->m_polygonShaderProgramColor,
                            draw.color, draw.opacity);
            const uintptr_t offset =
                indexOffset + draw.firstIndex * sizeof(GLushort);
            gl()->drawElements(GL_TRIANGLES, draw.count, GL_UNSIGNED_SHORT,
                               reinterpret_cast<const void*>(offset));
        }
        gl()->bindBuffer(GL_ELEMENT_ARRAY_BUFFER, previous);
        endPolygonDraw();
        batch.vertices.clear();
        batch.indices.clear();
        batch.draws.clear();
    }
    void bindPolygonVertices(const std::vector<float>& verts)
    {
        m_compositorContext->ensureDrawBuffers();
        m_compositorContext->polygonProgram();
        m_compositorContext->streamArrayBuffer(
            m_compositorContext->m_polygonPosBuffer,
            m_compositorContext->m_polygonPosBufferCapacity, verts.data(),
            verts.size() * sizeof(float));
        const GLsizei stride = (GLsizei)(3 * sizeof(float));
        gl()->vertexAttribPointer(
            m_compositorContext->m_polygonShaderProgramPosition, 2, GL_FLOAT,
            false, stride, 0);
        gl()->enableVertexAttribArray(
            m_compositorContext->m_polygonShaderProgramPosition);
        gl()->vertexAttribPointer(
            m_compositorContext->m_polygonShaderProgramCoverage, 1, GL_FLOAT,
            false, stride, (const void*)(2 * sizeof(float)));
        gl()->enableVertexAttribArray(
            m_compositorContext->m_polygonShaderProgramCoverage);
    }
    void endPolygonDraw()
    {
        gl()->bindBuffer(GL_ARRAY_BUFFER, 0);

        checkError(gl());
        gl()->disableVertexAttribArray(
            m_compositorContext->m_polygonShaderProgramPosition);
        gl()->disableVertexAttribArray(
            m_compositorContext->m_polygonShaderProgramCoverage);
    }

    virtual void drawRect(const LayoutRect& rt) override
    {
        drawRect(Unit::Rect(rt.x(), rt.y(), rt.width(), rt.height()));
    }

    Clipper2Lib::PathsD computeClippath(float (&dest)[4][2])
    {
        auto& lastState = m_state.back();
        if (lastState.matrixStaysInRect &&
            lastState.clip().abbreviatedClipPaths.size() == 0) {
            Unit::Rect r = toRect(dest);
            r.intersect(lastState.clipRect);
            return toPaths(r);
        }

        if (lastState.matrixStaysInRect &&
            lastState.clip().abbreviatedClipPaths.size()) {
            bool contains = true;
            for (const auto& path : lastState.clip().abbreviatedClipPaths) {
                if (contains) {
                    for (size_t i = 0; i < 4; i++) {
                        auto r = Clipper2Lib::PointInPolygon(
                            Clipper2Lib::PointD(dest[i][0], dest[i][1]), path);
                        if (Clipper2Lib::PointInPolygonResult::IsOutside == r) {
                            contains = false;
                            break;
                        }
                    }
                }
            }
            if (contains) {
                auto drawRect = toRect(dest);
                drawRect.intersect(lastState.clipRect);
                return toPaths(drawRect);
            }
        }

        INSTALL_PROFILE_TIMER("CompositorGL::computeClippath(complex)");
        if (!lastState.computedPathCommands) {
            auto hash = CompositorContextGL::hashPathCommands(
                lastState.clip().pathCommands);
            for (auto it = m_compositorContext->m_clipPathCache.begin();
                 it != m_compositorContext->m_clipPathCache.end(); ++it) {
                if ((*it)->first.clipRect == lastState.clipRect &&
                    (*it)->first.pathCommandsHash == hash &&
                    (*it)->first.pathCommands ==
                        lastState.clip().pathCommands) {
                    lastState.computedPathCommands = (*it)->second;
                    if (it != m_compositorContext->m_clipPathCache.begin()) {
                        auto entry = std::move(*it);
                        m_compositorContext->m_clipPathCache.erase(it);
                        m_compositorContext->m_clipPathCache.insert(
                            m_compositorContext->m_clipPathCache.begin(),
                            std::move(entry));
                    }
                    break;
                }
            }
            if (!lastState.computedPathCommands) {
                Clipper2Lib::PathD rectClip = toPath(lastState.clipRect);
                Clipper2Lib::PathsD computedPathCommands = { std::move(
                    rectClip) };
                for (const auto& pathCommand : lastState.clip().pathCommands) {
                    const bool evenOdd =
                        !pathCommand.empty() &&
                        pathCommand.front().command ==
                            GLClipGeometry::PathCommand::Command::EvenOdd;
                    Clipper2Lib::PathD path;
                    size_t estimatedSize = pathCommand.size();
                    for (const auto& command : pathCommand) {
                        if (command.command ==
                            GLClipGeometry::PathCommand::Command::ArcNegative) {
                            float radius = command.data[0];
                            float angle1 = command.data[1];
                            float angle2 = command.data[2];
                            float angleDiff = angle2 - angle1;
                            if (std::abs(angleDiff) >= M_PI * 2) {
                                angleDiff = -M_PI * 2;
                            } else {
                                while (angleDiff > 0.0f) {
                                    angleDiff -= M_PI * 2;
                                }
                            }

                            float scale = command.matrix.getScaleX() *
                                          command.matrix.getScaleY();
                            float arcLength =
                                std::abs(radius * angleDiff * scale);
                            size_t c =
                                std::min(static_cast<size_t>(arcLength / 2.0f),
                                         static_cast<size_t>(64));
                            c = std::max(c, static_cast<size_t>(4));
                            estimatedSize += c;
                        }
                    }
                    path.reserve(estimatedSize);

                    for (const auto& command : pathCommand) {
                        if (command.command ==
                            GLClipGeometry::PathCommand::Command::ArcNegative) {
                            float radius = command.data[0];
                            float angle1 = command.data[1];
                            float angle2 = command.data[2];
                            float angleDiff = angle2 - angle1;
                            if (std::abs(angleDiff) >= M_PI * 2) {
                                angleDiff = -M_PI * 2;
                            } else {
                                while (angleDiff > 0.0f) {
                                    angleDiff -= M_PI * 2;
                                }
                            }

                            float scale = command.matrix.getScaleX() *
                                          command.matrix.getScaleY();
                            float arcLength =
                                std::abs(radius * angleDiff * scale);
                            size_t c =
                                std::min(static_cast<size_t>(arcLength / 2.0f),
                                         static_cast<size_t>(64));
                            c = std::max(c, static_cast<size_t>(4));
                            float step = 1.0f / static_cast<float>(c);
                            for (size_t i = 0; i <= c; i++) {
                                float t = i * step;
                                float a = angle1 + angleDiff * t;
                                float dx = cos(a);
                                float dy = sin(a);
                                float x = command.x + dx * radius;
                                float y = command.y + dy * radius;
                                addToPath(path, command.matrix, x, y);
                            }
                        } else if (command.command !=
                                   GLClipGeometry::PathCommand::Command::
                                       EvenOdd) {
                            addToPath(path, command.matrix, command.x,
                                      command.y);
                        }
                    }
                    // The clip so far is Clipper's output, which both rules
                    // fill alike: the new path's rule decides.
                    computedPathCommands = Clipper2Lib::Intersect(
                        computedPathCommands, { std::move(path) },
                        evenOdd ? Clipper2Lib::FillRule::EvenOdd
                                : Clipper2Lib::FillRule::NonZero);
                }

                if (m_compositorContext->m_clipPathCache.size() >= 16) {
                    m_compositorContext->m_clipPathCache.pop_back();
                }
                m_compositorContext->m_clipPathCache.insert(
                    m_compositorContext->m_clipPathCache.begin(),
                    std::unique_ptr<
                        std::pair<CompositorContextGL::ClipPathCacheKey,
                                  Clipper2Lib::PathsD>>(
                        std::move(
                            new std::pair<CompositorContextGL::ClipPathCacheKey,
                                          Clipper2Lib::PathsD>(
                                std::move(std::make_pair(
                                    CompositorContextGL::ClipPathCacheKey{
                                        lastState.clipRect, hash,
                                        lastState.clip().pathCommands },
                                    computedPathCommands))))));
                lastState.computedPathCommands =
                    std::move(computedPathCommands);
            }
        }
        // use computed cache
        Clipper2Lib::PathD subject;
        subject.reserve(4);
        subject.emplace_back(dest[0][0], dest[0][1]);
        subject.emplace_back(dest[2][0], dest[2][1]);
        subject.emplace_back(dest[3][0], dest[3][1]);
        subject.emplace_back(dest[1][0], dest[1][1]);

        return Clipper2Lib::Intersect({ std::move(subject) },
                                      lastState.computedPathCommands.value(),
                                      Clipper2Lib::FillRule::NonZero);
    }

    void bindSecondMasks(const GLuint secondMasks[SECOND_MASK_COUNT])
    {
        for (int i = 0; i < SECOND_MASK_COUNT; i++) {
            if (secondMasks[i]) {
                gl()->activeTexture(GL_TEXTURE2 + i);
                gl()->bindTexture(GL_TEXTURE_2D, secondMasks[i]);
            }
        }
    }

    void setSecondMaskUniforms(GLint uvUniform, GLint shearUniform,
                               GLint enabledUniform,
                               const GLuint secondMasks[SECOND_MASK_COUNT],
                               float secondMaskUV[SECOND_MASK_COUNT][6])
    {
        GLfloat uv[SECOND_MASK_COUNT * 4];
        GLfloat shear[SECOND_MASK_COUNT * 2];
        GLfloat enabled[SECOND_MASK_COUNT];
        for (int i = 0; i < SECOND_MASK_COUNT; i++) {
            for (int j = 0; j < 4; j++) {
                uv[i * 4 + j] = secondMaskUV[i][j];
            }
            shear[i * 2] = secondMaskUV[i][4];
            shear[i * 2 + 1] = secondMaskUV[i][5];
            enabled[i] = secondMasks[i] ? 1 : 0;
        }
        gl()->uniform4fv(uvUniform, SECOND_MASK_COUNT, uv);
        gl()->uniform2fv(shearUniform, SECOND_MASK_COUNT, shear);
        gl()->uniform1fv(enabledUniform, SECOND_MASK_COUNT, enabled);
    }

    // Blurs the texture by radius texels onto the current target.
    void drawFilteredTexture(float position[8], GLuint textureID,
                             GLenum textureKind, size_t textureWidth,
                             size_t textureHeight, float radius, float alpha,
                             bool flipY)
    {
        // Use FBO in order to 2-pass blur
        pushFBOContext(textureWidth, textureHeight,
                       LayoutRect(0, 0, textureWidth, textureHeight));

        bool isScissorEnabled = gl()->isEnabled(GL_SCISSOR_TEST);

        if (isScissorEnabled) {
            gl()->disable(GL_SCISSOR_TEST);
        }

        gl()->clearColor(0, 0, 0, 0);
        gl()->clear(GL_COLOR_BUFFER_BIT);

        bool isEGLImage = textureKind != GL_TEXTURE_2D;
        float blurMainRadius = radius;
        // original code don't set sub radius but we set magic number
        // because we don't have antialias yet
        // setting sub radius reduce glitch
        float blurSubRadius = radius / 5;
        if (blurSubRadius == (int)radius) {
            blurSubRadius *= 0.85;
        }
        // blur W
        {
            float position[] = { -1, -1, -1, 1, 1, -1, 1, 1 };

            if (isEGLImage) {
                m_compositorContext->texBlurShaderProgramEGLImageExternalW();
            } else {
                m_compositorContext->texBlurShaderProgramW();
            }

            GLint* positionPos;
            GLint* texPos;
            GLint* texIdx;
            GLint* width;
            GLint* height;
            GLint* blurRadius;

            if (isEGLImage) {
                texPos = &m_compositorContext
                              ->m_texBlurShaderProgramEGLImageExternalWTexPos;
                texIdx = &m_compositorContext
                              ->m_texBlurShaderProgramEGLImageExternalWTexIdx;
                positionPos =
                    &m_compositorContext
                         ->m_texBlurShaderProgramEGLImageExternalWPosition;
                width =
                    &m_compositorContext
                         ->m_texBlurShaderProgramEGLImageExternalWTextureWidth;
                height =
                    &m_compositorContext
                         ->m_texBlurShaderProgramEGLImageExternalWTextureHeight;
                blurRadius =
                    &m_compositorContext
                         ->m_texBlurShaderProgramEGLImageExternalWBlurRadius;
            } else {
                texPos = &m_compositorContext->m_texBlurShaderProgramWTexPos;
                texIdx = &m_compositorContext->m_texBlurShaderProgramWTexIdx;
                positionPos =
                    &m_compositorContext->m_texBlurShaderProgramWPosition;
                width =
                    &m_compositorContext->m_texBlurShaderProgramWTextureWidth;
                height =
                    &m_compositorContext->m_texBlurShaderProgramWTextureHeight;
                blurRadius =
                    &m_compositorContext->m_texBlurShaderProgramWBlurRadius;
            }

            gl()->enableVertexAttribArray(*texPos);
            gl()->enableVertexAttribArray(*texIdx);

            gl()->uniform2fv(*positionPos, 4, position);

            gl()->uniform1f(*width, textureWidth);
            gl()->uniform1f(*height, textureHeight);
            gl()->uniform2f(*blurRadius, blurMainRadius, blurSubRadius);

            gl()->activeTexture(GL_TEXTURE0);
            gl()->bindTexture(textureKind, textureID);

            gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);

            gl()->disableVertexAttribArray(*texPos);
            gl()->disableVertexAttribArray(*texIdx);
        }

        // Out of the FBO cache until the H pass has read it.
        auto fboState = popFBOContext(false);
        checkError(gl());

        if (isScissorEnabled) {
            gl()->enable(GL_SCISSOR_TEST);
        }

        // blur H
        {
            m_compositorContext->texBlurShaderProgramH();

            GLint* texPos = &m_compositorContext->m_texBlurShaderProgramHTexPos;
            GLint* texIdx = &m_compositorContext->m_texBlurShaderProgramHTexIdx;
            GLint* positionPos =
                &m_compositorContext->m_texBlurShaderProgramHPosition;
            GLint* width =
                &m_compositorContext->m_texBlurShaderProgramHTextureWidth;
            GLint* height =
                &m_compositorContext->m_texBlurShaderProgramHTextureHeight;
            GLint* blurRadius =
                &m_compositorContext->m_texBlurShaderProgramHBlurRadius;
            GLint* alphaPos =
                &m_compositorContext->m_texBlurShaderProgramHAlpha;

            gl()->enableVertexAttribArray(*texPos);
            gl()->enableVertexAttribArray(*texIdx);

            gl()->uniform2fv(*positionPos, 4, position);

            gl()->activeTexture(GL_TEXTURE0);
            gl()->bindTexture(GL_TEXTURE_2D, fboState.fboTex);

            gl()->uniform1f(*width, textureWidth);
            gl()->uniform1f(*height, textureHeight);

            gl()->uniform2f(*blurRadius, blurSubRadius, blurMainRadius);

            float a = alpha;
            if (a != 1) {
                gl()->uniform1f(*alphaPos, a);
            }

            if (UNLIKELY(flipY)) {
                m_compositorContext->bindTexPos(*texPos, true);
            }

            gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);

            gl()->disableVertexAttribArray(*texPos);
            gl()->disableVertexAttribArray(*texIdx);

            if (a != 1) {
                gl()->uniform1f(*alphaPos, 1);
            }
            if (UNLIKELY(flipY)) {
                m_compositorContext->bindTexPos(*texPos, false);
            }
            checkError(gl());
        }
        checkError(gl());
        putFilterPassToCache(fboState);
    }

    struct FBOState {
        bool restoreScissor = false;
        GLint scissor[4] = {};
        GLuint fboId = 0;
        GLuint fboTex = 0;
        LayoutRect viewport;
        GLenum textureFormat = 0;
        Unit::IntSize textureSize;
    };

    // Draws the texture onto position, a quad in the target's clip space as
    // drawTexture takes it, through count color matrices (none: as it is),
    // with opacity alpha.
    void drawColorMatrices(GLuint textureID, GLenum textureKind,
                           const float position[8], const float* matrices,
                           size_t count, float alpha = 1, bool flipY = false)
    {
        auto& p = m_compositorContext->texColorMatrixProgram(textureKind !=
                                                             GL_TEXTURE_2D);
        float columns[CompositorContextGL::kMaxColorMatrices * 16];
        float offsets[CompositorContextGL::kMaxColorMatrices * 4];
        for (size_t i = 0; i < count; i++) {
            const float* m = matrices + i * 20;
            for (size_t r = 0; r < 4; r++) {
                for (size_t c = 0; c < 4; c++) {
                    columns[i * 16 + c * 4 + r] = m[r * 5 + c];
                }
                offsets[i * 4 + r] = m[r * 5 + 4];
            }
        }
        gl()->enableVertexAttribArray(p.texPos);
        gl()->enableVertexAttribArray(p.texIdx);
        gl()->uniform2fv(p.position, 4, position);
        float values[CompositorContextGL::kMaxColorMatrices * 20 + 2] = {};
        std::copy(matrices, matrices + count * 20, values);
        values[CompositorContextGL::kMaxColorMatrices * 20] = count;
        values[CompositorContextGL::kMaxColorMatrices * 20 + 1] = alpha;
        if (memcmp(values, p.values, sizeof(values))) {
            std::copy(values, values + sizeof(values) / sizeof(*values),
                      p.values);
            if (count) {
                gl()->uniformMatrix4fv(p.matrix, count, GL_FALSE, columns);
                gl()->uniform4fv(p.offset, count, offsets);
            }
            gl()->uniform1i(p.count, count);
            gl()->uniform1f(p.alpha, alpha);
        }
        if (UNLIKELY(flipY)) {
            m_compositorContext->bindTexPos(p.texPos, true);
        }
        gl()->activeTexture(GL_TEXTURE0);
        gl()->bindTexture(textureKind, textureID);
        gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        if (UNLIKELY(flipY)) {
            m_compositorContext->bindTexPos(p.texPos, false);
        }
        gl()->disableVertexAttribArray(p.texPos);
        gl()->disableVertexAttribArray(p.texIdx);
    }

    // The clip-space quad of rect, in pixels of a width x height target.
    static void quadOf(const Unit::Rect& rect, size_t width, size_t height,
                       float quad[8])
    {
        const float x0 = rect.x() * 2 / width - 1;
        const float y0 = rect.y() * 2 / height - 1;
        const float x1 = rect.maxX() * 2 / width - 1;
        const float y1 = rect.maxY() * 2 / height - 1;
        const float q[8] = { x0, y0, x0, y1, x1, y0, x1, y1 };
        std::copy(q, q + 8, quad);
    }

    const Compositor::FilterOperation* filterOperations()
    {
        return m_filterOperations.data() + m_state.back().filterBegin;
    }

    // The leading color functions of ops, up to the matrices one pass
    // applies, copied into matrices.
    static size_t takeColorMatrices(const Compositor::FilterOperation* ops,
                                    size_t count, float* matrices)
    {
        size_t n = 0;
        while (n < count && n < CompositorContextGL::kMaxColorMatrices &&
               ops[n].kind == Compositor::FilterOperation::ColorMatrix) {
            std::copy(ops[n].values, ops[n].values + 20, matrices + n * 20);
            n++;
        }
        return n;
    }

    // Blend state for drawing filter passes into their own targets; undone
    // by endFilterPasses().
    bool beginFilterPasses()
    {
        bool isScissorEnabled = gl()->isEnabled(GL_SCISSOR_TEST);
        if (isScissorEnabled) {
            gl()->disable(GL_SCISSOR_TEST);
        }
        setBlendEnabled(true);
        gl()->blendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl()->blendEquation(GL_FUNC_ADD);
        return isScissorEnabled;
    }

    void endFilterPasses(bool isScissorEnabled)
    {
        checkError(gl());
        updateBlendMode();
        if (isScissorEnabled) {
            gl()->enable(GL_SCISSOR_TEST);
        }
    }

    // Draws a texture through the color functions in the filter state, in
    // the draw itself (see drawsColorFunctions()): each takes a pixel to a
    // pixel, so every texture (and tile) goes on its own.
    void drawColorFilteredTexture(CompositeLayerGL* cs, float position[8],
                                  GLuint textureID, GLenum textureKind)
    {
        auto& state = m_state.back();
        float matrices[CompositorContextGL::kMaxColorMatrices * 20];
        const size_t count =
            takeColorMatrices(filterOperations(), state.filterCount, matrices);
        STARFISH_ASSERT(count == state.filterCount);
        // The target's blending is already set.
        if (textureKind != GL_TEXTURE_2D &&
            (!g_isOpenGLES3 || !cs->m_isEGLBufferOwner)) {
            m_compositorContext->m_needsSync = true;
        }
        drawColorMatrices(textureID, textureKind, position, matrices, count,
                          state.opacity, cs->flipY);
    }

    // Whether a surface goes through these color functions in its draw:
    // as many as one pass applies, and no mask or clip shape, which go
    // after the filter (CSS Masking). The others make a filtered image of
    // the surface first (drawFilteredSurface()).
    bool drawsColorFunctions(const Compositor::FilterOperation* ops,
                             size_t count)
    {
        auto& state = m_state.back();
        return !count || (count <= CompositorContextGL::kMaxColorMatrices &&
                          isColorOnly(ops, count) && !m_maskCount &&
                          !state.clip().roundedRectClipCount &&
                          state.clip().abbreviatedClipPaths.empty() &&
                          state.matrixStaysInRect);
    }

    static bool isColorOnly(const Compositor::FilterOperation* ops,
                            size_t count)
    {
        return std::all_of(ops, ops + count, [](const FilterOperation& op) {
            return op.kind == Compositor::FilterOperation::ColorMatrix;
        });
    }

    // How far a blur of this standard deviation (in any unit) reaches.
    static float blurReach(float deviation)
    {
        return deviation > 0
                   ? ShadowBlur::computeKernelSizeAtStdDeviation(deviation)
                   : 0;
    }

    // Where a filter list paints, in the units of dst: the input, each
    // drop-shadow() adding a moved copy of what came before (Filter
    // Effects 1). Pieces beyond the few kept merge into their bounds.
    struct FilterPieces {
        static const size_t kMax = 8;
        Unit::Rect rects[kMax];
        size_t count = 0;

        Unit::Rect bounds() const
        {
            Unit::Rect r;
            for (size_t i = 0; i < count; i++) {
                r.unite(rects[i]);
            }
            return r;
        }
    };

    static void inflate(Unit::Rect& r, float e)
    {
        r = Unit::Rect(r.x() - e, r.y() - e, r.width() + e * 2,
                       r.height() + e * 2);
    }

    static FilterPieces filterPieces(const Unit::Rect& dst,
                                     const Compositor::FilterOperation* ops,
                                     size_t count)
    {
        FilterPieces pieces;
        pieces.rects[pieces.count++] = dst;
        for (size_t i = 0; i < count; i++) {
            const Compositor::FilterOperation& op = ops[i];
            if (op.kind == Compositor::FilterOperation::Blur) {
                for (size_t j = 0; j < pieces.count; j++) {
                    inflate(pieces.rects[j], blurReach(op.values[0]));
                }
            } else if (op.kind == Compositor::FilterOperation::DropShadow) {
                if (pieces.count * 2 > FilterPieces::kMax) {
                    pieces.rects[0] = pieces.bounds();
                    pieces.count = 1;
                }
                const size_t n = pieces.count;
                for (size_t j = 0; j < n; j++) {
                    Unit::Rect r = pieces.rects[j];
                    r.setX(r.x() + op.values[0]);
                    r.setY(r.y() + op.values[1]);
                    inflate(r, blurReach(op.values[2]));
                    pieces.rects[pieces.count++] = r;
                }
            }
        }
        return pieces;
    }

    // The part of the drawing space the target shows, or nothing under a
    // perspective, whose inverse is not a plain rect.
    Optional<Unit::Rect> visibleDrawingRect()
    {
        auto& state = m_state.back();
        SkMatrix inverse;
        if (state.matrix.hasPerspective() || !state.matrix.invert(&inverse)) {
            return Optional<Unit::Rect>();
        }
        const Unit::Rect& clip = state.clipRect;
        SkRect r =
            SkRect::MakeXYWH(clip.x(), clip.y(), clip.width(), clip.height());
        inverse.mapRect(&r);
        return Unit::Rect(r.x(), r.y(), r.width(), r.height());
    }

    // The part of the filtered image of dst to make, in its units: what
    // the target can show of each piece, grown by how far the blurs read,
    // and on the grid of the source's pixels.
    // shortcut: a drop-shadow() whose input lies farther off the target
    // than that is left out, which only a list with more functions after
    // the shadow shows (drawFilteredSurface draws a last one apart); sample
    // the source at the offset if pages put shadows of such lists far.
    Unit::Rect filterRegion(const Unit::Rect& dst, const FilterPieces& pieces,
                            float reach, float slack, float sx, float sy)
    {
        Unit::Rect region;
        Optional<Unit::Rect> visible = visibleDrawingRect();
        if (visible) {
            Unit::Rect area = visible.value();
            inflate(area, reach + slack);
            for (size_t i = 0; i < pieces.count; i++) {
                Unit::Rect r = pieces.rects[i];
                r.intersect(area);
                region.unite(r);
            }
        } else {
            region = pieces.bounds();
        }
        if (region.isEmpty()) {
            return region;
        }
        const float x0 = std::floor((region.x() - dst.x()) * sx);
        const float y0 = std::floor((region.y() - dst.y()) * sy);
        const float maxSize = m_compositorContext->m_maxTextureSize;
        const float x1 =
            std::min(std::ceil((region.maxX() - dst.x()) * sx), x0 + maxSize);
        const float y1 =
            std::min(std::ceil((region.maxY() - dst.y()) * sy), y0 + maxSize);
        return Unit::Rect(dst.x() + x0 / sx, dst.y() + y0 / sy, (x1 - x0) / sx,
                          (y1 - y0) / sy);
    }

    // Runs the source through the filter list into a new target that holds
    // region of the result (in the units of dst), each pass taking the
    // result of the one before, in sx x sy texels per unit. shadowOnly: the
    // last function is a drop-shadow() and only its shadow, unmoved, is
    // made.
    FBOState renderFilterRegion(CompositeLayerGL* cs, const Unit::Rect& dst,
                                const Compositor::FilterOperation* ops,
                                size_t count, bool shadowOnly,
                                const Unit::Rect& region, float sx, float sy)
    {
        const size_t w = std::lround(region.width() * sx);
        const size_t h = std::lround(region.height() * sy);
        const bool flip = cs->flipY;
        // Rows of a flipped source run bottom up, and so do the targets'.
        const float dy = flip ? -sy : sy;
        const float sourceX = (dst.x() - region.x()) * sx;
        const float sourceY = flip ? (region.maxY() - dst.maxY()) * sy
                                   : (dst.y() - region.y()) * sy;
        const float sourceWidth = dst.width() * sx;
        const float sourceHeight = dst.height() * sy;
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
        const GLenum externalKind = GL_TEXTURE_2D;
#else
        const GLenum externalKind = GL_TEXTURE_EXTERNAL_OES;
#endif
        const GLenum sourceKind =
            cs->m_isEGLImageExternal ? externalKind : GL_TEXTURE_2D;
        if (sourceKind != GL_TEXTURE_2D &&
            (!g_isOpenGLES3 || !cs->m_isEGLBufferOwner)) {
            m_compositorContext->m_needsSync = true;
        }

        static const float fullQuad[] = { -1, -1, -1, 1, 1, -1, 1, 1 };
        auto blur = [&](GLuint texture, float radius) {
            drawFilteredTexture(const_cast<float*>(fullQuad), texture,
                                GL_TEXTURE_2D, w, h, radius, 1, false);
        };
        bool isScissorEnabled = beginFilterPasses();
        float matrices[CompositorContextGL::kMaxColorMatrices * 20];
        // The source where the region has it, through the first color
        // functions.
        size_t i = takeColorMatrices(ops, count, matrices);
        FBOState result = drawFilterPass(w, h, [&] {
            for (const auto& f : cs->m_textureFragments) {
                if (!f.textureID) {
                    continue;
                }
                float quad[8];
                quadOf(Unit::Rect(sourceX + f.srcX * sourceWidth,
                                  sourceY + f.srcY * sourceHeight,
                                  f.srcWidth * sourceWidth,
                                  f.srcHeight * sourceHeight),
                       w, h, quad);
                drawColorMatrices(f.textureID, sourceKind, quad, matrices, i);
            }
        });
        while (i < count) {
            const Compositor::FilterOperation& op = ops[i];
            FBOState pass;
            if (op.kind == Compositor::FilterOperation::ColorMatrix) {
                size_t n = takeColorMatrices(ops + i, count - i, matrices);
                pass = drawFilterPass(w, h, [&] {
                    drawColorMatrices(result.fboTex, GL_TEXTURE_2D, fullQuad,
                                      matrices, n);
                });
                i += n;
            } else if (op.kind == Compositor::FilterOperation::Blur) {
                pass = drawFilterPass(
                    w, h, [&] { blur(result.fboTex, op.values[0] * sx); });
                i++;
            } else {
                // The input's alpha in the shadow color, moved by the
                // offset, blurred, and the input over it. Every color turns
                // into the shadow color, whose alpha scales the input's.
                const bool onlyShadow = shadowOnly && i + 1 == count;
                float flood[20] = {};
                flood[4] = op.values[3];
                flood[9] = op.values[4];
                flood[14] = op.values[5];
                flood[18] = op.values[6];
                float quad[8];
                quadOf(Unit::Rect(onlyShadow ? 0 : op.values[0] * sx,
                                  onlyShadow ? 0 : op.values[1] * dy, w, h),
                       w, h, quad);
                auto drawShadow = [&] {
                    drawColorMatrices(result.fboTex, GL_TEXTURE_2D, quad, flood,
                                      1);
                };
                auto drawInput = [&] {
                    if (!onlyShadow) {
                        drawColorMatrices(result.fboTex, GL_TEXTURE_2D,
                                          fullQuad, nullptr, 0);
                    }
                };
                if (op.values[2] > 0) {
                    FBOState shadow = drawFilterPass(w, h, drawShadow);
                    pass = drawFilterPass(w, h, [&] {
                        blur(shadow.fboTex, op.values[2] * sx);
                        drawInput();
                    });
                    putFilterPassToCache(shadow);
                } else {
                    pass = drawFilterPass(w, h, [&] {
                        drawShadow();
                        drawInput();
                    });
                }
                i++;
            }
            putFilterPassToCache(result);
            result = pass;
        }
        endFilterPasses(isScissorEnabled);
        return result;
    }

    // Draws a surface through a filter list its draw cannot apply (see
    // drawsColorFunctions()). blur() and drop-shadow() read neighbouring
    // pixels and paint around the surface, so the passes run on targets
    // holding only the part the target can show (plus the blurs' reach),
    // kept per layer until it changes.
    void drawFilteredSurface(CompositeLayerGL* cs, const Unit::Rect& dst)
    {
        // Nothing shows, and the scales below would divide by zero.
        if (dst.isEmpty()) {
            return;
        }
        auto& state = m_state.back();
        const Compositor::FilterOperation* ops = filterOperations();
        const size_t count = state.filterCount;
        // Filter values are in units of dst; the passes work in texels.
        float sx = cs->m_bufferWidth / dst.width();
        float sy = cs->m_bufferHeight / dst.height();
        float reach = 0;
        for (size_t i = 0; i < count; i++) {
            if (ops[i].kind == Compositor::FilterOperation::Blur) {
                reach += blurReach(ops[i].values[0]);
            } else if (ops[i].kind == Compositor::FilterOperation::DropShadow) {
                reach += blurReach(ops[i].values[2]);
            }
        }
        // The bound the layer's ink has too (FilterFunctions::inkRect).
        const float kMaxReach = 2048;
        reach = std::min(reach, kMaxReach);

        // A last drop-shadow() under the layer's own pixels is drawn from a
        // shadow of the layer's size, moved, and the layer over it: no
        // target spans the offset. Opacity, blending and masks apply to
        // both together, so those draw the whole result instead.
        size_t colors = 0;
        while (colors < count &&
               ops[colors].kind == Compositor::FilterOperation::ColorMatrix) {
            colors++;
        }
        const bool shadowApart =
            colors + 1 == count &&
            ops[colors].kind == Compositor::FilterOperation::DropShadow &&
            state.opacity == 1 && state.blendMode == BlendMode::Normal &&
            !m_maskCount && drawsColorFunctions(ops, colors);
        const float offsetX = shadowApart ? ops[colors].values[0] : 0;
        const float offsetY = shadowApart ? ops[colors].values[1] : 0;

        FilterPieces pieces;
        if (shadowApart) {
            // The shadow's pieces, unmoved: the layer grown by the blur.
            pieces.rects[pieces.count++] = dst;
            inflate(pieces.rects[0], reach);
        } else {
            pieces = filterPieces(dst, ops, count);
        }
        // Where the target is, seen from the unmoved shadow.
        auto region = [&](float slack) {
            const SkMatrix matrix = state.matrix;
            state.matrix.preTranslate(offsetX, offsetY);
            Unit::Rect r = filterRegion(dst, pieces, reach, slack, sx, sy);
            state.matrix = matrix;
            return r;
        };
        Unit::Rect needed = region(0);
        auto* context = m_compositorContext;
        // shortcut: past the budget the passes run at a lower resolution.
        // Only a long reach of blurs gets there, which hides it, or a large
        // layer under a perspective, which comes out softer; tile the passes
        // if that ever matters.
        const float budget = context->filterBudget();
        const float area = needed.width() * sx * needed.height() * sy;
        if (area > budget) {
            const float k = std::sqrt(budget / area);
            sx *= k;
            sy *= k;
            needed = region(0);
        }
        if (!needed.isEmpty()) {
            CompositorContextGL::FilterResult key;
            key.surfaceId = cs->m_surfaceId;
            key.version = cs->m_contentVersion;
            key.shadowOnly = shadowApart;
            key.scaleX = sx;
            key.scaleY = sy;
            key.region = Unit::Rect(needed.x() - dst.x(), needed.y() - dst.y(),
                                    needed.width(), needed.height());
            // Externally updated textures change without a new version.
            bool cacheable =
                (!cs->m_isEGLImageExternal || cs->m_isEGLBufferOwner) &&
                std::none_of(cs->m_textureFragments.begin(),
                             cs->m_textureFragments.end(),
                             [](const CanvasSurfaceTextureInfo::
                                    CanvasSurfaceTextureInfoFragment& f) {
                                 return f.sharedTexture;
                             });
            CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment image;
            image.srcWidth = image.srcHeight = 1;
            Unit::Rect imageRect;
            Optional<FBOState> transient;
            Optional<CompositorContextGL::FilterResult*> cached =
                cacheable ? context->findFilterResult(key, ops, count)
                          : Optional<CompositorContextGL::FilterResult*>();
            if (cached) {
                if (!cached.value()->passes.empty()) {
                    context->dropCachedFBOs(cached.value()->passes);
                    std::vector<GLuint>().swap(cached.value()->passes);
                }
                image.textureID = cached.value()->textureId;
                image.textureWidth = cached.value()->width;
                image.textureHeight = cached.value()->height;
                imageRect = cached.value()->region;
                imageRect.setX(imageRect.x() + dst.x());
                imageRect.setY(imageRect.y() + dst.y());
            } else {
                // Some room around what is shown, so a scroll does not make
                // it again every frame, while that fits the cache and the
                // content stays: targets as small as can be pass from frame
                // to frame through the FBO cache.
                const float kSlack = 256;
                imageRect = needed;
                if (cacheable && !context->hasOutdatedFilterResult(
                                     cs->m_surfaceId, cs->m_contentVersion)) {
                    Unit::Rect room = region(kSlack);
                    if (room.width() * sx * room.height() * sy <=
                        context->cacheBudget()) {
                        imageRect = room;
                    }
                }
                std::vector<GLuint> passes;
                m_passRecord = &passes;
                FBOState result = renderFilterRegion(
                    cs, dst, ops, count, shadowApart, imageRect, sx, sy);
                m_passRecord = nullptr;
                image.textureID = result.fboTex;
                image.textureWidth = result.textureSize.width();
                image.textureHeight = result.textureSize.height();
                key.region =
                    Unit::Rect(imageRect.x() - dst.x(), imageRect.y() - dst.y(),
                               imageRect.width(), imageRect.height());
                key.operations.assign(ops, ops + count);
                key.fboId = result.fboId;
                key.textureId = result.fboTex;
                key.width = image.textureWidth;
                key.height = image.textureHeight;
                key.passes = std::move(passes);
                if (!cacheable || !context->storeFilterResult(std::move(key))) {
                    transient = result;
                }
            }
            imageRect.setX(imageRect.x() + offsetX);
            imageRect.setY(imageRect.y() + offsetY);
            state.filterCount = 0;
            drawSurfaceTextures(cs, imageRect, &image);
            state.filterCount = count;
            if (transient) {
                putFilterPassToCache(transient.value());
            }
        }
        if (shadowApart) {
            // The layer over its shadow, through its color functions.
            state.filterCount = colors;
            drawSurfaceTextures(cs, dst, nullptr);
            state.filterCount = count;
        }
    }

    void drawTexture(
        CompositeLayerGL* cs, float position[8], GLuint textureID,
        GLenum textureKind, GLenum textureBindNumber, size_t textureWidth,
        size_t textureHeight, GLuint maskTextureID, float maskUV[6],
        GLuint secondMasks[SECOND_MASK_COUNT],
        float secondMaskUV[SECOND_MASK_COUNT][6],
        Optional<const float*> roundedClipPos = nullptr,
        const GLClipGeometry::RoundedRectClip* roundedClips = nullptr,
        int roundedClipCount = 0)
    {
        auto& lastState = m_state.back();
        if (lastState.filterCount) {
            STARFISH_ASSERT(!maskTextureID && !roundedClipCount);
            drawColorFilteredTexture(cs, position, textureID, textureKind);
            return;
        }
        bool isEGLImage = textureKind != GL_TEXTURE_2D;
        bool enableMask = maskTextureID != 0;

        // Analytic rounded-rect clip: clip the quad with per-fragment SDFs
        // instead of a mask texture. Works for both GL_TEXTURE_2D and
        // EGLImageExternal (video) textures via two otherwise-identical
        // shader programs (texShaderProgramRoundedClip[EGLImageExternal]).
        if (roundedClipPos && roundedClips && roundedClipCount > 0) {
            auto* cc = m_compositorContext;
            struct {
                GLint texPos, texIdx, position, clipPos, alpha, ref, offset,
                    half, radius, count;
            } loc;
            if (isEGLImage) {
                cc->texShaderProgramRoundedClipEGLImageExternal();
                loc = {
                    cc->m_texShaderProgramRoundedClipEGLImageExternalTexPos,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalTexIdx,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalPosition,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalClipPos,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalAlpha,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalRef,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalOffset,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalHalf,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalRadius,
                    cc->m_texShaderProgramRoundedClipEGLImageExternalCount
                };
            } else {
                cc->texShaderProgramRoundedClip();
                loc = { cc->m_texShaderProgramRoundedClipTexPos,
                        cc->m_texShaderProgramRoundedClipTexIdx,
                        cc->m_texShaderProgramRoundedClipPosition,
                        cc->m_texShaderProgramRoundedClipClipPos,
                        cc->m_texShaderProgramRoundedClipAlpha,
                        cc->m_texShaderProgramRoundedClipRef,
                        cc->m_texShaderProgramRoundedClipOffset,
                        cc->m_texShaderProgramRoundedClipHalf,
                        cc->m_texShaderProgramRoundedClipRadius,
                        cc->m_texShaderProgramRoundedClipCount };
            }
            gl()->activeTexture(GL_TEXTURE0);
            gl()->bindTexture(textureKind, textureID);

            gl()->enableVertexAttribArray(loc.texPos);
            gl()->enableVertexAttribArray(loc.texIdx);
            gl()->uniform2fv(loc.position, 4, position);
            gl()->uniform2fv(loc.clipPos, 4, roundedClipPos.value());

            // uClipRef = clips[0].center (subtracted in vertex stage, highp).
            // uClipOffset[i] = clips[i].center - clips[0].center (fragment).
            gl()->uniform2f(loc.ref, roundedClips[0].cx, roundedClips[0].cy);
            float offsets[GLClipGeometry::kMaxAnalyticRoundedClips * 2];
            float halves[GLClipGeometry::kMaxAnalyticRoundedClips * 2];
            float radii[GLClipGeometry::kMaxAnalyticRoundedClips];
            for (int i = 0; i < roundedClipCount; i++) {
                offsets[i * 2] = roundedClips[i].cx - roundedClips[0].cx;
                offsets[i * 2 + 1] = roundedClips[i].cy - roundedClips[0].cy;
                halves[i * 2] = roundedClips[i].hx;
                halves[i * 2 + 1] = roundedClips[i].hy;
                radii[i] = roundedClips[i].radius;
            }
            gl()->uniform2fv(loc.offset, roundedClipCount, offsets);
            gl()->uniform2fv(loc.half, roundedClipCount, halves);
            gl()->uniform1fv(loc.radius, roundedClipCount, radii);
            gl()->uniform1i(loc.count, roundedClipCount);

            float a = lastState.opacity;
            if (a != 1) {
                gl()->uniform1f(loc.alpha, a);
            }
            if (UNLIKELY(cs->flipY)) {
                cc->bindTexPos(loc.texPos, true);
            }
            gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
            checkError(gl());
            if (UNLIKELY(cs->flipY)) {
                cc->bindTexPos(loc.texPos, false);
            }
            if (a != 1) {
                gl()->uniform1f(loc.alpha, 1);
            }
            gl()->disableVertexAttribArray(loc.texPos);
            gl()->disableVertexAttribArray(loc.texIdx);
            return;
        }

        // Select appropriate shader program based on mask requirement
        if (isEGLImage) {
            // Our own TBM buffers are guarded by the frame fence before the CPU
            // writes them again; other external images (video frames) are
            // recycled by their producer, so the embedder still has to sync.
            if (!g_isOpenGLES3 || !cs->m_isEGLBufferOwner) {
                m_compositorContext->m_needsSync = true;
            }
            if (enableMask) {
                m_compositorContext->texShaderProgramEGLImageExternalWithMask();
            } else {
                m_compositorContext->texShaderProgramEGLImageExternal();
            }
        } else {
            if (enableMask) {
                m_compositorContext->texShaderProgramWithMask();
            } else {
                m_compositorContext->texShaderProgram();
            }
        }

        if (enableMask) {
            gl()->activeTexture(GL_TEXTURE1);
            gl()->bindTexture(GL_TEXTURE_2D, maskTextureID);
            bindSecondMasks(secondMasks);
        }

        gl()->activeTexture(GL_TEXTURE0);
        gl()->bindTexture(textureKind, textureID);

        GLint* positionPos;
        GLint* alphaPos;
        GLint* texPos;
        GLint* texIdx;
        GLint* maskUVUniform = nullptr;
        GLint* maskShearUniform = nullptr;
        GLint* secondMaskUVUniform = nullptr;
        GLint* secondMaskShearUniform = nullptr;
        GLint* secondMaskEnabledUniform = nullptr;

        float a = lastState.opacity;
        if (isEGLImage && enableMask) {
            positionPos =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskPosition;
            alphaPos = &m_compositorContext
                            ->m_texShaderProgramEGLImageExternalWithMaskAlpha;
            texPos = &m_compositorContext
                          ->m_texShaderProgramEGLImageExternalWithMaskTexPos;
            texIdx = &m_compositorContext
                          ->m_texShaderProgramEGLImageExternalWithMaskTexIdx;
            maskUVUniform =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskMaskUV;
            maskShearUniform =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskMaskShear;
            secondMaskUVUniform =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskSecondMaskUV;
            secondMaskShearUniform =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskSecondMaskShear;
            secondMaskEnabledUniform =
                &m_compositorContext
                     ->m_texShaderProgramEGLImageExternalWithMaskSecondMaskEnabled;
        } else if (isEGLImage) {
            positionPos = &m_compositorContext
                               ->m_texShaderProgramEGLImageExternalPosition;
            alphaPos =
                &m_compositorContext->m_texShaderProgramEGLImageExternalAlpha;
            texPos =
                &m_compositorContext->m_texShaderProgramEGLImageExternalTexPos;
            texIdx =
                &m_compositorContext->m_texShaderProgramEGLImageExternalTexIdx;
            STARFISH_ASSERT(!enableMask);
        } else if (enableMask) {
            positionPos =
                &m_compositorContext->m_texShaderProgramWithMaskPosition;
            alphaPos = &m_compositorContext->m_texShaderProgramWithMaskAlpha;
            texPos = &m_compositorContext->m_texShaderProgramWithMaskTexPos;
            texIdx = &m_compositorContext->m_texShaderProgramWithMaskTexIdx;
            maskUVUniform =
                &m_compositorContext->m_texShaderProgramWithMaskMaskUV;
            maskShearUniform =
                &m_compositorContext->m_texShaderProgramWithMaskMaskShear;
            secondMaskUVUniform =
                &m_compositorContext->m_texShaderProgramWithMaskSecondMaskUV;
            secondMaskShearUniform =
                &m_compositorContext->m_texShaderProgramWithMaskSecondMaskShear;
            secondMaskEnabledUniform =
                &m_compositorContext
                     ->m_texShaderProgramWithMaskSecondMaskEnabled;
        } else {
            positionPos = &m_compositorContext->m_texShaderProgramPosition;
            alphaPos = &m_compositorContext->m_texShaderProgramAlpha;
            texPos = &m_compositorContext->m_texShaderProgramTexPos;
            texIdx = &m_compositorContext->m_texShaderProgramTexIdx;
            STARFISH_ASSERT(!enableMask);
        }

        gl()->enableVertexAttribArray(*texPos);
        gl()->enableVertexAttribArray(*texIdx);

        gl()->uniform2fv(*positionPos, 4, position);

        if (a != 1) {
            gl()->uniform1f(*alphaPos, a);
        }

        if (enableMask) {
            gl()->uniform4f(*maskUVUniform, maskUV[0], maskUV[1], maskUV[2],
                            maskUV[3]);
            gl()->uniform2f(*maskShearUniform, maskUV[4], maskUV[5]);
            setSecondMaskUniforms(*secondMaskUVUniform, *secondMaskShearUniform,
                                  *secondMaskEnabledUniform, secondMasks,
                                  secondMaskUV);
        }

        if (UNLIKELY(cs->flipY)) {
            m_compositorContext->bindTexPos(*texPos, true);
        }

        gl()->drawArrays(GL_TRIANGLE_STRIP, 0, 4);
        checkError(gl());

        if (UNLIKELY(cs->flipY)) {
            m_compositorContext->bindTexPos(*texPos, false);
        }

        if (a != 1) {
            gl()->uniform1f(*alphaPos, 1);
        }

        gl()->disableVertexAttribArray(*texPos);
        gl()->disableVertexAttribArray(*texIdx);
    }

    Unit::Rect boundingRect(const Clipper2Lib::PathD& path)
    {
        double minX = 0, minY = 0, maxX = 0, maxY = 0;

        if (path.size()) {
            minX = path[0].x;
            minY = path[0].y;
            maxX = path[0].x;
            maxY = path[0].y;
        }

        for (size_t i = 1; i < path.size(); i++) {
            minX = std::min(path[i].x, minX);
            minY = std::min(path[i].y, minY);
            maxX = std::max(path[i].x, maxX);
            maxY = std::max(path[i].y, maxY);
        }

        return Unit::Rect(minX, minY, std::abs(maxX - minX),
                          std::abs(maxY - minY));
    }

    void computeTexturePosition(const Unit::Rect& dst, const SkMatrix& ctm,
                                const SkMatrix& screenMatrix,
                                size_t screenWidth, size_t screenHeight,
                                float (&position)[8],
                                Optional<float*> clipPos = nullptr)
    {
        float dest[4][2]; // 0(LT) 1(LB) 2(RT) 3(RB)
        dest[0][0] = dst.x();
        dest[0][1] = dst.y();
        dest[1][0] = dst.x();
        dest[1][1] = dst.maxY();
        dest[2][0] = dst.maxX();
        dest[2][1] = dst.y();
        dest[3][0] = dst.maxX();
        dest[3][1] = dst.maxY();

        mapPointsByMatrix(dest[0][0], dest[0][1], ctm);
        mapPointsByMatrix(dest[1][0], dest[1][1], ctm);
        mapPointsByMatrix(dest[2][0], dest[2][1], ctm);
        mapPointsByMatrix(dest[3][0], dest[3][1], ctm);

        // Logical-screen (post-ctm, pre-screenMatrix) corners for the analytic
        // rounded-rect clip SDF - same space as
        // state.clip().roundedRectClips[].
        if (clipPos) {
            float* cp = clipPos.value();
            for (int i = 0; i < 4; i++) {
                cp[i * 2] = dest[i][0];
                cp[i * 2 + 1] = dest[i][1];
            }
        }

        mapPointsByMatrix(dest[0][0], dest[0][1], screenMatrix);
        mapPointsByMatrix(dest[1][0], dest[1][1], screenMatrix);
        mapPointsByMatrix(dest[2][0], dest[2][1], screenMatrix);
        mapPointsByMatrix(dest[3][0], dest[3][1], screenMatrix);

        float hw = 2.f / screenWidth;
        float hh = -2.f / screenHeight;
        position[0] = dest[0][0] * hw - 1;
        position[1] = dest[0][1] * hh + 1;

        position[2] = dest[1][0] * hw - 1;
        position[3] = dest[1][1] * hh + 1;

        position[4] = dest[2][0] * hw - 1;
        position[5] = dest[2][1] * hh + 1;

        position[6] = dest[3][0] * hw - 1;
        position[7] = dest[3][1] * hh + 1;
    }

    virtual void addMaskSurface(CanvasSurface* maskSurface,
                                const SkMatrix& drawToMask, float maskWidth,
                                float maskHeight) override
    {
        STARFISH_ASSERT(m_maskCount < maxMaskSurfaces);
        m_masks[m_maskCount++] = {
            &static_cast<CanvasSurfaceGL*>(maskSurface)->layer(), drawToMask,
            maskWidth, maskHeight
        };
    }

    virtual void clearMaskSurfaces() override
    {
        m_maskCount = 0;
    }

    virtual void drawSurface(CanvasSurface* cs, const Unit::Rect& dst) override
    {
        auto& layer = static_cast<CanvasSurfaceGL*>(cs)->layer();
        if (m_recording) {
            m_recording->recordSurface(dst, m_state.back(), layer, m_masks,
                                       m_maskCount);
        } else {
            drawLayer(&layer, dst);
        }
    }

    void drawLayer(CompositeLayerGL* csGL, const Unit::Rect& dst)
    {
        INSTALL_PROFILE_TIMER("CompositorGL::drawSurface");
        auto& textureInfo = csGL->m_textureFragments;
        if (textureInfo.size() == 0) {
            return;
        }

        auto& lastState = m_state.back();
        if (lastState.blendMode == BlendMode::Overlay) {
            STARFISH_UNSUPPORTED("Overlay on a surface");
        }
        if (lastState.blendMode == BlendMode::Normal &&
            lastState.opacity == 0) {
            return;
        }

        // A textured blit cannot be proven to opaquely cover the screen, so
        // commit any deferred clear before it.
        flushPendingClear();

        if (!drawsColorFunctions(filterOperations(), lastState.filterCount)) {
            drawFilteredSurface(csGL, dst);
            return;
        }
        drawSurfaceTextures(csGL, dst, nullptr);
    }

    // Draws the surface's textures onto dst, or instead replacement: one
    // texture made from them, oriented like them.
    void drawSurfaceTextures(
        CompositeLayerGL* csGL, const Unit::Rect& dst,
        const CanvasSurfaceTextureInfo::CanvasSurfaceTextureInfoFragment*
            replacement)
    {
        auto& textureInfo = csGL->m_textureFragments;
        auto& lastState = m_state.back();
        bool scissorClippingEnabled = false;
        bool shouldSkipTexturePainting = false;
        Unit::Rect visibleArea =
            Unit::Rect(0, 0, screenWidth(), screenHeight());

        SkMatrix ctm = lastState.matrix;
        SkMatrix screenMatrix = m_screenMatrix;
        size_t screenWidth = this->screenWidth();
        size_t screenHeight = this->screenHeight();
        FBOState maskFBO;
        float maskUV[6] = { 0, 0, 1, 1, 0, 0 };

        float dest[4][2]; // 0(LT) 1(LB) 2(RT) 3(RB)
        dest[0][0] = dst.x();
        dest[0][1] = dst.y();
        mapPointsToLogicalScreen(dest[0][0], dest[0][1]);

        dest[1][0] = dst.x();
        dest[1][1] = dst.maxY();
        mapPointsToLogicalScreen(dest[1][0], dest[1][1]);

        dest[2][0] = dst.maxX();
        dest[2][1] = dst.y();
        mapPointsToLogicalScreen(dest[2][0], dest[2][1]);

        dest[3][0] = dst.maxX();
        dest[3][1] = dst.maxY();
        mapPointsToLogicalScreen(dest[3][0], dest[3][1]);

        // Analytic rounded-rect clip: the SDF shader clips each fragment to the
        // intersection of all tracked rounded rects; we scissor to their bbox
        // intersection, skipping the mask FBO entirely.
        bool activeClip = !m_maskCount && lastState.clip().roundedClipChainOk &&
                          lastState.clip().roundedRectClipCount > 0 &&
                          lastState.matrixStaysInRect;

        if (activeClip) {
            visibleArea = toRect(dest);
            for (int i = 0; i < lastState.clip().roundedRectClipCount; i++) {
                const auto& rr = lastState.clip().roundedRectClips[i];
                Unit::Rect rrBox(rr.cx - rr.hx, rr.cy - rr.hy, rr.hx * 2.f,
                                 rr.hy * 2.f);
                visibleArea.intersect(rrBox);
            }
            visibleArea.intersect(lastState.clipRect);
            shouldSkipTexturePainting = visibleArea.isEmpty();
            gl()->enable(GL_SCISSOR_TEST);
            scissor(visibleArea.x(), visibleArea.y(), visibleArea.width(),
                    visibleArea.height());
            scissorClippingEnabled = true;
        } else if (lastState.clip().abbreviatedClipPaths.size() == 0 &&
                   lastState.matrixStaysInRect) {
            visibleArea = toRect(dest);
            visibleArea.intersect(lastState.clipRect);
            shouldSkipTexturePainting = visibleArea.isEmpty();
            gl()->enable(GL_SCISSOR_TEST);
            scissor(visibleArea.x(), visibleArea.y(), visibleArea.width(),
                    visibleArea.height());
            scissorClippingEnabled = true;
        } else {
            visibleArea = Unit::Rect(0, 0, 0, 0);
            auto result = computeClippath(dest);
            if (result.size()) {
                if (isRectangleClipPath(result)) {
                    visibleArea = toRect(result[0]);
                    gl()->enable(GL_SCISSOR_TEST);
                    scissor(visibleArea.x(), visibleArea.y(),
                            visibleArea.width(), visibleArea.height());
                    scissorClippingEnabled = true;
                } else {
                    float screenDest[4][2];
                    screenDest[0][0] = 0;
                    screenDest[0][1] = 0;

                    screenDest[1][0] = 0;
                    screenDest[1][1] = screenHeight;

                    screenDest[2][0] = screenWidth;
                    screenDest[2][1] = 0;

                    screenDest[3][0] = screenWidth;
                    screenDest[3][1] = screenHeight;

                    Clipper2Lib::PathsD screenResult;
                    Clipper2Lib::RectD clipBound;
                    screenResult = computeClippath(screenDest);
                    clipBound = Clipper2Lib::GetBounds(screenResult);
                    visibleArea =
                        Unit::Rect(clipBound.left, clipBound.top,
                                   clipBound.Width(), clipBound.Height());
                    Unit::Rect pixelSnappedVisibleArea = visibleArea;
                    float nx = std::floor(pixelSnappedVisibleArea.x());
                    float ny = std::floor(pixelSnappedVisibleArea.y());

                    pixelSnappedVisibleArea.setWidth(
                        std::ceil(pixelSnappedVisibleArea.width() +
                                  pixelSnappedVisibleArea.x() - nx));
                    pixelSnappedVisibleArea.setHeight(
                        std::ceil(pixelSnappedVisibleArea.height() +
                                  pixelSnappedVisibleArea.y() - ny));
                    pixelSnappedVisibleArea.setX(nx);
                    pixelSnappedVisibleArea.setY(ny);
                    if (!visibleArea.isEmpty()) {
                        // Try to get mask texture from cache first
                        GLenum maskFormat = GL_RGBA;
                        if (m_compositorContext->m_useSingleChannelMasks) {
                            maskFormat = GL_RED;
                        }
                        GLuint cachedMaskTexture =
                            m_compositorContext->takeMaskTextureFromCache(
                                pixelSnappedVisibleArea.width(),
                                pixelSnappedVisibleArea.height(), maskFormat,
                                screenResult, visibleArea);

                        if (cachedMaskTexture) {
                            maskFBO.fboTex = cachedMaskTexture;
                            maskFBO.textureSize =
                                Unit::IntSize(pixelSnappedVisibleArea.width(),
                                              pixelSnappedVisibleArea.height());
                            maskFBO.fboId = 0;
                            maskFBO.viewport = LayoutRect();
                            maskFBO.textureFormat = maskFormat;
                        } else {
                            // Create mask texture using FBO
                            // Draw clipping polygon with white color to create
                            // alpha mask
                            auto rw = pixelSnappedVisibleArea.width();
                            auto rh = pixelSnappedVisibleArea.height();
                            auto fboViewport = LayoutRect(
                                0, rh - pixelSnappedVisibleArea.height(),
                                pixelSnappedVisibleArea.width(),
                                pixelSnappedVisibleArea.height());
                            pushFBOContext(rw, rh, fboViewport, maskFormat);

                            gl()->clearColor(0, 0, 0, 0);
                            gl()->clear(GL_COLOR_BUFFER_BIT);

                            // Translate clip paths to FBO coordinates
                            SkMatrix fboMatrix;
                            fboMatrix.reset();
                            fboMatrix.postTranslate(-visibleArea.x(),
                                                    -visibleArea.y());
                            drawTessellatedPolygon(
                                screenResult, Unit::Color(255, 255, 255, 255),
                                1.0f, true, &fboMatrix, visibleArea.width(),
                                visibleArea.height());

                            // Get the mask texture from FBO
                            maskFBO = popFBOContext(false);

                            if (maskFormat == GL_RED) {
                                // Set texture swizzle so that reading alpha
                                // channel returns red channel value
                                gl()->bindTexture(GL_TEXTURE_2D,
                                                  maskFBO.fboTex);
                                gl()->texParameteri(GL_TEXTURE_2D,
                                                    GL_TEXTURE_SWIZZLE_A,
                                                    GL_RED);
                                gl()->bindTexture(GL_TEXTURE_2D, 0);
                            }
                            gl()->deleteFramebuffers(1, &maskFBO.fboId);
                            m_compositorContext->putMaskTextureToCache(
                                maskFBO.fboTex, maskFBO.textureSize.width(),
                                maskFBO.textureSize.height(),
                                maskFBO.textureFormat, screenResult,
                                visibleArea);
                        }

                        auto clipArea = toRect(dest);
                        clipArea.intersect(lastState.clipRect);
                        gl()->enable(GL_SCISSOR_TEST);
                        scissor(clipArea.x(), clipArea.y(), clipArea.width(),
                                clipArea.height());
                        scissorClippingEnabled = true;
                    } else {
                        shouldSkipTexturePainting = true;
                    }
                }
            } else {
                shouldSkipTexturePainting = true;
            }
        }

        if (!shouldSkipTexturePainting) {
            auto useCSSMask = [&](const Unit::Rect& localDst,
                                  GLuint& primaryMask, float(&primaryUV)[6],
                                  GLuint(&secondMasks)[SECOND_MASK_COUNT],
                                  float(&secondUV)[SECOND_MASK_COUNT][6]) {
                int secondCount = 0;
                for (size_t maskIndex = 0; maskIndex < m_maskCount;
                     maskIndex++) {
                    auto* maskSurface = m_masks[maskIndex].surface;
                    const SkMatrix& maskMatrix = m_masks[maskIndex].drawToMask;
                    float maskWidth = m_masks[maskIndex].width;
                    float maskHeight = m_masks[maskIndex].height;
                    if (maskSurface->m_textureFragments.empty()) {
                        continue;
                    }
                    GLuint texture =
                        maskSurface->m_textureFragments[0].textureID;
                    gl()->bindTexture(GL_TEXTURE_2D, texture);
                    const float eps = 0.0001f;
                    bool oneToOne =
                        lastState.matrixStaysInRect &&
                        std::abs(maskMatrix.getScaleX() - 1) < eps &&
                        std::abs(maskMatrix.getScaleY() - 1) < eps &&
                        std::abs(maskMatrix.getSkewX()) < eps &&
                        std::abs(maskMatrix.getSkewY()) < eps &&
                        std::abs(maskWidth - maskSurface->m_bufferWidth) <
                            0.01f &&
                        std::abs(maskHeight - maskSurface->m_bufferHeight) <
                            0.01f;
                    GLenum filter = oneToOne ? GL_NEAREST : GL_LINEAR;
                    gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                        filter);
                    gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                                        filter);
                    // The texture position (tx, ty) in [0, 1] covers localDst,
                    // upside down for a flipped surface. maskMatrix maps that
                    // point to the mask owner's box; the shader computes
                    //   u = tx * uv[2] + uv[0] + ty * uv[4]
                    //   v = 1 - (ty * uv[3] + uv[1] + tx * uv[5])
                    // Cairo uploads the CSS mask with its top row at texture
                    // coordinate zero. The clip-path mask comes from an FBO and
                    // uses the opposite Y direction in the shader.
                    float x0 = localDst.x();
                    float y0 = localDst.y();
                    float w = localDst.width();
                    float h = localDst.height();
                    if (csGL->flipY) {
                        y0 += h;
                        h = -h;
                    }
                    const SkMatrix& m = maskMatrix;
                    float uConst = (m.getScaleX() * x0 + m.getSkewX() * y0 +
                                    m.getTranslateX()) /
                                   maskWidth;
                    float vConst = (m.getSkewY() * x0 + m.getScaleY() * y0 +
                                    m.getTranslateY()) /
                                   maskHeight;
                    float uv[6] = { uConst,
                                    1 - vConst,
                                    m.getScaleX() * w / maskWidth,
                                    -m.getScaleY() * h / maskHeight,
                                    m.getSkewX() * h / maskWidth,
                                    -m.getSkewY() * w / maskHeight };
                    if (primaryMask) {
                        secondMasks[secondCount] = texture;
                        for (int i = 0; i < 6; i++) {
                            secondUV[secondCount][i] = uv[i];
                        }
                        secondCount++;
                    } else {
                        primaryMask = texture;
                        for (int i = 0; i < 6; i++) {
                            primaryUV[i] = uv[i];
                        }
                    }
                }
            };
            if (!replacement && csGL->m_isEGLImageExternal) {
                float texPosition[8];
                float clipPosition[8];
                computeTexturePosition(dst, ctm, screenMatrix, screenWidth,
                                       screenHeight, texPosition,
                                       activeClip ? clipPosition : nullptr);
                GLuint primaryMask = maskFBO.fboTex;
                GLuint secondMasks[SECOND_MASK_COUNT] = {};
                float secondMaskUV[SECOND_MASK_COUNT][6] = {};
                useCSSMask(dst, primaryMask, maskUV, secondMasks, secondMaskUV);
                drawTexture(
                    csGL, texPosition, csGL->m_textureFragments[0].textureID,
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
                    GL_TEXTURE_2D, -1,
#else
                    GL_TEXTURE_EXTERNAL_OES, -1,
#endif
                    csGL->m_bufferWidth, csGL->m_bufferHeight, primaryMask,
                    maskUV, secondMasks, secondMaskUV,
                    activeClip ? clipPosition : nullptr,
                    activeClip ? lastState.clip().roundedRectClips : nullptr,
                    activeClip ? lastState.clip().roundedRectClipCount : 0);
            } else {
                size_t coveredRowsCount = 0;
                size_t i = 0;
                const size_t rows = replacement ? 1 : csGL->m_hTextureCount;
                const size_t cols = replacement ? 1 : csGL->m_wTextureCount;
                for (size_t y = 0; y < rows; y++) {
                    size_t coveredColsCount = 0;
                    for (size_t x = 0; x < cols; x++) {
                        const auto& fragment =
                            replacement ? *replacement : textureInfo[i];

                        if (fragment.textureID) {
                            size_t texureDataX = coveredColsCount;
                            size_t texureDataY = coveredRowsCount;
                            size_t texureDataWidth = fragment.textureWidth;
                            size_t texureDataHeight = fragment.textureHeight;

                            float newDest[4][2]; // 0(LT) 1(LB) 2(RT) 3(RB)

                            float oldW = dst.width();
                            float oldH = dst.height();
                            Unit::Rect newDst(oldW * fragment.srcX + dst.x(),
                                              oldH * fragment.srcY + dst.y(),
                                              oldW * fragment.srcWidth,
                                              oldH * fragment.srcHeight);

                            SkPoint pt;
                            pt = SkPoint::Make(newDst.x(), newDst.y());

                            ctm.mapPoints(&pt, 1);
                            newDest[0][0] = pt.x();
                            newDest[0][1] = pt.y();

                            pt = SkPoint::Make(newDst.x(), newDst.maxY());
                            ctm.mapPoints(&pt, 1);
                            newDest[1][0] = pt.x();
                            newDest[1][1] = pt.y();

                            pt = SkPoint::Make(newDst.maxX(), newDst.y());
                            ctm.mapPoints(&pt, 1);
                            newDest[2][0] = pt.x();
                            newDest[2][1] = pt.y();

                            pt = SkPoint::Make(newDst.maxX(), newDst.maxY());
                            ctm.mapPoints(&pt, 1);
                            newDest[3][0] = pt.x();
                            newDest[3][1] = pt.y();

                            float minX = newDest[0][0], minY = newDest[0][1],
                                  maxX = newDest[0][0], maxY = newDest[0][1];

                            for (size_t i = 1; i < 4; i++) {
                                minX = std::min(newDest[i][0], minX);
                                minY = std::min(newDest[i][1], minY);
                                maxX = std::max(newDest[i][0], maxX);
                                maxY = std::max(newDest[i][1], maxY);
                            }

                            Unit::Rect screenBoundingRect(
                                minX, minY, std::abs(maxX - minX),
                                std::abs(maxY - minY));

                            if (screenBoundingRect.intersects(visibleArea)) {
                                GLuint tid = (GLuint)fragment.textureID;
                                float texPosition[8];
                                float clipPosition[8];
                                computeTexturePosition(
                                    newDst, ctm, screenMatrix, screenWidth,
                                    screenHeight, texPosition,
                                    activeClip ? clipPosition : nullptr);

                                if (maskFBO.fboTex) {
                                    // The clip mask is in screen space. Map
                                    // the texture position (tx, ty) through
                                    // the tile's own corners, so a rotated
                                    // tile samples the clip along its edges
                                    // rather than its bounding box.
                                    float sx =
                                        1.f / maskFBO.textureSize.width();
                                    float sy =
                                        1.f / maskFBO.textureSize.height();
                                    bool flip = csGL->flipY;
                                    const float* origin =
                                        flip ? newDest[1] : newDest[0];
                                    const float* yEnd =
                                        flip ? newDest[0] : newDest[1];
                                    maskUV[0] =
                                        (origin[0] - visibleArea.x()) * sx;
                                    maskUV[1] =
                                        (origin[1] - visibleArea.y()) * sy;
                                    maskUV[2] =
                                        (newDest[2][0] - newDest[0][0]) * sx;
                                    maskUV[3] = (yEnd[1] - origin[1]) * sy;
                                    maskUV[4] = (yEnd[0] - origin[0]) * sx;
                                    maskUV[5] =
                                        (newDest[2][1] - newDest[0][1]) * sy;
                                }

                                GLuint primaryMask = maskFBO.fboTex;
                                GLuint secondMasks[SECOND_MASK_COUNT] = {};
                                float secondMaskUV[SECOND_MASK_COUNT][6] = {};
                                useCSSMask(newDst, primaryMask, maskUV,
                                           secondMasks, secondMaskUV);
                                drawTexture(
                                    csGL, texPosition, tid, GL_TEXTURE_2D,
                                    GL_TEXTURE0, texureDataWidth,
                                    texureDataHeight, primaryMask, maskUV,
                                    secondMasks, secondMaskUV,
                                    activeClip ? clipPosition : nullptr,
                                    activeClip
                                        ? lastState.clip().roundedRectClips
                                        : nullptr,
                                    activeClip
                                        ? lastState.clip().roundedRectClipCount
                                        : 0);
                            }
                        }
                        i++;
                        coveredColsCount += csGL->m_textureTileSize;
                    }

                    coveredRowsCount += csGL->m_textureTileSize;
                }
            }
        }

        if (scissorClippingEnabled) {
            if (m_pass.target && m_fboState.empty()) {
                setTargetScissor();
            } else {
                gl()->disable(GL_SCISSOR_TEST);
            }
        }
    }

    virtual void postMatrix(const SkMatrix& matrix) override
    {
        auto& lastState = m_state.back();
        lastState.matrix.preConcat(matrix);

        if (!lastState.matrix.rectStaysRect()) {
            lastState.matrixStaysInRect = false;
        }
    }

    SkMatrix currentTransformMatrix()
    {
        return m_state.back().matrix;
    }

    virtual void applyMatrixTo(LayoutLocation& lp) override
    {
        SkPoint point = SkPoint::Make((float)lp.x(), (float)lp.y());
        m_state.back().matrix.mapPoints(&point, 1);
        lp.setX(point.x());
        lp.setY(point.y());
    }

    virtual void applyMatrixTo(LayoutRect& lp) override
    {
        SkRect sss = SkRect::MakeXYWH(SkFloatToScalar((float)lp.x()),
                                      SkFloatToScalar((float)lp.y()),
                                      SkFloatToScalar((float)lp.width()),
                                      SkFloatToScalar((float)lp.height()));
        m_state.back().matrix.mapRect(&sss);
        sss.sort();
        lp.setX(sss.x());
        lp.setY(sss.y());
        lp.setWidth(sss.width());
        lp.setHeight(sss.height());
    }

    virtual void resetMatrixAndClip() override
    {
        auto& lastState = m_state.back();
        lastState.matrix = SkMatrix::I();
        lastState.matrixStaysInRect = true;
        lastState.clipRect = Unit::Rect(0, 0, screenWidth(), screenHeight());
        lastState.clearClip();
        lastState.computedPathCommands.reset();
        applyDevicePixelRatio();
    }

    virtual void resetClip()
    {
        auto& lastState = m_state.back();
        lastState.clipRect = Unit::Rect(0, 0, screenWidth(), screenHeight());
        lastState.clearClip();
        lastState.computedPathCommands.reset();
    }

    static void addToPath(Clipper2Lib::PathD& path, const SkMatrix& matrix,
                          float x, float y)
    {
        SkPoint pt = SkPoint::Make(x, y);
        matrix.mapPoints(&pt, 1);
        path.emplace_back(Clipper2Lib::PointD(pt.x(), pt.y()));
    }

    virtual void moveTo(float x, float y) override
    {
        addToPath(m_abbreviatedPath, m_state.back().matrix, x, y);
        m_pathCommands.push_back({ GLClipGeometry::PathCommand::Command::MoveTo,
                                   x,
                                   y,
                                   { 0, 0, 0 },
                                   m_state.back().matrix });
    }

    virtual void lineTo(float x, float y) override
    {
        addToPath(m_abbreviatedPath, m_state.back().matrix, x, y);
        m_pathCommands.push_back({ GLClipGeometry::PathCommand::Command::LineTo,
                                   x,
                                   y,
                                   { 0, 0, 0 },
                                   m_state.back().matrix });
    }

    virtual void arcNegative(double cx, double cy, double radius, double angle1,
                             double angle2) override
    {
        m_pathCommands.push_back(
            { GLClipGeometry::PathCommand::Command::ArcNegative,
              (float)cx,
              (float)cy,
              { (float)radius, (float)angle1, (float)angle2 },
              m_state.back().matrix });

        float angleDiff = angle2 - angle1;
        if (std::abs(angleDiff) >= M_PI * 2) {
            angleDiff = -M_PI * 2;
        } else {
            while (angleDiff > 0.0f) {
                angleDiff -= M_PI * 2;
            }
        }

        float scale = m_state.back().matrix.getScaleX() *
                      m_state.back().matrix.getScaleY();
        float arcLength = std::abs(radius * angleDiff * scale);
        size_t c = std::min(static_cast<size_t>(arcLength / 2.0f),
                            static_cast<size_t>(8));
        c = std::max(c, static_cast<size_t>(2));
        m_abbreviatedPath.reserve(m_abbreviatedPath.size() + c + 1);
        float step = 1.0f / static_cast<float>(c);
        for (size_t i = 0; i <= c; i++) {
            float t = i * step;
            float a = angle1 + angleDiff * t;
            float dx = cos(a);
            float dy = sin(a);
            float x = cx + dx * radius;
            float y = cy + dy * radius;
            addToPath(m_abbreviatedPath, m_state.back().matrix, x, y);
        }
    }
    // Decide PURELY from geometry whether a clip path is an axis-aligned
    // rounded rectangle, and if so recover its center/half-size/radius (all in
    // the path's own space). This is independent of how the path was built
    // (arcs, beziers, line segments) - it estimates the corner radius from the
    // 45-degree diagonal extreme of each corner and then VERIFIES every point
    // lies on that rounded-rect boundary (rounded-box SDF ~ 0). A rotated,
    // sheared, elliptical, or non-rectangular shape fails the verification and
    // falls back to the mask path. `path` is the clip outline already mapped to
    // logical-screen space.
    bool detectRoundedRectClip(const Clipper2Lib::PathD& path,
                               GLClipGeometry::RoundedRectClip& out)
    {
        const size_t n = path.size();
        if (n < 8) { // a rounded rect tessellates to clearly more than this
            return false;
        }

        double minX = path[0].x, minY = path[0].y;
        double maxX = path[0].x, maxY = path[0].y;
        for (const auto& p : path) {
            minX = std::min(minX, p.x);
            minY = std::min(minY, p.y);
            maxX = std::max(maxX, p.x);
            maxY = std::max(maxY, p.y);
        }
        double cx = (minX + maxX) * 0.5;
        double cy = (minY + maxY) * 0.5;
        double hx = (maxX - minX) * 0.5;
        double hy = (maxY - minY) * 0.5;
        if (hx <= 0.5 || hy <= 0.5) {
            return false;
        }

        // Farthest extent of each corner along its diagonal. For a rounded rect
        // the (1,1) extreme sits on the corner arc at 45 degrees:
        //   max(px+py) = hx + hy - r*(2 - sqrt2)  =>  r = (hx+hy - s)/(2-sqrt2)
        double spp = -1e30, spm = -1e30, smp = -1e30, smm = -1e30;
        for (const auto& p : path) {
            double px = p.x - cx, py = p.y - cy;
            spp = std::max(spp, px + py);
            spm = std::max(spm, px - py);
            smp = std::max(smp, -px + py);
            smm = std::max(smm, -px - py);
        }
        const double k = 2.0 - std::sqrt(2.0);
        double rEst[4] = { (hx + hy - spp) / k, (hx + hy - spm) / k,
                           (hx + hy - smp) / k, (hx + hy - smm) / k };
        double r = (rEst[0] + rEst[1] + rEst[2] + rEst[3]) * 0.25;
        double rmax = std::min(hx, hy);
        if (r < -1.0 || r > rmax + 1.0) {
            return false;
        }
        r = std::max(0.0, std::min(r, rmax));

        // All four corners must agree (symmetric, circular corners).
        double agreeTol = std::max(1.5, 0.15 * r);
        for (int i = 0; i < 4; i++) {
            if (std::abs(rEst[i] - r) > agreeTol) {
                return false;
            }
        }

        // Verify: every boundary point must lie on the rounded-rect outline.
        // (Coarse arc tessellation sits slightly inside the true arc, so allow
        // a small tolerance; the shader still renders the exact rounded rect.)
        double vtol = std::max(2.0, 0.15 * r + 1.0);
        for (const auto& p : path) {
            double px = std::abs(p.x - cx);
            double py = std::abs(p.y - cy);
            double qx = px - hx + r;
            double qy = py - hy + r;
            double outside = std::sqrt(std::max(qx, 0.0) * std::max(qx, 0.0) +
                                       std::max(qy, 0.0) * std::max(qy, 0.0));
            double sd = std::min(std::max(qx, qy), 0.0) + outside - r;
            if (std::abs(sd) > vtol) {
                return false;
            }
        }

        out.cx = (float)cx;
        out.cy = (float)cy;
        out.hx = (float)hx;
        out.hy = (float)hy;
        out.radius = (float)r;
        return true;
    }

    // True if rounded rect 'inner' is contained in 'outer' (both axis-aligned,
    // logical-screen space). Samples inner's corner arcs against outer's SDF;
    // straight edges between corners are covered by convexity. Lets a chain of
    // nested rounded clips be reduced to its innermost rect.
    static bool roundedRectInside(const GLClipGeometry::RoundedRectClip& outer,
                                  const GLClipGeometry::RoundedRectClip& inner)
    {
        auto sdOuter = [&](float x, float y) -> float {
            float qx = std::abs(x - outer.cx) - outer.hx + outer.radius;
            float qy = std::abs(y - outer.cy) - outer.hy + outer.radius;
            float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
            return std::min(std::max(qx, qy), 0.f) +
                   std::sqrt(ox * ox + oy * oy) - outer.radius;
        };
        const float tol = 0.75f; // sub-pixel slack
        const float sgn[4][2] = { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
        for (int c = 0; c < 4; c++) {
            float ccx = inner.cx + sgn[c][0] * (inner.hx - inner.radius);
            float ccy = inner.cy + sgn[c][1] * (inner.hy - inner.radius);
            for (int k = 0; k <= 4; k++) {
                float ang = (float)k * (1.5707963f / 4.f); // 0..pi/2
                float px = ccx + sgn[c][0] * inner.radius * std::cos(ang);
                float py = ccy + sgn[c][1] * inner.radius * std::sin(ang);
                if (sdOuter(px, py) > tol) {
                    return false;
                }
            }
        }
        return true;
    }

    virtual void setFillRule(bool nonZero) override
    {
        m_fillRuleNonZero = nonZero;
    }

    virtual void clipPath() override
    {
        auto& lastState = m_state.back();
        if (m_abbreviatedPath.size()) {
            auto& clip = lastState.editClip();
            // Track rounded-rect clips for the analytic SDF shader path.
            // Nested clips (one contained in the other) are compressed: the
            // outer is discarded, keeping only the inner. Non-nested clips are
            // appended up to kMaxAnalyticRoundedClips; overflow breaks the
            // chain and forces the mask-FBO path.
            GLClipGeometry::RoundedRectClip rr;
            bool detected = detectRoundedRectClip(m_abbreviatedPath, rr);
            if (!clip.roundedClipChainOk) {
                // already on the mask path; nothing more to track
            } else if (!detected) {
                clip.roundedClipChainOk = false;
            } else {
                // Try nesting compression: if new and an existing clip are
                // nested, keep the inner (tighter) one and discard the outer.
                bool compressed = false;
                for (int i = 0; i < clip.roundedRectClipCount; i++) {
                    const auto& cur = clip.roundedRectClips[i];
                    bool newIsSmaller = rr.hx * rr.hy <= cur.hx * cur.hy;
                    const auto& inner = newIsSmaller ? rr : cur;
                    const auto& outer = newIsSmaller ? cur : rr;
                    if (roundedRectInside(outer, inner)) {
                        clip.roundedRectClips[i] = inner;
                        compressed = true;
                        break;
                    }
                }
                if (!compressed) {
                    if (clip.roundedRectClipCount <
                        GLClipGeometry::kMaxAnalyticRoundedClips) {
                        clip.roundedRectClips[clip.roundedRectClipCount++] = rr;
                    } else {
                        clip.roundedClipChainOk = false;
                    }
                }
            }
            clip.abbreviatedClipPaths.push_back(std::move(m_abbreviatedPath));
            if (!m_fillRuleNonZero) {
                m_pathCommands.insert(
                    m_pathCommands.begin(),
                    { GLClipGeometry::PathCommand::Command::EvenOdd,
                      0,
                      0,
                      { 0, 0, 0 },
                      SkMatrix::I() });
            }
            clip.pathCommands.push_back(std::move(m_pathCommands));
            lastState.computedPathCommands = Optional<Clipper2Lib::PathsD>();
        }
    }

    virtual void enableFilterEffect(const FilterOperation* operations,
                                    size_t count) override
    {
        auto& state = m_state.back();
        state.filterBegin = m_filterOperations.size();
        for (size_t i = 0; i < count; i++) {
            const FilterOperation& op = operations[i];
            if (m_filterOperations.size() > state.filterBegin &&
                foldColorMatrix(m_filterOperations.back(), op)) {
                continue;
            }
            m_filterOperations.push_back(op);
        }
        state.filterCount = m_filterOperations.size() - state.filterBegin;
    }

    // Folds op into the color matrix before it, into, when one matrix makes
    // the same image: each filter primitive clamps its result (Filter
    // Effects 1), so only when into never leaves [0, 1].
    static bool foldColorMatrix(FilterOperation& into,
                                const FilterOperation& op)
    {
        if (into.kind != FilterOperation::ColorMatrix ||
            op.kind != FilterOperation::ColorMatrix) {
            return false;
        }
        const float* a = into.values;
        for (size_t r = 0; r < 4; r++) {
            float low = a[r * 5 + 4];
            float high = low;
            for (size_t c = 0; c < 4; c++) {
                (a[r * 5 + c] < 0 ? low : high) += a[r * 5 + c];
            }
            // Allows for the rounding of rows that sum to 1.
            const float kEpsilon = 1e-5f;
            if (low < -kEpsilon || high > 1 + kEpsilon) {
                return false;
            }
        }
        const float* b = op.values;
        float m[20];
        for (size_t r = 0; r < 4; r++) {
            for (size_t c = 0; c < 5; c++) {
                float v = c == 4 ? b[r * 5 + 4] : 0;
                for (size_t k = 0; k < 4; k++) {
                    v += b[r * 5 + k] * a[k * 5 + c];
                }
                m[r * 5 + c] = v;
            }
        }
        std::copy(m, m + 20, into.values);
        return true;
    }

    void pushFBOContext(size_t width, size_t height, LayoutRect viewport,
                        GLenum textureFormat = GL_RGBA)
    {
        m_seenFBOUsage = true;

        if (!m_gotBaseFBORBOId) {
            m_gotBaseFBORBOId = true;
            GLint fbo = 0, rbo = 0;
            gl()->getIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
            gl()->getIntegerv(GL_RENDERBUFFER_BINDING, &rbo);
            m_baseFBOId = static_cast<GLuint>(fbo);
            m_baseRBOId = static_cast<GLuint>(rbo);
        }

        FBOState newFBOState;
        if (m_pass.target) {
            newFBOState.restoreScissor = gl()->isEnabled(GL_SCISSOR_TEST);
            if (newFBOState.restoreScissor) {
                gl()->getIntegerv(GL_SCISSOR_BOX, newFBOState.scissor);
                gl()->disable(GL_SCISSOR_TEST);
            }
        }
        newFBOState.textureFormat = textureFormat;
        newFBOState.textureSize = Unit::IntSize(width, height);

        CompositorContextGL::FBOCacheEntry cachedFBO;
        bool tookFromFBOCache = m_compositorContext->takeFBOFromCache(
            width, height, textureFormat, cachedFBO);

        if (tookFromFBOCache) {
            newFBOState.fboId = cachedFBO.fboId;
            newFBOState.fboTex = cachedFBO.textureId;

            gl()->bindFramebuffer(GL_FRAMEBUFFER, newFBOState.fboId);
            checkError(gl());
        } else {
            gl()->genFramebuffers(1, &newFBOState.fboId);
            checkError(gl());

            bool tookFromCache = true;
            newFBOState.fboTex =
                m_compositorContext->takeGenericTextureFromCache(width, height,
                                                                 textureFormat);
            if (newFBOState.fboTex == 0) {
                gl()->genTextures(1, &newFBOState.fboTex);
                tookFromCache = false;
                checkError(gl());
            }

            gl()->bindFramebuffer(GL_FRAMEBUFFER, newFBOState.fboId);
            checkError(gl());

            if (!tookFromCache) {
                gl()->bindTexture(GL_TEXTURE_2D, newFBOState.fboTex);
                checkError(gl());
                gl()->texImage2D(
                    GL_TEXTURE_2D, 0,
                    textureFormat == GL_RED ? GL_R8 : textureFormat, width,
                    height, 0, textureFormat, GL_UNSIGNED_BYTE, nullptr);
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                                    GL_CLAMP_TO_EDGE);
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                                    GL_CLAMP_TO_EDGE);
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                                    GL_LINEAR);
                gl()->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                                    GL_LINEAR);
                checkError(gl());
                gl()->bindTexture(GL_TEXTURE_2D, 0);
            }

            gl()->framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                       GL_TEXTURE_2D, newFBOState.fboTex, 0);
            checkError(gl());
        }

        if (m_pass.target) {
            m_compositorContext->updateHostColor();
        }
        newFBOState.viewport = viewport;
        gl()->viewport(viewport.x(), viewport.y(), viewport.width(),
                       viewport.height());

        m_fboState.push_back(newFBOState);
    }

    FBOState popFBOContext(bool putFBOToCache = true) // returns texture
    {
        FBOState lastState = m_fboState.back();
        m_fboState.pop_back();

        if (m_fboState.size()) {
            auto& s = m_fboState.back();
            gl()->bindFramebuffer(GL_FRAMEBUFFER, s.fboId);

            gl()->viewport(s.viewport.x(), s.viewport.y(), s.viewport.width(),
                           s.viewport.height());
        } else {
            if (m_baseRBOId) {
                gl()->bindRenderbuffer(GL_RENDERBUFFER, m_baseRBOId);
            }
            gl()->bindFramebuffer(GL_FRAMEBUFFER, m_baseFBOId);
            setViewport();
        }

        if (putFBOToCache) {
            m_compositorContext->putFBOToCache(
                lastState.fboId, lastState.fboTex,
                lastState.textureSize.width(), lastState.textureSize.height(),
                lastState.textureFormat);
        }
        if (m_pass.target) {
            if (lastState.restoreScissor) {
                gl()->enable(GL_SCISSOR_TEST);
                gl()->scissor(lastState.scissor[0], lastState.scissor[1],
                              lastState.scissor[2], lastState.scissor[3]);
            } else {
                gl()->disable(GL_SCISSOR_TEST);
            }
        }
        return lastState;
    }

    // A target the size of the input for one filter pass, which draw()
    // paints. It stays out of the FBO cache until putFilterPassToCache(): a
    // pass after it would take it while it is still read.
    template <typename Draw>
    FBOState drawFilterPass(size_t width, size_t height, const Draw& draw)
    {
        pushFBOContext(width, height, LayoutRect(0, 0, width, height));
        gl()->clearColor(0, 0, 0, 0);
        gl()->clear(GL_COLOR_BUFFER_BIT);
        draw();
        return popFBOContext(false);
    }

    void putFilterPassToCache(const FBOState& pass)
    {
        if (m_passRecord) {
            m_passRecord->push_back(pass.fboId);
        }
        m_compositorContext->putFBOToCache(
            pass.fboId, pass.fboTex, pass.textureSize.width(),
            pass.textureSize.height(), pass.textureFormat);
    }

protected:
    bool m_seenFBOUsage;
    bool m_gotBaseFBORBOId;
    float m_globalScale;
    size_t m_screenWidth;
    size_t m_screenHeight;
    GLPass m_pass;
    CompositorContextGL* m_compositorContext;
    std::vector<CompositorImplGLState> m_state;
    std::vector<FBOState> m_fboState;
    // The filter lists of this pass; states point into it.
    std::vector<Compositor::FilterOperation> m_filterOperations;
    // Collects the pass targets of the filtered image being made.
    std::vector<GLuint>* m_passRecord = nullptr;
    GLuint m_baseFBOId;
    GLuint m_baseRBOId;
    // A clip-path mask takes the primary slot and pushes every CSS mask into
    // the second one.
    static_assert(maxMaskSurfaces <= SECOND_MASK_COUNT,
                  "the second mask slot must fit every CSS mask");
    LayerMask m_masks[maxMaskSurfaces];
    size_t m_maskCount;

    friend class RecordedGLFrame;
    std::unique_ptr<RecordedGLFrame> m_recording;
    Optional<Renderer*> m_recordingRenderer;

    Clipper2Lib::PathD m_abbreviatedPath;
    std::vector<GLClipGeometry::PathCommand> m_pathCommands;
    bool m_fillRuleNonZero = true;
    SkMatrix m_screenMatrix;

    // Lazy full-screen clear: clearColor() defers the glClear; it is dropped if
    // the next screen op is a full-screen opaque rect that fully covers it
    // (the clear would be redundant), otherwise flushed before that op. Only
    // ever a default-framebuffer clear (FBO clears use gl()->clear directly).
    bool m_pendingClear;
    Unit::Color m_pendingClearColor;
};

namespace {

    void initializeReplayContext(CompositorContextGL& context, bool isGLES3)
    {
        context.gl()->getIntegerv(GL_MAX_TEXTURE_SIZE,
                                  &context.m_maxTextureSize);
        context.m_useSingleChannelMasks = isGLES3;
        context.initializeBuffers();
    }

    struct GLReplayResourceState {
        // Keep the GLES entry points alive independently of the producing view.
        explicit GLReplayResourceState(Renderer& renderer)
            : api(GL::createGeneric(&renderer))
            , context(std::make_unique<CompositorContextGL>(api.get()))
        {
        }

        ~GLReplayResourceState()
        {
            if (context) {
                // These handles may refer to a lost context.
                context->abandonGLResources();
            }
        }

        std::unique_ptr<GL> api;
        std::unique_ptr<CompositorContextGL> context;
    };

} // namespace

void RecordedGLFrame::replay(std::vector<Compositor::FilterOperation>&& filters,
                             Renderer& renderer, GLReplayStorage* resources)
{
    const bool canSwizzle = currentGLMajorVersion(m_pass.api) >= 3;
    const std::array<GLint, 4> identity = { GL_RED, GL_GREEN, GL_BLUE,
                                            GL_ALPHA };
    const GLenum channels[] = { GL_TEXTURE_SWIZZLE_R, GL_TEXTURE_SWIZZLE_G,
                                GL_TEXTURE_SWIZZLE_B, GL_TEXTURE_SWIZZLE_A };
    for (auto& entry : m_textures) {
        auto& texture = entry.second;
        if (!texture.import || !(texture.name = texture.import())) {
            return;
        }
        if (texture.swizzle != identity) {
            if (!canSwizzle) {
                STARFISH_LOG_ERROR("Recorded texture swizzle requires GLES 3");
                return;
            }
            GLint previous = 0;
            m_pass.api->getIntegerv(GL_TEXTURE_BINDING_2D, &previous);
            m_pass.api->bindTexture(GL_TEXTURE_2D, texture.name);
            for (size_t i = 0; i < texture.swizzle.size(); ++i) {
                m_pass.api->texParameteri(GL_TEXTURE_2D, channels[i],
                                          texture.swizzle[i]);
            }
            m_pass.api->bindTexture(GL_TEXTURE_2D, previous);
        }
    }
    if (!m_textures.empty()) {
        for (auto& layer : m_layers) {
            for (auto& fragment : layer.m_textureFragments) {
                if (fragment.textureID) {
                    fragment.textureID = m_textures.at(fragment.textureID).name;
                }
            }
        }
    }
    m_pass.api->bindFramebuffer(GL_FRAMEBUFFER,
                                m_pass.target.value().framebuffer);
    if (!resources) {
        CompositorContextGL context(m_pass.api);
        initializeReplayContext(context, canSwizzle);
        play(context, std::move(filters));
        return;
    }

    if (!resources->state) {
        auto state = std::make_shared<GLReplayResourceState>(renderer);
        initializeReplayContext(*state->context, canSwizzle);
        resources->state = std::move(state);
        resources->release = [](void* state) {
            static_cast<GLReplayResourceState*>(state)->context.reset();
        };
    } else {
        // The host can change GL state between passes on this context.
        static_cast<GLReplayResourceState*>(resources->state.get())
            ->context->initializeDrawState();
    }

    auto& context =
        *static_cast<GLReplayResourceState*>(resources->state.get())->context;
    // Drop allocations from the old budget when a resize changes it.
    if (context.m_screenPixels != m_pass.width * m_pass.height) {
        context.cleanUpFBOCache();
        context.cleanUpMaskTextureCache();
    }
    play(context, std::move(filters));
    // A subsequent replay can run on another context in the share group.
    // Filter results also own framebuffer names local to this context.
    context.cleanUpFBOCache();
    context.cleanUpTextureCache();
}

void RecordedGLFrame::play(CompositorContextGL& context,
                           std::vector<Compositor::FilterOperation>&& filters)
{
    if (m_capturePixels && m_pass.target) {
        capturePage(context, filters);
    }
    drawPass(m_pass, context, filters);
    if (m_capturePixels && !m_pass.target) {
        readPixels();
    }
}

void RecordedGLFrame::readPixels()
{
    auto* gl = m_pass.api;
    if (!m_pass.width || !m_pass.height ||
        m_pass.width > SIZE_MAX / 4 / m_pass.height) {
        m_capturePixels->clear();
        return;
    }
    const bool es3 = currentGLMajorVersion(gl) >= 3;
    GLint alignment = 0, rowLength = 0, skipRows = 0, skipPixels = 0,
          buffer = 0;
    gl->getIntegerv(GL_PACK_ALIGNMENT, &alignment);
    gl->pixelStorei(GL_PACK_ALIGNMENT, 1);
    if (es3) {
        gl->getIntegerv(GL_PACK_ROW_LENGTH, &rowLength);
        gl->getIntegerv(GL_PACK_SKIP_ROWS, &skipRows);
        gl->getIntegerv(GL_PACK_SKIP_PIXELS, &skipPixels);
        gl->getIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
        gl->pixelStorei(GL_PACK_ROW_LENGTH, 0);
        gl->pixelStorei(GL_PACK_SKIP_ROWS, 0);
        gl->pixelStorei(GL_PACK_SKIP_PIXELS, 0);
        gl->bindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    m_capturePixels->resize(m_pass.width * m_pass.height * 4);
    gl->readPixels(0, 0, m_pass.width, m_pass.height, GL_RGBA, GL_UNSIGNED_BYTE,
                   m_capturePixels->data());
    if (es3) {
        gl->bindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
        gl->pixelStorei(GL_PACK_ROW_LENGTH, rowLength);
        gl->pixelStorei(GL_PACK_SKIP_ROWS, skipRows);
        gl->pixelStorei(GL_PACK_SKIP_PIXELS, skipPixels);
    }
    gl->pixelStorei(GL_PACK_ALIGNMENT, alignment);
}

void RecordedGLFrame::capturePage(
    CompositorContextGL& context,
    std::vector<Compositor::FilterOperation>& filters)
{
    // The host target can contain other views. Replay the page alone, using
    // the same imported textures, before presenting the normal host pass.
    auto* gl = m_pass.api;
    GLuint texture = 0, framebuffer = 0;
    GLint previousTexture = 0;
    gl->getIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    gl->genTextures(1, &texture);
    gl->bindTexture(GL_TEXTURE_2D, texture);
    gl->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->texParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // A null upload pointer denotes a byte offset when an unpack PBO is bound.
    GLint unpackBuffer = 0;
    if (currentGLMajorVersion(gl) >= 3) {
        gl->getIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
        if (unpackBuffer) {
            gl->bindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        }
    }
    gl->texImage2D(GL_TEXTURE_2D, 0, GL_RGBA, m_pass.width, m_pass.height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    if (unpackBuffer) {
        gl->bindBuffer(GL_PIXEL_UNPACK_BUFFER, unpackBuffer);
    }
    gl->genFramebuffers(1, &framebuffer);
    if (framebuffer && texture) {
        gl->bindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        gl->framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                 GL_TEXTURE_2D, texture, 0);
        if (gl->checkFramebufferStatus(GL_FRAMEBUFFER) ==
            GL_FRAMEBUFFER_COMPLETE) {
            GLPass page = m_pass;
            page.target.reset();
            page.matrix = TransformationMatrix::identityMatrix();
            gl->disable(GL_SCISSOR_TEST);
            gl->clearColor(0, 0, 0, 0);
            gl->clear(GL_COLOR_BUFFER_BIT);
            drawPass(page, context, filters);
            readPixels();
        }
    }
    gl->bindFramebuffer(GL_FRAMEBUFFER, m_pass.target.value().framebuffer);
    gl->bindTexture(GL_TEXTURE_2D, previousTexture);
    gl->deleteFramebuffers(1, &framebuffer);
    gl->deleteTextures(1, &texture);
}

void RecordedGLFrame::drawPass(
    const GLPass& pass, CompositorContextGL& context,
    std::vector<Compositor::FilterOperation>& filters)
{
    CompositorImplGL output(pass, &context);
    output.m_filterOperations = std::move(filters);
    CompositorImplGL::PolygonBatch polygonBatch;
    Optional<BlendMode> blendMode;
    for (auto& draw : m_draws) {
        if (draw.covered) {
            continue;
        }
        // These fills share a shader and blend mode. Flush before another
        // operation can change the target or draw over the queued geometry.
        const bool batchPolygon = draw.operation == GLOperation::Rect &&
                                  draw.state.blendMode == BlendMode::Normal &&
                                  !draw.state.matrixStaysInRect;
        if (!batchPolygon) {
            output.flushPolygonBatch(polygonBatch);
        }
        auto& state = output.m_state.back();
        // A computed intersection includes both the path and the scissor.
        if (state.computedPathCommands &&
            (&state.clip() != &draw.state.clip() ||
             !(state.clipRect == draw.state.clipRect))) {
            state.computedPathCommands.reset();
        }
        static_cast<GLDrawState&>(state) = draw.state;
        if (pass.target) {
            state.opacity *= pass.target.value().opacity;
        }
        if (!blendMode || blendMode.value() != state.blendMode) {
            output.updateBlendMode();
            blendMode = state.blendMode;
        }
        output.m_maskCount = 0;
        for (const auto& mask : draw.masks) {
            output.m_masks[output.m_maskCount++] = { &layerAt(mask.layer),
                                                     mask.matrix, mask.width,
                                                     mask.height };
        }
        switch (draw.operation) {
        case GLOperation::Clear:
            output.clearColor(draw.color);
            break;
        case GLOperation::Rect:
            output.drawRect(draw.rect, batchPolygon ? &polygonBatch : nullptr);
            break;
        case GLOperation::Hole:
            output.punchHole(draw.rect);
            break;
        case GLOperation::Surface:
            output.drawLayer(&layerAt(draw.layer), draw.rect);
            break;
        }
    }
    output.flushPolygonBatch(polygonBatch);
    filters = std::move(output.m_filterOperations);
}

Compositor* CompositorFactory::create3dGl(WebView* webView,
                                          CompositorContext* ctx)
{
    auto* renderer = webView->renderer();
    renderer->waitForReplayReads();
    renderer->makeCurrent();
    GLPass pass{ renderer->gl(),
                 renderer->width(),
                 renderer->height(),
                 webView->screenInfo().devicePixelRatio,
                 webView->glCompositorScale(),
                 renderer->screenMatrix(),
                 renderer->externalGLRenderTarget() };
    return new CompositorImplGL(pass, static_cast<CompositorContextGL*>(ctx),
                                renderer);
}

Compositor* CompositorFactory::create2dGl(WebView* webView,
                                          CompositorContext* ctx,
                                          CanvasSurface* surface)
{
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

bool CompositorFactory::supportsFilterEffectGl(size_t textureWidth,
                                               size_t textureHeight)
{
    if (g_needsRGBShuffle) {
        return false;
    }
    if (textureWidth > g_maxTextureSize || textureHeight > g_maxTextureSize) {
        return false;
    }
    return true;
}

#if defined(STARFISH_ENABLE_TEST)
#if defined(PORT_CANVAS_BACKEND_CAIRO)

// Dump OpenGL texture to PNG file for debugging
// This function reads texture data using FBO and saves it as PNG
// Parameters:
//   gl - GL interface pointer
//   textureId - OpenGL texture ID to dump
//   width - texture width
//   height - texture height
//   path - output PNG file path
//   textureTarget - GL_TEXTURE_2D or GL_TEXTURE_EXTERNAL_OES (default:
//   GL_TEXTURE_2D)
void dumpTextureToPNG(GL* gl, GLuint textureId, int width, int height,
                      const char* path, GLenum textureTarget)
{
    if (!gl || !textureId || !path || width <= 0 || height <= 0) {
        STARFISH_LOG_ERROR("dumpTextureToPNG: Invalid parameters");
        return;
    }

    STARFISH_LOG_DEBUG("dumpTextureToPNG: textureId=%u, size=%dx%d, path=%s",
                       textureId, width, height, path);

    // Save current FBO and texture bindings
    GLint oldFBO = 0;
    GLint oldTexture = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFBO);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);

    // Create FBO for reading texture
    GLuint fbo = 0;
    gl->genFramebuffers(1, &fbo);
    gl->bindFramebuffer(GL_FRAMEBUFFER, fbo);

    // Attach texture to FBO
    gl->framebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             textureTarget, textureId, 0);

    // Check framebuffer status
    GLenum status = gl->checkFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        STARFISH_LOG_ERROR(
            "dumpTextureToPNG: Framebuffer not complete, status=0x%x", status);
        gl->bindFramebuffer(GL_FRAMEBUFFER, oldFBO);
        gl->deleteFramebuffers(1, &fbo);
        return;
    }

    // Wait for all GL operations to complete
    gl->finish();

    // Allocate buffer for texture data
    int rowLength = width * 4;
    int dataLength = rowLength * height;
    uint8_t* buffer = new uint8_t[dataLength];

    // Set pixel alignment
    gl->pixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl->pixelStorei(GL_PACK_ALIGNMENT, 1);

    // Read pixels from texture
    gl->readPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, buffer);

    // Convert RGBA to BGRA for PNG (cairo format)
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint8_t* pixel = &buffer[rowLength * y + x * 4];
            std::swap(pixel[0], pixel[2]); // swap R and B
        }
    }

    // Flip vertically (OpenGL has origin at bottom-left, PNG at top-left)
    for (int y = 0; y < height / 2; y++) {
        uint32_t* row1 = (uint32_t*)&buffer[rowLength * y];
        uint32_t* row2 = (uint32_t*)&buffer[rowLength * (height - y - 1)];
        for (int x = 0; x < width; x++) {
            std::swap(row1[x], row2[x]);
        }
    }

    // Write to PNG file using cairo
    cairo_surface_t* surface = cairo_image_surface_create_for_data(
        buffer, CAIRO_FORMAT_ARGB32, width, height, rowLength);
    cairo_status_t result = cairo_surface_write_to_png(surface, path);
    cairo_surface_destroy(surface);

    if (result != CAIRO_STATUS_SUCCESS) {
        STARFISH_LOG_ERROR("dumpTextureToPNG: Failed to write PNG: %s",
                           cairo_status_to_string(result));
    } else {
        STARFISH_LOG_DEBUG("dumpTextureToPNG: Successfully saved to %s", path);
    }

    // Cleanup
    delete[] buffer;
    gl->bindFramebuffer(GL_FRAMEBUFFER, oldFBO);
    gl->deleteFramebuffers(1, &fbo);

    // Note: We don't restore texture binding for GL_TEXTURE_EXTERNAL_OES
    // since we only saved GL_TEXTURE_BINDING_2D
    if (textureTarget == GL_TEXTURE_2D) {
        gl->bindTexture(GL_TEXTURE_2D, oldTexture);
    }
}

void screenShotImpl(Renderer* renderer, const char* path,
                    std::function<void()> callback)
{
    GL* gl = renderer->gl();
    gl->finish();

    auto deviceWidth = renderer->width();
    auto deviceHeight = renderer->height();
    auto rowLength = deviceWidth * 4;

    auto dataLength = rowLength * deviceHeight;

    gl->pixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl->pixelStorei(GL_PACK_ALIGNMENT, 1);
    uint8_t* buffer = new uint8_t[dataLength];
    gl->readPixels(0, 0, deviceWidth, deviceHeight, GL_RGBA, GL_UNSIGNED_BYTE,
                   buffer);

    // convert to rgba to bgra for cairo
    for (uint32_t y = 0; y < deviceHeight; y++) {
        for (uint32_t x = 0; x < deviceWidth; x++) {
            uint8_t* head = &buffer[rowLength * y + x * 4];
            std::swap(head[0], head[2]);
        }
    }

    // flip W
    /*
        for (uint32_t y = 0; y < deviceHeight; y++) {
            uint32_t* head = (uint32_t*)&buffer[rowLength * y];
            for (uint32_t x = 0; x < deviceWidth / 2; x++) {
                std::swap(head[x], head[deviceWidth - x - 1]);
            }
        }
    */
    // flip H
    for (uint32_t y = 0; y < deviceHeight / 2; y++) {
        uint32_t* head = (uint32_t*)&buffer[rowLength * y];
        uint32_t* head2 =
            (uint32_t*)&buffer[rowLength * (deviceHeight - y - 1)];
        for (uint32_t x = 0; x < deviceWidth; x++) {
            std::swap(head[x], head2[x]);
        }
    }

    cairo_surface_t* png_buffer;
    png_buffer = cairo_image_surface_create_for_data(
        (unsigned char*)buffer, CAIRO_FORMAT_ARGB32, deviceWidth, deviceHeight,
        rowLength);

    cairo_surface_write_to_png(png_buffer, path);
    cairo_surface_destroy(png_buffer);

    delete[] buffer;
    callback();
}
#endif
#endif

} // namespace Starfish

#endif
