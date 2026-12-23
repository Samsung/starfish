/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishCSSStyleDeclaration__
#define __StarfishCSSStyleDeclaration__

#include "binding/ScriptWrappable.h"
#include "core/style/Style.h"

#include <functional>

namespace Starfish {

class CSSRule;
class Element;
class Document;
class Frame;
class FrameBox;
class InlineNonReplacedBox;

CSSStyleValuePair::KeyKind lookupName(const char* buf, size_t len);

class CSSStyleDeclaration : public ScriptWrappable {
    friend class StyleResolver;
    friend class StyleRuleCSSStyleDeclaration;

public:
    static CSSStyleValuePair lengthToCSSStyleValue(Length len);

    CSSStyleDeclaration(Element* element);
    CSSStyleDeclaration(Document* document);

    void clear();

    CSSStyleDeclaration* clone(Element* element);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSStyleDeclaration);
    virtual ScriptBindingInstance* scriptBindingInstance() override;

    String* generateCSSText() const;

    void notifyNeedsStyleRecalc();
    void notifyNeedsStyleRecalc(CSSStyleValuePair::KeyKind keyKind);

    static void tokenizeCSSValue(CSSTokenVector& tokens, const char* src,
                                 size_t len, const char* seperator = "",
                                 size_t seperatorCount = 0,
                                 bool isCaseSensitive = false,
                                 bool preserveContentWS = false);

    void addValuePair(const CSSStyleValuePair& p);
    void addCSSValuePair(CSSStyleValuePair::KeyKind keyKind,
                         const CSSStyleValuePair& value);

    void removeCSSValuePair(CSSStyleValuePair::KeyKind keyKind);
    bool hasCSSValuePair(CSSStyleValuePair::KeyKind keyKind);
    // any property that could reveal the element, change its layout
    // participation, or feed arbitrary values through var()
    bool hasRenderingCriticalProperties();
    CSSStyleValuePair getCSSValuePair(CSSStyleValuePair::KeyKind keyKind);
    bool hasVarFunctionValueKindCSSValue(CSSStyleValuePair::KeyKind keyKind);

    bool shouldKeepAppearanceOrder(CSSStyleValuePair::KeyKind keyKind);

    static String* combineBoxString(String* t, String* r, String* b, String* l,
                                    bool* isCombined = nullptr);

    uint32_t length() const;

    String* item(uint32_t index);

    String* cssText() const;
    virtual void setCssText(String* text);

    String* getPropertyValue(String* name);
    String* getPropertyPriority(String* name);
    String* getPropertyValueInternal(CSSStyleValuePair::KeyKind keyKind);

    void setProperty(String* name, String* value, String* priority);

    String* removeProperty(String* name);

    // NOTE Based on IDL,
    // CSSStyleDeclaration has namedGetter, namedEnumerator, namedSetter
    Optional<String*> defaultNamedGetter(String* name);
    bool defaultNamedSetter(String* name, Optional<String*> value);
    void defaultNamedEnumerator(GCVector<String*>& enums);

    // The @font-face unicode-range descriptor, set by the @font-face parser.
    void setUnicodeRange(const char* value, size_t len, bool isImportant);

