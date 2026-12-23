/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#include "AnimatedValue.h"

#include "core/style/ComputedStyle.h"
#include "core/style/CalcData.h"
#include "core/style/Length.h"
#include "core/style/LengthUtil.h"
#include "core/dom/Element.h"
#include "core/dom/Document.h"
#include "core/style/FilterFunctions.h"

namespace Starfish {

Optional<AnimatedValue*> AnimatedValue::create(
    ComputedStyle* style, Element* element, const CSSStyleValuePair& property,
    const CSSStyleValuePair::KeyKind& keyKind, size_t layer,
    bool neededOriginProperty)
{
    STARFISH_ASSERT(style != nullptr);

    // Rolling back the animation origin requires the underlying cascade.
    // Until that is available here, leave this property unanimated.
    if (property.valueKind() == CSSStyleValuePair::Revert) {
        return NullOption;
    }

    switch (keyKind) {
    case CSSStyleValuePair::Color:
        if (neededOriginProperty) {
            return new AnimatedValue(style->color());
        }
        // css-color-4 #currentcolor-color: in color itself, currentcolor
        // is the inherited color.
        if (property.valueKind() ==
                CSSStyleValuePair::ValueKind::NamedColorValueKind &&
            property.namedColorValue() == NamedColor::currentColor) {
            return new AnimatedValue(
                element->renderingParentNode()->style()->color());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::BackgroundColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->backgroundColor());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::BorderBottomColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().bottom().color());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::BorderLeftColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().left().color());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::BorderRightColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().right().color());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::BorderTopColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().top().color());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::CaretColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->caretColor());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::OutlineColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->outlineColor());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::TextDecorationColor:
        if (neededOriginProperty) {
            return new AnimatedValue(style->textDecorationColor());
        }
        return AnimatedValue::createAnimatedValueFromColor(style, property);
    case CSSStyleValuePair::Width:
        if (neededOriginProperty) {
            return new AnimatedValue(style->width());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MaxWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->maxWidth());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MinWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->minWidth());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MarginTop:
        if (neededOriginProperty) {
            return new AnimatedValue(style->margin().top());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MarginRight:
        if (neededOriginProperty) {
            return new AnimatedValue(style->margin().right());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MarginBottom:
        if (neededOriginProperty) {
            return new AnimatedValue(style->margin().bottom());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MarginLeft:
        if (neededOriginProperty) {
            return new AnimatedValue(style->margin().left());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::BorderTopWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().top().width());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::BorderRightWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().right().width());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::BorderBottomWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().bottom().width());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::BorderLeftWidth:
        if (neededOriginProperty) {
            return new AnimatedValue(style->border().left().width());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::PaddingTop:
        if (neededOriginProperty) {
            return new AnimatedValue(style->padding().top());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::PaddingRight:
        if (neededOriginProperty) {
            return new AnimatedValue(style->padding().right());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::PaddingBottom:
        if (neededOriginProperty) {
            return new AnimatedValue(style->padding().bottom());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::PaddingLeft:
        if (neededOriginProperty) {
            return new AnimatedValue(style->padding().left());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::Height:
        if (neededOriginProperty) {
            return new AnimatedValue(style->height());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MaxHeight:
        if (neededOriginProperty) {
            return new AnimatedValue(style->maxHeight());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::MinHeight:
        if (neededOriginProperty) {
            return new AnimatedValue(style->minHeight());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::Left:
        if (neededOriginProperty) {
            return new AnimatedValue(style->left());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::Right:
        if (neededOriginProperty) {
            return new AnimatedValue(style->right());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::Top:
        if (neededOriginProperty) {
            return new AnimatedValue(style->top());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::Bottom:
        if (neededOriginProperty) {
            return new AnimatedValue(style->bottom());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::FontSize:
        if (neededOriginProperty) {
            return new AnimatedValue(style->fontSize());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
        break;
    case CSSStyleValuePair::BackgroundPositionX:
        if (neededOriginProperty) {
            return new AnimatedValue(style->backgroundPositionX(layer));
        }

        if (style->backgroundLayerSize() > 0) {
            return AnimatedValue::createAnimatedValueFromBackgroundPosition(
                property, layer);
        } else {
            // TODO: Consider how to handle in this case.
            STARFISH_UNIMPLEMENTED();
        }
        break;
    case CSSStyleValuePair::BackgroundPositionY:
        if (neededOriginProperty) {
            return new AnimatedValue(style->backgroundPositionY(layer));
        }

        if (style->backgroundLayerSize() > 0) {
            return AnimatedValue::createAnimatedValueFromBackgroundPosition(
                property, layer);
        } else {
            // TODO: Consider how to handle in this case.
            STARFISH_UNIMPLEMENTED();
        }
        break;
    case CSSStyleValuePair::MaskPositionX:
        if (neededOriginProperty) {
            return new AnimatedValue(style->maskPositionX(layer));
        }
        return AnimatedValue::createAnimatedValueFromBackgroundPosition(
            property, layer);
    case CSSStyleValuePair::MaskPositionY:
        if (neededOriginProperty) {
            return new AnimatedValue(style->maskPositionY(layer));
        }
        return AnimatedValue::createAnimatedValueFromBackgroundPosition(
            property, layer);
    case CSSStyleValuePair::BackgroundSize:
        if (style->backgroundLayerSize() > 0) {
            if (neededOriginProperty) {
                return new AnimatedValue(
                    style->backgroundSizeLengthValue(layer));
            }
            return AnimatedValue::createAnimatedValueFromBackgroundSize(
                property, layer);
        } else {
            // TODO: Consider how to handle in this case.
            STARFISH_UNIMPLEMENTED();
        }
        break;
    case CSSStyleValuePair::Opacity:
        if (neededOriginProperty) {
            return new AnimatedValue(style->opacity());
        }

        if (property.valueKind() == CSSStyleValuePair::ValueKind::Number) {
            return new AnimatedValue(property.numberValue());
        } else {
            STARFISH_UNIMPLEMENTED();
            return nullptr;
        }
        break;
    case CSSStyleValuePair::Transform:
        if (neededOriginProperty) {
            StyleTransformDataGroup* transform = style->transforms();
            if (transform) {
                return new AnimatedValue(transform);
            } else {
                return new AnimatedValue(new StyleTransformDataGroup());
            }
        }
        if (property.valueKind() == CSSStyleValuePair::ValueKind::None) {
            // CSS Transforms interpolates none as an empty transform list.
            return new AnimatedValue(new StyleTransformDataGroup());
        }

        if (property.valueKind() ==
            CSSStyleValuePair::ValueKind::TransformFunctions) {
            auto transformValue = property.transformValue();
            ComputedStyle receiver(style);
            transformValue->toTransformDataGroup(element, &receiver);
            STARFISH_ASSERT(receiver.transforms() != nullptr);
            return new AnimatedValue(receiver.transforms());
        } else {
            return nullptr;
        }
        break;
    case CSSStyleValuePair::KeyKind::TransformOrigin: {
        if (neededOriginProperty) {
            return new AnimatedValue(style->transformOrigin());
        }
        auto* transformOrigin = style->transformOrigin();
        ComputedStyle receiver(style);
        receiver.ensureTransformOrigin()->initializeOriginValue(property);
        return new AnimatedValue(receiver.transformOrigin());
    }
    case CSSStyleValuePair::KeyKind::Translate:
    case CSSStyleValuePair::KeyKind::Rotate:
    case CSSStyleValuePair::KeyKind::Scale:
        if (neededOriginProperty) {
            return createFromIndividualTransform(style, keyKind);
        }
        if (property.valueKind() == CSSStyleValuePair::ValueKind::Inherit) {
            return createFromIndividualTransform(
                element->renderingParentNode()->style(), keyKind);
        }
        if (keyKind == CSSStyleValuePair::KeyKind::Translate) {
            return new AnimatedValue(IndividualTranslate::create(property));
        }
        if (keyKind == CSSStyleValuePair::KeyKind::Rotate) {
            return new AnimatedValue(IndividualRotate::create(property));
        }
        return new AnimatedValue(IndividualScale::create(property));
    case CSSStyleValuePair::KeyKind::X:
        if (neededOriginProperty) {
            return new AnimatedValue(style->x());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::Y:
        if (neededOriginProperty) {
            return new AnimatedValue(style->y());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::CX:
        if (neededOriginProperty) {
            return new AnimatedValue(style->cx());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::CY:
        if (neededOriginProperty) {
            return new AnimatedValue(style->cy());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::RX:
        if (neededOriginProperty) {
            return new AnimatedValue(style->rx());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::RY:
        if (neededOriginProperty) {
            return new AnimatedValue(style->ry());
        }
        return AnimatedValue::createAnimatedValueFromLength(property);
    case CSSStyleValuePair::KeyKind::Fill:
        if (!neededOriginProperty) {
            if (property.valueKind() ==
                CSSStyleValuePair::ValueKind::ColorValueKind) {
                return AnimatedValue::createAnimatedValueFromColor(style,
                                                                   property);
            }
        }
        FALLTHROUGH;
    case CSSStyleValuePair::KeyKind::Filter:
        if (!neededOriginProperty) {
            return AnimatedValue::createAnimatedValueFromFilter(property);
        }
        FALLTHROUGH;
    default:
        STARFISH_UNIMPLEMENTED();
        return Optional<AnimatedValue*>();
    }

    return Optional<AnimatedValue*>();
}

Optional<AnimatedValue*> AnimatedValue::createForSVGAnimation(
    Element* element, const CSSStyleValuePair& property,
    const CSSStyleValuePair::KeyKind& keyKind)
{
    // Create AnimatedValues for SVG's animation attribues.

    switch (keyKind) {
    case CSSStyleValuePair::KeyKind::X:
    case CSSStyleValuePair::KeyKind::Y:
    case CSSStyleValuePair::KeyKind::CX:
    case CSSStyleValuePair::KeyKind::CY:
    case CSSStyleValuePair::KeyKind::RX:
    case CSSStyleValuePair::KeyKind::RY:
    case CSSStyleValuePair::KeyKind::Width:
    case CSSStyleValuePair::KeyKind::Height:
    case CSSStyleValuePair::KeyKind::Transform:
    case CSSStyleValuePair::KeyKind::Unknown:
        if (property.valueKind() ==
            CSSStyleValuePair::ValueKind::TransformFunctions) {
            // dummy computed style to create StyleTransformDataGroup.
            ComputedStyle dummy(element->document()->style());

            auto transformValue = property.transformValue();
            transformValue->toTransformDataGroup(element, &dummy);
            STARFISH_ASSERT(dummy.transforms() != nullptr);
            return new AnimatedValue(dummy.transforms());
        } else if (property.valueKind() ==
                   CSSStyleValuePair::ValueKind::AnimateMotionValueKind) {
            return new AnimatedValue(property.animateMotion());
        } else {
            return AnimatedValue::createAnimatedValueFromLength(property);
        }
    case CSSStyleValuePair::KeyKind::Fill:
        // shortcut: a SMIL animation can begin before its element has a
        // style; currentcolor then takes the document's, the initial color.
        // Resolve it when sampling if pages need the element's.
        return AnimatedValue::createAnimatedValueFromColor(
            element->style() ? element->style() : element->document()->style(),
            property);
    default:
        STARFISH_UNIMPLEMENTED();
        return Optional<AnimatedValue*>();
    }

    return Optional<AnimatedValue*>();
}

Optional<AnimatedValue*> AnimatedValue::createAnimatedValueFromColor(
    ComputedStyle* style, const CSSStyleValuePair& property)
{
    if (property.valueKind() == CSSStyleValuePair::ValueKind::ColorValueKind) {
        return new AnimatedValue(property.colorValue());
    } else if (property.valueKind() ==
               CSSStyleValuePair::ValueKind::NamedColorValueKind) {
        // currentcolor: the element's own color, as for color-mix() below.
        // shortcut: taken when the animation starts, so a later change of
        // color is not followed; resolve it per sample if pages need it.
        if (property.namedColorValue() == NamedColor::currentColor) {
            return new AnimatedValue(style->color());
        }
        return new AnimatedValue(
            NamedColor::namedColorToColor(property.namedColorValue()));
    } else if (property.valueKind() ==
               CSSStyleValuePair::ValueKind::UnresolvedColorValueKind) {
        // Resolve against the animated element's style, as the cascade
        // does once the style is final (ComputedStyle::resolvePendingColors).
        // Deviation: for the `color` property itself css-color-4
        // #currentcolor-color means the inherited color (handled for a
        // plain currentcolor in create()); the element's own color stands
        // in here.
        return new AnimatedValue(property.unresolvedColorValue()->resolve(
            style->color(), style->usedColorSchemeIsDark()));
    } else {
        // FIXME: Leave it as is to avoid regression. However, at some point it
        // will have to be replaced by an empty optional.

        // TODO: Consider how to handle in this case.
        STARFISH_UNIMPLEMENTED();
        return new AnimatedValue(Unit::Color(0, 0, 0, 0));
    }
}

Optional<AnimatedValue*> AnimatedValue::createAnimatedValueFromLength(
    const CSSStyleValuePair& property)
{
    if (property.valueKind() == CSSStyleValuePair::ValueKind::Length) {
        return new AnimatedValue(property.lengthValue());
    } else if (property.valueKind() ==
               CSSStyleValuePair::ValueKind::CalcValueKind) {
        return new AnimatedValue(property.lengthValue());
    } else if (property.valueKind() == CSSStyleValuePair::ValueKind::Auto) {
        return new AnimatedValue(Length());
    } else if (property.valueKind() ==
               CSSStyleValuePair::ValueKind::Percentage) {
        return new AnimatedValue(
            Length(Length::Percent, property.percentageValue()));
    } else {
        // FIXME: Leave it as is to avoid regression. However, at some point it
        // will have to be replaced by an empty optional.

        // TODO: Consider how to handle in this case.
        STARFISH_UNIMPLEMENTED();
        return new AnimatedValue(Length(Length::Fixed, 0));
    }
}

Optional<AnimatedValue*>
AnimatedValue::createAnimatedValueFromBackgroundPosition(
    const CSSStyleValuePair& property, size_t layer)
{
    Optional<Length> maybeLength;
    if (property.valueKind() == CSSStyleValuePair::ValueKind::ValueListKind) {
        ValueList* list = property.multiValue();
        if (list->size() > layer) {
            maybeLength =
                LengthUtil::backgroundPositionToLength((*list)[layer]);
        } else {
            maybeLength = LengthUtil::backgroundPositionToLength(
                (*list)[list->size() - 1]);
        }
    } else {
        // Only the shorthand stores one position per layer. A longhand
        // declared on its own holds a single value, which applies to every
        // layer as the list is repeated to match the number of images
        // (css-backgrounds-3 #layering).
        maybeLength = LengthUtil::backgroundPositionToLength(property);
    }

    if (maybeLength) {
        return new AnimatedValue(maybeLength.value());
    } else {
        STARFISH_UNIMPLEMENTED();
    }

    return Optional<AnimatedValue*>();
}

Optional<AnimatedValue*> AnimatedValue::createAnimatedValueFromBackgroundSize(
    const CSSStyleValuePair& property, size_t layer)
{
    Optional<LengthSize> maybeLengthSize;
    if (property.valueKind() == CSSStyleValuePair::ValueKind::ValueListKind) {
        ValueList* list = property.multiValue();
        if (list->size() > layer) {
            maybeLengthSize =
                LengthUtil::backgroundSizeToLengthSize((*list)[layer]);
        } else {
            maybeLengthSize = LengthUtil::backgroundSizeToLengthSize(
                (*list)[list->size() - 1]);
        }
    }

    if (maybeLengthSize) {
        return new AnimatedValue(maybeLengthSize.value());
    } else {
        STARFISH_UNIMPLEMENTED();
    }

    return Optional<AnimatedValue*>();
}

Optional<AnimatedValue*> AnimatedValue::createAnimatedValueFromFilter(
    const CSSStyleValuePair& property)
{
    if (property.valueKind() == CSSStyleValuePair::ValueKind::None) {
        // none: the task interpolates with the other side's identity.
        return new AnimatedValue(static_cast<FilterFunction*>(nullptr));
    }
    if (property.valueKind() == CSSStyleValuePair::ValueKind::ValueListKind) {
        ValueList* list = property.multiValue();
        if (list->size() == 1) {
            CSSStyleValuePair property = (*list)[0];
            if (property.valueKind() ==
                CSSStyleValuePair::ValueKind::FilterFunctionValueKind) {
                FilterFunction* filterFunc =
                    FilterFunction::create(*property.filterFunctionValue());
                return new AnimatedValue(filterFunc);
            }
        } else {
            STARFISH_UNIMPLEMENTED();
        }
    }
    return Optional<AnimatedValue*>();
}

Optional<AnimatedValue*> AnimatedValue::createAnimatedValueFromAnimateMotion(
    const CSSStyleValuePair& property)
{
    return new AnimatedValue(property.animateMotion());
}

AnimatedValue* AnimatedValue::createFromIndividualTransform(
    ComputedStyle* style, CSSStyleValuePair::KeyKind keyKind)
{
    if (keyKind == CSSStyleValuePair::KeyKind::Translate) {
        return new AnimatedValue(style->translate());
    }
    if (keyKind == CSSStyleValuePair::KeyKind::Rotate) {
        return new AnimatedValue(style->rotate());
    }
    STARFISH_ASSERT(keyKind == CSSStyleValuePair::KeyKind::Scale);
    return new AnimatedValue(style->scale());
}

void AnimatedValue::changeToFixedIfNeeded(Length curFontSize,
                                          Length rootFontSize, Font* font,
                                          LayoutUnit viewportWidth,
                                          LayoutUnit viewportHeight,
                                          Optional<ComputedStyle*> cs)
{
    if (isLength()) {
        if (!getLength().isFixed()) {
            Length length = getLength();
            length.changeToFixedIfNeeded(curFontSize, rootFontSize, font,
                                         viewportWidth, viewportHeight, cs);
            setLength(length);
        }
    }

    if (isTransformOriginData()) {
        if (m_data.m_transformOriginData->originValue()) {
            TransformOriginData* originValue =
                m_data.m_transformOriginData->originValue();
            originValue->getXAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, viewportWidth, viewportHeight,
                cs);
            originValue->getYAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, viewportWidth, viewportHeight,
                cs);
            originValue->getZAxis().changeToFixedIfNeeded(
                curFontSize, rootFontSize, font, viewportWidth, viewportHeight,
                cs);
        }
    }

    if (m_type == ValueType::Translate && m_data.m_translate) {
        m_data.m_translate->changeToFixedIfNeeded(
            curFontSize, rootFontSize, font,
            LayoutSize(viewportWidth, viewportHeight), cs);
    }

    if (isFilter() && getFilterValue()) {
        getFilterValue()->checkComputed(
            curFontSize, rootFontSize, font,
            LayoutSize(viewportWidth, viewportHeight),
            cs ? cs.value() : nullptr);
    }
}

} // namespace Starfish
