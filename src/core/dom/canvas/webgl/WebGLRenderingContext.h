/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishWebGLRenderingContext__
#define __StarfishWebGLRenderingContext__

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "platform/canvas/gl/GLTypes.h"
#include "core/dom/canvas/webgl/WebGLRenderingContextBaseMixIn.h"
#include "core/dom/canvas/webgl/WebGLUtils.h"
#include "core/dom/canvas/webgl/WebGLContextAttributes.h"
#include "core/util/GCDescriptor.h"
#include "core/dom/canvas/webgl/WebGLExtensions.h"
#include "core/modules/canvas/image/NativeImageData.h"

#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace Starfish {

class WebGLActiveInfo;
class WebGLBuffer;
class WebGLObject;
class WebGLProgram;
class WebGLShader;
enum class WebGLFragmentOutputs : uint8_t;
class WebGLTexture;
struct TextureImageLevelInfo;
class WebGLFramebuffer;
class WebGLRenderbuffer;
class WebGLUniformLocation;
class WebGLRenderingContextState;
class WebGLShaderPrecisionFormat;
class HTMLVideoElement;
class ImageData;
class OffscreenCanvas;
class String;
class Float32ArrayOrSequenceOfGLfloat;
class Int32ArrayOrSequenceOfGLint;
class ArrayBufferOrSharedArrayBufferOrArrayBufferView;
class
    ImageBitmapOrImageDataOrHTMLImageElementOrHTMLCanvasElementOrHTMLVideoElementOrOffscreenCanvas;
class GL;

class TexImageHelper final {
public:
    struct ImageData {
        ImageData() = default;
        size_t width = 0;
        size_t height = 0;
        size_t stride = 0;
        GLenum format = 0;
        unsigned char* data = nullptr;
    };

    TexImageHelper(size_t width, size_t height, size_t stride, GLenum format,
                   void* data);
    TexImageHelper(NativeImageData* imageData, GLenum format);
    TexImageHelper(::Starfish::ImageData* imageData, GLenum format);

    // Copies ArrayBufferView data, whose rows are stride bytes apart, tightly
    // packed and flipped or premultiplied as asked. Returns the GL error to
    // report when the copy cannot be made.
    GLenum draw(const bool needsFlipY, const bool needsPremultiplyAlpha,
                const GLenum type, const size_t bytesPerPixel);

    // From the color space of a source to unpackColorSpace.
    enum class ColorSpaceConversion : uint8_t {
        None,
        SrgbToDisplayP3,
        DisplayP3ToSrgb,
    };

    // Converts the RGBA8 image of a TexImageSource to format/type, its colors
    // un-multiplied, converted to another color space and premultiplied as
    // asked, in that order. Returns the GL error to report when the conversion
    // is not possible.
    GLenum drawSubRectangle(const bool needsFlipY,
                            const bool needsPremultiplyAlpha,
                            const bool needsUnpremultiplyAlpha,
                            const ColorSpaceConversion colorSpaceConversion,
                            const GLenum type, size_t skipPixels,
                            size_t skipRows, size_t destWidth,
                            size_t destHeight, size_t depth,
                            size_t imageHeight);

    // The pixels to upload: the converted copy once draw() or
    // drawSubRectangle() made one, the source itself otherwise.
    const void* data() const;
    // The size of the image data() holds.
    size_t width() const
    {
        return m_width;
    }
    size_t height() const
    {
        return m_height;
    }
    Optional<GLenum> dataFormat() const;

private:
    struct FreeDeleter {
        void operator()(unsigned char* data) const
        {
            free(data);
        }
    };

    // Makes the zero-filled buffer of a copy; false when it cannot be had.
    bool allocate(size_t byteLength);
    unsigned char multiplyAlpha(unsigned char color, float alpha);
    void writePixel(unsigned char* dest, const uint8_t* rgba,
                    const uint8_t* channels, size_t count, GLenum type,
                    bool needsPremultiplyAlpha);
    void premultiplyPixel(unsigned char* pixel, GLenum type);

    ImageData m_sourceImage;
    std::unique_ptr<unsigned char, FreeDeleter> m_data;
    bool m_isConverted = false;
    size_t m_width;
    size_t m_height;
    Optional<GLenum> m_dataFormat;
    bool m_isNativeImageDataUsed;
    bool m_isImageDataUsed = false;
};

using Float32List = Float32ArrayOrSequenceOfGLfloat;
using Int32List = Int32ArrayOrSequenceOfGLint;
using AllowSharedBufferSource = ArrayBufferOrSharedArrayBufferOrArrayBufferView;
using TexImageSource =
    ImageBitmapOrImageDataOrHTMLImageElementOrHTMLCanvasElementOrHTMLVideoElementOrOffscreenCanvas;

using GLErrorSet = std::unordered_set<GLenum>;
using GLTextureMap = std::unordered_map<GLenum, GLuint>;
using GLExtensionMap =
    GCUnorderedMap<std::string, ScriptObject, CaseInsensitiveHash,
                   CaseInsensitiveEqual>;

class WebGLRenderingContext : public WebGLRenderingContextBaseMixIn {
public:
    WebGLRenderingContext(HTMLCanvasElement* canvasElement);
    WebGLRenderingContext(OffscreenCanvas* offscreenCanvas);
    virtual ~WebGLRenderingContext();

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(WebGLRenderingContext);

    // getContext()'s options as WebGLContextAttributes. The conversion runs
    // script and may throw, so call this before making the context and check
    // the state of the canvas again afterwards.
    static WebGLContextAttributes contextAttributesFromOptions(
        ScriptBindingInstance* instance, ScriptValue options);
    void preInitialize(const WebGLContextAttributes& attributes);