    template <typename T>
    void setProperty(T name, T value, bool isImportant, bool allowSrcProperty)
    {
        struct Params {
            CSSStyleDeclaration* self;
            std::pair<CSSStyleValuePair::KeyKind, AtomicString> result;
            bool isImportant;
        } params;
        params.self = this;
        params.isImportant = isImportant;

        // Resolve name type and custom proerty name if needed.
        name->peekUTF8Buffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                Params* params = reinterpret_cast<Params*>(data);
                params->result.first = lookupName(buf, len);

                if (params->result.first ==
                    CSSStyleValuePair::KeyKind::CustomProperty) {
                    params->result.second = AtomicString::createAtomicString(
                        ((DocumentHoldable*)params->self->m_node)->starfish(),
                        buf, len);
                }
#ifndef NDEBUG
                if (params->result.first ==
                    CSSStyleValuePair::KeyKind::Unknown) {
                    STARFISH_LOG_ERROR("Unsupported css property: %s", buf);
                }
#endif
                return 0;
            },
            &params);

        if (params.result.first == CSSStyleValuePair::KeyKind::Src &&
            !allowSrcProperty) {
            return;
        }

        value->peekUTF8Buffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                Params* params = reinterpret_cast<Params*>(data);
                CSSStyleDeclaration* self = params->self;
                CSSStyleValuePair::KeyKind kind = params->result.first;

                if (kind == CSSStyleValuePair::KeyKind::Unknown) {
                } else {
                    if (kind == CSSStyleValuePair::KeyKind::CustomProperty) {
                        self->setCustomProperty(
                            params->result.second,
                            String::createASCIIString(buf, len));
                    } else {
                        self->setPropertyInternal(kind, buf, len,
                                                  params->isImportant);
                    }
                }
                return 0;
            },
            &params);
    }

    bool setPropertyInternal(CSSStyleValuePair::KeyKind keyKind,
                             const char* value, size_t valueLength,
                             bool isImportant);

    const GCAtomicVector<CSSStyleValuePair>& cssValues()
    {
        return m_cssValues;
    }

    bool hasLogicalInset() const
    {
        return m_hasLogicalInset;
    }

    bool mayRevertInCascade() const
    {
        return m_mayRevertInCascade;
    }

    Optional<MutablePropertyValueList*> cssCustomValues()
    {
        return m_cssCustomValues;
    }

    virtual CSSRule* parentRule() const
    {
        return nullptr;
    }

    String* cssFloat()
    {
        return getPropertyValue(String::createASCIIString("float"));
    }

    void setCssFloat(String* value)
    {
        setProperty(String::createASCIIString("float"), value,
                    String::emptyString);
    }

    virtual bool isInlineStyle() const
    {
        return false;
    }

    virtual bool isComputedStyle() const
    {
        return false;
    }

    virtual void updateValue(CSSStyleValuePair::KeyKind keyKind,
                             String* customPropertyName = nullptr)
    {
        // Do nothing.
    }

    static bool parseUnitPositionShorthand(const CSSTokenVector& tokens,
                                           CSSStyleValuePair::KeyKind keykind,
                                           CSSStyleValuePair* retx,
                                           CSSStyleValuePair* rety,
                                           bool allowComma = true);
    static bool parseFontShorthand(const CSSTokenVector& tokens,
                                   CSSStyleValuePair* style,
                                   // UNSUPPORTED CSSStyleValuePair* variant,
                                   CSSStyleValuePair* weight,
                                   // UNSUPPORTED CSSStyleValuePair* stretch,
                                   CSSStyleValuePair* size,
                                   CSSStyleValuePair* lineHeight,
                                   CSSStyleValuePair* family);

