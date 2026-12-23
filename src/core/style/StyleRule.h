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

#ifndef __StarfishStyleRule__
#define __StarfishStyleRule__

#include "core/style/CSSRule.h"
#include "core/style/CascadeLayer.h"
#include "core/style/ContainerQuery.h"
#include "core/style/CounterStyle.h"

namespace Starfish {

class CSSSelector;
class CSSStyleSheet;
class CSSStyleDeclaration;
class Document;
class MediaQuerySet;
class TextResource;
class StyleRule;
class StyleRuleMedia;
class StyleRuleImport;
class StyleRuleFontFace;
class StyleRuleSupports;
class StyleRuleCounterStyle;
class StyleRuleNamespace;
class StyleRuleProperty;
class StyleRuleLayerBlock;
class StyleRuleLayerStatement;
class StyleRuleContainer;
class StyleRuleKeyframe;
class StyleRuleKeyframes;

class StyleRuleBase : public gc {
public:
    StyleRuleBase(CSSRule::Type ruleType)
        : m_ruleType(ruleType)
    {
    }

    StyleRuleBase(StyleRuleBase& o)
        : m_ruleType(o.type())
    {
    }

    virtual ~StyleRuleBase()
    {
    }

    CSSRule::Type type() const
    {
        return m_ruleType;
    }

    bool isStyleRule()
    {
        return type() == CSSRule::Type::STYLE_RULE;
    }

    bool isMediaRule()
    {
        return type() == CSSRule::Type::MEDIA_RULE;
    }

    bool isImportRule()
    {
        return type() == CSSRule::Type::IMPORT_RULE;
    }

    bool isCharsetRule()
    {
        return type() == CSSRule::Type::CHARSET_RULE;
    }

    bool isNamespaceRule()
    {
        return type() == CSSRule::Type::NAMESPACE_RULE;
    }

    bool isFontFaceRule()
    {
        return type() == CSSRule::Type::FONT_FACE_RULE;
    }

    bool isKeyframesRule()
    {
        return type() == CSSRule::Type::KEYFRAMES_RULE;
    }

    bool isKeyframeRule()
    {
        return type() == CSSRule::Type::KEYFRAME_RULE;
    }

    bool isCounterStyleRule()
    {
        return type() == CSSRule::Type::COUNTER_STYLE_RULE;
    }

    bool isSupportsRule()
    {
        return type() == CSSRule::Type::SUPPORTS_RULE;
    }

    bool isDocumentRule()
    {
        return type() == CSSRule::Type::DOCUMENT_RULE;
    }

    bool isFontFeatureValuesRule()
    {
        return type() == CSSRule::Type::FONT_FEATURE_VALUES_RULE;
    }

    bool isViewportRule()
    {
        return type() == CSSRule::Type::VIEWPORT_RULE;
    }

    bool isRegionStyleRule()
    {
        return type() == CSSRule::Type::REGION_STYLE_RULE;
    }

    bool isPropertyRule()
    {
        return type() == CSSRule::Type::PROPERTY_RULE;
    }

    bool isLayerBlockRule()
    {
        return type() == CSSRule::Type::LAYER_BLOCK_RULE;
    }

    bool isLayerStatementRule()
    {
        return type() == CSSRule::Type::LAYER_STATEMENT_RULE;
    }

    bool isContainerRule()
    {
        return type() == CSSRule::Type::CONTAINER_RULE;
    }

    inline StyleRule* asStyleRule();
    inline StyleRuleMedia* asStyleRuleMedia();
    inline StyleRuleImport* asStyleRuleImport();
    inline StyleRuleFontFace* asStyleRuleFontFace();
    inline StyleRuleSupports* asStyleRuleSupports();
    inline StyleRuleCounterStyle* asStyleRuleCounterStyle();
    inline StyleRuleNamespace* asStyleRuleNamespace();
    inline StyleRuleProperty* asStyleRuleProperty();
    inline StyleRuleLayerBlock* asStyleRuleLayerBlock();
    inline StyleRuleLayerStatement* asStyleRuleLayerStatement();
    inline StyleRuleContainer* asStyleRuleContainer();
    inline StyleRuleKeyframe* asStyleRuleKeyframe();
    inline StyleRuleKeyframes* asStyleRuleKeyframes();

