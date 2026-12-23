/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishIndividualTransforms__
#define __StarfishIndividualTransforms__

#include "core/style/Length.h"

namespace Starfish {

class CSSStyleValuePair;

// The computed values of the translate, rotate, and scale properties
// (css-transforms-2 #individual-transforms); `none` is an absent value. Styles
// share them through `inherit`, so a new value takes a new object. When only
// one end of an animation is none, it counts as the identity.

class IndividualTranslate : public gc {
public:
    static Optional<IndividualTranslate*> create(
        const CSSStyleValuePair& value);
    static Optional<IndividualTranslate*> interpolate(
        Optional<IndividualTranslate*> from, Optional<IndividualTranslate*> to,
        float progress);

    IndividualTranslate(const Length& x, const Length& y, const Length& z)
        : m_x(x)
        , m_y(y)
        , m_z(z)
    {
    }

    const Length& x() const
    {
        return m_x;
    }

    const Length& y() const
    {
        return m_y;
    }

    const Length& z() const
    {
        return m_z;
    }

    void changeToFixedIfNeeded(const Length& curFontSize,
                               const Length& rootFontSize, Optional<Font*> font,
                               const LayoutSize& windowSize,
                               Optional<ComputedStyle*> cs)
    {
        for (Length* offset : { &m_x, &m_y, &m_z }) {
            offset->changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                          windowSize.width(),
                                          windowSize.height(), cs);
        }
    }

    bool operator==(const IndividualTranslate& o) const
    {
        return m_x == o.m_x && m_y == o.m_y && m_z == o.m_z;
    }

private:
    Length m_x;
    Length m_y;
    Length m_z;
};

class IndividualRotate : public gc {
public:
    static Optional<IndividualRotate*> create(const CSSStyleValuePair& value);
    static Optional<IndividualRotate*> interpolate(
        Optional<IndividualRotate*> from, Optional<IndividualRotate*> to,
        float progress);

    IndividualRotate(float x, float y, float z, float angle)
        : m_x(x)
        , m_y(y)
        , m_z(z)
        , m_angle(angle)
    {
    }

    float x() const
    {
        return m_x;
    }

    float y() const
    {
        return m_y;
    }

    float z() const
    {
        return m_z;
    }

    // In degrees.
    float angle() const
    {
        return m_angle;
    }

    // Like rotate3d(), a rotation around another axis than z has no effect.
    float angleAroundZ() const
    {
        if (m_x || m_y || !m_z) {
            return 0;
        }
        return m_z < 0 ? -m_angle : m_angle;
    }

    bool operator==(const IndividualRotate& o) const
    {
        return m_x == o.m_x && m_y == o.m_y && m_z == o.m_z &&
               m_angle == o.m_angle;
    }

    void* operator new(size_t size)
    {
        return GC_MALLOC_ATOMIC(size);
    }
    void* operator new[](size_t size) = delete;

private:
    IndividualRotate withUnitAxis() const;

    float m_x;
    float m_y;
    float m_z;
    float m_angle;
};

class IndividualScale : public gc {
public:
    static Optional<IndividualScale*> create(const CSSStyleValuePair& value);
    static Optional<IndividualScale*> interpolate(
        Optional<IndividualScale*> from, Optional<IndividualScale*> to,
        float progress);

    IndividualScale(float x, float y, float z)
        : m_x(x)
        , m_y(y)
        , m_z(z)
    {
    }

    float x() const
    {
        return m_x;
    }

    float y() const
    {
        return m_y;
    }

    float z() const
    {
        return m_z;
    }

    bool operator==(const IndividualScale& o) const
    {
        return m_x == o.m_x && m_y == o.m_y && m_z == o.m_z;
    }

    void* operator new(size_t size)
    {
        return GC_MALLOC_ATOMIC(size);
    }
    void* operator new[](size_t size) = delete;

private:
    float m_x;
    float m_y;
    float m_z;
};
} // namespace Starfish

#endif
