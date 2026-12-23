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

#include "StarfishConfig.h"

#include "core/style/CSSRule.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/ShadowRoot.h"
#include "core/dom/Traverse.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSRule.h"
#include "core/style/CSSRuleList.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleRule.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/StyleRule.h"
#include "core/style/StyleUtil.h"
#include "core/style/MediaQuerySet.h"
#include "core/style/MediaList.h"

namespace Starfish {

CSSRule::CSSRule(CSSStyleSheet* parent)
    : ScriptWrappable(this)
    , m_parentIsRule(false)
    , m_parentStyleSheet(parent)
{
}

ScriptBindingInstance* CSSRule::scriptBindingInstance()
{
    return parentStyleSheet()->scriptBindingInstance();
}

CSSStyleRule::CSSStyleRule(StyleRule* styleRule, CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_styleRule(styleRule)
    , m_propertiesWrapper(nullptr)
{
}

CSSStyleDeclaration* CSSStyleRule::style()
{
    if (!m_propertiesWrapper) {
        m_propertiesWrapper = new StyleRuleCSSStyleDeclaration(
            m_styleRule->styleDeclaration(), this->asCSSStyleRule());
    }

    return m_propertiesWrapper;
}

String* CSSStyleRule::cssText()
{
    StringBuilder result;
    result.appendString(selectorText());
    result.appendString(" { ");

    String* decls = m_styleRule->styleDeclaration()->generateCSSText();
    result.appendString(decls);
    result.appendString(" }");
    return result.finalize();
}

// Rule sets and the style of every element depend on the rules of a sheet.
static void notifyRuleChanged(CSSRule* rule)
{
    CSSStyleSheet* sheet = rule->parentStyleSheet();
    if (sheet->root()) {
        sheet->root()->styleResolver().setNeedsRecalcRuleSet();
    } else {
        // A constructed sheet has no root node of its own; the document
        // and any of its shadow roots may have adopted it.
        Document* document = rule->scriptBindingInstance()->ownerDocument();
        document->styleResolver().setNeedsRecalcRuleSet();
        Traverse::traverseIncludingShadowDOM(document, [](Node* node) {
            if (node->isShadowRoot()) {
                node->styleResolver().setNeedsRecalcRuleSet();
            }
        });
    }
    rule->scriptBindingInstance()
        ->ownerWindow()
        ->browsingContext()
        ->setNeedsStyleSheetsRecalcAndWholeDocumentNeedsStyleRecalc();
}

String* CSSStyleRule::selectorText() const
{
    return generateSelectorText();
}

void CSSStyleRule::setSelectorText(String* selectorText)
{
    CSSParser parser(scriptBindingInstance()->ownerDocument());
    if (parentStyleSheet()) {
        parser.setStyleSheet(parentStyleSheet());
    }
    parser.makeToken(selectorText);

    bool isValid = true;
    GCVector<CSSSelectorList*> list;
    parser.parseSelector(list, isValid);

    if (!isValid || list.size() == 0) {
        return;
    }

    // TODO: Now, our engine has a list of CSSSelectorLists that are separated
    // by ','.
    // However, it should have only one CSSSelectorList like 'div, p, span'.
    m_styleRule->wrapperTakeSelectorList(*list[0]);

    notifyRuleChanged(this);
}

String* CSSStyleRule::generateSelectorText() const
{
    CSSSelectorList selectorList = m_styleRule->selectorList();
    return selectorList.selectorText();
}

CSSGroupingRule::CSSGroupingRule(StyleRuleGroup* groupRule,
                                 CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_groupRule(groupRule)
    , m_ruleListWrapper(nullptr)
{
    m_childRuleWrappers.resize(groupRule->childRules().size());
}

CSSRuleList* CSSGroupingRule::cssRules()
{
    if (!m_ruleListWrapper) {
        m_ruleListWrapper = new LiveCSSRuleList<CSSGroupingRule>(
            const_cast<CSSGroupingRule*>(this));
    }
    return m_ruleListWrapper;
}

unsigned CSSGroupingRule::insertRule(String* ruleString, unsigned index)
{
    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_groupRule->childRules().size());

    if (index > m_groupRule->childRules().size()) {
        StringBuilder msg;
        msg.appendString("the index ");
        msg.appendString(String::fromInt(index));
        msg.appendString(
            " must be less than or equal to the length of the rule list.");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            DOMException::INDEX_SIZE_ERR, s.data());
    }

    auto parentSheet = parentStyleSheet();
    // A constructed sheet has no root node to parse against.
    Node* node = parentSheet && parentSheet->root()
                     ? parentSheet->root()
                     : scriptBindingInstance()->ownerDocument();
    CSSParser parser(node);
    if (parentSheet) {
        parser.setStyleSheet(parentSheet);
    }
    RefPtr<CSSToken> token = parser.makeToken(ruleString);

    GCVector<StyleRuleBase*> rules;
    parser.parseRules(token, rules, CSSParser::RuleListType::TopLevelRuleList,
                      true);

    if (rules.size() != 1) {
        StringBuilder msg;
        msg.appendString("the rule '");
        msg.appendString(ruleString);
        msg.appendString("' is invalid and cannot be parsed.");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            DOMException::SYNTAX_ERR, s.data());
    }

