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
#include "core/dom/Document.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/style/CSSRule.h"
#include "core/style/CSSStyleDeclaration.h"
#include "core/style/CSSStyleRule.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/CSSParser.h"
#include "core/style/StyleRule.h"
#include "core/style/MediaQuerySet.h"
#include "core/style/AncestorSelectorFilter.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "platform/loader/ResourceLoader.h"

namespace Starfish {

CSSRule* StyleRuleBase::createCSSOMWrapper(CSSStyleSheet* parentSheet) const
{
    return createCSSOMWrapper(parentSheet, 0);
}

CSSRule* StyleRuleBase::createCSSOMWrapper(CSSRule* parentRule) const
{
    return createCSSOMWrapper(0, parentRule);
}

CSSRule* StyleRuleBase::createCSSOMWrapper(CSSStyleSheet* parentSheet,
                                           CSSRule* parentRule) const
{
    CSSRule* rule = nullptr;
    StyleRuleBase* self = const_cast<StyleRuleBase*>(this);

    switch (type()) {
    case CSSRule::Type::STYLE_RULE:
        rule = new CSSStyleRule(self->asStyleRule(), parentSheet);
        break;
    case CSSRule::Type::MEDIA_RULE:
        rule = new CSSMediaRule(self->asStyleRuleMedia(), parentSheet);
        break;
    case CSSRule::Type::IMPORT_RULE:
        rule = new CSSImportRule(self->asStyleRuleImport(), parentSheet);
        break;
    case CSSRule::Type::FONT_FACE_RULE:
        rule = new CSSFontFaceRule(self->asStyleRuleFontFace(), parentSheet);
        break;
    case CSSRule::Type::SUPPORTS_RULE:
        rule = new CSSSupportsRule(self->asStyleRuleSupports(), parentSheet);
        break;
    case CSSRule::Type::COUNTER_STYLE_RULE:
        rule = new CSSCounterStyleRule(self->asStyleRuleCounterStyle(),
                                       parentSheet);
        break;
    case CSSRule::Type::NAMESPACE_RULE:
        rule = new CSSNamespaceRule(self->asStyleRuleNamespace(), parentSheet);
        break;
    case CSSRule::Type::PROPERTY_RULE:
        rule = new CSSPropertyRule(self->asStyleRuleProperty(), parentSheet);
        break;
    case CSSRule::Type::LAYER_BLOCK_RULE:
        rule =
            new CSSLayerBlockRule(self->asStyleRuleLayerBlock(), parentSheet);
        break;
    case CSSRule::Type::LAYER_STATEMENT_RULE:
        rule = new CSSLayerStatementRule(self->asStyleRuleLayerStatement(),
                                         parentSheet);
        break;
    case CSSRule::Type::CONTAINER_RULE:
        rule = new CSSContainerRule(self->asStyleRuleContainer(), parentSheet);
        break;
    case CSSRule::Type::KEYFRAME_RULE:
        rule = new CSSKeyframeRule(self->asStyleRuleKeyframe(), parentSheet);
        break;
    case CSSRule::Type::KEYFRAMES_RULE:
        rule = new CSSKeyframesRule(self->asStyleRuleKeyframes(), parentSheet);
        break;
    default:
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        return nullptr;
    }

    if (parentRule) {
        rule->setParentRule(parentRule);
    }

    return rule;
}

StyleRule::StyleRule(CSSSelectorList&& selectorList, CSSStyleDeclaration* decl)
    : StyleRuleBase(CSSRule::Type::STYLE_RULE)
    , m_selectorList(std::move(selectorList))
    , m_styleDeclaration(decl)
    , m_order(0)
    , m_isUARule(false)
{
    initFlagsRelatedWithSelectorList();
}

static bool containsRelationalSelector(const CSSSelectorList& list)
{
    for (const auto& part : list) {
        auto* selector = part.m_selector;
        if (selector->type() != CSSSelector::PseudoClass &&
            selector->type() != CSSSelector::PseudoElement) {
            continue;
        }
        auto* pseudo = selector->asCSSPseudoSelector();
        if (pseudo->pseudoType() == CSSSelector::PseudoHas) {
            return true;
        }
        for (auto* argument : pseudo->selectorArguments()) {
            if (containsRelationalSelector(*argument)) {
                return true;
            }
        }
    }
    return false;
}

void StyleRule::initFlagsRelatedWithSelectorList()
{
    m_isSimpleIDSelector = false;
    m_isSimpleClassSelector = false;
    m_isSimpleTagSelector = false;
    m_isSimplePseudoClassHostSelector = false;
    m_hasSlottedSelector = false;
    m_hasRelationalSelector = containsRelationalSelector(m_selectorList);

    unsigned size = m_selectorList.size();
    if (size == 1) {
        if (m_selectorList[0].m_selector->type() == CSSSelector::Type::Id) {
            m_isSimpleIDSelector = true;
        } else if (m_selectorList[0].m_selector->type() ==
                   CSSSelector::Type::Class) {
            m_isSimpleClassSelector = true;
        } else if (m_selectorList[0].m_selector->type() ==
                   CSSSelector::Type::Tag) {
            m_isSimpleTagSelector = true;
        } else if (m_selectorList[0]
                       .m_selector->isPseudoClassHostFamilySelector()) {
            m_isSimplePseudoClassHostSelector = true;
        }
    }

    // A shadow host is featureless in its own tree. A compound of :host
    // and :has() can select it (Selectors 4 §3.2 and CSS Shadow 1).
    if (m_hasRelationalSelector) {
        bool hasHost = false;
        bool hostCompound = true;
        for (const auto& part : m_selectorList) {
            auto* selector = part.m_selector;
            if ((part.m_relation != CSSSelectorListItem::SubSelector &&
                 part.m_relation != CSSSelectorListItem::None) ||
                (!selector->isPseudoClassHostFamilySelector() &&
                 (selector->type() != CSSSelector::PseudoClass ||
                  selector->asCSSPseudoSelector()->pseudoType() !=
                      CSSSelector::PseudoHas))) {
                hostCompound = false;
                break;
            }
            hasHost |= selector->isPseudoClassHostFamilySelector();
        }
        m_isSimplePseudoClassHostSelector = hostCompound && hasHost;
    }

    // ::slotted() is always the subject (index 0 in this subject-first
    // storage order) since the grammar requires it to be the rightmost
    // compound; unlike :host() this is checked independently of `size` so
    // that ancestor combinators (".x ::slotted(*)") are still recognized.
    if (size > 0 && m_selectorList[0].m_selector->isSlottedSelector()) {
        m_hasSlottedSelector = true;
    }

    AncestorSelectorFilter::computeIdentifierHash(this);
}

void* StyleRule::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(StyleRule));
    bool& typeInited = GCDescriptorCache<StyleRule>::inited;
    GC_descr& descr = GCDescriptorCache<StyleRule>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(StyleRule)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(StyleRule, m_selectorList));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(StyleRule, m_styleDeclaration));
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(StyleRule));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void StyleRule::wrapperTakeSelectorList(CSSSelectorList& selectors)
{
    m_selectorList = std::move(selectors);
    initFlagsRelatedWithSelectorList();
}