protected:
    void rootPointerValueIfExists(const CSSStyleValuePair& v);
    void removeRootPointerValue(const CSSStyleValuePair& v);

    bool isShorthandProperty(CSSStyleValuePair::KeyKind keyKind);
    bool isStickyProperty(CSSStyleValuePair::KeyKind keyKind);

    bool isInInlineStyleWithVarFunctionValueKind(
        CSSStyleValuePair::KeyKind keyKind);

    enum class PropertyType {
        kLonghand,
        kShorthand,
        kSticky, // This term is not used in the web standard.
    };

    template <PropertyType type>
    String* getPropertyValueInternalFor(CSSStyleValuePair::KeyKind keyKind);

    template <PropertyType type>
    bool setPropertyInternalFor(CSSStyleValuePair::KeyKind keyKind,
                                const char* value, size_t valueLength,
                                bool isImportant);

    String* removePropertyInternal(CSSStyleValuePair::KeyKind keyKind);

    // Named property getter/setter/remover for shorthand properties.
    // These are typically implemented as a combination of long-handed
    // properties.
    String* Border();
    void setBorder(const char* value, size_t len, bool isImportant);
    void removeBorder();
    void addBorderCSSValuePairs(const CSSStyleValuePair& width,
                                const CSSStyleValuePair& style,
                                const CSSStyleValuePair& color);

    String* BorderBlockStart();
    void setBorderBlockStart(const char* value, size_t len, bool isImportant);
    void removeBorderBlockStart();
    void addFlowRelativeBorderCSSValuePairs(
        std::pair<CSSStyleValuePair::KeyKind, CSSStyleValuePair> longhands[3]);

    String* BorderBlockEnd();
    void setBorderBlockEnd(const char* value, size_t len, bool isImportant);
    void removeBorderBlockEnd();

    String* BorderInlineStart();
    void setBorderInlineStart(const char* value, size_t len, bool isImportant);
    void removeBorderInlineStart();

    String* BorderInlineEnd();
    void setBorderInlineEnd(const char* value, size_t len, bool isImportant);
    void removeBorderInlineEnd();

    String* BorderBlock();
    void setBorderBlock(const char* value, size_t len, bool isImportant);
    void removeBorderBlock();
    String* BorderInline();
    void setBorderInline(const char* value, size_t len, bool isImportant);
    void removeBorderInline();
    String* BorderBlockWidth();
    void setBorderBlockWidth(const char* value, size_t len, bool isImportant);
    void removeBorderBlockWidth();
    String* BorderBlockStyle();
    void setBorderBlockStyle(const char* value, size_t len, bool isImportant);
    void removeBorderBlockStyle();
    String* BorderBlockColor();
    void setBorderBlockColor(const char* value, size_t len, bool isImportant);
    void removeBorderBlockColor();
    String* BorderInlineWidth();
    void setBorderInlineWidth(const char* value, size_t len, bool isImportant);
    void removeBorderInlineWidth();
    String* BorderInlineStyle();
    void setBorderInlineStyle(const char* value, size_t len, bool isImportant);
    void removeBorderInlineStyle();
    String* BorderInlineColor();
    void setBorderInlineColor(const char* value, size_t len, bool isImportant);
    void removeBorderInlineColor();

    String* BorderTop();
    void setBorderTop(const char* value, size_t len, bool isImportant);
    void removeBorderTop();
    void addBorderTopCSSValuePairs(const CSSStyleValuePair& width,
                                   const CSSStyleValuePair& style,
                                   const CSSStyleValuePair& color);

    String* BorderRight();
    void setBorderRight(const char* value, size_t len, bool isImportant);
    void removeBorderRight();
    void addBorderRightCSSValuePairs(const CSSStyleValuePair& width,
                                     const CSSStyleValuePair& style,
                                     const CSSStyleValuePair& color);

    String* BorderBottom();
    void setBorderBottom(const char* value, size_t len, bool isImportant);
    void removeBorderBottom();
    void addBorderBottomCSSValuePairs(const CSSStyleValuePair& width,
                                      const CSSStyleValuePair& style,
                                      const CSSStyleValuePair& color);

    String* BorderLeft();
    void setBorderLeft(const char* value, size_t len, bool isImportant);
    void removeBorderLeft();
    void addBorderLeftCSSValuePairs(const CSSStyleValuePair& width,
                                    const CSSStyleValuePair& style,
                                    const CSSStyleValuePair& color);

    String* BorderImage();
    void setBorderImage(const char* value, size_t len, bool isImportant);
    void removeBorderImage();

    String* BorderStyle(bool* isCombined = nullptr);
    void setBorderStyle(const char* value, size_t len, bool isImportant);
    void removeBorderStyle();

    String* BorderWidth(bool* isCombined = nullptr);
    void setBorderWidth(const char* value, size_t len, bool isImportant);
    void removeBorderWidth();

    String* BorderColor(bool* isCombined = nullptr);
    void setBorderColor(const char* value, size_t len, bool isImportant);
    void removeBorderColor();

    String* BorderRadius();
    void setBorderRadius(const char* value, size_t len, bool isImportant);
    void removeBorderRadius();

    String* Background();
    void setBackground(const char* value, size_t len, bool isImportant);
    void removeBackground();

    String* BackgroundRepeat();
    void setBackgroundRepeat(const char* value, size_t len, bool isImportant);
    void removeBackgroundRepeat();

    virtual String* BackgroundPosition();
    void setBackgroundPosition(const char* value, size_t len, bool isImportant);
    void removeBackgroundPosition();

    String* GridTemplate();
    void setGridTemplate(const char* value, size_t len, bool isImportant);
    void removeGridTemplate();

    String* Inset(bool* isCombined = nullptr);
    void setInset(const char* value, size_t len, bool isImportant);
    void removeInset();
    String* InsetBlock();
    void setInsetBlock(const char* value, size_t len, bool isImportant);
    void removeInsetBlock();
    String* InsetInline();
    void setInsetInline(const char* value, size_t len, bool isImportant);
    void removeInsetInline();

    String* TextDecoration();
    void setTextDecoration(const char* value, size_t len, bool isImportant);
    void removeTextDecoration();

    String* Margin(bool* isCombined = nullptr);
    void setMargin(const char* value, size_t len, bool isImportant);
    void removeMargin();

    String* MarginBlock();
    void setMarginBlock(const char* value, size_t len, bool isImportant);
    void removeMarginBlock();

    String* MarginInline();
    void setMarginInline(const char* value, size_t len, bool isImportant);
    void removeMarginInline();

    String* Padding(bool* isCombined = nullptr);
    void setPadding(const char* value, size_t len, bool isImportant);
    void removePadding();

    String* PaddingBlock();
    void setPaddingBlock(const char* value, size_t len, bool isImportant);
    void removePaddingBlock();

    String* PaddingInline();
    void setPaddingInline(const char* value, size_t len, bool isImportant);
    void removePaddingInline();

    String* Font();
    void setFont(const char* value, size_t len, bool isImportant);
    void removeFont();

    String* Outline();
    void setOutline(const char* value, size_t len, bool isImportant);
    void removeOutline();

    String* Columns();
    void setColumns(const char* value, size_t len, bool isImportant);
    void removeColumns();

    String* Container();
    void setContainer(const char* value, size_t len, bool isImportant);
    void removeContainer();

    String* ColumnRule();
    void setColumnRule(const char* value, size_t len, bool isImportant);
    void removeColumnRule();

    String* PageBreakBefore();
    void setPageBreakBefore(const char* value, size_t len, bool isImportant);
    void removePageBreakBefore();

    String* PageBreakAfter();
    void setPageBreakAfter(const char* value, size_t len, bool isImportant);
    void removePageBreakAfter();

    String* PageBreakInside();
    void setPageBreakInside(const char* value, size_t len, bool isImportant);
    void removePageBreakInside();

    String* legacyPageBreak(CSSStyleValuePair::KeyKind longhand);
    void setLegacyPageBreak(CSSStyleValuePair::KeyKind shorthand,
                            CSSStyleValuePair::KeyKind longhand,
                            const char* value, size_t len, bool isImportant);

    String* Overflow();
    void setOverflow(const char* value, size_t len, bool isImportant);
    void removeOverflow();

    String* TextWrap();
    void setTextWrap(const char* value, size_t len, bool isImportant);
    void removeTextWrap();

    String* WhiteSpace();
    void setWhiteSpace(const char* value, size_t len, bool isImportant);
    void removeWhiteSpace();

    String* Transition();
    void setTransition(const char* value, size_t len, bool isImportant);
    void removeTransition();

    String* Animation();
    void setAnimation(const char* value, size_t len, bool isImportant);
    void removeAnimation();

    String* FlexFlow();
    void setFlexFlow(const char* value, size_t len, bool isImportant);
    void removeFlexFlow();

    String* Flex();
    void setFlex(const char* value, size_t len, bool isImportant);
    void removeFlex();

    String* ListStyle();
    void setListStyle(const char* value, size_t len, bool isImportant);
    void removeListStyle();

    String* Mask();
    void setMask(const char* value, size_t len, bool isImportant);
    void removeMask();

    String* MaskPosition();
    void setMaskPosition(const char* value, size_t len, bool isImportant);
    void removeMaskPosition();

    String* MaskRepeat();
    void setMaskRepeat(const char* value, size_t len, bool isImportant);
    void removeMaskRepeat();

    String* Gap();
    void setGap(const char* value, size_t len, bool isImportant);
    void removeGap();

    // Named property getter/setter/remover for custom properties.
    String* customProperty(String* key);
    void removeCustomProperty(String* key);
    void setCustomProperty(AtomicString key, String* value);

    // Named property setter for sticky longhand properties.
    // These implementations are not common.
    void setD(const char* value, size_t len, bool isImportant);
    void setFontFamily(const char* value, size_t len, bool isImportant);
    void setSrc(const char* value, size_t len, bool isImportant);
    void setTransitionDelay(const char* value, size_t len, bool isImportant);
    void setTransitionDuration(const char* value, size_t len, bool isImportant);
    void setTransitionProperty(const char* value, size_t len, bool isImportant);
    void setTransitionTimingFunction(const char* value, size_t len,
                                     bool isImportant);
    void setAnimationName(const char* value, size_t len, bool isImportant);
    void setAnimationDuration(const char* value, size_t len, bool isImportant);
    void setAnimationTimingFunction(const char* value, size_t len,
                                    bool isImportant);
    void setAnimationDelay(const char* value, size_t len, bool isImportant);
    void setAnimationIterationCount(const char* value, size_t len,
                                    bool isImportant);
    void setAnimationDirection(const char* value, size_t len, bool isImportant);
    void setAnimationPlayState(const char* value, size_t len, bool isImportant);
    void setAnimationFillMode(const char* value, size_t len, bool isImportant);

    String* twoLonghandShorthand(CSSStyleValuePair::KeyKind first,
                                 CSSStyleValuePair::KeyKind second);
    void setLogicalBorderSides(CSSStyleValuePair::KeyKind shorthand,
                               CSSStyleValuePair::KeyKind physicalShorthand,
                               CSSStyleValuePair::KeyKind start,
                               CSSStyleValuePair::KeyKind end,
                               const char* value, size_t length,
                               bool isImportant);
    void setLogicalInset(CSSStyleValuePair::KeyKind start,
                         CSSStyleValuePair::KeyKind end, const char* value,
                         size_t length, bool isImportant);
    void setFourSidedShorthandProperty(
        CSSStyleValuePair::KeyKind fourSidedShorthand,
        const CSSStyleValuePair::KeyKind sides[4], const char* value,
        size_t length, bool isImportant);

    void appendCSSText(StringBuilder& txtBuilder, const size_t pos,
                       const char* cssName, String* value,
                       bool isImportant) const;
    String* cssTextAffectedByAllProperty(const size_t& pos) const;
    size_t customPropertyCount() const;
    void appendCustomPropertyText(StringBuilder& text) const;

    String* UnitPosition(CSSStyleValuePair::KeyKind keyKind);
    void setUnitPosition(const char* value, size_t len, bool isImportant,
                         CSSStyleValuePair::KeyKind keyKind);
    void removeUnitPosition(CSSStyleValuePair::KeyKind keyKind);

    String* UnitRepeatStyle(CSSStyleValuePair::KeyKind keyKind);
    void setUnitRepeatStyle(const char* value, size_t len, bool isImportant,
                            CSSStyleValuePair::KeyKind keyKind);
    void removeUnitRepeatStyle(CSSStyleValuePair::KeyKind keyKind);

    bool m_mayRevertInCascade = false;
    bool m_hasLogicalInset = false;
    GCAtomicVector<CSSStyleValuePair> m_cssValues;
    Optional<MutablePropertyValueList*> m_cssCustomValues;
    GCVector<void*> m_pointerRooter;
    Node* m_node;
};