    void initialize() override;
    void flushForReadback() override;
    void flushForCompositing() override;
    void onResize() override;
    // A copy of the drawing buffer as a 2D canvas draws it: premultiplied,
    // in the platform's pixel order, the size of the drawing buffer; the
    // caller owns it. Not for use inside a context scope: it makes this
    // context current and the main one current again (WEBGL.md §5.1).
    Optional<NativeImageData*> copyDrawingBuffer();

    GLsizei drawingBufferWidth() const;
    GLsizei drawingBufferHeight() const;
    // Whether the drawing buffer holds premultiplied colors.
    bool hasPremultipliedDrawingBuffer() const
    {
        return m_attributes.alpha() && m_attributes.premultipliedAlpha();
    }
    String* drawingBufferColorSpace();
    void setDrawingBufferColorSpace(String* value);
    String* unpackColorSpace();
    void setUnpackColorSpace(String* value);

    // Implement WebGLRenderingContextBase
    Optional<WebGLContextAttributes> getContextAttributes();
    bool isContextLost();
    Optional<GCVector<String*>> getSupportedExtensions();
    Optional<ScriptObject> getExtension(String* name);
    void activeTexture(GLenum texture);
    void attachShader(WebGLProgram* program, WebGLShader* shader);
    void bindAttribLocation(WebGLProgram* program, GLuint index, String* name);
    void bindBuffer(GLenum target, Optional<WebGLBuffer*> buffer);
    virtual void bindFramebuffer(GLenum target,
                                 Optional<WebGLFramebuffer*> buffer);
    void bindRenderbuffer(GLenum target, Optional<WebGLRenderbuffer*> buffer);
    void bindTexture(GLenum target, Optional<WebGLTexture*> texture);
    void blendColor(GLclampf red, GLclampf green, GLclampf blue,
                    GLclampf alpha);
    void blendEquation(GLenum mode);
    void blendEquationSeparate(GLenum modeRGB, GLenum modeAlpha);
    void blendFunc(GLenum sfactor, GLenum dfactor);
    void blendFuncSeparate(GLenum srcRGB, GLenum dstRGB, GLenum srcAlpha,
                           GLenum dstAlpha);

    GLenum checkFramebufferStatus(GLenum target);
    virtual void clear(uint32_t mask);
    void clearColor(float red, float green, float blue, float alpha);
    void clearDepth(GLclampf depth);
    void clearStencil(GLint s);
    void colorMask(GLboolean red, GLboolean green, GLboolean blue,
                   GLboolean alpha);
    void compileShader(WebGLShader* shader);