    if (rules[0]->isImportRule()) {
        throw new DOMException(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            DOMException::HIERARCHY_REQUEST_ERR,
            "'@import' rules cannot be inserted inside a group rule.");
    }

    {
        // TODO: throw exception for @namespace at-rule.
    }

    m_groupRule->wrapperInsertRule(index, rules[0]);
    m_childRuleWrappers.insert(m_childRuleWrappers.begin() + index,
                               (CSSRule*)(nullptr));

    notifyRuleChanged(this);
    return index;
}

void CSSGroupingRule::deleteRule(unsigned index)
{
    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_groupRule->childRules().size());

    if (index >= m_groupRule->childRules().size()) {
        StringBuilder msg;
        msg.appendString("the index ");
        msg.appendString(String::fromInt(index));
        msg.appendString(" is greater than the length of the rule list.");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            DOMException::INDEX_SIZE_ERR, s.data());
    }

    m_groupRule->wrapperRemoveRule(index);

    if (m_childRuleWrappers[index]) {
        m_childRuleWrappers[index]->setParentRule(nullptr);
    }
    m_childRuleWrappers.erase(m_childRuleWrappers.begin() + index);

    notifyRuleChanged(this);
}

unsigned CSSGroupingRule::length() const
{
    return m_groupRule->childRules().size();
}

CSSRule* CSSGroupingRule::item(unsigned index)
{
    if (index >= length()) {
        return nullptr;
    }

    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_groupRule->childRules().size());

    if (!m_childRuleWrappers[index]) {
        m_childRuleWrappers[index] =
            m_groupRule->childRules()[index]->createCSSOMWrapper(
                const_cast<CSSGroupingRule*>(this));
    }

    return m_childRuleWrappers[index];
}

void CSSGroupingRule::appendCSSTextForItems(StringBuilder& result)
{
    unsigned size = length();
    for (unsigned i = 0; i < size; ++i) {
        result.appendString("  ");
        result.appendString(item(i)->cssText());
        result.appendChar('\n');
    }
}

CSSConditionRule::CSSConditionRule(StyleRuleCondition* condition_rule,
                                   CSSStyleSheet* parent)
    : CSSGroupingRule(condition_rule, parent)
{
}

String* CSSConditionRule::conditionText() const
{
    return static_cast<StyleRuleCondition*>(m_groupRule)->conditionText();
}

CSSMediaRule::CSSMediaRule(StyleRuleMedia* mediaRule, CSSStyleSheet* parent)
    : CSSConditionRule(mediaRule, parent)
    , m_mediaWrapper(nullptr)
{
}

String* CSSMediaRule::cssText()
{
    StringBuilder result;
    result.appendString("@media ");
    if (mediaQuerySet()) {
        result.appendString(mediaQuerySet()->mediaText());
        result.appendChar(' ');
    }
    result.appendString("{ \n");
    appendCSSTextForItems(result);
    result.appendString(" }");
    return result.finalize();
}

