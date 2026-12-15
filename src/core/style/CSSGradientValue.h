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

#ifndef __StarfishCSSGradientValue__
#define __StarfishCSSGradientValue__

#include "core/style/Style.h"
namespace Starfish {

class CSSLinearGradientValue;
class GradientData;
class ColorStop;

enum class GradientType { LinearGradient, RadialGradient, ConicGradient };

enum SideOrConer {
    toLeft = 1 << 0,
    toRight = 1 << 1,
    toTop = 1 << 2,
    toBottom = 1 << 3
};

class CSSColorStop : public gc {
public:
    CSSColorStop()
        : m_color()
        , m_offset()
    {
    }

    CSSStyleValuePair color()
    {
        return m_color;
    }

    void setColor(CSSStyleValuePair& color)
    {
        m_color = color;
    }

    CSSStyleValuePair offset()
    {
        return m_offset;
    }

    void setOffset(CSSStyleValuePair& offset)
    {
        m_offset = offset;
    }

private:
    CSSStyleValuePair m_color;
    CSSStyleValuePair m_offset;
};

class CSSGradientValue : public gc {
public:
    CSSGradientValue(GradientType gradientType)
        : m_gradientType(gradientType)
        , m_cssColorStopList()
    {
    }

    virtual ~CSSGradientValue()
    {
    }

    GradientType type()
    {
        return m_gradientType;
    }

    bool isCacheable() const;

    virtual String* toString() = 0;
    virtual GradientData* convertToGradientData() = 0;
    virtual bool equals(CSSGradientValue* src)
    {
        if (m_gradientType != src->m_gradientType) {
            return false;
        }

        if (m_cssColorStopList.size() != src->m_cssColorStopList.size()) {
            return false;
        }

        for (size_t i = 0; i < m_cssColorStopList.size(); i++) {
            if (m_cssColorStopList[i]->color() !=
                    src->m_cssColorStopList[i]->color() ||
                m_cssColorStopList[i]->offset() !=
                    src->m_cssColorStopList[i]->offset()) {
                return false;
            }
        }

        return true;
    }

    GCVector<CSSColorStop*>& cssColorStopList()
    {
        return m_cssColorStopList;
    }

protected:
    void convertCSSColorStopsToColorStops(GCVector<ColorStop*>& out);
    String* colorStopListToString();

    GradientType m_gradientType;
    GCVector<CSSColorStop*> m_cssColorStopList;
};

class CSSLinearGradientValue : public CSSGradientValue {
public:
    CSSLinearGradientValue(CSSAngle angle = CSSAngle(180))
        : CSSGradientValue(GradientType::LinearGradient)
        , m_angle(angle)
        , m_leftOrRight()
        , m_topOrBottom()
    {
    }

    CSSAngle angle()
    {
        return m_angle;
    }

    void setAngle(CSSAngle val)
    {
        m_angle = val;
    }

    CSSStyleValuePair leftOrRight()
    {
        return m_leftOrRight;
    }

    void setLeftOrRight(CSSStyleValuePair& leftOrRight)
    {
        m_leftOrRight = leftOrRight;
    }

    CSSStyleValuePair topOrBottom()
    {
        return m_topOrBottom;
    }

    void setTopOrBottom(CSSStyleValuePair& topOrBottom)
    {
        m_topOrBottom = topOrBottom;
    }

    virtual String* toString() override;
    virtual GradientData* convertToGradientData() override;

    virtual bool equals(CSSGradientValue* src) override
    {
        if (CSSGradientValue::equals(src)) {
            CSSLinearGradientValue* s = (CSSLinearGradientValue*)src;
            return m_angle == s->m_angle && m_leftOrRight == s->m_leftOrRight &&
                   m_topOrBottom == s->m_topOrBottom;
        } else {
            return false;
        }
    }

private:
    CSSAngle m_angle;
    CSSStyleValuePair m_leftOrRight;
    CSSStyleValuePair m_topOrBottom;
};

enum class RadialGradientSizeKeyword {
    None,
    ClosetSide,
    FarthestSide,
    ClosetCorner,
    FarthestCorner
};

class CSSRadialGradientSize : public gc {
public:
    CSSRadialGradientSize()
        : m_firstRadius()
        , m_secondRadius()
        , m_keyword(RadialGradientSizeKeyword::None)
    {
    }

    CSSStyleValuePair firstRadius()
    {
        return m_firstRadius;
    }

    void setFirstRadius(CSSStyleValuePair firstRadius)
    {
        m_firstRadius = firstRadius;
    }

    CSSStyleValuePair secondRadius()
    {
        return m_secondRadius;
    }

    void setSecondRadius(CSSStyleValuePair secondRadius)
    {
        m_secondRadius = secondRadius;
    }

    bool hasValue()
    {
        return hasFirstRadius() || hasSecondRadius() || hasKeyword();
    }