    void copyTexImage2D(GLenum target, GLint level, GLenum internalformat,
                        GLint x, GLint y, GLsizei width, GLsizei height,
                        GLint border);
    void copyTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                           GLint yoffset, GLint x, GLint y, GLsizei width,
                           GLsizei height);

    WebGLBuffer* createBuffer();
    WebGLFramebuffer* createFramebuffer();
    WebGLProgram* createProgram();
    WebGLRenderbuffer* createRenderbuffer();
    WebGLShader* createShader(unsigned long type);
    WebGLTexture* createTexture();
    void cullFace(GLenum mode);
    virtual void deleteBuffer(Optional<WebGLBuffer*> buffer);
    void deleteFramebuffer(Optional<WebGLFramebuffer*> framebuffer);
    void deleteProgram(Optional<WebGLProgram*> program);
    void deleteRenderbuffer(Optional<WebGLRenderbuffer*> renderbuffer);
    void deleteShader(Optional<WebGLShader*> shader);
    void deleteTexture(Optional<WebGLTexture*> texture);
    void depthFunc(GLenum func);
    void depthMask(GLboolean flag);
    void depthRange(GLclampf zNear, GLclampf zFar);
    void detachShader(WebGLProgram* program, WebGLShader* shader);
    void disable(GLenum cap);
    void disableVertexAttribArray(GLuint index);
    void drawArrays(GLenum mode, GLint first, GLsizei count);
    void drawElements(GLenum mode, GLsizei count, GLenum type,
                      WebGLintptr offset);
    // Core in WebGL 2, reached through ANGLE_instanced_arrays in WebGL 1.
    void vertexAttribDivisor(GLuint index, GLuint divisor);
    void drawArraysInstanced(GLenum mode, GLint first, GLsizei count,
                             GLsizei instanceCount);
    void drawElementsInstanced(GLenum mode, GLsizei count, GLenum type,
                               WebGLintptr offset, GLsizei instanceCount);
    // Core in WebGL 2, reached through WEBGL_draw_buffers in WebGL 1.
    void drawBuffers(GCAtomicVector<GLenum> buffers);
    void enable(GLenum cap);
    void enableVertexAttribArray(GLuint index);
    void finish();
    void flush();
    void framebufferRenderbuffer(GLenum target, GLenum attachment,
                                 GLenum renderbuffertarget,
                                 Optional<WebGLRenderbuffer*> renderbuffer);
    void framebufferTexture2D(GLenum target, GLenum attachment,
                              GLenum textarget, Optional<WebGLTexture*> texture,
                              GLint level);
    void frontFace(GLenum mode);
    void generateMipmap(GLenum target);
    WebGLActiveInfo* getActiveAttrib(WebGLProgram* program, GLuint index);
    WebGLActiveInfo* getActiveUniform(WebGLProgram* program, GLuint index);
    Optional<GCVector<WebGLShader*>> getAttachedShaders(WebGLProgram* program);
    GLint getAttribLocation(WebGLProgram* program, String* name);
    ScriptValue getBufferParameter(GLenum target, GLenum pname);
    ScriptValue getParameter(GLenum pname);
    GLenum getError();
    ScriptValue getFramebufferAttachmentParameter(GLenum target,
                                                  GLenum attachment,
                                                  GLenum pname);
    ScriptValue getProgramParameter(WebGLProgram* program, GLenum pname);
    String* getProgramInfoLog(WebGLProgram* program);
    ScriptValue getRenderbufferParameter(GLenum target, GLenum pname);
    ScriptValue getShaderParameter(WebGLShader* shader, GLenum pname);
    WebGLShaderPrecisionFormat* getShaderPrecisionFormat(GLenum shadertype,
                                                         GLenum precisiontype);
    String* getShaderInfoLog(WebGLShader* shader);
    String* getShaderSource(WebGLShader* shader);
    ScriptValue getTexParameter(GLenum target, GLenum pname);
    ScriptValue getUniform(WebGLProgram* program,
                           WebGLUniformLocation* location);
    WebGLUniformLocation* getUniformLocation(WebGLProgram* program,
                                             String* name);
    ScriptValue getVertexAttrib(GLuint index, GLenum pname);
    WebGLintptr getVertexAttribOffset(GLuint index, GLenum pname);

    void hint(GLenum target, GLenum mode);
    bool isBuffer(Optional<WebGLBuffer*> buffer);
    bool isEnabled(GLenum cap);
    bool isFramebuffer(Optional<WebGLFramebuffer*> framebuffer);
    bool isProgram(Optional<WebGLProgram*> program);
    bool isRenderbuffer(Optional<WebGLRenderbuffer*> renderbuffer);
    bool isShader(Optional<WebGLShader*> shader);
    bool isTexture(Optional<WebGLTexture*> texture);
    void lineWidth(GLfloat width);
    void linkProgram(WebGLProgram* program);
    void pixelStorei(GLenum pname, GLint param);
    void polygonOffset(GLfloat factor, GLfloat units);
    void renderbufferStorage(GLenum target, GLenum internalformat,
                             GLsizei width, GLsizei height);
    void sampleCoverage(GLclampf value, GLboolean invert);
    void scissor(GLint x, GLint y, GLsizei width, GLsizei height);
    void texParameterf(GLenum target, GLenum pname, GLfloat param);
    void texParameteri(GLenum target, GLenum pname, GLint param);
    void uniform1f(Optional<WebGLUniformLocation*> uniform, GLfloat x);
    void uniform2f(Optional<WebGLUniformLocation*> uniform, GLfloat x,
                   GLfloat y);
    void uniform3f(Optional<WebGLUniformLocation*> uniform, GLfloat x,
                   GLfloat y, GLfloat z);
    void uniform4f(Optional<WebGLUniformLocation*> uniform, GLfloat x,
                   GLfloat y, GLfloat z, GLfloat w);
    void uniform1i(Optional<WebGLUniformLocation*> uniform, GLint x);
    void uniform2i(Optional<WebGLUniformLocation*> uniform, GLint x, GLint y);
    void uniform3i(Optional<WebGLUniformLocation*> uniform, GLint x, GLint y,
                   GLint z);
    void uniform4i(Optional<WebGLUniformLocation*> uniform, GLint x, GLint y,
                   GLint z, GLint w);
    void useProgram(Optional<WebGLProgram*> program);
    void validateProgram(WebGLProgram* program);
    virtual void shaderSource(WebGLShader* shader, String* source);
    virtual bool validateDrawCallBuffers()
    {
        return true;
    }
    virtual Optional<WebGLFramebuffer*> getBoundFramebuffer(GLenum target);

    void stencilFunc(GLenum func, GLint ref, GLuint mask);
    void stencilFuncSeparate(GLenum face, GLenum func, GLint ref, GLuint mask);
    void stencilMask(GLuint mask);
    void stencilMaskSeparate(GLenum face, GLuint mask);
    void stencilOp(GLenum fail, GLenum zfail, GLenum zpass);
    void stencilOpSeparate(GLenum face, GLenum fail, GLenum zfail,
                           GLenum zpass);

    void vertexAttrib1f(GLuint index, GLfloat x);
    void vertexAttrib2f(GLuint index, GLfloat x, GLfloat y);
    void vertexAttrib3f(GLuint index, GLfloat x, GLfloat y, GLfloat z);
    void vertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z,
                        GLfloat w);

    void vertexAttrib1fv(GLuint index, Float32List values);
    void vertexAttrib2fv(GLuint index, Float32List values);
    void vertexAttrib3fv(GLuint index, Float32List values);
    void vertexAttrib4fv(GLuint index, Float32List values);
    void vertexAttribPointer(GLuint index, GLint size, GLenum type,
                             GLboolean normalized, GLsizei stride,
                             WebGLintptr offset);
    void viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height);

    // Implement WebGLRenderingContextOverloads
    void bufferData(GLenum target, WebGLsizeiptr size, GLenum usage);
    void bufferData(GLenum target, Optional<AllowSharedBufferSource> data,
                    GLenum usage);
    void bufferSubData(GLenum target, WebGLintptr offset,
                       AllowSharedBufferSource data);

    void compressedTexImage2D(GLenum target, GLint level, GLenum internalformat,
                              GLsizei width, GLsizei height, GLint border,
                              ScriptArrayBufferView data);
    void compressedTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                                 GLint yoffset, GLsizei width, GLsizei height,
                                 GLenum format, ScriptArrayBufferView data);

    void readPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                    GLenum format, GLenum type,
                    Optional<ScriptArrayBufferView> pixels);