StyleRuleGroup::StyleRuleGroup(CSSRule::Type type,
                               GCVector<StyleRuleBase*>& rules)
    : StyleRuleBase(type)
{
    m_childRules.assign(rules.begin(), rules.end());
}
StyleRuleGroup::StyleRuleGroup(StyleRuleGroup& o)
    : StyleRuleBase(o.type())
{
    m_childRules.assign(o.childRules().begin(), o.childRules().end());
}

void StyleRuleGroup::wrapperInsertRule(unsigned index, StyleRuleBase* rule)
{
    m_childRules.insert(m_childRules.begin() + index, rule);
}

void StyleRuleGroup::wrapperRemoveRule(unsigned index)
{
    m_childRules.erase(m_childRules.begin() + index);
}

StyleRuleCondition::StyleRuleCondition(CSSRule::Type type,
                                       String* conditionText,
                                       GCVector<StyleRuleBase*>& rules)
    : StyleRuleGroup(type, rules)
    , m_conditionText(conditionText)
{
}

StyleRuleCondition::StyleRuleCondition(CSSRule::Type type,
                                       GCVector<StyleRuleBase*>& rules)
    : StyleRuleGroup(type, rules)
{
    m_conditionText = String::emptyString;
}

StyleRuleCondition::StyleRuleCondition(StyleRuleCondition& conditionRule)
    : StyleRuleGroup(conditionRule)
    , m_conditionText(conditionRule.m_conditionText)
{
}

StyleRuleMedia::StyleRuleMedia(MediaQuerySet* media,
                               GCVector<StyleRuleBase*>& rules)
    : StyleRuleCondition(CSSRule::Type::MEDIA_RULE, rules)
    , m_mediaQuerySet(media)
{
}

