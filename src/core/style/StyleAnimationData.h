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

#ifndef __StarfishStyleAnimationData__
#define __StarfishStyleAnimationData__

namespace Starfish {

class TimingFunction;
class AnimationKeyframe : public gc {
public:
    static TimingFunction* defaultTimingFunction();

    AnimationKeyframe()
        : m_keyframeSelector(0)
        , m_duration(CSSTime(0))
        , m_delay(CSSTime(0))
        , m_timingFunction(defaultTimingFunction())
    {
    }

    AnimationKeyframe(const AnimationKeyframe& keyframe, bool isClone = false)
        : m_keyframeSelector(keyframe.keyframeSelector())
        , m_duration(keyframe.duration())
        , m_delay(keyframe.delay())
        , m_timingFunction(keyframe.timingFunction())
    {
        if (isClone) {
            m_properties.assign(keyframe.properties().begin(),
                                keyframe.properties().end());
            if (keyframe.m_customProperties) {
                m_customProperties = new MutablePropertyValueList(
                    *keyframe.m_customProperties.value());
            }
        } else {
            m_properties.resize(keyframe.keyKinds().size());
        }
        m_keyKinds.assign(keyframe.keyKinds().begin(),
                          keyframe.keyKinds().end());
    }

    double keyframeSelector() const
    {
        return m_keyframeSelector;
    }

    void setKeyframeSelector(double keyframeSelector)
    {
        m_keyframeSelector = keyframeSelector;
    }

    CSSTime duration() const
    {
        return m_duration;
    }

    void setDuration(CSSTime duration)
    {
        m_duration = duration;
    }

    CSSTime delay() const
    {
        return m_delay;
    }

    void setDelay(CSSTime delay)
    {
        m_delay = delay;
    }

    TimingFunction* timingFunction() const
    {
        return m_timingFunction;
    }

    void setTimingFunction(TimingFunction* f)
    {
        STARFISH_ASSERT(f != nullptr);
        m_timingFunction = f;
    }

    const GCVector<CSSStyleValuePair>& properties() const
    {
        return m_properties;
    }

    const GCVector<CSSStyleValuePair::KeyKind>& keyKinds() const
    {
        return m_keyKinds;
    }

    void addProperty(CSSStyleValuePair::KeyKind keyKind,
                     CSSStyleValuePair property)
    {
        size_t idx = keyKindIndex(keyKind);
        if (idx != SIZE_MAX) {
            m_properties[idx] = property;
        } else {
            m_properties.push_back(property);
            m_keyKinds.push_back(keyKind);
        }
    }

    size_t propertySize() const
    {
        STARFISH_ASSERT(m_properties.size() == m_keyKinds.size());
        return m_properties.size();
    }

    size_t keyKindIndex(const CSSStyleValuePair::KeyKind& keyKind)
    {
        for (size_t i = 0; i < m_keyKinds.size(); i++) {
            if (keyKind == m_keyKinds[i]) {
                return i;
            }
        }
        return SIZE_MAX;
    }

    // Custom properties this keyframe sets. Unlike the properties above, a
    // keyframe that does not set one has no entry for it.
    Optional<MutablePropertyValueList*> customProperties() const
    {
        return m_customProperties;
    }

    void setCustomProperty(AtomicString name, String* value)
    {
        if (!m_customProperties) {
            m_customProperties = new MutablePropertyValueList();
        }
        m_customProperties.value()->setProperty(name, value);
    }

private:
    double m_keyframeSelector;
    CSSTime m_duration;
    CSSTime m_delay;
    TimingFunction* m_timingFunction;
    GCVector<CSSStyleValuePair> m_properties;
    // TODO: This is legacy code. CSSStyleValuePair is a key value pair. Why do
    // we need to have another vector for the KeyKind?
    GCVector<CSSStyleValuePair::KeyKind> m_keyKinds;
    Optional<MutablePropertyValueList*> m_customProperties;
};

class AnimationKeyframes : public gc {
public:
    AnimationKeyframes()
        : m_name(String::emptyString)
        , m_duration(0)
        , m_delay(0)
        , m_timingFunction(AnimationKeyframe::defaultTimingFunction())
        , m_iterationCount(1.0f)
        , m_direction(AnimationDirectionValue::Normal)
        , m_playState(AnimationPlayStateValue::Running)
        , m_fillMode(AnimationFillModeValue::None)
    {
    }

    void setName(String* name)
    {
        STARFISH_ASSERT(name != nullptr);
        m_name = name;
    }

    String* name() const
    {
        return m_name;
    }

    void setTimingFunction(TimingFunction* f)
    {
        STARFISH_ASSERT(f != nullptr);
        m_timingFunction = f;
    }

    TimingFunction* timingFunction() const
    {
        return m_timingFunction;
    }

    void setDuration(CSSTime t)
    {
        m_duration = t;
    }