    bool hasFirstRadius()
    {
        const auto& valueKind = m_firstRadius.valueKind();
        return (valueKind == CSSStyleValuePair::ValueKind::Percentage) ||
               (valueKind == CSSStyleValuePair::ValueKind::Length) ||
               (valueKind == CSSStyleValuePair::ValueKind::CalcValueKind);
    }

    bool hasSecondRadius()
    {
        const auto& valueKind = m_secondRadius.valueKind();
        return (valueKind == CSSStyleValuePair::ValueKind::Percentage) ||
               (valueKind == CSSStyleValuePair::ValueKind::Length) ||
               (valueKind == CSSStyleValuePair::ValueKind::CalcValueKind);
    }

    bool hasKeyword()
    {
        return m_keyword != RadialGradientSizeKeyword::None;
    }

    RadialGradientSizeKeyword keyword()
    {
        return m_keyword;
    }

    void setKeyword(RadialGradientSizeKeyword keyword)
    {
        m_keyword = keyword;
    }

    bool operator==(const CSSRadialGradientSize& src)
    {
        return m_firstRadius == src.m_firstRadius &&
               m_secondRadius == src.m_secondRadius &&
               m_keyword == src.m_keyword;
    }

private:
    CSSStyleValuePair m_firstRadius;
    CSSStyleValuePair m_secondRadius;
    RadialGradientSizeKeyword m_keyword;
};

enum class RadialGradientShape { None, Circle, Elipse };
class CSSRadialGradientValue : public CSSGradientValue {
public:
    CSSRadialGradientValue(
        RadialGradientShape shape = RadialGradientShape::None)
        : CSSGradientValue(GradientType::RadialGradient)
        , m_shape(shape)
        , m_size()
        , m_positionX()
        , m_positionY()
    {
    }

    CSSRadialGradientValue(RadialGradientShape shape,
                           CSSRadialGradientSize& size,
                           CSSStyleValuePair& positionX,
                           CSSStyleValuePair& positionY)
        : CSSGradientValue(GradientType::RadialGradient)
        , m_shape(shape)
        , m_size(size)
        , m_positionX(positionX)
        , m_positionY(positionY)
    {
    }

    RadialGradientShape shape()
    {
        return m_shape;
    }

    void setShape(RadialGradientShape shape)
    {
        m_shape = shape;
    }

    CSSRadialGradientSize size()
    {
        return m_size;
    }

    void setSize(CSSRadialGradientSize& size)
    {
        m_size = size;
    }

    CSSStyleValuePair positionX()
    {
        return m_positionX;
    }

    void setPositionX(CSSStyleValuePair& positionX)
    {
        m_positionX = positionX;
    }

    CSSStyleValuePair positionY()
    {
        return m_positionY;
    }

    void setPositionY(CSSStyleValuePair& positionY)
    {
        m_positionY = positionY;
    }

    virtual String* toString() override;
    virtual GradientData* convertToGradientData() override;
    virtual bool equals(CSSGradientValue* src) override
    {
        if (CSSGradientValue::equals(src)) {
            CSSRadialGradientValue* s = (CSSRadialGradientValue*)src;
            return m_shape == s->m_shape && m_size == s->m_size &&
                   m_positionX == s->m_positionX &&
                   m_positionY == s->m_positionY;
        } else {
            return false;
        }
    }

private:
    RadialGradientShape m_shape;
    CSSRadialGradientSize m_size; // size of the gradient's ending shape
    CSSStyleValuePair m_positionX;
    CSSStyleValuePair m_positionY;
};

class CSSConicGradientValue : public CSSGradientValue {
public:
    CSSConicGradientValue(bool repeating)
        : CSSGradientValue(GradientType::ConicGradient)
        , m_repeating(repeating)
        , m_angle(0)
        , m_positionX()
        , m_positionY()
    {
    }

    bool repeating()
    {
        return m_repeating;
    }

    CSSAngle angle()
    {
        return m_angle;
    }

    void setAngle(CSSAngle val)
    {
        m_angle = val;
    }

    CSSStyleValuePair positionX()
    {
        return m_positionX;
    }

    void setPositionX(CSSStyleValuePair& positionX)
    {
        m_positionX = positionX;
    }

    CSSStyleValuePair positionY()
    {
        return m_positionY;
    }

    void setPositionY(CSSStyleValuePair& positionY)
    {
        m_positionY = positionY;
    }

    virtual String* toString() override;
    virtual GradientData* convertToGradientData() override;
    virtual bool equals(CSSGradientValue* src) override
    {
        if (CSSGradientValue::equals(src)) {
            CSSConicGradientValue* s = (CSSConicGradientValue*)src;
            return m_repeating == s->m_repeating && m_angle == s->m_angle &&
                   m_positionX == s->m_positionX &&
                   m_positionY == s->m_positionY;
        } else {
            return false;
        }
    }

private:
    bool m_repeating;
    CSSAngle m_angle;
    CSSStyleValuePair m_positionX;
    CSSStyleValuePair m_positionY;
};
} // namespace Starfish

#endif
