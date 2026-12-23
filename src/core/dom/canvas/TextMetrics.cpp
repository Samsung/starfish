/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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

#ifdef STARFISH_ENABLE_CANVAS

#include "StarfishConfig.h"
#include "EscargotPublic.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/Document.h"
#include "core/dom/canvas/TextMetrics.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/canvas/font/Font.h"

namespace Starfish {
TextMetrics::TextMetrics(ExecutionContext* ownerExecutionContext, Font* font,
                         String* text, float width, Unit::Location origin)
    : ScriptWrappable(this)
    , m_executionContext(ownerExecutionContext)
    , m_font(font)
    , m_text(text)
    , m_width(width)
    , m_origin(origin)
{
    STARFISH_ASSERT(ownerExecutionContext != nullptr);
}

ScriptBindingInstance* TextMetrics::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

const Unit::Rect& TextMetrics::inkBounds()
{
    if (!m_inkBounds) {
        m_inkBounds = m_font->inkBounds(StringView(m_text));
    }
    return m_inkBounds.value();
}

double TextMetrics::actualBoundingBoxLeft()
{
    return -(m_origin.x() + inkBounds().x());
}

double TextMetrics::actualBoundingBoxRight()
{
    return m_origin.x() + inkBounds().maxX();
}

double TextMetrics::actualBoundingBoxAscent()
{
    return -(m_origin.y() + inkBounds().y());
}

double TextMetrics::actualBoundingBoxDescent()
{
    return m_origin.y() + inkBounds().maxY();
}

double TextMetrics::fontBoundingBoxAscent()
{
    return m_font->metrics().m_ascender.toFloat() - m_origin.y();
}

double TextMetrics::fontBoundingBoxDescent()
{
    return m_origin.y() - m_font->metrics().m_descender.toFloat();
}

// The em box takes the font's ascent and descent in proportion.
double TextMetrics::emHeightAscent()
{
    const auto metrics = m_font->metrics();
    const float height = metrics.m_fontHeight.toFloat();
    const float ratio = height ? metrics.m_ascender.toFloat() / height : 0;
    return m_font->size() * ratio - m_origin.y();
}

double TextMetrics::emHeightDescent()
{
    return m_font->size() - emHeightAscent();
}

double TextMetrics::hangingBaseline()
{
    // The same place as canvasTextTop() puts it.
    const float ascender = m_font->metrics().m_ascender.toFloat();
    return ascender - ascender * 0.2f - m_origin.y();
}

double TextMetrics::alphabeticBaseline()
{
    return -m_origin.y();
}

double TextMetrics::ideographicBaseline()
{
    return -fontBoundingBoxDescent();
}
} // namespace Starfish

#endif