    CSSTime duration() const
    {
        return m_duration;
    }

    void setDelay(CSSTime t)
    {
        m_delay = t;
    }

    CSSTime delay() const
    {
        return m_delay;
    }

    void setIterationCount(float d)
    {
        m_iterationCount = d;
    }

    float iterationCount() const
    {
        return m_iterationCount;
    }

    void setDirection(AnimationDirectionValue d)
    {
        m_direction = d;
    }

    AnimationDirectionValue direction() const
    {
        return m_direction;
    }

    void setPlayState(AnimationPlayStateValue d)
    {
        m_playState = d;
    }

    AnimationPlayStateValue playState() const
    {
        return m_playState;
    }

    void setFillMode(AnimationFillModeValue d)
    {
        m_fillMode = d;
    }

    AnimationFillModeValue fillMode() const
    {
        return m_fillMode;
    }

    size_t animationKeyframeListSize() const
    {
        return m_animationKeyframeList.size();
    }

    GCVector<AnimationKeyframe*>& animationKeyframeList()
    {
        return m_animationKeyframeList;
    }

    const GCVector<AnimationKeyframe*>& animationKeyframeList() const
    {
        return m_animationKeyframeList;
    }

    AnimationKeyframe* animationKeyframe(size_t index)
    {
        STARFISH_ASSERT(m_animationKeyframeList.size() > index);
        return m_animationKeyframeList[index];
    }

private:
    String* m_name;
    CSSTime m_duration;
    CSSTime m_delay;
    TimingFunction* m_timingFunction;
    float m_iterationCount;
    AnimationDirectionValue m_direction;
    AnimationPlayStateValue m_playState;
    AnimationFillModeValue m_fillMode;
    GCVector<AnimationKeyframe*> m_animationKeyframeList;
};

// https://drafts.csswg.org/css-animations/#animation
// StyleAnimationData represent CSS animation shorthand property.
// Constituent properties:
/// animation-delay
/// animation-direction
/// animation-duration
/// animation-fill-mode
/// animation-iteration-count
/// animation-name
/// animation-play-state
/// animation-timeline
/// animation-timing-function

// animation has a layer.
// animation = <single-animation>#
class StyleAnimationData : public gc {
public:
    StyleAnimationData()
        : m_nameSize(0)
        , m_durationSize(0)
        , m_timingFunctionSize(0)
        , m_delaySize(0)
        , m_iterationCountSize(0)
        , m_directionSize(0)
        , m_playStateSize(0)
        , m_fillModeSize(0)
    {
    }

    size_t totalAnimationKeyframesListSize()
    {
        size_t size = 0;
        for (const AnimationKeyframes& keyframes : m_animationKeyframesList) {
            size += keyframes.animationKeyframeListSize();
        }
        return size;
    }

    size_t animationKeyframesListSize()
    {
        return m_animationKeyframesList.size();
    }

    AnimationKeyframes& animationKeyframes(size_t index)
    {
        STARFISH_ASSERT(m_animationKeyframesList.size() > index);
        return m_animationKeyframesList[index];
    }

    void resizeIfNeeds(size_t index, size_t& currentSize);

    bool operator==(const StyleAnimationData& b) const
    {
        STARFISH_UNIMPLEMENTED();
        return false;
    }

    bool operator!=(const StyleAnimationData& b) const
    {
        return !operator==(b);
    }

    // animation-name /////////////////////////////
    void clearAnimationNames()
    {
        m_nameSize = 0;
    }

    void setAnimationName(String* name, size_t index)
    {
        STARFISH_ASSERT(name != nullptr);
        resizeIfNeeds(index, m_nameSize);
        m_animationKeyframesList[index].setName(name);
    }

    String* animationName(size_t index) const
    {
        STARFISH_ASSERT(m_nameSize <= m_animationKeyframesList.size());
        STARFISH_ASSERT(index < m_nameSize);
        return m_animationKeyframesList[index].name();
    }

    size_t animationNameSize()
    {
        return m_nameSize;
    }

    // animation-timing-function /////////////////////////////
    void clearTimingFunctions()
    {
        m_timingFunctionSize = 0;
    }

    void setTimingFunction(TimingFunction* f, size_t index)
    {
        STARFISH_ASSERT(f != nullptr);
        resizeIfNeeds(index, m_timingFunctionSize);
        m_animationKeyframesList[index].setTimingFunction(f);
    }

    TimingFunction* timingFunction(size_t index) const
    {
        STARFISH_ASSERT(m_timingFunctionSize <=
                        m_animationKeyframesList.size());
        if (m_timingFunctionSize == 0) {
            return AnimationKeyframe::defaultTimingFunction();
        }
        uint16_t p = index % m_timingFunctionSize;
        STARFISH_ASSERT(m_animationKeyframesList[p].timingFunction() !=
                        nullptr);
        return m_animationKeyframesList[p].timingFunction();
    }