StyleRuleMedia::StyleRuleMedia(StyleRuleMedia& o)
    : StyleRuleCondition(o)
    , m_mediaQuerySet(nullptr)
{
    if (o.mediaQuerySet()) {
        m_mediaQuerySet = MediaQuerySet::create(
            o.mediaQuerySet()->document()->executionContext());
        m_mediaQuerySet->queryVector().assign(
            o.mediaQuerySet()->queryVector().begin(),
            o.mediaQuerySet()->queryVector().end());
    }
}

StyleRuleImport::StyleRuleImport(String* href,
                                 Optional<CascadeLayerName*> layerName,
                                 MediaQuerySet* media)
    : StyleRuleBase(CSSRule::Type::IMPORT_RULE)
    , m_strHref(href)
    , m_layerName(layerName)
    , m_mediaQuerySet(media)
    , m_generatedSheet(nullptr)
    , m_styleSheetTextResource(nullptr)
    , m_parentStyleSheet(nullptr)
    , m_loading(false)
{
}

Document* StyleRuleImport::document()
{
    STARFISH_ASSERT(m_parentStyleSheet);
    STARFISH_ASSERT(m_parentStyleSheet->origin());
    return m_parentStyleSheet->origin()->document();
}

void StyleRuleImport::willStyleSheetLoad()
{
    document()->window()->browsingContext()->markHasPendingStyleSheet();
}

void StyleRuleImport::didStyleSheetLoadComplete()
{
    document()->window()->browsingContext()->unmarkHasPendingStyleSheet();
}

class ImportedStyleSheetDownloadClient : public ResourceClient {
public:
    ImportedStyleSheetDownloadClient(StyleRuleImport* ownerRule, Resource* res)
        : ResourceClient(res)
        , m_ownerRule(ownerRule)
    {
    }

    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        m_ownerRule->m_styleSheetTextResource = nullptr;
        m_ownerRule->didStyleSheetLoadComplete();
        m_ownerRule->m_loading = false;
    }

    virtual void didLoadFinished()
    {
        ResourceClient::didLoadFinished();

        if (m_ownerRule->m_generatedSheet) {
            m_ownerRule->m_generatedSheet->clearOwnerRule();
        }

        TextResource* resource = m_resource->asTextResource();
        Document* doc = m_ownerRule->document();
        if (!doc) {
            return;
        }

        // A cross-origin response is not origin-clean, nor is anything
        // imported by a sheet that is not;
        // https://drafts.csswg.org/cssom/#concept-css-style-sheet-origin-clean-flag
        CSSStyleSheet* parent = m_ownerRule->parentStyleSheet();
        CSSStyleSheet* sheet =
            new CSSStyleSheet(parent->origin(), resource->text());
        sheet->setOriginClean(parent->originClean() &&
                              !resource->responseIsCrossOrigin());
        if (sheet) {
            m_ownerRule->m_generatedSheet = sheet;
            m_ownerRule->m_generatedSheet->parseSheetIfneeds();
            m_ownerRule->m_loading = false;
            m_ownerRule->m_generatedSheet->willAddToDocument();
            m_ownerRule->m_generatedSheet->root()
                ->styleResolver()
                .setNeedsRecalcRuleSet();
            doc->window()->browsingContext()->setNeedsStyleSheetsRecalc();
        }

        m_ownerRule->m_styleSheetTextResource = nullptr;
        m_ownerRule->didStyleSheetLoadComplete();
    }

protected:
    StyleRuleImport* m_ownerRule;
};

void StyleRuleImport::clearParentStyleSheet()
{
    // The rule is leaving its sheet: a load still in progress has nowhere
    // to deliver the imported sheet.
    if (m_styleSheetTextResource) {
        m_styleSheetTextResource->cancel();
        m_styleSheetTextResource = nullptr;
        m_loading = false;
    }
    m_parentStyleSheet = nullptr;
}

bool StyleRuleImport::isLoading() const
{
    return m_loading || !m_generatedSheet;
}

void StyleRuleImport::unloadStyleSheetIfExists()
{
    if (m_styleSheetTextResource) {
        m_styleSheetTextResource->cancel();
        m_styleSheetTextResource = nullptr;
    }
    if (m_generatedSheet) {
        m_generatedSheet->willRemovedFromDocument();
        m_parentStyleSheet->origin()->styleResolver().removeSheet(
            m_generatedSheet);
        document()->window()->browsingContext()->setNeedsStyleSheetsRecalc();
        m_generatedSheet = nullptr;
    }
}