private:
public:
    void texImage2D(GLenum target, GLint level, GLint internalFormat,
                    GLsizei width, GLsizei height, GLint border, GLenum format,
                    GLenum type, Optional<ScriptArrayBufferView> pixels);
    void texImage2D(GLenum target, GLint level, GLint internalFormat,
                    GLenum format, GLenum type, TexImageSource source);
    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLsizei width, GLsizei height, GLenum format,
                       GLenum type, Optional<ScriptArrayBufferView> pixels);
    void texSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                       GLenum format, GLenum type, TexImageSource source);

    void uniform1fv(Optional<WebGLUniformLocation*> location, Float32List v);
    void uniform2fv(Optional<WebGLUniformLocation*> location, Float32List v);
    void uniform3fv(Optional<WebGLUniformLocation*> location, Float32List v);
    void uniform4fv(Optional<WebGLUniformLocation*> location, Float32List v);

    void uniform1iv(Optional<WebGLUniformLocation*> location, Int32List v);
    void uniform2iv(Optional<WebGLUniformLocation*> location, Int32List v);
    void uniform3iv(Optional<WebGLUniformLocation*> location, Int32List v);
    void uniform4iv(Optional<WebGLUniformLocation*> location, Int32List v);

    void uniformMatrix2fv(Optional<WebGLUniformLocation*> uniform,
                          GLboolean transpose, Float32List value);
    void uniformMatrix3fv(Optional<WebGLUniformLocation*> uniform,
                          GLboolean transpose, Float32List value);
    void uniformMatrix4fv(Optional<WebGLUniformLocation*> uniform,
                          GLboolean transpose, Float32List value);

    GL* gl();

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLRenderingContext,
                                     WebGLRenderingContextBaseMixIn);
    FILL_GC_POINTER(WebGLRenderingContext, m_state);
    FILL_GC_POINTER(WebGLRenderingContext, m_unpackColorSpace);
    FILL_GC_POINTER(WebGLRenderingContext, m_drawingBufferColorSpace);
    FILL_GC_POINTER(WebGLRenderingContext, m_boundRenderbuffer);
    FILL_GC_COLLECTION(WebGLRenderingContext, m_enabledExtensions);
    FILL_GC_COLLECTION(WebGLRenderingContext, m_boundTextureObjects);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

public:
    // Use setGLError only on WebGLRenderingContext and GLExtensions.
    void setGLError(GLenum code, const char* message = nullptr);
    bool hasGLError();
    bool hasNewGLError();
    bool executeInContextScope(std::function<void()> callback);
    WebGLRenderingContextState* getState();

    bool isFromCurrentContext(WebGLObject* object);
    // Whether the GL object still exists: after delete*() a program lives on
    // while current, a shader while attached (OpenGL ES 2.0 §2.10.3, §2.10.1).
    bool hasGLObject(WebGLProgram* program);
    bool hasGLObject(WebGLShader* shader);
    // INVALID_OPERATION for another context's object (WebGL 1.0 §5.14),
    // INVALID_VALUE once its GL object is gone. The name must not reach the
    // driver then: every context shares one GL namespace, so a freed name
    // may already name another context's object.
    bool validateProgramOrShader(WebGLProgram* program);
    bool validateProgramOrShader(WebGLShader* shader);
    bool isExtensionEnabled(const char* requestedName);
    bool validateDrawCallVertexAttribs();
    bool validateStencilSettings();
    // Bumped by every change to the state
    // WebGLFramebuffer::checkWebGLStatus() reads, which
    // WebGLFramebuffer::webGLStatus() caches against.
    uint32_t framebufferStatusEpoch() const
    {
        return m_framebufferStatusEpoch;
    }
    void invalidateFramebufferStatus()
    {
        ++m_framebufferStatusEpoch;
    }

private:
    bool checkAttribOrUniformName(String* name);
    // The color attachment points this context takes: MAX_COLOR_ATTACHMENTS in
    // WebGL 2 and with WEBGL_draw_buffers, COLOR_ATTACHMENT0 alone otherwise.
    GLint colorAttachmentCount();
    bool isBlendEquationEnabled(GLenum mode);
    bool isBlendFactorEnabled(GLenum factor, bool isDestination);
    // Frees the GL program of a deleted program that is no longer current.
    void releaseProgram(WebGLProgram* program);

protected:
    void handleTexImageWithArrayBufferView(
        GLenum target, GLint level, GLsizei width, GLsizei height,
        GLsizei depth, GLenum format, GLenum type,
        Optional<ScriptArrayBufferView> pixels, unsigned long long srcOffset,
        std::function<void(const TexImageHelper*)> updateImage,
        // Defines the level for a null source; only overloads that take a
        // null source pass it.
        std::function<void()> allocateImage = nullptr);
    // Gives a level made without data its initial contents.
    void initializeTextureLevel(GLenum target, GLint level, GLsizei width,
                                GLsizei height, GLsizei depth, GLenum format,
                                GLenum type);
    void zeroCompressedTextureStorage(GLenum target, GLsizei levels,
                                      GLenum internalformat, GLsizei width,
                                      GLsizei height, GLsizei depth);
    // Gives the storage texStorage2D/3D made for `texture`, bound to
    // `target`, its initial contents.
    void initializeTextureStorage(GLenum target, WebGLTexture* texture,
                                  GLsizei levels, GLenum internalformat,
                                  GLsizei width, GLsizei height, GLsizei depth);
    // A destWidth and destHeight of 0 upload the whole source.
    void handleTexImageWithImageSource(
        const GLenum target, const GLenum format, const GLenum type,
        const TexImageSource& source,
        std::function<void(const TexImageHelper*)> updateImage,
        size_t skipPixels = 0, size_t skipRows = 0, GLsizei destWidth = 0,
        GLsizei destHeight = 0, GLsizei depth = 1, size_t imageHeight = 0);

