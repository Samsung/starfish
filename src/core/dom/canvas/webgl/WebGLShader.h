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

#ifndef __StarfishWebGLShader__
#define __StarfishWebGLShader__

#if defined(STARFISH_ENABLE_CANVAS) && defined(STARFISH_ENABLE_WEBGL)

#include "core/dom/canvas/webgl/WebGLObject.h"

namespace Starfish {

// The draw buffers a fragment shader has an output for, as its text tells.
enum class WebGLFragmentOutputs : uint8_t {
    NotFragmentShader,
    // GLSL ES 1.00 that names neither gl_FragColor nor gl_FragData.
    None,
    // GLSL ES 1.00 with gl_FragColor and without GL_EXT_draw_buffers
    // enabled, or with a gl_FragData of one element.
    DrawBuffer0,
    // GLSL ES 1.00 with GL_EXT_draw_buffers enabled, where gl_FragColor
    // broadcasts and every gl_FragData defaults to zero, or with
    // a gl_FragData of more elements.
    AllDrawBuffers,
    // GLSL ES 3.00, whose declared outputs the driver lists.
    Declared,
};

class WebGLShader : public WebGLObject {
public:
    WebGLShader(ScriptBindingInstance* instance, WebGLRenderingContext* context,
                GLuint object);
    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(WebGLShader);

    void setSource(const std::string& source)
    {
        m_source = source;
    }
    const std::string& source() const
    {
        return m_source;
    }

    void setCompileFailed(bool failed)
    {
        m_compileFailed = failed;
    }
    bool compileFailed() const
    {
        return m_compileFailed;
    }
    // Whether the source the driver last compiled writes gl_FragColor without
    // enabling GL_EXT_draw_buffers, which makes gl_FragColor DRAW_BUFFER0's
    // output alone (WEBGL_draw_buffers).
    void setWritesFragColorToDrawBuffer0Only(bool writes)
    {
        m_writesFragColorToDrawBuffer0Only = writes;
    }
    bool writesFragColorToDrawBuffer0Only() const
    {
        return m_writesFragColorToDrawBuffer0Only;
    }

    // The draw buffers the fragment shader the driver last compiled has
    // an output for (WebGLProgram::updateFragmentOutputs()).
    void setFragmentOutputs(WebGLFragmentOutputs outputs)
    {
        m_fragmentOutputs = outputs;
    }
    WebGLFragmentOutputs fragmentOutputs() const
    {
        return m_fragmentOutputs;
    }

    // Number of live programs this shader is attached to.
    uint32_t attachCount() const
    {
        return m_attachCount;
    }
    void incrementAttachCount()
    {
        m_attachCount++;
    }
    void decrementAttachCount()
    {
        m_attachCount--;
    }
    void setInfoLog(const std::string& infoLog)
    {
        m_infoLog = infoLog;
    }
    const std::string& infoLog() const
    {
        return m_infoLog;
    }

    BEGIN_IMPLEMENT_NEW_WITH_GC_DESC(WebGLShader, WebGLObject);
    END_IMPLEMENT_NEW_WITH_GC_DESC();

private:
    std::string m_source;
    bool m_compileFailed = false;
    bool m_writesFragColorToDrawBuffer0Only = false;
    WebGLFragmentOutputs m_fragmentOutputs =
        WebGLFragmentOutputs::NotFragmentShader;
    uint32_t m_attachCount = 0;
    std::string m_infoLog;
};
} // namespace Starfish

#endif
#endif