void StyleRuleImport::requestStyleSheet()
{
    if (!m_parentStyleSheet || !m_parentStyleSheet->origin()) {
        return;
    }

    Document* doc = document();
    if (!doc) {
        return;
    }

    unloadStyleSheetIfExists();
    ResourceURL* absURL =
        new ResourceURL(m_strHref, m_parentStyleSheet->url()->urlString());

    if (!document()->contentSecurityPolicy()->allowSource(
            CSPDirectives::StyleSrc, absURL)) {
        return;
    }

    CSSStyleSheet* rootSheet = m_parentStyleSheet;
    for (CSSStyleSheet* sheet = m_parentStyleSheet; sheet;
         sheet = sheet->parentStyleSheet()) {
        if (absURL->getUrlPathString()->equals(
                sheet->url()->getUrlPathString())) {
            return;
        }
        rootSheet = sheet;
    }

    if (m_styleSheetTextResource) {
        m_styleSheetTextResource->cancel();
    }
    m_styleSheetTextResource = doc->resourceLoader().fetchText(absURL);
    m_styleSheetTextResource->addResourceClient(
        new ImportedStyleSheetDownloadClient(this, m_styleSheetTextResource));

    RequestData* reqData = new RequestData();
    reqData->m_url = absURL;
    reqData->m_referrer = new ReferrerURL(document()->documentURI());
    reqData->m_destination = RequestDestination::Style;
    reqData->m_syncLevel = RequestSyncLevel::NeverSync;

    m_styleSheetTextResource->request(reqData, true);
    m_loading = true;
}

StyleRuleFontFace::StyleRuleFontFace(CSSStyleDeclaration* decl)
    : StyleRuleBase(CSSRule::Type::FONT_FACE_RULE)
    , m_styleDeclaration(decl)
{
}

StyleRuleCounterStyle::StyleRuleCounterStyle(String* name)
    : StyleRuleBase(CSSRule::Type::COUNTER_STYLE_RULE)
    , m_descriptors(new CounterStyle(name, CounterStyle::SymbolicSystem))
    , m_specified(0)
{
}

bool StyleRuleCounterStyle::definesCounterStyle() const
{
    const CounterStyle* descriptors = m_descriptors;
    if (m_extendsName) {
        return !isSpecified(SymbolsDescriptor);
    }
    switch (descriptors->system()) {
    case CounterStyle::AlphabeticSystem:
    case CounterStyle::NumericSystem:
        return descriptors->symbols().size() >= 2;
    case CounterStyle::AdditiveSystem:
        return descriptors->additiveSymbols().size();
    default:
        return descriptors->symbols().size();
    }
}

CounterStyle* StyleRuleCounterStyle::createCounterStyle(
    const CounterStyle* extended) const
{
    if (!m_extendsName) {
        return new CounterStyle(*m_descriptors);
    }
    CounterStyle* style = new CounterStyle(name(), extended);
    if (isSpecified(NegativeDescriptor)) {
        style->setNegativePrefix(m_descriptors->negativePrefix());
        style->setNegativeSuffix(m_descriptors->negativeSuffix());
    }
    if (isSpecified(PrefixDescriptor)) {
        style->setPrefix(m_descriptors->prefix());
    }
    if (isSpecified(SuffixDescriptor)) {
        style->setSuffix(m_descriptors->suffix());
    }
    if (isSpecified(RangeDescriptor)) {
        style->setRanges(m_descriptors);
    }
    if (isSpecified(PadDescriptor)) {
        style->setPadWidth(m_descriptors->padWidth());
        style->setPadSymbol(m_descriptors->padSymbol());
    }
    return style;
}

StyleRuleNamespace::StyleRuleNamespace(String* namespaceURI, String* prefix)
    : StyleRuleBase(CSSRule::Type::NAMESPACE_RULE)
    , m_namespaceURI(namespaceURI)
    , m_prefix(prefix)
{
}

StyleRuleProperty::StyleRuleProperty(AtomicString name, String* syntax,
                                     bool inherits,
                                     Optional<String*> initialValue)
    : StyleRuleBase(CSSRule::Type::PROPERTY_RULE)
    , m_name(name)
    , m_syntax(syntax)
    , m_initialValue(initialValue)
    , m_inherits(inherits)
{
}

bool StyleRuleProperty::isNumericSyntax() const
{
    return m_syntax->equals("<number>") || m_syntax->equals("<integer>") ||
           m_syntax->equals("<length>") || m_syntax->equals("<percentage>") ||
           m_syntax->equals("<length-percentage>") ||
           m_syntax->equals("<angle>") || m_syntax->equals("<time>");
}

StyleRuleLayerBlock::StyleRuleLayerBlock(const CascadeLayerName& name,
                                         GCVector<StyleRuleBase*>& rules)
    : StyleRuleGroup(CSSRule::Type::LAYER_BLOCK_RULE, rules)
    , m_name(name)
{
}

