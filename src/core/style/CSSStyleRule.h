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

#ifndef __StarfishCSSStyleRule__
#define __StarfishCSSStyleRule__

#include "core/style/CSSRule.h"

namespace Starfish {

class CSSRuleList;
class CSSStyleSheet;
class CSSStyleDeclaration;
class StyleRule;
class StyleRuleGroup;
class StyleRuleCondition;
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
class StyleRuleKeyframes;
class StyleRuleKeyframe;
class MediaQuerySet;
class MediaList;

class CSSStyleRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSStyleRule);

    CSSStyleRule(StyleRule* styleRule, CSSStyleSheet* parent);
    String* cssText() override;
    String* selectorText() const;
    void setSelectorText(String* selectorText);
    StyleRule* styleRule() const
    {
        return m_styleRule;
    }

    CSSStyleDeclaration* style();

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::STYLE_RULE;
    }
    String* generateSelectorText() const;

    StyleRule* m_styleRule;
    CSSStyleDeclaration* m_propertiesWrapper;
};

class CSSGroupingRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSGroupingRule);

    CSSGroupingRule(StyleRuleGroup* group_rule, CSSStyleSheet* parent);

    CSSRuleList* cssRules() override;
    unsigned insertRule(String* rule, unsigned index);
    void deleteRule(unsigned index);

    // For CSSRuleList
    unsigned length() const;
    CSSRule* item(unsigned index);

protected:
    void appendCSSTextForItems(StringBuilder& result);

    StyleRuleGroup* m_groupRule;
    GCVector<CSSRule*> m_childRuleWrappers;
    CSSRuleList* m_ruleListWrapper;
};

class CSSConditionRule : public CSSGroupingRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSConditionRule);

    CSSConditionRule(StyleRuleCondition* condition_rule, CSSStyleSheet* parent);

    virtual String* conditionText() const;
    virtual void setConditionText(String* text)
    {
        return;
    }
};

class CSSMediaRule : public CSSConditionRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSMediaRule);

    CSSMediaRule(StyleRuleMedia*, CSSStyleSheet*);

    String* cssText() override;
    String* conditionText() const override;
    MediaList* media();

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::MEDIA_RULE;
    }
    MediaQuerySet* mediaQuerySet() const;
    MediaList* m_mediaWrapper;
};

class CSSImportRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSImportRule);

    CSSImportRule(StyleRuleImport*, CSSStyleSheet*);

    String* cssText() override;
    String* href() const;
    Optional<CSSStyleSheet*> styleSheet();
    MediaList* media();
    Optional<String*> layerName() const;

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::IMPORT_RULE;
    }
    StyleRuleImport* m_importRule;
    CSSStyleSheet* m_styleSheetWrapper;
    MediaList* m_mediaWrapper;
};

class CSSFontFaceRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSFontFaceRule);

    CSSFontFaceRule(StyleRuleFontFace* fontFaceRule, CSSStyleSheet* parent);
    String* cssText() override;
    StyleRuleFontFace* fontFaceRule() const
    {
        return m_fontFaceRule;
    }

    CSSStyleDeclaration* style();

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::FONT_FACE_RULE;
    }

    StyleRuleFontFace* m_fontFaceRule;
    CSSStyleDeclaration* m_propertiesWrapper;
};

class CSSSupportsRule : public CSSConditionRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSSupportsRule);

    CSSSupportsRule(StyleRuleSupports*, CSSStyleSheet*);
    String* cssText() override;
    String* conditionText() const override;
    void setConditionText(String* conditionText) override;

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::SUPPORTS_RULE;
    }
};

class CSSCounterStyleRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSCounterStyleRule);

    CSSCounterStyleRule(StyleRuleCounterStyle* counterStyleRule,
                        CSSStyleSheet* parent);
    String* cssText() override;

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::COUNTER_STYLE_RULE;
    }
};

class CSSNamespaceRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSNamespaceRule);

    CSSNamespaceRule(StyleRuleNamespace* namespaceRule, CSSStyleSheet* parent);
    String* cssText() override;
    StyleRuleNamespace* namespaceRule() const
    {
        return m_namespaceRule;
    }
    String* namespaceURI() const;
    String* prefix() const;

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::NAMESPACE_RULE;
    }
    StyleRuleNamespace* m_namespaceRule;
};