private:
    bool isKnownFormatAndType(GLenum format, GLenum type);
    // Points the bound WebGL 1 framebuffer's driver DEPTH (with `depth`) and
    // STENCIL (with `stencil`) attachment points at the images it has there
    // for WebGL (WebGLFramebuffer::webGL1DepthStencilImage()).
    void attachWebGL1DepthStencil(WebGLFramebuffer* framebuffer, bool depth,
                                  bool stencil);
    // The size of the color buffer reads come from, if it is known.
    bool readFramebufferSize(GLsizei& width, GLsizei& height);
    // The format and type IMPLEMENTATION_COLOR_READ_FORMAT and _TYPE give;
    // false when they give null.
    bool implementationColorRead(GLenum& format, GLenum& type);
    // Whether WebGL 1 reads from a floating-point color buffer
    // (WebGLFramebuffer::isHalfFloatColorAttachment()).
    bool isReadBufferHalfFloat();
    // INVALID_OPERATION, and true, when a copy into `level` of `texture` at
    // `target` would write the image the read buffer reads.
    bool copiesIntoReadBuffer(const WebGLTexture* texture, GLenum target,
                              GLint level);
    // MAX_TEXTURE_SIZE or MAX_CUBE_MAP_TEXTURE_SIZE, as reported and enforced.
    GLint textureSizeLimit(GLenum pname);
    bool validateTexImageSource(GLenum format, GLenum type);
    bool validateTexSubImageFormat(GLenum format);
    bool isTexSubImageTypeAllowed(GLenum target, GLint level, GLenum format,
                                  GLenum type);
    // The text the driver compiles for a shader whose source reads as `view`
    // (the source as the preprocessor reads it) and, in `code`, the lines the
    // compiler surely sees as they are, with every other name and every macro
    // name as `#name` (shaderLimitationError()); false with `error` when the
    // shader fails to compile instead. `writesFragColorToDrawBuffer0Only`
    // tells whether the text writes gl_FragColor without enabling
    // GL_EXT_draw_buffers, `fragmentOutputs` what a fragment shader with
    // the text outputs to.
    bool shaderSourceForDriver(const std::string& view, std::string& out,
                               std::string& code, std::string& error,
                               bool& writesFragColorToDrawBuffer0Only,
                               WebGLFragmentOutputs& fragmentOutputs);
    bool isShaderExtensionEnabled(const std::string& name);
    // `enablesDrawBuffers` follows the directive when it is for
    // GL_EXT_draw_buffers and passes to the driver.
    void appendExtensionDirective(const std::string& view, size_t line,
                                  size_t rest, size_t end, std::string& out,
                                  bool& enablesDrawBuffers);
    bool isBoundCubeMapTexture(GLenum target);
    // The texture bound at texture unit `unit` (a number, not an enum) to
    // `target`.
    WebGLTexture* sampledTexture(GLuint unit, GLenum target) const;
    // Whether OpenGL ES 2.0 §3.8.2, or the float filters before
    // OES_texture_float_linear / OES_texture_half_float_linear, makes
    // `texture` incomplete for a sampler of `target`, which the ES 3 driver
    // underneath does not.
    bool isIncompleteForWebGL1(const WebGLTexture* texture, GLenum target);
    // Whether OpenGL ES 3.0.6 §3.8.13 makes `texture` incomplete for a sampler
    // at `unit`, though a driver can sample it all the same: a 32-bit float
    // format filtered before OES_texture_float_linear, or a depth format
    // filtered without a depth comparison.
    virtual bool isIncompleteForWebGL2(GLuint unit, const WebGLTexture* texture)
    {
        return false;
    }
    // Before a draw: binds an image-less texture, which samples (0,0,0,1),
    // in place of every such texture the current program samples, and
    // returns whether it bound any. restoreSampledTextureBindings() then puts
    // the page's bindings back.
    bool bindIncompleteTextureStandIns();
    void restoreSampledTextureBindings();
    // Before a draw: a drawing buffer made with stencil and without depth
    // has a depth buffer all the same (FramebufferTexture), so this disables
    // the depth test for a draw into it and returns whether it did, for
    // the caller to enable it again after the draw.
    bool suspendDepthTestWithoutDepth();
    // Reject sampler format mismatches and framebuffer feedback loops.
    bool validateSampledTextures();
    virtual bool samplerMatchesTexture(GLuint unit, GLenum type,
                                       const WebGLTexture* texture) const
    {
        return true; // WebGL 1 has only floating-point samplers.
    }
    // A draw buffer the fragment shader has no output for, or an output of
    // another type (float, int, or uint) for, makes a draw
    // INVALID_OPERATION unless colorMask() disables every channel (WebGL
    // 2.0 "Draw Buffers"; WEBGL_draw_buffers, where gl_FragColor without
    // "#extension GL_EXT_draw_buffers" is DRAW_BUFFER0's output alone) or,
    // as WebGL 2's draw-buffers.html conformance test wants,
    // RASTERIZER_DISCARD is on.
    bool validateFragmentOutputs();
    // The levels [base, last] a sampler at `unit` of `target` reads from
    // `texture`, and whether the engine's record defines every one of them.
    bool sampledLevels(const WebGLTexture* texture, GLuint unit, GLenum target,
                       GLint& base, GLint& last);
    // The minification filter a sampler at `unit` reads `texture` with.
    virtual GLenum samplerMinFilter(GLuint unit,
                                    const WebGLTexture* texture) const;
    void releaseOutOfHeapMembers() override;
    void releaseInternalGLObjects() override;