    CSSRule* createCSSOMWrapper(CSSStyleSheet* parent_sheet = 0) const;
    CSSRule* createCSSOMWrapper(CSSRule* parent_rule) const;

protected:
    CSSRule::Type m_ruleType;
    CSSRule* createCSSOMWrapper(CSSStyleSheet* parentSheet,
                                CSSRule* parentRule) const;
};

class StyleRule : public StyleRuleBase {
    friend class StyleResolver;
    friend class CSSStyleSheet;
    friend class AncestorSelectorFilter;

public:
    static const unsigned maximumIdentifierCount = 10;

    // CSS Shadow defines which element a shadow-scoped selector targets; rule
    // promotion is Starfish's way of routing that rule to the StyleResolver
    // which styles the target. A rule needs cross-scope routing when its
    // declaration target is not styled by the resolver which owns the shadow
    // stylesheet. See:
    // https://drafts.csswg.org/css-shadow-1/#host-element-in-tree
    // https://drafts.csswg.org/css-shadow-1/#slotted-pseudo
    enum class ShadowScopeRuleTarget {
        Local,
        Host,
        Slotted,
    };

    StyleRule(CSSSelectorList&& selectorList, CSSStyleDeclaration* decl);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    CSSSelectorList& selectorList()
    {
        return m_selectorList;
    }

    CSSStyleDeclaration* styleDeclaration()
    {
        return m_styleDeclaration;
    }

    size_t order()
    {
        return m_order;
    }

    void setOrder(size_t o)
    {
        m_order = o;
    }

    bool isUARule()
    {
        return m_isUARule;
    }

    void setIsUARule(bool b)
    {
        m_isUARule = b;
    }

    bool isSimpleIDSelector()
    {
        return m_isSimpleIDSelector;
    }

    bool isSimpleClassSelector()
    {
        return m_isSimpleClassSelector;
    }

    bool isSimpleTagSelector()
    {
        return m_isSimpleTagSelector;
    }

    bool isSimplePseudoClassHostSelector()
    {
        return m_isSimplePseudoClassHostSelector;
    }

    ShadowScopeRuleTarget shadowScopeRuleTarget()
    {
        if (isSimplePseudoClassHostSelector()) {
            return ShadowScopeRuleTarget::Host;
        }
        if (hasSlottedSelector()) {
            return ShadowScopeRuleTarget::Slotted;
        }
        return ShadowScopeRuleTarget::Local;
    }

    // True when the selector's subject (index 0; see the reversed,
    // subject-first storage order built by CSSParser::parseComplexSelector)
    // is ::slotted(). Unlike :host()'s "simple" flag, this intentionally
    // allows ancestor combinators before ::slotted() (e.g. ".x ::slotted(*)")
    // since ::slotted() is always required to be the rightmost compound.
    bool hasSlottedSelector()
    {
        return m_hasSlottedSelector;
    }

    bool hasRelationalSelector() const
    {
        return m_hasRelationalSelector;
    }

    void initFlagsRelatedWithSelectorList();
    void wrapperTakeSelectorList(CSSSelectorList& selectors);

protected:
    CSSSelectorList m_selectorList;
    CSSStyleDeclaration* m_styleDeclaration;
    size_t m_order;
    bool m_isUARule : 1;
    bool m_isSimpleIDSelector : 1;
    bool m_isSimpleClassSelector : 1;
    bool m_isSimpleTagSelector : 1;
    bool m_isSimplePseudoClassHostSelector : 1;
    bool m_hasSlottedSelector : 1;
    bool m_hasRelationalSelector : 1;

    unsigned m_identifierHashes[maximumIdentifierCount];
};

class StyleRuleGroup : public StyleRuleBase {
    friend class StyleResolver;

public:
    StyleRuleGroup(CSSRule::Type type, GCVector<StyleRuleBase*>& rules);
    StyleRuleGroup(StyleRuleGroup& o);

    GCVector<StyleRuleBase*>& childRules()
    {
        return m_childRules;
    }

