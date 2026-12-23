/*
 * Copyright (c) 2025-present Samsung Electronics Co., Ltd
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

#include "core/animation/Animation.h"
#include "core/animation/AnimationExecutor.h"
#include "core/animation/AnimationTask.h"
#include "core/animation/AnimationApplier.h"
#include "core/dom/AnimationEvent.h"
#include "core/dom/svg/SVGAnimationElement.h"
#include "core/dom/Document.h"
#include "core/dom/Element.h"
#include "core/dom/PseudoElement.h"
#include "core/page/WebView.h"
#include "core/style/CSSProperty.h"

namespace Starfish {

size_t ActiveElementAnimation::hashValue() const
{
    // Not cached: this object lives in conservatively scanned GC memory, and
    // a heap-pointer-derived hash cached in a member field would sit there
    // permanently, risking misidentification as a pointer on every
    // collection. m_activeAnimations (the only user) already caches this
    // safely itself (GC-safe odd-shifted storage in its robin_hash bucket).
    size_t hash = 0;
    hash_combine(hash, m_name->hashValue());
    hash_combine(hash, (size_t)m_element);
    hash_combine(hash, static_cast<size_t>(m_animationType));
    return hash;
}

bool ActiveElementAnimation::equals(const ActiveElementAnimation* other) const
{
    STARFISH_ASSERT(other != nullptr);
    return (m_name->equals(other->m_name) == true) &&
           (m_element == other->m_element) &&
           (m_animationType == other->m_animationType);
}

bool ActiveElementAnimation::isOddIteration(
    ActiveAnimationTask* activeAnimationTask)
{
    float iterationCount = this->iterationCount();
    float iterationStart = activeAnimationTask->iterationStart();

    bool ret = false;
    if (!std::isinf(iterationCount)) {
        ret = std::fmod(iterationCount - iterationStart + 1, 2) >= 1;
    } else {
        ret = std::fmod(iterationStart, 2) >= 1;
    }
    return ret;
}

bool ActiveElementAnimation::isForwardDirection(
    ActiveAnimationTask* activeAnimationTask)
{
    bool isOdd = isOddIteration(activeAnimationTask);
    AnimationDirectionValue dir = this->direction();
    bool ret = (dir == AnimationDirectionValue::Normal) ||
               (dir == AnimationDirectionValue::Alternate && isOdd) ||
               (dir == AnimationDirectionValue::AlternateReverse && !isOdd);
    return ret;
}

AnimationExecutor::ExecutionContext::ExecutionContext(
    AnimationExecutor* executor, Element* element,
    Optional<ComputedStyle*> fromStyle, Optional<Frame*> oldFrame,
    ComputedStyle* toStyle, uint64_t tick, ComputedStyleDamage& damage,
    bool (&damagedKeys)[CSSStyleValuePair::KeyKindSize])
    : m_executor(executor)
    , m_element(element)
    , m_fromStyle(fromStyle)
    , m_oldFrame(oldFrame)
    , m_toStyle(toStyle)
    , m_tick(tick)
    , m_hasActiveTask(false)
    , m_needsToCheckActiveExecutorInWebView(false)
    , m_needsToRecomputeStylePropertyDamage(false)
    , m_damage(damage)
    , m_damagedKeys(damagedKeys)
    , m_canceledAnimationProgress()
    , m_beforeRunningStates(std::make_pair(false, false))
    , m_afterRunningStates(std::make_pair(false, false))
{
}

AnimationExecutor::ExecutionContext::~ExecutionContext()
{
    if (m_needsToRecomputeStylePropertyDamage) {
        recomputeStyleDamageInAnimation();
    }

    if (m_needsToCheckActiveExecutorInWebView) {
        // Registers or unregisters an executor which has a valid animation task
        // with the active animation executor.
        m_element->document()
            ->webView()
            ->updateActiveAnimationExecutorRegistration(m_executor);
    }
}

void AnimationExecutor::ExecutionContext::begin()
{
    m_beforeRunningStates =
        std::make_pair(m_element->isRunningOpacityAnimation(),
                       m_element->isRunningTransformAnimation());
}

void AnimationExecutor::ExecutionContext::end()
{
    m_afterRunningStates =
        std::make_pair(m_element->isRunningOpacityAnimation(),
                       m_element->isRunningTransformAnimation());
}

void AnimationExecutor::ExecutionContext::recomputeStyleDamageInAnimation()
{
    // NOTE: This originated from legacy code.
    if (!m_fromStyle.hasValue()) {
        return;
    }

    m_damage = ComputedStyleDamage::ComputedStyleDamageNone;
    memset(m_damagedKeys, 0, sizeof(m_damagedKeys));

    if (!m_element->frame()) {
        m_damage = (ComputedStyleDamage)(ComputedStyleDamage::
                                             ComputedStyleDamageRebuildFrame);
    }

    m_damage = (ComputedStyleDamage)(m_damage |
                                     compareStyle(
                                         m_fromStyle.getValue(), m_toStyle,
                                         m_damagedKeys,
                                         m_element->isSVGDescendantElement()));

    if (m_afterRunningStates.first != m_beforeRunningStates.first &&
        m_toStyle->opacity() == 1) {
        m_damage =
            (ComputedStyleDamage)(m_damage |
                                  ComputedStyleDamageEstablishesStackingContext);
    }
    if (m_afterRunningStates.second != m_beforeRunningStates.second &&
        (!m_toStyle->transforms() || !m_toStyle->transforms()->size())) {
        m_damage =
            (ComputedStyleDamage)(m_damage |
                                  ComputedStyleDamageEstablishesStackingContext);
    }
}

void AnimationExecutor::iterateAnimationTasks(void (*fn)(ActiveAnimationTask*,
                                                         void*),
                                              void* data)
{
    for (size_t i = 0; i < m_activeTransitions.size(); i++) {
        fn(m_activeTransitions[i], data);
    }

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end(); animations++) {
        const auto& v = (*animations).second;
        for (size_t i = 0; i < v.size(); i++) {
            fn(v[i], data);
        }
    }
}

void AnimationExecutor::dispose()
{
    if (m_activeTransitions.size() > 0) {
        m_activeTransitions.clear();
    }
    for (auto iter = m_activeAnimations.begin();
         iter != m_activeAnimations.end(); iter++) {
        iter.value().clear();
    }
    m_activeAnimations.clear();
}

void AnimationExecutor::removeEntriesOfDocument(Document* document)
{
    for (size_t i = 0; i < m_activeTransitions.size();) {
        Element* element = m_activeTransitions[i]->targetElement();
        if (element && element->document() == document) {
            m_activeTransitions.erase(i);
        } else {
            i++;
        }
    }

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        Element* element = (*animations).first->element();
        if (element && element->document() == document) {
            animations.value().clear();
            animations = m_activeAnimations.erase(animations);
        } else {
            animations++;
        }
    }
}

void AnimationExecutor::removeEntriesOfElement(Element* element)
{
    for (size_t i = 0; i < m_activeTransitions.size();) {
        if (m_activeTransitions[i]->targetElement() == element) {
            m_activeTransitions[i]->detachFromElement();
            m_activeTransitions.erase(i);
        } else {
            i++;
        }
    }

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        ActiveElementAnimation* activeElementAnimation = (*animations).first;
        if (activeElementAnimation->element() != element) {
            animations++;
            continue;
        }
        for (auto& task : animations.value()) {
            task->detachFromElement();
        }
        // The Animation object handed out by Element.animate() has to learn
        // that its effect stopped, or its finished promise stays pending for
        // good. The animation was not replaced, so this is a cancellation, not
        // a removal.
        if (activeElementAnimation->webAnimation()) {
            activeElementAnimation->webAnimation()->notifyCanceled();
        }
        animations.value().clear();
        animations = m_activeAnimations.erase(animations);
    }
}

bool AnimationExecutor::hasActiveTransition(Element* element,
                                            CSSStyleValuePair::KeyKind p)
{
    STARFISH_ASSERT(element != nullptr);
    for (size_t i = 0; i < m_activeTransitions.size(); i++) {
        if (m_activeTransitions[i]->targetElement() == element &&
            m_activeTransitions[i]->property() == p) {
            return true;
        }
    }
    return false;
}

void AnimationExecutor::registerTransition(ActiveAnimationTask* task)
{
    m_activeTransitions.push_back(task);
    task->attachToElement();
    task->fireTransitionStartEvent();
}

bool AnimationExecutor::hasActiveAnimationTask(String* animationName,
                                               Element* element,
                                               AnimationType animationType,
                                               CSSStyleValuePair::KeyKind p,
                                               size_t layer)
{
    STARFISH_ASSERT(element != nullptr);
    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        auto activeElementAnimation = (*animations).first;
        if ((*animations).second.size() != 0) {
            for (auto task = (*animations).second.begin();
                 task != (*animations).second.end();) {
                if ((*task)->targetElement() == element &&
                    (*task)->animationType() == animationType &&
                    (*task)->property() == p &&
                    (*task)->layerIndex() == layer &&
                    activeElementAnimation->name()->equals(animationName)) {
                    return true;
                } else {
                    task++;
                }
            }
        }
        animations++;
    }
    return false;
}

void AnimationExecutor::removeActiveAnimationTaskIfNeeds(
    String* animationName, Element* element, AnimationType animationType,
    CSSStyleValuePair::KeyKind p, size_t layer)
{
    STARFISH_ASSERT(element != nullptr);

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        auto activeElementAnimation = (*animations).first;
        if ((*animations).second.size() == 0) {
            animations = m_activeAnimations.erase(animations);
        } else {
            for (auto task = (*animations).second.begin();
                 task != (*animations).second.end();) {
                if ((*task)->targetElement() == element &&
                    (*task)->animationType() == animationType &&
                    (*task)->property() == p &&
                    (*task)->layerIndex() == layer &&
                    activeElementAnimation->name()->equals(animationName)) {
                    task = animations.value().erase(task);
                } else {
                    task++;
                }
            }
            animations++;
        }
    }
}

void AnimationExecutor::cancelActiveAnimationTaskIfNeeds(
    String* animationName, Element* element, AnimationType animationType,
    CSSStyleValuePair::KeyKind p, size_t layer)
{
    STARFISH_ASSERT(element != nullptr);

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        auto activeElementAnimation = (*animations).first;
        if ((*animations).second.size() == 0) {
            animations = m_activeAnimations.erase(animations);
        } else {
            for (auto task = (*animations).second.begin();
                 task != (*animations).second.end();) {
                if ((*task)->targetElement() == element &&
                    (*task)->animationType() == animationType &&
                    (*task)->property() == p &&
                    (*task)->layerIndex() == layer &&
                    activeElementAnimation->name()->equals(animationName)) {
                    (*task)->detachFromElement();
                    task = animations.value().erase(task);
                } else {
                    task++;
                }
            }
            animations++;
        }
    }
}

void AnimationExecutor::registerAnimation(ActiveAnimationTask* task,
                                          String* name, size_t index,
                                          float iterationCount,
                                          AnimationDirectionValue direction,
                                          AnimationPlayStateValue playState,
                                          AnimationType animationType)
{
    task->attachToElement();
    task->setIterationStart(iterationCount);
    task->setDirection(direction);
    task->setIsRunning(playState == AnimationPlayStateValue::Running);

    ActiveElementAnimation* key =
        new ActiveElementAnimation(name, task->targetElement(), animationType,
                                   index, iterationCount, direction, playState);
    task->setIsForward(key->isForwardDirection(task));
    auto iter = m_activeAnimations.find(key);
    if (iter == m_activeAnimations.end()) {
        GCVector<ActiveAnimationTask*> v;
        v.push_back(task);
        m_activeAnimations.insert(std::make_pair(key, v));
    } else {
        // Because all of tasks with same property are already removed in
        // removeActiveAnimationTaskIfNeeds(), just add the task to vector.
        iter.value().push_back(task);
    }
}

void AnimationExecutor::attachWebAnimation(String* animationName,
                                           Element* element,
                                           Animation* animation)
{
    STARFISH_ASSERT(element != nullptr);

    for (auto& animations : m_activeAnimations) {
        ActiveElementAnimation* activeElementAnimation = animations.first;
        if (activeElementAnimation->element() == element &&
            activeElementAnimation->animationType() ==
                AnimationType::WebAnimation &&
            activeElementAnimation->name()->equals(animationName)) {
            activeElementAnimation->setWebAnimation(animation);
            // The generated animation name is unique, so at most one entry
            // can match.
            return;
        }
    }
}

bool AnimationExecutor::cancelWebAnimation(String* animationName,
                                           Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    bool canceled = false;
    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        ActiveElementAnimation* activeElementAnimation = (*animations).first;
        if (activeElementAnimation->element() != element ||
            activeElementAnimation->animationType() !=
                AnimationType::WebAnimation ||
            !activeElementAnimation->name()->equals(animationName)) {
            animations++;
            continue;
        }

        for (auto& task : (*animations).second) {
            task->detachFromElement();
            canceled = true;
        }
        animations = m_activeAnimations.erase(animations);
    }
    return canceled;
}

void AnimationExecutor::removeReplacedWebAnimations(String* newAnimationName,
                                                    Element* element)
{
    STARFISH_ASSERT(element != nullptr);

    // https://drafts.csswg.org/web-animations-1/#replacing-animations
    // A Web Animation past its active period keeps a task per filled
    // property, so a page that keeps calling Element.animate() would pile
    // them up forever. Once the animation named newAnimationName animates
    // every property such a finished animation still fills, the old one no
    // longer contributes anything and is removed.
    GCVector<CSSStyleValuePair::KeyKind> replacingProperties;
    for (auto& animations : m_activeAnimations) {
        ActiveElementAnimation* activeElementAnimation = animations.first;
        if (activeElementAnimation->element() == element &&
            activeElementAnimation->animationType() ==
                AnimationType::WebAnimation &&
            activeElementAnimation->name()->equals(newAnimationName)) {
            for (auto& task : animations.second) {
                replacingProperties.push_back(task->property());
            }
            break;
        }
    }
    if (replacingProperties.empty()) {
        return;
    }

    for (auto animations = m_activeAnimations.begin();
         animations != m_activeAnimations.end();) {
        ActiveElementAnimation* activeElementAnimation = (*animations).first;
        if (activeElementAnimation->element() != element ||
            activeElementAnimation->animationType() !=
                AnimationType::WebAnimation ||
            activeElementAnimation->name()->equals(newAnimationName)) {
            animations++;
            continue;
        }

        // Only a finished animation is replaceable; a task filling forwards
        // after its active period marks exactly that state.
        bool replaced = !(*animations).second.empty();
        for (auto& task : (*animations).second) {
            bool covered = false;
            for (auto& property : replacingProperties) {
                if (property == task->property()) {
                    covered = true;
                    break;
                }
            }
            if (!task->isInForwardsFillMode() || !covered) {
                replaced = false;
                break;
            }
        }
        if (!replaced) {
            animations++;
            continue;
        }

        for (auto& task : (*animations).second) {
            task->detachFromElement();
        }
        if (activeElementAnimation->webAnimation()) {
            activeElementAnimation->webAnimation()->notifyRemoved();
        }
        animations = m_activeAnimations.erase(animations);
    }
}

uint64_t AnimationExecutor::transformOpacityAnimationRemainTime()
{
    uint64_t result = 0;
    uint64_t tick = tickCount();

    struct Data {
        uint64_t* result;
        uint64_t* tick;
    } d;
    d.result = &result;
    d.tick = &tick;

    iterateAnimationTasks(
        [](ActiveAnimationTask* task, void* data) {
            Data* d = (Data*)data;
            if (task->property() == CSSStyleValuePair::KeyKind::Opacity ||
                CSSPropertyHelper::isTransformProperty(task->property())) {
                *d->result = std::max(*d->result, task->remainTime(*d->tick) +
                                                      17); // add 1/60s
            }
        },
        &d);

    return result;
}

void AnimationExecutor::checkActiveTransitionsState(ExecutionContext& context)
{
    for (size_t i = 0; i < m_activeTransitions.size(); i++) {
        STARFISH_ASSERT(m_activeTransitions[i]->isTransition());
        if (m_activeTransitions[i]->targetElement() != context.m_element) {
            continue;
        }

        bool shouldRemove = false;
        bool isCancel = true;
        // time is up
        if (m_activeTransitions[i]->fraction(context.m_tick) >= 1) {
            shouldRemove = true;
            isCancel = false;
        }

        // element invisible
        if (!shouldRemove &&
            context.m_toStyle->display() == DisplayValue::NoneDisplayValue) {
            shouldRemove = true;
        }

        // transition targetToValue changed
        if (!shouldRemove &&
            !m_activeTransitions[i]->taskCanContinue(context.m_toStyle)) {
            shouldRemove = true;
        }

        // transition property gone || other properties changed
        if (!shouldRemove) {
            StyleTransitionData* data = context.m_toStyle->transition();
            if (data == nullptr) {
                shouldRemove = true;
            } else {
                bool found = false;
                for (size_t j = 0; j < data->size(); j++) {
                    if (data->property(j) == CSSStyleValuePair::KeyKind::All) {
                        found = true;
                        break;
                    }
                    if (m_activeTransitions[i]->isKindOfTransitionProperty(
                            data->property(j))) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    shouldRemove = true;
                }
            }
        }

        if (shouldRemove) {
            if (!isCancel) {
                context.m_damagedKeys[m_activeTransitions[i]->property()] =
                    false;
                m_activeTransitions[i]->fireTransitionEndEvent();
            } else {
                auto key = m_activeTransitions[i]->property();
                double progress =
                    m_activeTransitions[i]->fraction(context.m_tick);
                context.m_canceledAnimationProgress.push_back(
                    std::make_pair(key, progress));
                m_activeTransitions[i]->fireTransitionCancelEvent(
                    context.m_tick);
            }
            m_activeTransitions[i]->detachFromElement();
            m_activeTransitions.erase(i);
            context.m_needsToRecomputeStylePropertyDamage = true;
            context.m_needsToCheckActiveExecutorInWebView = true;

            if (!m_activeTransitions.size()) {
                break;
            }
            i--;
        } else {
            context.m_hasActiveTask = true;
        }
    }
}

void AnimationExecutor::addNewActiveTransitionIfNeeds(ExecutionContext& context)
{
    if (!context.m_fromStyle.hasValue() ||
        context.m_fromStyle->display() == DisplayValue::NoneDisplayValue) {
        return;
    }

    if (context.m_toStyle->display() == DisplayValue::NoneDisplayValue ||
        context.m_toStyle->transitionLayerSize() == 0) {
        return;
    }

    if (context.m_damage == ComputedStyleDamage::ComputedStyleDamageNone) {
        return;
    }

    if (applyTransitionIfNeeds(
            context.m_element, context.m_fromStyle.getValue(),
            context.m_oldFrame, context.m_toStyle, context.m_damagedKeys,
            context.m_canceledAnimationProgress)) {
        context.m_hasActiveTask = true;
        context.m_needsToCheckActiveExecutorInWebView = true;
    }
}

void AnimationExecutor::executeActiveTransitionsStep(ExecutionContext& context)
{
    if (!context.m_hasActiveTask) {
        return;
    }

    for (size_t i = 0; i < m_activeTransitions.size(); i++) {
        if (m_activeTransitions[i]->targetElement() == context.m_element) {
            m_activeTransitions[i]->step(context.m_tick, context.m_toStyle);
        }
    }
    context.m_needsToRecomputeStylePropertyDamage = true;
}

static bool isInAnimationName(String* name, StyleAnimationData* data)
{
    for (size_t i = 0; i < data->animationNameSize(); i++) {
        if (data->animationName(i)->equals(name)) {
            return true;
        }
    }
    return false;
}

bool AnimationExecutor::hasContinuingAnimation(Element* element,
                                               CSSStyleValuePair::KeyKind p,
                                               ComputedStyle* newStyle)
{
    for (auto& pair : m_activeAnimations) {
        ActiveElementAnimation* animation = pair.first;
        if (animation->element() != element ||
            (animation->animationType() == AnimationType::KeyFramesAnimation &&
             (!newStyle->animation() ||
              !isInAnimationName(animation->name(), newStyle->animation())))) {
            continue;
        }
        for (auto* task : pair.second) {
            if (task->property() == p) {
                return true;
            }
        }
    }
    return false;
}

void AnimationExecutor::checkActiveAnimationsState(ExecutionContext& context)
{
    if (m_isRecascading) {
        // The extra pass only re-substitutes var(); the pass before it has
        // already checked this element's animations, so just step them.
        context.m_hasActiveTask = true;
        return;
    }

    double cancelTick = 0.0;
    double endTick = 0.0;
    std::set<SVGAnimationElement*> expiredAnimationTasks;
    std::set<SVGAnimationElement*> repeatedAnimationTasks;

    auto iter = m_activeAnimations.begin();
    while (iter != m_activeAnimations.end()) {
        ActiveElementAnimation* activeElementAnimation = iter.key();
        GCVector<ActiveAnimationTask*>& animationTasks = iter.value();
        if (activeElementAnimation->element() != context.m_element) {
            iter++;
            continue;
        }

        bool needsToFireAnimationEndEvent = false;
        bool needsToFireAnimationCancelEvent = false;
        bool needsToFireAnimationRepeatEvent = false;
        bool isSVGAnimation = activeElementAnimation->animationType() ==
                              AnimationType::SVGAnimation;
        float iterationCount = activeElementAnimation->iterationCount();
        // An animation whose name left animation-name is canceled, whatever
        // its fill mode.
        // https://drafts.csswg.org/css-animations-1/#animations
        bool isNameGone = activeElementAnimation->animationType() ==
                              AnimationType::KeyFramesAnimation &&
                          context.m_toStyle->animation() &&
                          !isInAnimationName(activeElementAnimation->name(),
                                             context.m_toStyle->animation());
        for (size_t i = 0; i < animationTasks.size(); i++) {
            ActiveAnimationTask* task = animationTasks[i];
            STARFISH_ASSERT(!task->isTransition());

            if (task->targetElement() != context.m_element) {
                continue;
            }

            bool shouldRemove = isNameGone;
            bool isCancel = true;
            bool isRepeat = false;
            task->setIsForward(
                activeElementAnimation->isForwardDirection(task));

            if (!isNameGone && task->didReachedToEnd()) {
                task->clearDidReachedToEnd();
                if (std::isinf(iterationCount)) {
                    float f = task->iterationStart() == 1 ? 0 : 1;
                    task->setIterationStart(f);
                    isRepeat = true;
                } else {
                    float f = task->iterationStart() - 1;
                    task->setIterationStart(f);
                    isRepeat = true;
                    if (task->iterationStart() < 1) {
                        // time is up
                        shouldRemove = true;
                        isCancel = false;
                        isRepeat = false;
                        task->setIterationStart(iterationCount);
                    }
                }
            }
            if (isRepeat) {
                // The next iteration has begun: its first frame already runs
                // in that iteration's direction, not the previous one's.
                // https://drafts.csswg.org/css-animations-1/#animation-direction
                task->setIsForward(
                    activeElementAnimation->isForwardDirection(task));
            }

            // element invisible
            if (!shouldRemove && context.m_toStyle->display() ==
                                     DisplayValue::NoneDisplayValue) {
                shouldRemove = true;
            }

            // animation property gone || other properties changed
            if (!shouldRemove &&
                task->animationType() == AnimationType::KeyFramesAnimation) {
                if (context.m_toStyle->animation()) {
                    StyleAnimationData* styleAnimationData =
                        context.m_toStyle->animation();
                    for (size_t n = 0;
                         n < styleAnimationData->animationNameSize(); n++) {
                        if (styleAnimationData->animationName(n)->equals(
                                "none")) {
                            // animation name is gone.
                            shouldRemove = true;
                        }

                        if (!activeElementAnimation->name()->equals(
                                styleAnimationData->animationName(n))) {
                            continue;
                        }

                        // CSS keeps the matched animation and updates its
                        // playback state, resuming from the held animation
                        // time.
                        // https://drafts.csswg.org/css-animations-1/#animation-play-state
                        if (!activeElementAnimation->webAnimation()) {
                            activeElementAnimation->setPlayState(
                                styleAnimationData->playState(n));
                        }
                        bool found = false;
                        AnimationKeyframes& animationKeyframes =
                            styleAnimationData->animationKeyframes(n);
                        if (task->isCustomPropertyTask()) {
                            found =
                                static_cast<ActiveCustomPropertyAnimationTask*>(
                                    task)
                                    ->isSetBy(animationKeyframes);
                        } else if (animationKeyframes
                                       .animationKeyframeListSize() > 0) {
                            AnimationKeyframe* animationKeyframe =
                                animationKeyframes.animationKeyframe(0);
                            for (auto& keyKind :
                                 animationKeyframe->keyKinds()) {
                                if (task->isKindOfTransitionProperty(keyKind)) {
                                    found = true;
                                    break;
                                }
                            }
                        }
                        if (!found) {
                            shouldRemove = true;
                        }
                    }
                } else {
                    shouldRemove = true;
                }
            }

            if (shouldRemove) {
                if (!isCancel) {
                    // css-animations-1 4.2: the active duration.
                    endTick = task->duration() * iterationCount / 1000.0;
                    needsToFireAnimationEndEvent = true;
                } else {
                    auto key = task->property();
                    double progress = task->fraction(context.m_tick);
                    context.m_canceledAnimationProgress.push_back(
                        std::make_pair(key, progress));

                    // css-animations-1 4.2: the active time at cancellation.
                    cancelTick = task->duration() *
                                 (task->completedIterations() + progress) /
                                 1000.0;
                    // A finished animation that only fills is not canceled.
                    // https://drafts.csswg.org/css-animations-2/#event-dispatch
                    if (!task->isInForwardsFillMode()) {
                        needsToFireAnimationCancelEvent = true;
                    }
                }

                // A Web Animation is not backed by the animation property of
                // the style, so its absence must not cancel the fill mode.
                bool animationPropetyHasGone =
                    !isSVGAnimation &&
                    task->animationType() != AnimationType::WebAnimation &&
                    !context.m_toStyle->animation();

                if (!task->fillsForwards() || animationPropetyHasGone ||
                    isNameGone) {
                    // This style pass already took the task's value, so the
                    // element needs another one without it.
                    if (task->isCustomPropertyTask()) {
                        m_removedCustomPropertyTargets.push_back(
                            task->targetElement());
                    }
                    task->detachFromElement();
                    animationTasks.erase(i);
                    i--;
                } else {
                    context.m_hasActiveTask = true;
                    // if already in fill-mode, we should not fire end event
                    if (task->isInForwardsFillMode()) {
                        needsToFireAnimationEndEvent = false;
                    } else {
                        task->markInForwardsFillMode();
                        task->setForwardsFillModeState(context.m_tick);
                        task->step(context.m_tick, context.m_toStyle);
                    }
                }

                if (needsToFireAnimationEndEvent && isSVGAnimation) {
                    STARFISH_ASSERT(isSVGAnimation &&
                                    task->originAnimationElement().hasValue());
                    expiredAnimationTasks.insert(
                        task->originAnimationElement().value());
                }
                context.m_needsToRecomputeStylePropertyDamage = true;
                context.m_needsToCheckActiveExecutorInWebView = true;
            } else {
                context.m_hasActiveTask = true;
                if (isRepeat && isSVGAnimation) {
                    STARFISH_ASSERT(isSVGAnimation &&
                                    task->originAnimationElement().hasValue());
                    repeatedAnimationTasks.insert(
                        task->originAnimationElement().value());
                }
            }
        }

        // Fire events
        if (activeElementAnimation->animationType() ==
            AnimationType::SVGAnimation) {
            fireSVGAnimationEvents(repeatedAnimationTasks,
                                   SVGAnimationEventType::RepeatEvent);
            fireSVGAnimationEvents(expiredAnimationTasks,
                                   SVGAnimationEventType::EndEvent);
        } else {
            if (needsToFireAnimationCancelEvent) {
                fireKeyFramesAnimationEvent(
                    KeyFramesAnimationEventType::AnimationCancel,
                    context.m_element, activeElementAnimation->name(),
                    cancelTick);
            } else if (needsToFireAnimationEndEvent) {
                fireKeyFramesAnimationEvent(
                    KeyFramesAnimationEventType::AnimationEnd,
                    context.m_element, activeElementAnimation->name(), endTick);
            }

            // An animation started by Element.animate() also reports its end
            // or its cancellation through the Animation object it returned.
            if (activeElementAnimation->webAnimation()) {
                if (needsToFireAnimationCancelEvent) {
                    activeElementAnimation->webAnimation()->notifyCanceled();
                } else if (needsToFireAnimationEndEvent) {
                    activeElementAnimation->webAnimation()->notifyFinished();
                }
            }
        }

        if (animationTasks.empty()) {
            // if animationTasks is empty, remove it from activeAnimations in
            // executor. if both activeTransitions and activeAnimations in the
            // executor are empty, it is removed from the webview's active
            // animation executor list.
            iter = m_activeAnimations.erase(iter);
        } else {
            iter++;
        }
    }
}

void AnimationExecutor::addNewActiveAnimationsIfNeeds(ExecutionContext& context)
{
    if (context.m_toStyle->display() == DisplayValue::NoneDisplayValue) {
        return;
    }

    if (!(context.m_damage &
          ComputedStyleDamage::ComputedStyleDamageAnimation)) {
        return;
    }

    if (context.m_element->didPrepareAnimation()) {
        return;
    }

    StyleAnimationData* styleAnimationData = context.m_toStyle->animation();
    if (!styleAnimationData ||
        !styleAnimationData->totalAnimationKeyframesListSize()) {
        return;
    }

    AnimationApplier animationApplier(context.m_element,
                                      AnimationType::KeyFramesAnimation,
                                      context.m_toStyle);
    if (animationApplier.apply()) {
        context.m_hasActiveTask = true;
        context.m_needsToCheckActiveExecutorInWebView = true;
    }
}

void AnimationExecutor::executeActiveAnimationsStep(ExecutionContext& context)
{
    if (!context.m_hasActiveTask) {
        return;
    }

    stepAnimationTasks(context.m_element, context.m_tick, context.m_toStyle,
                       false);
    context.m_needsToRecomputeStylePropertyDamage = true;
}

// Later in animation-name, then from Element.animate(), composites higher.
// https://drafts.csswg.org/css-animations-2/#animation-composite-order
// shortcut: animations from Element.animate() keep no creation order among
// themselves; track it once several of them animate the same property.
static bool isLowerInCompositeOrder(ActiveElementAnimation* a,
                                    ActiveElementAnimation* b)
{
    bool aIsScripted = a->animationType() == AnimationType::WebAnimation;
    bool bIsScripted = b->animationType() == AnimationType::WebAnimation;
    if (aIsScripted != bIsScripted) {
        return bIsScripted;
    }
    return a->index() < b->index();
}

void AnimationExecutor::stepAnimationTasks(Element* target, uint64_t tick,
                                           ComputedStyle* style,
                                           bool customPropertiesOnly)
{
    auto step = [&](const GCVector<ActiveAnimationTask*>& tasks) {
        for (auto* task : tasks) {
            if (task->targetElement() == target &&
                (!customPropertiesOnly || task->isCustomPropertyTask())) {
                task->step(tick, style);
            }
        }
    };

    // m_activeAnimations iterates in hash order, not composite order, so
    // collect target's animations and sort them once there are several.
    ActiveElementAnimation* first = nullptr;
    const GCVector<ActiveAnimationTask*>* firstTasks = nullptr;
    GCVector<ActiveElementAnimation*> animations;
    for (auto& pair : m_activeAnimations) {
        if (pair.first->element() != target) {
            continue;
        }
        if (!first) {
            first = pair.first;
            firstTasks = &pair.second;
            continue;
        }
        if (animations.empty()) {
            animations.push_back(first);
        }
        animations.push_back(pair.first);
    }
    if (animations.empty()) {
        if (firstTasks) {
            step(*firstTasks);
        }
        return;
    }
    std::stable_sort(animations.begin(), animations.end(),
                     isLowerInCompositeOrder);
    for (auto* animation : animations) {
        step(m_activeAnimations.find(animation).value());
    }
}

void AnimationExecutor::applyCustomPropertyAnimations(Element* target,
                                                      uint64_t tick,
                                                      ComputedStyle* style)
{
    stepAnimationTasks(target, tick, style, true);
}

// Pseudo-element styles are computed with their origin element's.
static void markForRecascade(Element* target)
{
    if (target->isPseudoElement()) {
        target = target->asPseudoElement()->originElement();
    }
    target->setNeedsStyleRecalcForAnimation();
}

bool AnimationExecutor::markCustomPropertyTargetsForRecascade()
{
    bool marked = !m_removedCustomPropertyTargets.empty();
    for (Element* target : m_removedCustomPropertyTargets) {
        markForRecascade(target);
    }
    m_removedCustomPropertyTargets.clear();
    for (auto& pair : m_activeAnimations) {
        for (auto* task : pair.second) {
            if (task->isCustomPropertyTask() &&
                static_cast<ActiveCustomPropertyAnimationTask*>(task)
                    ->takeAwaitsCascade()) {
                markForRecascade(task->targetElement());
                marked = true;
            }
        }
    }
    return marked;
}

bool AnimationExecutor::resolveUnresolvedAnimatedValues()
{
    bool resolved = false;
    for (auto& pair : m_activeAnimations) {
        for (auto* task : pair.second) {
            bool wasUnresolved = task->hasUnresolvedAnimatedValues();
            task->setIsForward(pair.first->isForwardDirection(task));
            task->resolveUnresolvedAnimatedValues();
            if (wasUnresolved && !task->hasUnresolvedAnimatedValues()) {
                markForRecascade(task->targetElement());
                resolved = true;
            }
        }
    }
    return resolved;
}

void AnimationExecutor::fireKeyFramesAnimationEvent(
    KeyFramesAnimationEventType type, Element* element, String* animationName,
    double elapsedTime)
{
    AnimationEventInit init;
    init.setAnimationName(animationName);
    init.setElapsedTime(elapsedTime);
    init.setBubbles(true);
    init.setCancelable(false);
    String* eventType;
    switch (type) {
    case KeyFramesAnimationEventType::AnimationStart:
        eventType =
            element->starfish()->staticStrings()->m_animationstart.localName();
        break;
    case KeyFramesAnimationEventType::AnimationCancel:
        eventType =
            element->starfish()->staticStrings()->m_animationcancel.localName();
        break;
    case KeyFramesAnimationEventType::AnimationEnd:
        eventType =
            element->starfish()->staticStrings()->m_animationend.localName();
        break;
    }

    // This comment originated from legacy.
    /// TODO add more information to init.

    AnimationEvent* event =
        new AnimationEvent(element->executionContext(), eventType, init);
    element->dispatchEventIdleTimeByUA(event);
}

void AnimationExecutor::fireSVGAnimationEvents(
    const std::set<SVGAnimationElement*>& originAnimationElements,
    SVGAnimationEventType type)
{
    for (auto& element : originAnimationElements) {
        fireSVGAnimationEvent(element, type);
    }
}

void AnimationExecutor::fireSVGAnimationEvent(Element* element,
                                              SVGAnimationEventType type)
{
    String* eventType;
    switch (type) {
    case SVGAnimationEventType::BeginEvent:
        eventType =
            element->starfish()->staticStrings()->m_beginEvent.localName();
        break;
    case SVGAnimationEventType::RepeatEvent:
        eventType =
            element->starfish()->staticStrings()->m_repeatEvent.localName();
        break;
    case SVGAnimationEventType::EndEvent:
        eventType =
            element->starfish()->staticStrings()->m_endEvent.localName();
        break;
    }

    Event* e = new Event(element->executionContext(), eventType,
                         EventInit(false, false));
    element->EventTarget::dispatchEventIdleTimeByUA(e);
}

} // namespace Starfish