// https://drafts.css-houdini.org/css-properties-values-api/#the-css-property-rule-interface
class CSSPropertyRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSPropertyRule);

    CSSPropertyRule(StyleRuleProperty* propertyRule, CSSStyleSheet* parent);
    String* cssText() override;
    String* name() const;
    String* syntax() const;
    bool inherits() const;
    Optional<String*> initialValue() const;

private:
    CSSRule::Type type() const override
    {
        return static_cast<CSSRule::Type>(0);
    }
    StyleRuleProperty* m_propertyRule;
};

// https://drafts.csswg.org/css-cascade-5/#the-csslayerblockrule-interface
class CSSLayerBlockRule : public CSSGroupingRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSLayerBlockRule);

    CSSLayerBlockRule(StyleRuleLayerBlock* layerRule, CSSStyleSheet* parent);
    String* cssText() override;
    String* name() const;

private:
    CSSRule::Type type() const override
    {
        return static_cast<CSSRule::Type>(0);
    }
};

// https://drafts.csswg.org/css-cascade-5/#the-csslayerstatementrule-interface
class CSSLayerStatementRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSLayerStatementRule);

    CSSLayerStatementRule(StyleRuleLayerStatement* layerRule,
                          CSSStyleSheet* parent);
    String* cssText() override;
    GCVector<String*> nameList() const;

private:
    CSSRule::Type type() const override
    {
        return static_cast<CSSRule::Type>(0);
    }
    StyleRuleLayerStatement* m_layerRule;
};

// https://drafts.csswg.org/css-conditional-5/#dictdef-csscontainercondition
struct CSSContainerCondition {
    DEFINE_GETTER_SETTER(String*, name, Name);
    DEFINE_GETTER_SETTER(String*, query, Query);

    String* m_name;
    String* m_query;
};

// https://drafts.csswg.org/css-conditional-5/#the-csscontainerrule-interface
class CSSContainerRule : public CSSConditionRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSContainerRule);

    CSSContainerRule(StyleRuleContainer* containerRule, CSSStyleSheet* parent);
    String* cssText() override;
    String* conditionText() const override;
    String* containerName() const;
    String* containerQuery() const;
    GCVector<CSSContainerCondition> conditions() const;

private:
    CSSRule::Type type() const override
    {
        return static_cast<CSSRule::Type>(0);
    }
};

class CSSKeyframeRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSKeyframeRule);

    CSSKeyframeRule(StyleRuleKeyframe* keyframeRule, CSSStyleSheet* parent);

    String* cssText() override;
    String* keyText() const;
    void setKeyText(String* text);
    CSSStyleDeclaration* style();

    StyleRuleKeyframe* styleRule() const
    {
        return m_keyframeRule;
    }

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::KEYFRAME_RULE;
    }

    StyleRuleKeyframe* m_keyframeRule;
    CSSStyleDeclaration* m_propertiesWrapper;
};

class CSSKeyframesRule : public CSSRule {
public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(CSSKeyframesRule);

    CSSKeyframesRule(StyleRuleKeyframes* keyframesRule, CSSStyleSheet* parent);
    String* cssText() override;
    CSSRuleList* cssRules() override;
    StyleRuleKeyframes* keyframesRule() const
    {
        return m_keyframesRule;
    }

    void appendRule(String* rule);
    void deleteRule(String* keyList);
    CSSKeyframeRule* findRule(String* keyList);

    String* name() const;
    void setName(String* name);

    unsigned length() const;
    CSSRule* item(unsigned index);

    void styleChanged();

private:
    CSSRule::Type type() const override
    {
        return CSSRule::Type::KEYFRAMES_RULE;
    }
    StyleRuleKeyframes* m_keyframesRule;
    GCVector<CSSRule*> m_childRuleWrappers;
    CSSRuleList* m_ruleListWrapper;
};
} // namespace Starfish

#endif