String* CSSMediaRule::conditionText() const
{
    if (!mediaQuerySet()) {
        return String::emptyString;
    }

    return mediaQuerySet()->mediaText();
}

MediaList* CSSMediaRule::media()
{
    if (!mediaQuerySet()) {
        return nullptr;
    }
    if (!m_mediaWrapper) {
        m_mediaWrapper = new MediaList(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            mediaQuerySet());
    }
    return m_mediaWrapper;
}

MediaQuerySet* CSSMediaRule::mediaQuerySet() const
{
    return static_cast<StyleRuleMedia*>(m_groupRule)->mediaQuerySet();
}

CSSImportRule::CSSImportRule(StyleRuleImport* importRule, CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_importRule(importRule)
    , m_styleSheetWrapper(nullptr)
    , m_mediaWrapper(nullptr)
{
}

String* CSSImportRule::cssText()
{
    StringBuilder result;
    result.appendString("@import url(");
    StyleUtil::appendCSSString(result, m_importRule->href());
    result.appendChar(')');

    if (Optional<String*> layer = layerName()) {
        result.appendString(" layer");
        if (!layer.value()->isEmpty()) {
            result.appendChar('(');
            result.appendString(layer.value());
            result.appendChar(')');
        }
    }
    if (m_importRule->mediaQuerySet()) {
        String* mediaText = m_importRule->mediaQuerySet()->mediaText();
        if (!mediaText->isEmpty()) {
            result.appendChar(' ');
            result.appendString(mediaText);
        }
    }
    result.appendChar(';');

    return result.finalize();
}

String* CSSImportRule::href() const
{
    return m_importRule->href();
}

MediaList* CSSImportRule::media()
{
    if (!m_mediaWrapper) {
        m_mediaWrapper = new MediaList(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            m_importRule->mediaQuerySet());
    }
    return m_mediaWrapper;
}

// https://drafts.csswg.org/cssom/#dom-cssimportrule-layername
Optional<String*> CSSImportRule::layerName() const
{
    if (!m_importRule->layerName()) {
        return NullOption;
    }
    return cascadeLayerNameText(*m_importRule->layerName().value());
}

Optional<CSSStyleSheet*> CSSImportRule::styleSheet()
{
    if (!m_importRule->styleSheet()) {
        return nullptr;
    }

    if (!m_styleSheetWrapper) {
        m_styleSheetWrapper = m_importRule->styleSheet();
        m_styleSheetWrapper->setOwnerRule(this);
    }

    return m_styleSheetWrapper;
}

CSSFontFaceRule::CSSFontFaceRule(StyleRuleFontFace* fontFaceRule,
                                 CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_fontFaceRule(fontFaceRule)
    , m_propertiesWrapper(nullptr)
{
}

CSSStyleDeclaration* CSSFontFaceRule::style()
{
    if (!m_propertiesWrapper) {
        m_propertiesWrapper = new StyleRuleCSSStyleDeclaration(
            m_fontFaceRule->styleDeclaration(), this);
    }

    return m_propertiesWrapper;
}

String* CSSFontFaceRule::cssText()
{
    StringBuilder result;
    result.appendString("@font-face { ");

    String* decls = m_fontFaceRule->styleDeclaration()->generateCSSText();
    result.appendString(decls);
    result.appendString(" }");
    return result.finalize();
}

CSSSupportsRule::CSSSupportsRule(StyleRuleSupports* supportsRule,
                                 CSSStyleSheet* parent)
    : CSSConditionRule(supportsRule, parent)
{
}

String* CSSSupportsRule::cssText()
{
    StringBuilder result;
    result.appendString("@supports ");
    result.appendString(conditionText());
    result.appendString(" {\n");
    appendCSSTextForItems(result);
    result.appendString(" }");
    return result.finalize();
}

String* CSSSupportsRule::conditionText() const
{
    if (!m_groupRule) {
        return String::emptyString;
    }

    STARFISH_ASSERT(m_groupRule->isSupportsRule());
    StyleRuleSupports* supports = static_cast<StyleRuleSupports*>(m_groupRule);
    return supports->conditionText();
}

void CSSSupportsRule::setConditionText(String* conditionText)
{
    if (!m_groupRule) {
        return;
    }

    STARFISH_ASSERT(m_groupRule->isSupportsRule());
    StyleRuleSupports* supports = static_cast<StyleRuleSupports*>(m_groupRule);
    if (supports->eval(scriptBindingInstance()->ownerDocument(),
                       conditionText)) {
        supports->setConditionText(conditionText);
        supports->setSupported(true);
    }
}

CSSCounterStyleRule::CSSCounterStyleRule(
    StyleRuleCounterStyle* counterStyleRule, CSSStyleSheet* parent)
    : CSSRule(parent)
{
}

String* CSSCounterStyleRule::cssText()
{
    // TODO: print @counter-style after parsing the rule
    StringBuilder ret;
    ret.appendString("@counter-style { ");
    ret.appendString(" }");
    return ret.finalize();
}

CSSNamespaceRule::CSSNamespaceRule(StyleRuleNamespace* namespaceRule,
                                   CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_namespaceRule(namespaceRule)
{
}

String* CSSNamespaceRule::cssText()
{
    StringBuilder result;
    result.appendString("@namespace ");
    if (!prefix()->equals(String::emptyString)) {
        result.appendString(CSSPropertyParser::serializeIdent(prefix()));
        result.appendChar(' ');
    }
    result.appendString("url(");
    StyleUtil::appendCSSString(result, namespaceURI());
    result.appendString(");");
    return result.finalize();
}

String* CSSNamespaceRule::namespaceURI() const
{
    return m_namespaceRule->namespaceURI();
}

String* CSSNamespaceRule::prefix() const
{
    return m_namespaceRule->prefix();
}

CSSPropertyRule::CSSPropertyRule(StyleRuleProperty* propertyRule,
                                 CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_propertyRule(propertyRule)
{
}

String* CSSPropertyRule::cssText()
{
    StringBuilder result;
    result.appendString("@property ");
    result.appendString(CSSPropertyParser::serializeIdent(name()));
    result.appendString(" { syntax: ");
    StyleUtil::appendCSSString(result, syntax());
    result.appendString("; inherits: ");
    if (inherits()) {
        result.appendString("true");
    } else {
        result.appendString("false");
    }
    result.appendString(";");
    if (m_propertyRule->initialValue()) {
        result.appendString(" initial-value: ");
        result.appendString(m_propertyRule->initialValue().value());
        result.appendString(";");
    }
    result.appendString(" }");
    return result.finalize();
}

String* CSSPropertyRule::name() const
{
    return m_propertyRule->name().string();
}

String* CSSPropertyRule::syntax() const
{
    return m_propertyRule->syntax();
}

bool CSSPropertyRule::inherits() const
{
    return m_propertyRule->inherits();
}

Optional<String*> CSSPropertyRule::initialValue() const
{
    return m_propertyRule->initialValue();
}

CSSLayerBlockRule::CSSLayerBlockRule(StyleRuleLayerBlock* layerRule,
                                     CSSStyleSheet* parent)
    : CSSGroupingRule(layerRule, parent)
{
}

String* CSSLayerBlockRule::cssText()
{
    StringBuilder result;
    result.appendString("@layer ");
    if (!name()->isEmpty()) {
        result.appendString(name());
        result.appendChar(' ');
    }
    result.appendString("{\n");
    appendCSSTextForItems(result);
    result.appendChar('}');
    return result.finalize();
}

String* CSSLayerBlockRule::name() const
{
    return cascadeLayerNameText(m_groupRule->asStyleRuleLayerBlock()->name());
}

CSSLayerStatementRule::CSSLayerStatementRule(StyleRuleLayerStatement* layerRule,
                                             CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_layerRule(layerRule)
{
}

String* CSSLayerStatementRule::cssText()
{
    StringBuilder result;
    result.appendString("@layer ");
    const auto& names = m_layerRule->names();
    for (size_t i = 0; i < names.size(); i++) {
        if (i) {
            result.appendString(", ");
        }
        result.appendString(cascadeLayerNameText(names[i]));
    }
    result.appendChar(';');
    return result.finalize();
}

GCVector<String*> CSSLayerStatementRule::nameList() const
{
    GCVector<String*> result;
    for (const auto& name : m_layerRule->names()) {
        result.push_back(cascadeLayerNameText(name));
    }
    return result;
}

CSSContainerRule::CSSContainerRule(StyleRuleContainer* containerRule,
                                   CSSStyleSheet* parent)
    : CSSConditionRule(containerRule, parent)
{
}

String* CSSContainerRule::cssText()
{
    StringBuilder result;
    result.appendString("@container ");
    result.appendString(conditionText());
    result.appendString(" {\n");
    appendCSSTextForItems(result);
    result.appendChar('}');
    return result.finalize();
}

String* CSSContainerRule::conditionText() const
{
    return m_groupRule->asStyleRuleContainer()->conditionText();
}

// https://drafts.csswg.org/css-conditional-5/#dom-csscontainerrule-containername
// It is empty for a list of conditions; so is containerQuery.
String* CSSContainerRule::containerName() const
{
    const auto& conditions = m_groupRule->asStyleRuleContainer()->conditions();
    return conditions.size() == 1 ? conditions[0].nameText()
                                  : String::emptyString;
}

String* CSSContainerRule::containerQuery() const
{
    const auto& conditions = m_groupRule->asStyleRuleContainer()->conditions();
    return conditions.size() == 1 ? conditions[0].queryText
                                  : String::emptyString;
}

GCVector<CSSContainerCondition> CSSContainerRule::conditions() const
{
    GCVector<CSSContainerCondition> result;
    for (const ContainerCondition& condition :
         m_groupRule->asStyleRuleContainer()->conditions()) {
        result.push_back({ condition.nameText(), condition.queryText });
    }
    return result;
}

CSSKeyframeRule::CSSKeyframeRule(StyleRuleKeyframe* keyframeRule,
                                 NULLABLE CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_keyframeRule(keyframeRule)
    , m_propertiesWrapper(nullptr)
{
    STARFISH_ASSERT(keyframeRule != nullptr);
}

String* CSSKeyframeRule::cssText()
{
    return m_keyframeRule->cssText();
}

String* CSSKeyframeRule::keyText() const
{
    // This attribute represents the keyframe selector as a comma-separated list
    // of percentage values. The from and to keywords map to 0% and 100%,
    // respectively.
    return m_keyframeRule->selectorListText();
}

void CSSKeyframeRule::setKeyText(String* text)
{
    STARFISH_ASSERT(text != nullptr);
    bool ret = m_keyframeRule->setSelectorListText(
        scriptBindingInstance()->ownerDocument(), text);
    if (!ret) {
        StringBuilder msg;
        msg.appendString(
            "Failed to set the 'keyText' property on 'CSSKeyframeRule': The "
            "key '");
        msg.appendString(text);
        msg.appendString("' is invalid and cannot be parsed");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(
            scriptBindingInstance()->ownerDocument()->executionContext(),
            DOMException::INDEX_SIZE_ERR, s.data());
    }

    if (parentRule()) {
        (static_cast<CSSKeyframesRule*>(parentRule()))->styleChanged();
    }
}

CSSStyleDeclaration* CSSKeyframeRule::style()
{
    if (!m_propertiesWrapper) {
        m_propertiesWrapper = new StyleRuleCSSStyleDeclaration(
            m_keyframeRule->styleDeclaration(), this->asCSSKeyframeRule());
    }

    return m_propertiesWrapper;
}

CSSKeyframesRule::CSSKeyframesRule(StyleRuleKeyframes* keyframesRule,
                                   NULLABLE CSSStyleSheet* parent)
    : CSSRule(parent)
    , m_keyframesRule(keyframesRule)
    , m_ruleListWrapper(nullptr)
{
    STARFISH_ASSERT(keyframesRule != nullptr);
    m_childRuleWrappers.resize(m_keyframesRule->keyframeList().size());
}

String* CSSKeyframesRule::cssText()
{
    // TODO: Consider <keyframes-name> and <keyframe-block-list>
    StringBuilder result;
    result.appendString("@keyframes ");
    result.appendString(CSSPropertyParser::serializeIdent(name()));
    result.appendString(" { \n");

    for (StyleRuleKeyframe* keyframe : m_keyframesRule->keyframeList()) {
        result.appendString("  ");
        result.appendString(keyframe->cssText());
        result.appendChar('\n');
    }

    result.appendString(" }");
    return result.finalize();
}

CSSRuleList* CSSKeyframesRule::cssRules()
{
    if (!m_ruleListWrapper) {
        m_ruleListWrapper = new LiveCSSRuleList<CSSKeyframesRule>(
            const_cast<CSSKeyframesRule*>(this));
    }
    return m_ruleListWrapper;
}

void CSSKeyframesRule::appendRule(String* rule)
{
    STARFISH_ASSERT(rule != nullptr);
    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_keyframesRule->keyframeList().size());

    CSSStyleSheet* styleSheet = parentStyleSheet();

    CSSParser parser(scriptBindingInstance()->ownerDocument());
    RefPtr<CSSToken> token = parser.makeToken(rule);

    GCVector<StyleRuleBase*> keyframe;
    parser.parseKeyframeStyleRule(token, keyframe,
                                  CSSParser::AllowedRulesType::KeyframeRules);

    if (keyframe.size() != 1) {
        return;
    }
    m_keyframesRule->wrapperAppendKeyframe(
        static_cast<StyleRuleKeyframe*>(keyframe[0]));
    m_childRuleWrappers.resize(length());

    notifyRuleChanged(this);
}

void CSSKeyframesRule::deleteRule(String* keyList)
{
    STARFISH_ASSERT(keyList != nullptr);
    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_keyframesRule->keyframeList().size());
    int i = m_keyframesRule->findKeyframeIndex(
        scriptBindingInstance()->ownerDocument(), keyList);
    if (i < 0) {
        return;
    }
    m_keyframesRule->wrapperRemoveKeyframe(i);

    if (m_childRuleWrappers[i]) {
        m_childRuleWrappers[i]->setParentRule(nullptr);
    }
    m_childRuleWrappers.erase(m_childRuleWrappers.begin() + i);

    notifyRuleChanged(this);
}

CSSKeyframeRule* CSSKeyframesRule::findRule(String* keyList)
{
    STARFISH_ASSERT(keyList != nullptr);
    int i = m_keyframesRule->findKeyframeIndex(
        scriptBindingInstance()->ownerDocument(), keyList);
    return (i >= 0) ? static_cast<CSSKeyframeRule*>(item(i)) : nullptr;
}

unsigned CSSKeyframesRule::length() const
{
    return m_keyframesRule->keyframeList().size();
}

CSSRule* CSSKeyframesRule::item(unsigned index)
{
    if (index >= length()) {
        return nullptr;
    }

    STARFISH_ASSERT(m_childRuleWrappers.size() ==
                    m_keyframesRule->keyframeList().size());

    if (!m_childRuleWrappers[index]) {
        m_childRuleWrappers[index] =
            m_keyframesRule->keyframeList()[index]->createCSSOMWrapper(
                const_cast<CSSKeyframesRule*>(this));
    }

    return m_childRuleWrappers[index];
}

void CSSKeyframesRule::styleChanged()
{
    notifyRuleChanged(this);
    m_keyframesRule->styleChanged();
}

String* CSSKeyframesRule::name() const
{
    return m_keyframesRule->keyframesName();
}

void CSSKeyframesRule::setName(String* name)
{
    return m_keyframesRule->setKeyframesName(name);
}
} // namespace Starfish