#ifdef STARFISH_ENABLE_MULTIMEDIA
    // Copies the current frame of `video` on the GPU into `level` of the
    // texture bound to `target` at (xoffset, yoffset), first allocating the
    // level to the frame size when `internalFormat` is given (texImage2D).
    void texImageVideo(GLenum target, GLint level,
                       Optional<GLint> internalFormat, GLint xoffset,
                       GLint yoffset, GLenum format, GLenum type,
                       HTMLVideoElement* video);
#endif

protected:
    bool isFromCurrentProgram(WebGLUniformLocation* uniform);
    // Whether every value is a texture unit a sampler can take: from 0 to
    // MAX_COMBINED_TEXTURE_IMAGE_UNITS - 1 (OpenGL ES 3.0.6 §2.12.6).
    bool areTextureUnits(const GLint* values, size_t count);
    bool isFormatGenerateMipmapSupported(GLenum internalFormat);

protected:
    virtual bool isDefaultFramebufferBound();
    // INVALID_FRAMEBUFFER_OPERATION, and false, when the framebuffer bound to
    // `target` is not complete for WebGL.
    bool validateFramebufferComplete(GLenum target);
    // Whether a transform feedback is active and not paused (WebGL 2).
    virtual bool isTransformFeedbackActiveUnpaused()
    {
        return false;
    }
    // INVALID_OPERATION, and false, when transform feedback cannot record
    // an array draw of `count` vertices and `instanceCount` instances in
    // `mode`; otherwise counts the vertices it records (WebGL 2).
    virtual bool validateTransformFeedbackDraw(GLenum mode, GLsizei count,
                                               GLsizei instanceCount)
    {
        return true;
    }
    enum class BufferAccess { Use, ReplaceDataStore, ReadBack };
    virtual bool validateBufferAccess(GLenum target, BufferAccess access)
    {
        return true;
    }

private:
    // The part of construction every kind of owner shares.
    void initializeState();
    GLuint getCurrentFBO();
    void flushDrawingCommands();
    // Reads the drawing buffer as RGBA, top row first, into pixels whose rows
    // are stride bytes apart. This context must be current; the page's read
    // and pack state is left as it was.
    void readDrawingBuffer(uint8_t* pixels, size_t stride);
    // Runs `clear` with `framebuffer` bound to DRAW_FRAMEBUFFER and every
    // state a clear obeys at its default: no scissor test or rasterizer
    // discard, every write mask on, clear values (0, 0, 0, 0), 1 and 0. The
    // page's state is read back from the GL first and put back after. A
    // template, so that no closure goes to the heap; only the .cpp uses it.
    template <typename Clear>
    void clearWithDefaultState(GLuint framebuffer, const Clear& clear);
    // Clears a new image of `internalFormat` to color 0, depth 1.0 and
    // stencil 0; `attach` attaches it at the point it is given to the
    // DRAW_FRAMEBUFFER, a framebuffer made for the purpose.
    void initializeImage(GLenum internalFormat,
                         const std::function<void(GLenum)>& attach);
    // Fills pixels as readDrawingBuffer() would when the drawing buffer reads
    // cleared, and returns whether it did.
    bool readClearedDrawingBuffer(uint8_t* pixels, size_t stride);
    // Reads the drawing buffer of `source`, a canvas given as a texture
    // source, into pixels as an upload takes them: RGBA rows of width texels,
    // a premultipliedAlpha buffer taken back to straight colors unless
    // the upload premultiplies. isPremultiplied tells whether the pixels are,
    // and isDisplayP3 whether their drawingBufferColorSpace is display-p3.
    // Returns false when there is nothing to upload.
    bool readSourceDrawingBuffer(WebGLRenderingContext* source,
                                 std::vector<uint8_t>& pixels, GLsizei& width,
                                 GLsizei& height, bool premultiplyAlpha,
                                 bool& isPremultiplied, bool& isDisplayP3);
    // Clears every image of a drawing buffer just made, the page's state
    // left as it was. The context must be current.
    void clearNewDrawingBuffer();