    void wrapperInsertRule(unsigned index, StyleRuleBase* rule);
    void wrapperRemoveRule(unsigned index);

protected:
    GCVector<StyleRuleBase*> m_childRules;
};

class StyleRuleCondition : public StyleRuleGroup {
public:
    StyleRuleCondition(CSSRule::Type, String* condition_text,
                       GCVector<StyleRuleBase*>& rules);
    StyleRuleCondition(CSSRule::Type, GCVector<StyleRuleBase*>& rules);
    StyleRuleCondition(StyleRuleCondition&);

    virtual String* conditionText() const
    {
        return m_conditionText;
    }

    virtual void setConditionText(String* conditionText)
    {
        m_conditionText = conditionText;
    }

protected:
    String* m_conditionText;
};

class StyleRuleMedia : public StyleRuleCondition {
    friend class StyleResolver;

public:
    StyleRuleMedia(MediaQuerySet* media, GCVector<StyleRuleBase*>& rules);
    StyleRuleMedia(StyleRuleMedia& o);

    MediaQuerySet* mediaQuerySet() const
    {
        return m_mediaQuerySet;
    }

protected:
    MediaQuerySet* m_mediaQuerySet;
};

class StyleRuleImport : public StyleRuleBase {
    friend class StyleResolver;
    friend class ImportedStyleSheetDownloadClient;

public:
    StyleRuleImport(String* href, Optional<CascadeLayerName*> layerName,
                    MediaQuerySet* media);

    // The layer the imported rules go to, if any.
    Optional<CascadeLayerName*> layerName() const
    {
        return m_layerName;
    }

    MediaQuerySet* mediaQuerySet() const
    {
        return m_mediaQuerySet;
    }

    CSSStyleSheet* parentStyleSheet()
    {
        return m_parentStyleSheet;
    }

    void setParentStyleSheet(CSSStyleSheet* sheet)
    {
        m_parentStyleSheet = sheet;
    }

    void clearParentStyleSheet();

    String* href() const
    {
        return m_strHref;
    }

    CSSStyleSheet* styleSheet()
    {
        return m_generatedSheet;
    }

    void setStyleSheet(String* href, ResourceURL* baseURL, String* charset,
                       CSSStyleSheet* styleSheet);

    Document* document();
    void requestStyleSheet();
    bool isLoading() const;
    void unloadStyleSheetIfExists();

protected:
    void willStyleSheetLoad();
    void didStyleSheetLoadComplete();

    String* m_strHref;
    Optional<CascadeLayerName*> m_layerName;
    MediaQuerySet* m_mediaQuerySet;
    CSSStyleSheet* m_generatedSheet;
    TextResource* m_styleSheetTextResource;
    CSSStyleSheet* m_parentStyleSheet;
    bool m_loading;
};

class StyleRuleFontFace : public StyleRuleBase {
    friend class StyleResolver;

public:
    StyleRuleFontFace(CSSStyleDeclaration* decl);
    CSSStyleDeclaration* styleDeclaration()
    {
        return m_styleDeclaration;
    }

protected:
    CSSStyleDeclaration* m_styleDeclaration;
};

class StyleRuleSupports : public StyleRuleCondition {
    friend class StyleResolver;

public:
    StyleRuleSupports(String* conditionText, bool isSupported,
                      GCVector<StyleRuleBase*>& rules);
    StyleRuleSupports(StyleRuleSupports& o);

    bool isSupported()
    {
        return m_isSupported;
    }

    void setSupported(bool isSupported)
    {
        m_isSupported = isSupported;
    }

    bool eval(Document* doc, String* conditionText);

private:
    bool m_isSupported;
};

// An @counter-style rule (css-counter-styles-3). The descriptors live in a
// CounterStyle that starts at the initial values; names it refers to are
// resolved per document by StyleResolver::counterStyle().
class StyleRuleCounterStyle : public StyleRuleBase {
public:
    enum SpecifiedDescriptor : uint8_t {
        NegativeDescriptor = 1 << 0,
        PrefixDescriptor = 1 << 1,
        SuffixDescriptor = 1 << 2,
        RangeDescriptor = 1 << 3,
        PadDescriptor = 1 << 4,
        SymbolsDescriptor = 1 << 5,
    };