class StyleRuleCSSStyleDeclaration : public CSSStyleDeclaration {
public:
    StyleRuleCSSStyleDeclaration(CSSStyleDeclaration* src, CSSRule* parentRule);

    virtual ScriptBindingInstance* scriptBindingInstance() override;

    virtual CSSRule* parentRule() const override
    {
        return m_parentRule;
    }

    CSSStyleSheet* parentStyleSheet() const;
    void setCssText(String* text) override;

protected:
    CSSRule* m_parentRule;
};

class InlineCSSStyleDeclaration : public CSSStyleDeclaration {
public:
    InlineCSSStyleDeclaration(Element* element)
        : CSSStyleDeclaration(element)
    {
    }

    void setCssText(String* text) override;

    bool isInlineStyle() const override
    {
        return true;
    }
};

class ComputedStyleCSSStyleDeclaration : public CSSStyleDeclaration {
public:
    ComputedStyleCSSStyleDeclaration(Element* element)
        : CSSStyleDeclaration(element)
    {
    }

    void setCssText(String* text) override;

    bool isComputedStyle() const override
    {
        return true;
    }

    void layoutIfNeeds();
    void resolveStyleIfNeeds();
    void buildFrameTreeIfNeeds();

    String* BackgroundPosition() override;

    void updateValue(CSSStyleValuePair::KeyKind keyKind,
                     String* customPropertyName) override;

private:
    enum class RequiredStyleResolveStage {
        None,
        FrameTreeBuild,
        Layout,
    };

    void updateWithLengthValueForMBP(
        CSSStyleValuePair::KeyKind keykind, Frame* frame, ComputedStyle* style,
        const std::function<Length(ComputedStyle*)>& valueFromStyle,
        const std::function<LayoutUnit(FrameBox*)>& valueFromFrameBox);

    void triggerResolveComputedStyleIfNeeds(CSSStyleValuePair::KeyKind keyKind);

    Optional<ComputedStyle*> resolveStyleForProperty(
        CSSStyleValuePair::KeyKind keyKind);
    ComputedStyle* resolveStyleOfNonRenderedElement();

    RequiredStyleResolveStage requiredStage(CSSStyleValuePair::KeyKind keyKind,
                                            ComputedStyle* style);

    RequiredStyleResolveStage requiredStageForLength(const Length& length);
};
} // namespace Starfish

#endif
