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

#ifndef __StarfishTextMetrics__
#define __StarfishTextMetrics__

#ifdef STARFISH_ENABLE_CANVAS

#include "binding/ScriptWrappable.h"
#include "core/style/Unit.h"

namespace Starfish {

class Font;

// https://html.spec.whatwg.org/multipage/canvas.html#textmetrics
class TextMetrics : public ScriptWrappable {
public:
    // The text's alphabetic baseline starts at origin, relative to the point
    // that fillText() would take.
    TextMetrics(ExecutionContext* ownerExecutionContext, Font* font,
                String* text, float width, Unit::Location origin);
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(TextMetrics);
    virtual ScriptBindingInstance* scriptBindingInstance();

    DEFINE_GETTER(double, width);
    double actualBoundingBoxLeft();
    double actualBoundingBoxRight();
    double fontBoundingBoxAscent();
    double fontBoundingBoxDescent();
    double actualBoundingBoxAscent();
    double actualBoundingBoxDescent();
    double emHeightAscent();
    double emHeightDescent();
    double hangingBaseline();
    double alphabeticBaseline();
    double ideographicBaseline();

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

private:
    const Unit::Rect& inkBounds();

    ExecutionContext* m_executionContext;
    Font* m_font;
    String* m_text;
    double m_width;
    Unit::Location m_origin;
    // Most callers read only the width, and this has to load every glyph.
    Optional<Unit::Rect> m_inkBounds;
};
} // namespace Starfish
#endif
#endif