    StyleRuleCounterStyle(String* name);

    String* name() const
    {
        return m_descriptors->name();
    }

    CounterStyle* descriptors() const
    {
        return m_descriptors;
    }

    Optional<String*> extendsName() const
    {
        return m_extendsName;
    }

    void setExtendsName(Optional<String*> name)
    {
        m_extendsName = name;
    }

    Optional<String*> fallbackName() const
    {
        return m_fallbackName;
    }

    void setFallbackName(String* name)
    {
        m_fallbackName = name;
    }

    bool isSpecified(SpecifiedDescriptor d) const
    {
        return m_specified & d;
    }

    void setSpecified(SpecifiedDescriptor d)
    {
        m_specified |= d;
    }

    // Whether the descriptors define a counter style at all; a rule that
    // does not is still valid but has no effect.
    bool definesCounterStyle() const;

    // The style before its fallback is resolved; |extended| is the style
    // named by "system: extends", if any.
    CounterStyle* createCounterStyle(const CounterStyle* extended) const;

private:
    CounterStyle* m_descriptors;
    Optional<String*> m_extendsName;
    Optional<String*> m_fallbackName;
    uint8_t m_specified;
};

class StyleRuleNamespace : public StyleRuleBase {
public:
    StyleRuleNamespace(String* namespaceURI, String* prefix);

    String* namespaceURI() const
    {
        return m_namespaceURI;
    }

    String* prefix() const
    {
        return m_prefix;
    }

private:
    String* m_namespaceURI;
    String* m_prefix;
};

// https://drafts.css-houdini.org/css-properties-values-api/#at-property-rule
class StyleRuleProperty : public StyleRuleBase {
public:
    StyleRuleProperty(AtomicString name, String* syntax, bool inherits,
                      Optional<String*> initialValue);

    const AtomicString& name() const
    {
        return m_name;
    }

    String* syntax() const
    {
        return m_syntax;
    }

    bool inherits() const
    {
        return m_inherits;
    }

    Optional<String*> initialValue() const
    {
        return m_initialValue;
    }

    // Whether values of this syntax interpolate as a number with a unit.
    bool isNumericSyntax() const;

private:
    AtomicString m_name;
    String* m_syntax;
    Optional<String*> m_initialValue;
    bool m_inherits;
};

// https://drafts.csswg.org/css-cascade-5/#layer-block
class StyleRuleLayerBlock : public StyleRuleGroup {
public:
    StyleRuleLayerBlock(const CascadeLayerName& name,
                        GCVector<StyleRuleBase*>& rules);

    const CascadeLayerName& name() const
    {
        return m_name;
    }

private:
    CascadeLayerName m_name;
};

// https://drafts.csswg.org/css-cascade-5/#layer-empty
class StyleRuleLayerStatement : public StyleRuleBase {
public:
    StyleRuleLayerStatement(const GCVector<CascadeLayerName>& names);

    const GCVector<CascadeLayerName>& names() const
    {
        return m_names;
    }

private:
    GCVector<CascadeLayerName> m_names;
};

// https://drafts.csswg.org/css-conditional-5/#container-rule
class StyleRuleContainer : public StyleRuleCondition {
public:
    StyleRuleContainer(const GCVector<ContainerCondition>& conditions,
                       GCVector<StyleRuleBase*>& rules);

    const GCVector<ContainerCondition>& conditions() const
    {
        return m_conditions;
    }

    String* conditionText() const override;

private:
    GCVector<ContainerCondition> m_conditions;
};

// <keyframe-block> = <keyframe-selector># { <declaration-list> }
class StyleRuleKeyframe : public StyleRuleBase {
public:
    StyleRuleKeyframe(GCAtomicVector<double>& selectorList,
                      CSSStyleDeclaration* decl);

    String* selectorListText();
    bool setSelectorListText(Document* doc, String* text);
    String* cssText();

    GCAtomicVector<double>& selectorList()
    {
        return m_selectorList;
    }