StyleRuleLayerStatement::StyleRuleLayerStatement(
    const GCVector<CascadeLayerName>& names)
    : StyleRuleBase(CSSRule::Type::LAYER_STATEMENT_RULE)
    , m_names(names)
{
}

StyleRuleContainer::StyleRuleContainer(
    const GCVector<ContainerCondition>& conditions,
    GCVector<StyleRuleBase*>& rules)
    : StyleRuleCondition(CSSRule::Type::CONTAINER_RULE, rules)
    , m_conditions(conditions)
{
}

String* StyleRuleContainer::conditionText() const
{
    StringBuilder text;
    for (size_t i = 0; i < m_conditions.size(); i++) {
        if (i) {
            text.appendString(", ");
        }
        text.appendString(m_conditions[i].text());
    }
    return text.finalize();
}

StyleRuleKeyframe::StyleRuleKeyframe(GCAtomicVector<double>& selectorList,
                                     CSSStyleDeclaration* decl)
    : StyleRuleBase(CSSRule::Type::KEYFRAME_RULE)
    , m_selectorList(std::move(selectorList))
    , m_styleDeclaration(decl)
{
    STARFISH_ASSERT(decl != nullptr);
}

String* StyleRuleKeyframe::selectorListText()
{
    STARFISH_ASSERT(!m_selectorList.empty());
    StringBuilder builder;
    for (unsigned i = 0; i < m_selectorList.size(); ++i) {
        if (i) {
            builder.appendString(", ");
        }
        builder.appendString(String::fromDouble(m_selectorList[i] * 100));
        builder.appendChar('%');
    }
    return builder.finalize();
}

bool StyleRuleKeyframe::setSelectorListText(Document* doc, String* text)
{
    STARFISH_ASSERT(doc != nullptr);
    STARFISH_ASSERT(text != nullptr);
    STARFISH_ASSERT(!text->isEmpty());

    CSSParser parser(doc);
    RefPtr<CSSToken> token = parser.makeToken(text);
    GCAtomicVector<double> selectorList;
    parser.parseKeyframeSelectorList(token, selectorList);

    if (selectorList.empty()) {
        return false;
    }

    m_selectorList = selectorList;
    return true;
}

String* StyleRuleKeyframe::cssText()
{
    StringBuilder result;
    result.appendString(selectorListText());
    result.appendString(" { ");
    String* decls = styleDeclaration()->cssText();
    result.appendString(decls);
    result.appendString(" }");

    return result.finalize();
}

StyleRuleKeyframes::StyleRuleKeyframes(
    String* keyframesName, GCVector<StyleRuleKeyframe*>& keyframeList)
    : StyleRuleBase(CSSRule::Type::KEYFRAMES_RULE)
    , m_keyframesName(keyframesName)
    , m_keyframeList(std::move(keyframeList))
    , m_version(0)
{
    STARFISH_ASSERT(m_keyframesName != nullptr);
}

void StyleRuleKeyframes::wrapperAppendKeyframe(StyleRuleKeyframe* keyframe)
{
    STARFISH_ASSERT(keyframe != nullptr);
    m_keyframeList.push_back(keyframe);
    styleChanged();
}

void StyleRuleKeyframes::wrapperRemoveKeyframe(int index)
{
    m_keyframeList.erase(m_keyframeList.begin() + index);
    styleChanged();
}

int StyleRuleKeyframes::findKeyframeIndex(Document* doc,
                                          String* keyframeSelector) const
{
    STARFISH_ASSERT(doc != nullptr);
    STARFISH_ASSERT(keyframeSelector != nullptr);
    CSSParser parser(doc);
    RefPtr<CSSToken> token = parser.makeToken(keyframeSelector);

    GCAtomicVector<double> selectorList;
    parser.parseKeyframeSelectorList(token, selectorList);

    if (selectorList.size() == 0) {
        return -1;
    }

    for (size_t i = m_keyframeList.size(); i--;) {
        if (m_keyframeList[i]->selectorList() == selectorList) {
            return i;
        }
    }
    return -1;
}

StyleRuleSupports::StyleRuleSupports(String* conditionText, bool isSupported,
                                     GCVector<StyleRuleBase*>& rules)
    : StyleRuleCondition(CSSRule::Type::SUPPORTS_RULE, conditionText, rules)
    , m_isSupported(isSupported)
{
}

bool StyleRuleSupports::eval(Document* doc, String* conditionText)
{
    CSSParser parser(doc);
    parser.makeToken(conditionText);
    return parser.parseSupportsCondition();
}
} // namespace Starfish