    size_t timingFunctionSize() const
    {
        return m_timingFunctionSize;
    }

    // animation-duration /////////////////////////////
    void clearDurations()
    {
        m_durationSize = 0;
    }

    void setDuration(CSSTime duration, size_t index)
    {
        resizeIfNeeds(index, m_durationSize);
        m_animationKeyframesList[index].setDuration(duration);
    }

    CSSTime duration(size_t index) const
    {
        STARFISH_ASSERT(m_durationSize <= m_animationKeyframesList.size());
        if (m_durationSize == 0) {
            return CSSTime(0);
        }
        uint16_t p = index % m_durationSize;
        return m_animationKeyframesList[p].duration();
    }

    size_t durationSize() const
    {
        return m_durationSize;
    }

    // animation-delay /////////////////////////////
    void clearDelays()
    {
        m_delaySize = 0;
    }

    void setDelay(CSSTime delay, size_t index)
    {
        resizeIfNeeds(index, m_delaySize);
        m_animationKeyframesList[index].setDelay(delay);
    }

    CSSTime delay(size_t index) const
    {
        STARFISH_ASSERT(m_delaySize <= m_animationKeyframesList.size());
        if (m_delaySize == 0) {
            return CSSTime(0);
        }
        uint16_t p = index % m_delaySize;
        return m_animationKeyframesList[p].delay();
    }

    size_t delaySize() const
    {
        return m_delaySize;
    }

    // animation-iteration-count //////////////////////////
    void clearIterationCounts()
    {
        m_iterationCountSize = 0;
    }

    void setIterationCount(float value, size_t index)
    {
        resizeIfNeeds(index, m_iterationCountSize);
        m_animationKeyframesList[index].setIterationCount(value);
    }

    float iterationCount(size_t index) const
    {
        STARFISH_ASSERT(m_iterationCountSize <=
                        m_animationKeyframesList.size());
        if (m_iterationCountSize == 0) {
            return 1;
        }
        uint16_t p = index % m_iterationCountSize;
        return m_animationKeyframesList[p].iterationCount();
    }

    size_t iterationCountSize() const
    {
        return m_iterationCountSize;
    }

    // animation-direction //////////////////////////
    void clearDirections()
    {
        m_directionSize = 0;
    }

    void setDirection(AnimationDirectionValue value, size_t index)
    {
        resizeIfNeeds(index, m_directionSize);
        m_animationKeyframesList[index].setDirection(value);
    }

    AnimationDirectionValue direction(size_t index) const
    {
        STARFISH_ASSERT(m_directionSize <= m_animationKeyframesList.size());
        if (m_directionSize == 0) {
            return AnimationDirectionValue::Normal;
        }
        uint16_t p = index % m_directionSize;
        return m_animationKeyframesList[p].direction();
    }

    size_t directionSize() const
    {
        return m_directionSize;
    }

    // animation-play-state //////////////////////////
    void clearPlayStates()
    {
        m_playStateSize = 0;
    }

    void setPlayState(AnimationPlayStateValue value, size_t index)
    {
        resizeIfNeeds(index, m_playStateSize);
        m_animationKeyframesList[index].setPlayState(value);
    }

    AnimationPlayStateValue playState(size_t index) const
    {
        STARFISH_ASSERT(m_playStateSize <= m_animationKeyframesList.size());
        if (m_playStateSize == 0) {
            return AnimationPlayStateValue::Running;
        }
        uint16_t p = index % m_playStateSize;
        return m_animationKeyframesList[p].playState();
    }

    size_t playStateSize() const
    {
        return m_playStateSize;
    }

    // animation-fill-mode //////////////////////////
    void clearFillMode()
    {
        m_fillModeSize = 0;
    }

    void setFillMode(AnimationFillModeValue value, size_t index)
    {
        resizeIfNeeds(index, m_fillModeSize);
        m_animationKeyframesList[index].setFillMode(value);
    }

    AnimationFillModeValue fillMode(size_t index) const
    {
        STARFISH_ASSERT(m_fillModeSize <= m_animationKeyframesList.size());
        if (m_fillModeSize == 0) {
            return AnimationFillModeValue::None;
        }
        uint16_t p = index % m_fillModeSize;
        return m_animationKeyframesList[p].fillMode();
    }

    size_t fillModeSize() const
    {
        return m_fillModeSize;
    }

    bool isValidToApply(size_t index) const;

private:
    GCVector<AnimationKeyframes> m_animationKeyframesList;
    size_t m_nameSize;
    size_t m_durationSize;
    size_t m_timingFunctionSize;
    size_t m_delaySize;
    size_t m_iterationCountSize;
    size_t m_directionSize;
    size_t m_playStateSize;
    size_t m_fillModeSize;
};
} // namespace Starfish

#endif