    CSSStyleDeclaration* styleDeclaration()
    {
        return m_styleDeclaration;
    }

private:
    GCAtomicVector<double> m_selectorList;
    CSSStyleDeclaration* m_styleDeclaration;
};

// https://drafts.csswg.org/css-animations-1/#keyframes
// @keyframes = @keyframes <keyframes-name> { <qualified-rule-list> }
// <keyframes-name> = <custom-ident> | <string>
// <keyframe-block> = <keyframe-selector># { <declaration-list> }
// <keyframe-selector> = from | to | <percentage [0,100]>
class StyleRuleKeyframes : public StyleRuleBase {
public:
    // TODO: Consider <keyframe-block-list>
    StyleRuleKeyframes(String* keyframesName,
                       GCVector<StyleRuleKeyframe*>& keyframeList);

    String* keyframesName() const
    {
        return m_keyframesName;
    }

    void setKeyframesName(String* keyframesName)
    {
        m_keyframesName = keyframesName;
    }

    const GCVector<StyleRuleKeyframe*>& keyframeList() const
    {
        return m_keyframeList;
    }

    void styleChanged()
    {
        m_version++;
    }

    unsigned int version() const
    {
        return m_version;
    }

    void wrapperAppendKeyframe(StyleRuleKeyframe*);
    void wrapperRemoveKeyframe(int);
    int findKeyframeIndex(Document* doc, String* keyframeSelector) const;

private:
    String* m_keyframesName;
    GCVector<StyleRuleKeyframe*> m_keyframeList;
    unsigned int m_version;
};

inline StyleRule* StyleRuleBase::asStyleRule()
{
    STARFISH_ASSERT(isStyleRule());
    return (StyleRule*)this;
}

inline StyleRuleMedia* StyleRuleBase::asStyleRuleMedia()
{
    STARFISH_ASSERT(isMediaRule());
    return (StyleRuleMedia*)this;
}

inline StyleRuleImport* StyleRuleBase::asStyleRuleImport()
{
    STARFISH_ASSERT(isImportRule());
    return (StyleRuleImport*)this;
}

inline StyleRuleFontFace* StyleRuleBase::asStyleRuleFontFace()
{
    STARFISH_ASSERT(isFontFaceRule());
    return (StyleRuleFontFace*)this;
}

inline StyleRuleSupports* StyleRuleBase::asStyleRuleSupports()
{
    STARFISH_ASSERT(isSupportsRule());
    return (StyleRuleSupports*)this;
}

inline StyleRuleCounterStyle* StyleRuleBase::asStyleRuleCounterStyle()
{
    STARFISH_ASSERT(isCounterStyleRule());
    return (StyleRuleCounterStyle*)this;
}

inline StyleRuleNamespace* StyleRuleBase::asStyleRuleNamespace()
{
    STARFISH_ASSERT(isNamespaceRule());
    return (StyleRuleNamespace*)this;
}

inline StyleRuleProperty* StyleRuleBase::asStyleRuleProperty()
{
    STARFISH_ASSERT(isPropertyRule());
    return (StyleRuleProperty*)this;
}

inline StyleRuleLayerBlock* StyleRuleBase::asStyleRuleLayerBlock()
{
    STARFISH_ASSERT(isLayerBlockRule());
    return (StyleRuleLayerBlock*)this;
}

inline StyleRuleLayerStatement* StyleRuleBase::asStyleRuleLayerStatement()
{
    STARFISH_ASSERT(isLayerStatementRule());
    return (StyleRuleLayerStatement*)this;
}

inline StyleRuleContainer* StyleRuleBase::asStyleRuleContainer()
{
    STARFISH_ASSERT(isContainerRule());
    return (StyleRuleContainer*)this;
}

inline StyleRuleKeyframe* StyleRuleBase::asStyleRuleKeyframe()
{
    STARFISH_ASSERT(isKeyframeRule());
    return (StyleRuleKeyframe*)this;
}

inline StyleRuleKeyframes* StyleRuleBase::asStyleRuleKeyframes()
{
    STARFISH_ASSERT(isKeyframesRule());
    return (StyleRuleKeyframes*)this;
}
} // namespace Starfish

#endif
