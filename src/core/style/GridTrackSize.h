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

#ifndef __StarfishGridTrackSize__
#define __StarfishGridTrackSize__

#include "GridLength.h"

namespace Starfish {

enum class GridTrackSizeType {
    kLength,
    kMinMax,
    kMinContent,
    kMaxContent,
    kFitContent,
    kLineNames,
    kFixedRepeat,
    kAutoRepeat,
};

class GridTrackSize : public gc {
public:
    static String* toStringWithGridLengths(GCVector<GridTrackSize*>* v);
    static bool equals(const GCVector<GridTrackSize*>& lhs,
                       const GCVector<GridTrackSize*>& rhs);

    GridTrackSize(GridTrackSizeType type);

    GridTrackSizeType type() const
    {
        return m_type;
    }

    template <typename T>
    T* as()
    {
        return static_cast<T*>(this);
    }

    bool equals(GridTrackSize* other);

    String* toString();

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs) = 0;

protected:
    GridTrackSizeType m_type;
};

class GridTrackSizeLength : public GridTrackSize {
public:
    GridTrackSizeLength(const GridLength& length);

    GridLength gridLegnth() const
    {
        return m_length;
    }

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs);

private:
    GridLength m_length;
};

// fit-content( <length-percentage [0,∞]> )
class GridTrackSizeFitContent : public GridTrackSize {
public:
    GridTrackSizeFitContent(const Length& limit);

    const Length& limit() const
    {
        return m_limit.length();
    }

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs);

private:
    GridLength m_limit;
};

// The <line-names> between two tracks of a track list; it names the line
// after the tracks that come before it.
class GridTrackSizeLineNames : public GridTrackSize {
public:
    GridTrackSizeLineNames(const GCVector<String*>& names);

    const GCVector<String*>& names() const
    {
        return m_names;
    }

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs)
    {
    }

private:
    GCVector<String*> m_names;
};

class GridTrackSizeMinMax : public GridTrackSize {
public:
    GridTrackSizeMinMax(const GridLength& min, const GridLength& max);

    GridLength min() const
    {
        return m_min;
    }

    GridLength max() const
    {
        return m_max;
    }

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs);

private:
    GridLength m_min;
    GridLength m_max;
};

class GridTrackSizeMinContent : public GridTrackSize {
public:
    GridTrackSizeMinContent();

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs)
    {
    }
};

class GridTrackSizeMaxContent : public GridTrackSize {
public:
    GridTrackSizeMaxContent();

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs)
    {
    }
};

class GridTrackSizeRepeat : public GridTrackSize {
public:
    GridTrackSizeRepeat(GridTrackSizeType type,
                        const GCVector<GridTrackSize*>& gridTrackSizes);

    const GCVector<GridTrackSize*>& gridTrackSizes()
    {
        return m_gridTrackSizes;
    }

    virtual void checkComputed(Length curFontSize, Length rootFontSize,
                               Font* font, LayoutSize windowSize,
                               ComputedStyle* cs);

protected:
    GCVector<GridTrackSize*> m_gridTrackSizes;
};

// css-grid-1 #overlarge-grids lets a UA clamp a grid that memory cannot
// hold; repeat() never expands past this many tracks per track list.
static const uint32_t kGridMaxRepeatTracks = 10000;

class GridTrackSizeFixedRepeat : public GridTrackSizeRepeat {
public:
    GridTrackSizeFixedRepeat(const GCVector<GridTrackSize*>& gridTrackSizes,
                             uint32_t repeatCount);

    uint32_t repeatCount()
    {
        return m_repeatCount;
    }

private:
    uint32_t m_repeatCount;
};

enum class AutoRepeatType {
    kAutoFit,
    kAutoFill,
};

class GridTrackSizeAutoRepeat : public GridTrackSizeRepeat {
public:
    GridTrackSizeAutoRepeat(const GCVector<GridTrackSize*>& gridTrackSizes,
                            AutoRepeatType autoRepeatType);

    AutoRepeatType autoRepeatType()
    {
        return m_autoRepeatType;
    }

private:
    AutoRepeatType m_autoRepeatType;
};

} // namespace Starfish

#endif