protected:
    bool hasBoundTexture(GLenum target) const;
    WebGLTexture* getBoundTextureObject(GLenum target) const;
    GLenum activeTextureUnit() const
    {
        return m_activeTextureUnit;
    }
    Optional<WebGLRenderbuffer*> boundRenderbuffer() const
    {
        return m_boundRenderbuffer;
    }

    bool isCompressedFormatEnabled(GLenum format);
    bool isCompressedFormatValidForTarget(GLenum target, GLenum format);
    // INVALID_VALUE, and false, unless level, width and height fit the
    // reported limits of `target` (OpenGL ES 3.0.6 §3.8.3). TEXTURE_3D, the
    // layer count of a TEXTURE_2D_ARRAY and other targets are left to the GL.
    bool validateTexLevelAndSize(GLenum target, GLint level, GLsizei width,
                                 GLsizei height);
    // INVALID_OPERATION, and false, for an S3TC image that breaks
    // WEBGL_compressed_texture_s3tc's block rule; call it after
    // validateTexLevelAndSize().
    bool validateCompressedTexDimensions(GLenum format, GLint level,
                                         GLsizei width, GLsizei height);
    bool checkCompressedTexImage(GLenum target, bool is3D, GLenum format,
                                 GLsizei width, GLsizei height, GLsizei depth,
                                 size_t imageSize);
    // Shared by every compressedTex(Sub)Image2D/3D overload; data is client
    // memory, or an offset when it comes from a PIXEL_UNPACK_BUFFER.
    void compressedTexImage(GLenum target, bool is3D, GLint level,
                            GLenum internalformat, GLsizei width,
                            GLsizei height, GLsizei depth, GLint border,
                            size_t imageSize, const void* data);
    void compressedTexSubImage(GLenum target, bool is3D, GLint level,
                               GLint xoffset, GLint yoffset, GLint zoffset,
                               GLsizei width, GLsizei height, GLsizei depth,
                               GLenum format, size_t imageSize,
                               const void* data);

    // A texture binding is identified by the texture unit it was made on and
    // the target it was made to.
    static uint64_t textureBindingKey(GLenum unit, GLenum target)
    {
        return (static_cast<uint64_t>(unit) << 32) |
               static_cast<uint64_t>(target);
    }

    GLenum getUniformType(WebGLProgram* program,
                          WebGLUniformLocation* location);
    Optional<ScriptValue> getUniformImpl(WebGLProgram* program,
                                         WebGLUniformLocation* location,
                                         GLenum type);

    // Web IDL "converting an ECMAScript value to an IDL union type": a value
    // that matches no member type is a TypeError. The bindings hand it over
    // as an empty union, so the operation checks it before anything else
    // (the conversion precedes its steps); its IDL needs [RaisesException].
    template <typename Union>
    void throwIfNotConverted(const Union& value)
    {
        if (value.isNoneValue()) {
            throwConversionError();
        }
    }
    [[noreturn]] void throwConversionError();

    void implementUniformNfv(
        size_t n, void (GL::*uniformNfv)(GLint, GLsizei, const GLfloat*),
        Optional<WebGLUniformLocation*> location, Float32List data,
        unsigned long long srcOffset, GLuint srcLength);
    void implementUniformNiv(
        size_t n, void (GL::*uniformNiv)(GLint, GLsizei, const GLint*),
        Optional<WebGLUniformLocation*> location, Int32List data,
        unsigned long long srcOffset, GLuint srcLength);
    void implementUniformMatrixMxNfv(
        size_t m, size_t n,
        void (GL::*uniformMatrixMxNfv)(GLint, GLsizei, GLboolean,
                                       const GLfloat*),
        Optional<WebGLUniformLocation*> location, GLboolean transpose,
        Float32List data, unsigned long long srcOffset, GLuint srcLength);

private:
    virtual bool checkInternalFormat(GLint internalFormat, GLenum format,
                                     GLenum type);
    virtual bool isSrcDataValid(ScriptArrayBufferView srcData, GLenum type);
    virtual size_t getBytesPerPixel(GLenum format, GLenum type);
    virtual int webGLVersion() const
    {
        return 1;
    }
    // The last edits of the text the driver compiles (compileShader()).
    virtual void adjustShaderSourceForDriver(std::string& source)
    {
    }

    bool m_hasPendingJobsBetweenFrames;

