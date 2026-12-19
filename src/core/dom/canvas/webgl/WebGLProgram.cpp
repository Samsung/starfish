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
#include "WebGLProgram.h"
#include "WebGLShader.h"
#include "platform/canvas/gl/GL.h"
#include "platform/canvas/gl/IncludeGL.h"

namespace Starfish {

WebGLProgram::WebGLProgram(ScriptBindingInstance* instance,
                           WebGLRenderingContext* context, GLuint object)
    : WebGLObject(instance, context, object)
{
}

void WebGLProgram::addAttachedShader(WebGLShader* shader)
{
    if (shader) {
        for (size_t i = 0; i < 2; ++i) {
            if (m_attachedShaders[i] == shader) {
                return;
            }
            if (m_attachedShaders[i] == nullptr) {
                m_attachedShaders[i] = shader;
                return;
            }
        }
    }
}

void WebGLProgram::removeDetachedShader(WebGLShader* shader)
{
    for (size_t i = 0; i < 2; ++i) {
        if (m_attachedShaders[i] == shader) {
            m_attachedShaders[i] = nullptr;
        }
    }
}

Optional<GCVector<WebGLShader*>> WebGLProgram::getAttachedShaders() const
{
    GCVector<WebGLShader*> shaders;
    for (size_t i = 0; i < 2; ++i) {
        if (m_attachedShaders[i]) {
            shaders.push_back(m_attachedShaders[i]);
        }
    }
    return shaders;
}

// The 4-byte components of a transform feedback varying of `type` (OpenGL
// ES 3.0.6 §2.15.2).
static uint32_t transformFeedbackComponents(GLenum type)
{
    switch (type) {
    case GL_FLOAT:
    case GL_INT:
    case GL_UNSIGNED_INT:
        return 1;
    case GL_FLOAT_VEC2:
    case GL_INT_VEC2:
    case GL_UNSIGNED_INT_VEC2:
        return 2;
    case GL_FLOAT_VEC3:
    case GL_INT_VEC3:
    case GL_UNSIGNED_INT_VEC3:
        return 3;
    case GL_FLOAT_VEC4:
    case GL_INT_VEC4:
    case GL_UNSIGNED_INT_VEC4:
    case GL_FLOAT_MAT2:
        return 4;
    case GL_FLOAT_MAT2x3:
    case GL_FLOAT_MAT3x2:
        return 6;
    case GL_FLOAT_MAT2x4:
    case GL_FLOAT_MAT4x2:
        return 8;
    case GL_FLOAT_MAT3:
        return 9;
    case GL_FLOAT_MAT3x4:
    case GL_FLOAT_MAT4x3:
        return 12;
    case GL_FLOAT_MAT4:
        return 16;
    default:
        return 0;
    }
}

void WebGLProgram::updateTransformFeedbackBuffers(GL* gl)
{
    m_transformFeedbackStrides.clear();
    GLint count = 0;
    gl->getProgramiv(glObject(), GL_TRANSFORM_FEEDBACK_VARYINGS, &count);
    GLint mode = 0;
    gl->getProgramiv(glObject(), GL_TRANSFORM_FEEDBACK_BUFFER_MODE, &mode);
    for (GLint index = 0; index < count; ++index) {
        GLsizei length = 0;
        GLsizei size = 0;
        GLenum type = 0;
        GLchar name[1];
        gl->getTransformFeedbackVarying(glObject(), index, 1, &length, &size,
                                        &type, name);
        const uint32_t bytes = 4 * transformFeedbackComponents(type) *
                               static_cast<uint32_t>(std::max(size, 0));
        if (mode == GL_INTERLEAVED_ATTRIBS && index > 0) {
            m_transformFeedbackStrides[0] += bytes;
        } else {
            m_transformFeedbackStrides.push_back(bytes);
        }
    }
}

void WebGLProgram::updateUniformBlocks(GL* gl)
{
    m_uniformBlocks.clear();
    GLint numBlocks = 0;
    gl->getProgramiv(glObject(), GL_ACTIVE_UNIFORM_BLOCKS, &numBlocks);
    if (numBlocks <= 0) {
        return;
    }
    for (GLint i = 0; i < numBlocks; i++) {
        GLint dataSize = 0;
        gl->getActiveUniformBlockiv(glObject(), i, GL_UNIFORM_BLOCK_DATA_SIZE,
                                    &dataSize);
        GLint binding = 0;
        gl->getActiveUniformBlockiv(glObject(), i, GL_UNIFORM_BLOCK_BINDING,
                                    &binding);
        UniformBlockInfo info;
        info.dataSize = dataSize;
        info.binding = binding;
        m_uniformBlocks.push_back(info);
    }
}

// The texture target a sampler type reads, 0 for a type that is no sampler.
static GLenum samplerTarget(GLenum type)
{
    switch (type) {
    case GL_SAMPLER_2D:
    case GL_SAMPLER_2D_SHADOW:
    case GL_INT_SAMPLER_2D:
    case GL_UNSIGNED_INT_SAMPLER_2D:
        return GL_TEXTURE_2D;
    case GL_SAMPLER_CUBE:
    case GL_SAMPLER_CUBE_SHADOW:
    case GL_INT_SAMPLER_CUBE:
    case GL_UNSIGNED_INT_SAMPLER_CUBE:
        return GL_TEXTURE_CUBE_MAP;
    case GL_SAMPLER_3D:
    case GL_INT_SAMPLER_3D:
    case GL_UNSIGNED_INT_SAMPLER_3D:
        return GL_TEXTURE_3D;
    case GL_SAMPLER_2D_ARRAY:
    case GL_SAMPLER_2D_ARRAY_SHADOW:
    case GL_INT_SAMPLER_2D_ARRAY:
    case GL_UNSIGNED_INT_SAMPLER_2D_ARRAY:
        return GL_TEXTURE_2D_ARRAY;
    default:
        return 0;
    }
}

GLenum WebGLProgram::SamplerInfo::textureTarget() const
{
    return samplerTarget(type);
}

void WebGLProgram::updateFragmentOutputs(GL* gl)
{
    m_writesFragColorToDrawBuffer0Only = false;
    m_knowsFragmentOutputs = false;
    m_fragmentOutputs = 0;
    m_intFragmentOutputs = 0;
    m_uintFragmentOutputs = 0;
    for (WebGLShader* shader : m_attachedShaders) {
        if (!shader) {
            continue;
        }
        m_writesFragColorToDrawBuffer0Only |=
            shader->writesFragColorToDrawBuffer0Only();
        switch (shader->fragmentOutputs()) {
        case WebGLFragmentOutputs::None:
            m_knowsFragmentOutputs = true;
            break;
        case WebGLFragmentOutputs::DrawBuffer0:
            m_knowsFragmentOutputs = true;
            m_fragmentOutputs = 1;
            break;
        case WebGLFragmentOutputs::AllDrawBuffers:
            m_knowsFragmentOutputs = true;
            m_fragmentOutputs = ~0u;
            break;
        case WebGLFragmentOutputs::Declared:
            m_knowsFragmentOutputs = updateDeclaredFragmentOutputs(gl);
            break;
        case WebGLFragmentOutputs::NotFragmentShader:
            break;
        }
    }
}

bool WebGLProgram::updateDeclaredFragmentOutputs(GL* gl)
{
    GLint count = 0;
    if (!gl->getProgramInterfaceiv(glObject(), GL_PROGRAM_OUTPUT,
                                   GL_ACTIVE_RESOURCES, &count)) {
        return false;
    }
    for (GLint index = 0; index < count; ++index) {
        const GLenum props[] = { GL_LOCATION, GL_ARRAY_SIZE, GL_TYPE };
        GLint values[] = { -1, 0, 0 };
        if (!gl->getProgramResourceiv(glObject(), GL_PROGRAM_OUTPUT, index, 3,
                                      props, 3, nullptr, values)) {
            return false;
        }
        uint32_t* typeMask = nullptr;
        switch (values[2]) {
        case GL_INT:
        case GL_INT_VEC2:
        case GL_INT_VEC3:
        case GL_INT_VEC4:
            typeMask = &m_intFragmentOutputs;
            break;
        case GL_UNSIGNED_INT:
        case GL_UNSIGNED_INT_VEC2:
        case GL_UNSIGNED_INT_VEC3:
        case GL_UNSIGNED_INT_VEC4:
            typeMask = &m_uintFragmentOutputs;
            break;
        default:
            break;
        }
        // An array takes a location per element; a built-in such as
        // gl_FragDepth has none.
        const GLint location = values[0];
        for (GLint i = location; i >= 0 && i < location + values[1] && i < 32;
             ++i) {
            m_fragmentOutputs |= 1u << i;
            if (typeMask) {
                *typeMask |= 1u << i;
            }
        }
    }
    return true;
}

void WebGLProgram::updateAttribLocations(GL* gl)
{
    m_attribLocations = 0;
    m_intAttribLocations = 0;
    m_uintAttribLocations = 0;
    GLint count = 0;
    gl->getProgramiv(glObject(), GL_ACTIVE_ATTRIBUTES, &count);
    GLint maxNameLength = 0;
    gl->getProgramiv(glObject(), GL_ACTIVE_ATTRIBUTE_MAX_LENGTH,
                     &maxNameLength);
    if (count <= 0 || maxNameLength <= 0) {
        return;
    }
    std::vector<char> name(maxNameLength, '\0');
    for (GLint index = 0; index < count; ++index) {
        GLint size = 0;
        GLenum type = 0;
        GLsizei length = 0;
        gl->getActiveAttrib(glObject(), index, maxNameLength, &length, &size,
                            &type, name.data());
        const GLint location = gl->getAttribLocation(glObject(), name.data());
        if (location < 0) {
            // Built-ins such as gl_VertexID have no array behind them.
            continue;
        }
        GLint columns = 1;
        uint32_t* typeMask = nullptr;
        switch (type) {
        case GL_FLOAT_MAT2:
        case GL_FLOAT_MAT2x3:
        case GL_FLOAT_MAT2x4:
            columns = 2;
            break;
        case GL_FLOAT_MAT3:
        case GL_FLOAT_MAT3x2:
        case GL_FLOAT_MAT3x4:
            columns = 3;
            break;
        case GL_FLOAT_MAT4:
        case GL_FLOAT_MAT4x2:
        case GL_FLOAT_MAT4x3:
            columns = 4;
            break;
        case GL_INT:
        case GL_INT_VEC2:
        case GL_INT_VEC3:
        case GL_INT_VEC4:
            typeMask = &m_intAttribLocations;
            break;
        case GL_UNSIGNED_INT:
        case GL_UNSIGNED_INT_VEC2:
        case GL_UNSIGNED_INT_VEC3:
        case GL_UNSIGNED_INT_VEC4:
            typeMask = &m_uintAttribLocations;
            break;
        default:
            break;
        }
        // The context tracks the first 32 arrays and no more
        // (WebGLRenderingContextState::kMaxVertexAttribs), nor do the masks.
        for (GLint i = location; i < location + columns && i < 32; ++i) {
            m_attribLocations |= 1u << i;
            if (typeMask) {
                *typeMask |= 1u << i;
            }
        }
    }
}

void WebGLProgram::updateSamplers(GL* gl)
{
    m_samplers.clear();
    GLint count = 0;
    gl->getProgramiv(glObject(), GL_ACTIVE_UNIFORMS, &count);
    GLint maxNameLength = 0;
    gl->getProgramiv(glObject(), GL_ACTIVE_UNIFORM_MAX_LENGTH, &maxNameLength);
    if (count <= 0 || maxNameLength <= 0) {
        return;
    }
    std::vector<char> name(maxNameLength, '\0');
    for (GLint index = 0; index < count; ++index) {
        GLint size = 0;
        GLenum type = 0;
        GLsizei length = 0;
        gl->getActiveUniform(glObject(), index, maxNameLength, &length, &size,
                             &type, name.data());
        if (!samplerTarget(type) || size <= 0) {
            continue;
        }
        std::string base(name.data(), std::max<GLsizei>(length, 0));
        // The driver names an array, even one of a single element, by its
        // first element.
        const bool isArray =
            base.size() > 3 && base.compare(base.size() - 3, 3, "[0]") == 0;
        if (size > 1 && isArray) {
            base.resize(base.size() - 3);
        }
        // Every element gets an entry, in order, so that `remaining` counts
        // entries; a sampler array is far shorter than 2^16 (it takes one
        // texture unit per element).
        for (GLint element = 0; element < size; ++element) {
            SamplerInfo info;
            info.location = gl->getUniformLocation(
                glObject(),
                size > 1 ? (base + "[" + std::to_string(element) + "]").c_str()
                         : base.c_str());
            info.type = static_cast<uint16_t>(type);
            info.remaining = static_cast<uint16_t>(
                std::min<GLint>(size - element, UINT16_MAX));
            info.unit = 0;
            info.isArray = isArray;
            m_samplers.push_back(info);
        }
    }
}

} // namespace Starfish

#endif