protected:
    // DRAW_BUFFER0 of the default framebuffer, BACK or NONE (drawBuffers()).
    GLenum m_defaultDrawBuffer = 0x405; /* GL_BACK */
    GLErrorSet m_GLErrors;
    void completePendingJobs();
    // Runs `read`, a readPixels or copyTex(Sub)Image* call, with the
    // drawing buffer's resolved image bound to READ_FRAMEBUFFER in place of
    // the multisampled one, when that is what READ_FRAMEBUFFER reads.
    void readFromReadFramebuffer(const std::function<void()>& read);
    // The rectangle of a copyTexSubImage* call: xoffset and yoffset in
    // the destination level, x, y, width and height in the read framebuffer.
    struct CopyRect {
        GLint xoffset;
        GLint yoffset;
        GLint x;
        GLint y;
        GLsizei width;
        GLsizei height;
    };
    // Clips `rect` to the read framebuffer and moves the destination offset
    // with it, as WebGL leaves texels of outside pixels untouched. Checks
    // the whole rectangle against `destination` first, since the GL sees only
    // the clipped one; INVALID_VALUE, and false, when it does not fit.
    bool clipCopyToReadFramebuffer(const TextureImageLevelInfo* destination,
                                   GLsizei destinationDepth, GLint zoffset,
                                   CopyRect& rect);
    // Clears the image of `renderbuffer`'s storage to its initial values
    // (initializeImage()).
    void initializeRenderbuffer(WebGLRenderbuffer* renderbuffer);
    static bool isValidDrawMode(GLenum mode);
    static bool isRenderbufferFormatWebGL2(GLenum format);
    // A program variable, block or output name as the driver knows it: each
    // identifier shaderSourceForDriver() renames, renamed. Empty, which names
    // nothing, when an identifier has a prefix only WebGL may use (WebGL 1.0
    // "Supported GLSL Constructs"): no shader declares such a name.
    static std::string programNameForDriver(String* name);
    // Gives a name the driver reports, in name[0, length), the shader's
    // spelling back, in place; the new length.
    static GLsizei programNameFromDriver(char* name, GLsizei length);
    // Whether size bytes from offset stay within capacity bytes, computed
    // so that no sum can wrap.
    static bool isRangeWithin(uint64_t offset, uint64_t size, uint64_t capacity)
    {
        return size <= capacity && offset <= capacity - size;
    }
    // The bytes of one element of view, from its type: 1 for a DataView. Not
    // byteLength() / arrayLength(), which divides by zero for an empty view.
    static size_t viewElementSize(ScriptArrayBufferView view);
    // A buffer binding point of this context's WebGL version.
    bool isValidBufferTarget(GLenum target);
    // Reads the error of the bufferData just issued to target and returns
    // whether it succeeded; after OUT_OF_MEMORY the recorded size is 0.
    bool bufferDataSucceeded(GLenum target);
    // True when every enabled attribute array advances per instance, which an
    // instanced draw is not allowed to do under ANGLE_instanced_arrays.
    bool hasOnlyNonZeroAttribDivisors();
    // Whether the buffer bound to ELEMENT_ARRAY_BUFFER actually holds the
    // indices a draw asks for. Reading past it crashes some drivers.
    bool hasEnoughElementArrayData(GLsizei count, GLenum type,
                                   WebGLintptr offset);
    // Whether the buffers behind the enabled attribute arrays the current
    // program reads hold every element a draw fetches: vertexCount of them
    // for the arrays without a divisor (-1 when the vertices come from
    // the indices and are not checked), and one per divisor instances for
    // the rest. Not every driver clamps a fetch past the buffer, and a draw of
    // 2^31 instances wedges some GPUs.
    bool hasEnoughVertexArrayData(int64_t vertexCount, GLsizei instanceCount);

    bool hasDepthBuffer() const
    {
        return m_attributes.m_depth;
    }
    bool hasStencilBuffer() const
    {
        return m_attributes.m_stencil;
    }

    bool computeRequiredPackBytes(GLsizei width, GLsizei height, GLenum format,
                                  GLenum type, size_t& requiredBytes);
    // The ArrayBufferView and TexImageSource overloads read client memory
    // and must not run while a PIXEL_UNPACK_BUFFER is bound; the offset
    // overloads read from that buffer (WebGL 2.0 §3.7.6).
    bool checkUnpackBufferBinding(bool fromPixelUnpackBuffer);
    // The bytes an upload to target reads from client memory or from the
    // PIXEL_UNPACK_BUFFER under the current unpack state, and the distance
    // between its rows.
    bool computeRequiredUnpackBytes(GLenum target, GLsizei width,
                                    GLsizei height, GLsizei depth,
                                    GLenum format, GLenum type,
                                    size_t& requiredBytes, size_t& rowStride);

    GLint packAlignment() const
    {
        return m_packAlignment;
    }
    GLint packRowLength() const
    {
        return m_packRowLength;
    }
    GLint packSkipPixels() const
    {
        return m_packSkipPixels;
    }
    GLint packSkipRows() const
    {
        return m_packSkipRows;
    }

    bool unpackFlipY() const
    {
        return m_unpackFlipY;
    }
    bool unpackPremultiplyAlpha() const
    {
        return m_unpackPremultiplyAlpha;
    }
    GLint unpackAlignment() const
    {
        return m_unpackAlignment;
    }
    GLint unpackRowLength() const
    {
        return m_unpackRowLength;
    }
    GLint unpackImageHeight() const
    {
        return m_unpackImageHeight;
    }
    GLint unpackSkipPixels() const
    {
        return m_unpackSkipPixels;
    }
    GLint unpackSkipRows() const
    {
        return m_unpackSkipRows;
    }
    GLint unpackSkipImages() const
    {
        return m_unpackSkipImages;
    }

private:
    GLTextureMap m_boundTextures;
    // Keyed by textureBindingKey(unit, target).
    GCUnorderedMap<uint64_t, WebGLTexture*> m_boundTextureObjects;
    GLenum m_activeTextureUnit;
    bool m_unpackFlipY;
    bool m_unpackPremultiplyAlpha;
    GLenum m_unpackColorspaceConversion;
    GLint m_packAlignment{ 4 };
    GLint m_packRowLength{ 0 };
    GLint m_packSkipPixels{ 0 };
    GLint m_packSkipRows{ 0 };
    GLint m_unpackAlignment{ 4 };
    GLint m_unpackRowLength{ 0 };
    GLint m_unpackImageHeight{ 0 };
    GLint m_unpackSkipPixels{ 0 };
    GLint m_unpackSkipRows{ 0 };
    GLint m_unpackSkipImages{ 0 };
    WebGLContextAttributes m_attributes;
    bool m_isContextLost;
    GL* m_gl;

    // The followings are gc managed.
    WebGLRenderingContextState* m_state;
    String* m_unpackColorSpace;
    String* m_drawingBufferColorSpace;
    Optional<WebGLRenderbuffer*> m_boundRenderbuffer;
    GLExtensionMap m_enabledExtensions;
    uint32_t m_framebufferStatusEpoch = 0;
    // VIEWPORT's x and y as the page gave them (see viewport()).
    GLint m_viewportX = 0;
    GLint m_viewportY = 0;
    // The image-less 2D, cube, 3D, and 2D array textures
    // bindIncompleteTextureStandIns() binds, made on first use.
    GLuint m_incompleteTextureStandIns[4] = { 0, 0, 0, 0 };
#ifdef STARFISH_ENABLE_MULTIMEDIA
    // Built on the first video upload: copy programs for a GL_TEXTURE_2D and a
    // GL_TEXTURE_EXTERNAL_OES source, their full-viewport quad, and the 2D
    // frame texture with the size of its storage.
    GLuint m_videoCopyPrograms[2] = { 0, 0 };
    GLuint m_videoCopyQuad = 0;
    GLuint m_videoCopySource = 0;
    size_t m_videoCopySourceWidth = 0;
    size_t m_videoCopySourceHeight = 0;
#endif
};
} // namespace Starfish

#endif
#endif
