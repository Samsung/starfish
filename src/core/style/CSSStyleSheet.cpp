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
#include "binding/ScriptBindingInstance.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/DOMException.h"
#include "core/dom/HTMLLinkElement.h"
#include "core/dom/Node.h"
#include "core/dom/NodeList.h"
#include "core/dom/SelectorQuery.h"
#include "core/dom/Traverse.h"
#include "core/layout/Frame.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "core/style/AncestorSelectorFilter.h"
#include "core/style/CSSParser.h"
#include "core/style/CSSRuleList.h"
#include "core/style/CSSStyleRule.h"
#include "core/style/CSSStyleSheet.h"
#include "core/style/MediaList.h"
#include "core/style/MediaQueryEvaluator.h"
#include "core/style/StyleRule.h"
#include "binding/generated/ElementOrProcessingInstructionUnion.h"
#include "binding/generated/MediaListOrDOMStringUnion.h"

namespace Starfish {

class StyleSheetCSSRuleList : public CSSRuleList {
public:
    StyleSheetCSSRuleList(CSSStyleSheet* sheet)
        : m_styleSheet(sheet)
    {
    }

    ScriptBindingInstance* scriptBindingInstance() override
    {
        return m_styleSheet->scriptBindingInstance();
    }

private:
    unsigned length() const override
    {
        return m_styleSheet->length();
    }

    CSSRule* item(unsigned index) const override
    {
        return m_styleSheet->item(index);
    }

    CSSStyleSheet* styleSheet() const override
    {
        return m_styleSheet;
    }

    CSSStyleSheet* m_styleSheet;
};

template <typename RuleType>
static void sortByLayer(GCVector<CollectedNameRule<RuleType>>& rules)
{
    std::stable_sort(rules.begin(), rules.end(),
                     [](const CollectedNameRule<RuleType>& a,
                        const CollectedNameRule<RuleType>& b) {
                         return a.second->order() < b.second->order();
                     });
}

void RuleSet::sortNameRulesByLayer()
{
    sortByLayer(m_keyframes);
    sortByLayer(m_propertyRules);
    sortByLayer(m_counterStyleRules);
    std::fill(m_counterStyles.begin(), m_counterStyles.end(), nullptr);
}

static Node* findRootOfStyleSheet(Node* origin)
{
    if (origin->isInShadowRoot()) {
        return origin->parentShadowRoot();
    } else {
        return origin->document();
    }
}

// Constructor for constructable stylesheets
CSSStyleSheet::CSSStyleSheet(ExecutionContext* executionContext,
                             const CSSStyleSheetInit& options)
    : StyleSheet(executionContext)
    , m_sourceString(String::emptyString)
    , m_origin(nullptr)
    , m_root(nullptr)
    , m_ownerRule(nullptr)
    , m_ruleList(nullptr)
    , m_mediaQuerySet(nullptr)
    , m_mediaWrapper(nullptr)
    , m_disabled(options.disabled())
    , m_originClean(true)
{
    // Parse media option if provided
    const MediaListOrDOMString& media = options.media();
    if (media.isDOMStringValue()) {
        String* mediaString = media.getDOMStringValue();
        if (mediaString && !mediaString->isEmpty()) {
            // Parse media string using CSSParser
            CSSParser parser(executionContext);
            parser.makeToken(mediaString);
            m_mediaQuerySet = parser.parseMediaQuery();
        }
    } else if (media.isMediaListValue()) {
        // If MediaList is provided, use its MediaQuerySet
        m_mediaQuerySet = MediaQuerySet::create(executionContext);
        MediaList* mediaList = media.getMediaListValue();
        if (mediaList && mediaList->mediaQuerySet()) {
            // Copy the media queries from the provided MediaList
            for (size_t i = 0;
                 i < mediaList->mediaQuerySet()->queryVector().size(); i++) {
                m_mediaQuerySet->addMediaQuery(
                    mediaList->mediaQuerySet()->queryVector()[i]);
            }
        }
    }
}

// Constructor for stylesheets from style/link elements
CSSStyleSheet::CSSStyleSheet(Node* origin, String* str)
    : StyleSheet(origin->executionContext())
    , m_sourceString(str)
    , m_origin(origin)
    , m_root(findRootOfStyleSheet(origin))
    , m_ownerRule(nullptr)
    , m_ruleList(nullptr)
    , m_mediaQuerySet(nullptr)
    , m_mediaWrapper(nullptr)
    , m_disabled(false)
    , m_originClean(true)
{
}

void CSSStyleSheet::addRule(StyleRuleBase* rule)
{
    if (rule->isImportRule()) {
        if (m_importRules.empty()) {
            m_rulesBeforeImports.swap(m_childRules);
        }
        STARFISH_ASSERT(m_childRules.size() == 0);

        StyleRuleImport* importRule = rule->asStyleRuleImport();
        m_importRules.push_back(importRule);
        m_importRules.back()->setParentStyleSheet(this);
        m_importRules.back()->requestStyleSheet();
        return;
    }

    m_childRules.push_back(rule);
}

void CSSStyleSheet::setOwnerRule(CSSRule* ownerRule)
{
    m_ownerRule = ownerRule;
}

void CSSStyleSheet::registerNamespace(const AtomicString& prefix,
                                      const AtomicString& uri)
{
    // A later @namespace re-declaring the same prefix (or the default
    // namespace) overrides the earlier one -- CSS Namespaces §2 doesn't
    // define this explicitly, but it follows from "@namespace rules are
    // processed in order" plus prefix resolution always consulting the
    // current state of the map.
    if (prefix.isEmptyAtomicString()) {
        m_defaultNamespaceURI = Optional<AtomicString>(uri);
        return;
    }
    m_namespacePrefixMap[prefix] = uri;
}

Optional<AtomicString> CSSStyleSheet::namespaceURIFromPrefix(
    const AtomicString& prefix) const
{
    auto iter = m_namespacePrefixMap.find(prefix);
    if (iter == m_namespacePrefixMap.end()) {
        return Optional<AtomicString>();
    }
    return iter->second;
}

ResourceURL* CSSStyleSheet::url()
{
    // Constructable stylesheets have no origin node; relative URLs inside them
    // resolve against the constructing document's base URL.
    if (m_origin == nullptr) {
        if (m_executionContext != nullptr &&
            m_executionContext->hasDocument()) {
            return m_executionContext->document()->baseURL();
        }
        return nullptr;
    }
    if (m_origin->isHTMLLinkElement()) {
        STARFISH_ASSERT(m_origin->asHTMLLinkElement()->href());
        return m_origin->asHTMLLinkElement()->url();
    }
    return m_origin->document()->baseURL();
}

void CSSStyleSheet::parseSheetIfneeds()
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kStyle, "Parse Style Sheet");
    if (m_sourceString != String::emptyString) {
        CSSParser parser(m_origin);
        parser.parseStyleSheet(m_sourceString, this);
        m_sourceString = String::emptyString;
    }
}

// http://www.w3.org/TR/css3-selectors/#specificity
// We use 256 as the base of the specificity number system.
static unsigned calcSpecificity(CSSSelectorList& selectorList)
{
    // Make sure the result doesn't overflow
    static const unsigned idMask =
        0xff0000; // count the number of ID selectors in the selector (= a)
    static const unsigned classMask =
        0x00ff00; // count the number of class selectors, attributes selectors,
                  // and pseudo-classes in the selector (= b)
    static const unsigned elementMask =
        0x0000ff; // count the number of type selectors and pseudo-elements in
                  // the selector (= c)

    unsigned total = 0;
    unsigned temp = 0;

    for (unsigned i = 0; i < selectorList.size(); i++) {
        CSSSelector* selector = selectorList[i].m_selector;

        CSSSelector::PseudoType pseudoType = CSSSelector::PseudoNone;
        if (selector->type() == CSSSelector::Type::PseudoClass ||
            selector->type() == CSSSelector::Type::PseudoElement) {
            pseudoType = selector->asCSSPseudoSelector()->pseudoType();
        }

        if (pseudoType == CSSSelector::PseudoType::PseudoSlotted) {
            // ::slotted(<compound>) contributes the pseudo-element's own unit
            // (from specificityForOneSelector() below) plus its single
            // argument compound's specificity -- unlike :host(), whose
            // argument intentionally does not contribute (see the comment
            // below).
            GCVector<CSSSelectorList*>& args =
                selector->asCSSPseudoSelector()->selectorArguments();
            STARFISH_ASSERT(args.size() == 1);
            temp = total + selector->specificityForOneSelector() +
                   calcSpecificity(*args[0]);
        } else if (pseudoType == CSSSelector::PseudoType::PseudoNot ||
                   pseudoType == CSSSelector::PseudoType::PseudoIs ||
                   pseudoType == CSSSelector::PseudoType::PseudoHas) {
            // :not(), :is() and :has() contribute the specificity of their
            // single most specific branch (Selectors-4 specificity of a
            // pseudo-class).
            unsigned best = 0;
            GCVector<CSSSelectorList*>& args =
                selector->asCSSPseudoSelector()->selectorArguments();
            for (size_t j = 0; j < args.size(); j++) {
                unsigned branchSpecificity = calcSpecificity(*args[j]);
                if (branchSpecificity > best) {
                    best = branchSpecificity;
                }
            }
            temp = total + best;
        } else if ((pseudoType == CSSSelector::PseudoType::PseudoNthChild ||
                    pseudoType ==
                        CSSSelector::PseudoType::PseudoNthLastChild) &&
                   selector->asCSSPseudoSelector()
                       ->selectorArguments()
                       .size()) {
            // :nth-child(An+B of S) adds its most specific branch of S to
            // the pseudo-class itself.
            unsigned best = 0;
            GCVector<CSSSelectorList*>& args =
                selector->asCSSPseudoSelector()->selectorArguments();
            for (size_t j = 0; j < args.size(); j++) {
                best = std::max(best, calcSpecificity(*args[j]));
            }
            temp = total + selector->specificityForOneSelector() + best;
        } else if (pseudoType == CSSSelector::PseudoType::PseudoWhere) {
            // :where() always contributes zero specificity.
            temp = total;
        } else {
            // Note: :host()'s compound-selector argument intentionally does
            // not contribute here (falls through to a flat
            // specificityForOneSelector() below, same as any other
            // pseudo-class) -- unlike :not()/:is(), generalizing this would
            // change :host()'s existing specificity behavior, which is out
            // of scope for now.
            temp = total + selector->specificityForOneSelector();
        }

        // Clamp each component to its max in the case of overflow.
        if ((temp & idMask) < (total & idMask)) {
            total |= idMask;
        } else if ((temp & classMask) < (total & classMask)) {
            total |= classMask;
        } else if ((temp & elementMask) < (total & elementMask)) {
            total |= elementMask;
        } else {
            total = temp;
        }
    }

    return total;
}

static bool compareSpecificity(const CollectedStyleRule& r1,
                               const CollectedStyleRule& r2)
{
    return calcSpecificity(r1.first->selectorList()) <
           calcSpecificity(r2.first->selectorList());
}

CSSStyleSheet* CSSStyleSheet::parentStyleSheet() const
{
    return m_ownerRule ? m_ownerRule->parentStyleSheet() : nullptr;
}

void CSSStyleSheet::sortStyleRulesBySpecificity()
{
    std::stable_sort(m_styleRules.begin(), m_styleRules.end(),
                     compareSpecificity);
}

unsigned CSSSelectorList::specificity()
{
    if (m_specificity == 0) {
        m_specificity = calcSpecificity(*this);
    }
    return m_specificity;
}

bool CSSStyleSheet::matchesMediaQueries(
    const MediaQueryEvaluator& evaluator, MediaQuerySet* mediaQueries,
    MediaQueryResultList* viewportDependentResult,
    MediaQueryResultList* deviceDependentResult)
{
    if (!mediaQueries) {
        return true;
    }

    return evaluator.eval(mediaQueries, viewportDependentResult,
                          deviceDependentResult);
}

void CSSStyleSheet::collectRulesOfSheet(
    CSSStyleSheet* sheet,
    GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>>& webFonts,
    StyleRuleContext* context, StyleResolver& resolver,
    MediaQueryResultList* viewportDependentResult,
    MediaQueryResultList* deviceDependentResult)
{
    if (disabled()) {
        return;
    }
    collectStyleRules(sheet->m_rulesBeforeImports, webFonts, context, resolver,
                      viewportDependentResult, deviceDependentResult);
    for (StyleRuleImport* rule : sheet->importRules()) {
        if (!matchesMediaQueries(resolver.mediaQueryEvaluator(),
                                 rule->mediaQuerySet(), viewportDependentResult,
                                 deviceDependentResult)) {
            continue;
        }
        // https://drafts.csswg.org/css-cascade-5/#at-import
        // The layer is there even if the sheet fails to load.
        CascadeLayer* layer = context->layer();
        if (rule->layerName()) {
            layer = layer->declare(*rule->layerName().value(), rule);
        }
        if (rule->isLoading()) {
            continue;
        }
        ResourceURL* url = new ResourceURL(
            rule->href(), rule->parentStyleSheet()->url()->urlString());
        collectRulesOfSheet(rule->styleSheet(), webFonts,
                            new StyleRuleContext(url, layer), resolver,
                            viewportDependentResult, deviceDependentResult);
    }
    collectStyleRules(sheet->m_childRules, webFonts, context, resolver,
                      viewportDependentResult, deviceDependentResult);
}

void CSSStyleSheet::collectStyleRules(
    GCVector<StyleRuleBase*>& rules,
    GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>>& webFonts,
    StyleRuleContext* context, StyleResolver& resolver,
    MediaQueryResultList* viewportDependentResult,
    MediaQueryResultList* deviceDependentResult)
{
    if (disabled()) {
        return;
    }
    auto iter = rules.begin();
    while (iter != rules.end()) {
        auto rule = (*iter);
        if (rule->isStyleRule()) {
            m_styleRules.push_back(
                std::make_pair((StyleRule*)(*iter), context));
        } else if (rule->isMediaRule()) {
            StyleRuleMedia* media = (StyleRuleMedia*)(*iter);
            if (matchesMediaQueries(
                    resolver.mediaQueryEvaluator(), media->mediaQuerySet(),
                    viewportDependentResult, deviceDependentResult)) {
                collectStyleRules(media->childRules(), webFonts, context,
                                  resolver, viewportDependentResult,
                                  deviceDependentResult);
            }
        } else if (rule->isFontFaceRule()) {
            webFonts.push_back(
                std::make_pair(rule->asStyleRuleFontFace()->styleDeclaration(),
                               context->url()));
        } else if (rule->isSupportsRule()) {
            StyleRuleSupports* supports = rule->asStyleRuleSupports();
            if (supports->isSupported()) {
                collectStyleRules(supports->childRules(), webFonts, context,
                                  resolver, viewportDependentResult,
                                  deviceDependentResult);
            }
        } else if (rule->isLayerBlockRule()) {
            StyleRuleLayerBlock* block = rule->asStyleRuleLayerBlock();
            CascadeLayer* layer =
                context->layer()->declare(block->name(), block);
            collectStyleRules(block->childRules(), webFonts,
                              new StyleRuleContext(context->url(), layer,
                                                   context->containerRules()),
                              resolver, viewportDependentResult,
                              deviceDependentResult);
        } else if (rule->isContainerRule()) {
            StyleRuleContainer* container = rule->asStyleRuleContainer();
            auto* containerRules =
                new ContainerRuleChain(container, context->containerRules());
            collectStyleRules(
                container->childRules(), webFonts,
                new StyleRuleContext(context->url(), context->layer(),
                                     containerRules),
                resolver, viewportDependentResult, deviceDependentResult);
        } else if (rule->isLayerStatementRule()) {
            for (const auto& name :
                 rule->asStyleRuleLayerStatement()->names()) {
                context->layer()->declare(name, rule);
            }
        } else if (rule->isKeyframesRule() == true) {
            m_keyframes.push_back(
                std::make_pair(rule->asStyleRuleKeyframes(), context->layer()));
        } else if (rule->isPropertyRule()) {
            m_propertyRules.push_back(
                std::make_pair(rule->asStyleRuleProperty(), context->layer()));
        } else if (rule->isCounterStyleRule()) {
            m_counterStyleRules.push_back(std::make_pair(
                rule->asStyleRuleCounterStyle(), context->layer()));
        }
        iter++;
    }
}

static void invalidateStyleOfMatchedElementWorker(
    Node* parentElement, StyleResolver& styleResolver,
    AncestorSelectorFilter& filter, GCVector<CollectedStyleRule>& styleRules,
    bool adding)
{
    filter.pushNode(parentElement);

    RenderingSiblingIterator iter(parentElement->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (child->isElement() && !child->needsStyleRecalc()) {
            StyleResolver& resolver = child->styleResolver();
            AtomicString elementName =
                child->asElement()->name().localNameAtomic();
            AtomicString elementId = child->asElement()->atomicId();
            const GCAtomicTightVector<AtomicString>& elementClasses =
                child->asElement()->classNames();
            bool canUseAncestorSelectorFilter =
                filter.canUseAncestorSelectorFilter(child->asElement());

            for (size_t i = 0; i < styleRules.size(); i++) {
                // A newly added :has() rule must watch its inputs even if it
                // has no witness yet. Use the same matcher as the style pass.
                bool trackHas =
                    adding && styleRules[i].first->hasRelationalSelector();
                if (!trackHas && canUseAncestorSelectorFilter &&
                    filter.canIgnoreSelector(styleRules[i].first,
                                             child->asElement())) {
                    continue;
                }
                StyleResolver::MatchResult result(
                    nullptr, trackHas ? child->asElement() : nullptr);
                bool matches =
                    resolver.matchSelector(
                        child->asElement(), elementName, elementId,
                        elementClasses, styleRules[i].first->selectorList(), 0,
                        result, false) == StyleResolver::Match::SelectorMatches;

                if (matches) {
                    child->asElement()->setNeedsStyleRecalc();
                    break;
                }
            }
        }
    }

    iter = RenderingSiblingIterator(parentElement->firstRenderingChild());
    while (true) {
        Optional<Node*> child = iter.next();
        if (!child) {
            break;
        }
        if (child->isShadowRoot()) {
            continue;
        }
        if (child->isElement()) {
            invalidateStyleOfMatchedElementWorker(child.value(), styleResolver,
                                                  filter, styleRules, adding);
        }
    }

    filter.popNode();
}

void CSSStyleSheet::willRemovedFromDocument()
{
    if (m_origin->document()
            ->browsingContext()
            ->needsStyleRecalcForWholeDocument()) {
        return;
    }
    LongTaskFinder t("CSSStyleSheet::willRemovedFromDocument", 1);
    AncestorSelectorFilter filter;
    invalidateStyleOfMatchedElementWorker(m_root, m_root->styleResolver(),
                                          filter, m_styleRules, false);
}

void CSSStyleSheet::willAddToDocument()
{
    if (m_origin->document()
            ->browsingContext()
            ->needsStyleRecalcForWholeDocument()) {
        return;
    }
    LongTaskFinder t("CSSStyleSheet::willAddToDocument", 1);

    StyleResolver& resolver = m_origin->styleResolver();
    auto viewportDependentResult =
        &resolver.viewportDependentMediaQueryResults();
    auto deviceDependentResult = &resolver.deviceDependentMediaQueryResults();

    GCVector<std::pair<CSSStyleDeclaration*, ResourceURL*>> webFonts;
    clearStyleRules();
    collectRulesOfSheet(
        this, webFonts, new StyleRuleContext(url(), new CascadeLayer()),
        resolver, viewportDependentResult, deviceDependentResult);

    AncestorSelectorFilter filter;
    invalidateStyleOfMatchedElementWorker(m_root, m_root->styleResolver(),
                                          filter, m_styleRules, true);
}

String* CSSStyleSheet::href() const
{
    // For constructable stylesheets, m_origin is nullptr
    if (!m_origin) {
        return String::emptyString;
    } else if (m_origin->isHTMLLinkElement()) {
        STARFISH_ASSERT(m_origin->asHTMLLinkElement()->href());
        return m_origin->asHTMLLinkElement()->href();
    } else if (m_ownerRule) {
        CSSImportRule* rule = m_ownerRule->asCSSImportRule();
        ResourceURL* url = new ResourceURL(
            rule->href(), rule->parentStyleSheet()->url()->urlString());
        return url->urlString();
    }
    return String::emptyString;
}

String* CSSStyleSheet::title() const
{
    // For constructable stylesheets, return nulltpr.
    if (!m_origin) {
        return nullptr;
    }
    if (m_origin->isElement()) {
        auto title = m_origin->asElement()->getAttribute(
            m_origin->starfish()->staticStrings()->m_title);
        if (title.hasValue()) {
            return title.getValue();
        }
    }
    return String::emptyString;
}

Optional<ElementOrProcessingInstruction> CSSStyleSheet::ownerNode() const
{
    if (!m_origin) {
        return Optional<ElementOrProcessingInstruction>();
    }
    if (m_origin->isElement()) {
        return ElementOrProcessingInstruction::createElement(
            m_origin->asElement());
    }
    if (m_origin->isProcessingInstruction()) {
        return ElementOrProcessingInstruction::createProcessingInstruction(
            m_origin->asProcessingInstruction());
    }
    return Optional<ElementOrProcessingInstruction>();
}

void CSSStyleSheet::setMediaQuerySet(MediaQuerySet* mediaQuerySet)
{
    m_mediaQuerySet = mediaQuerySet;

    if (m_mediaWrapper && m_mediaQuerySet) {
        m_mediaWrapper->setMediaQuerySet(m_mediaQuerySet);
    }
}

MediaList* CSSStyleSheet::media()
{
    // For constructable stylesheets, create an empty MediaList if needed
    if (!m_mediaQuerySet) {
        m_mediaQuerySet = MediaQuerySet::create(m_executionContext);
    }

    if (!m_mediaWrapper) {
        m_mediaWrapper = new MediaList(m_executionContext, m_mediaQuerySet);
    }

    return m_mediaWrapper;
}

// https://drafts.csswg.org/cssom/#dom-cssstylesheet-cssrules
static void throwIfNotOriginClean(ExecutionContext* executionContext,
                                  bool originClean)
{
    if (!originClean) {
        throw new DOMException(executionContext, DOMException::SECURITY_ERR,
                               "Cannot access rules of a cross-origin sheet");
    }
}

CSSRuleList* CSSStyleSheet::cssRules()
{
    throwIfNotOriginClean(m_executionContext, m_originClean);
    if (!m_ruleList) {
        m_ruleList = new StyleSheetCSSRuleList(this);
    }
    return m_ruleList;
}

bool CSSStyleSheet::wrapperInsertRule(StyleRuleBase* rule, unsigned index)
{
    // TODO: We need to check security issues.
    STARFISH_ASSERT(index <= length());

    if (m_importRules.empty()) {
        // Without an import, all rules are in one list.
        m_childRules.insert(m_childRules.begin(), m_rulesBeforeImports.begin(),
                            m_rulesBeforeImports.end());
        m_rulesBeforeImports.clear();
    } else if (index < m_rulesBeforeImports.size() ||
               (index == m_rulesBeforeImports.size() &&
                rule->isLayerStatementRule())) {
        if (!rule->isLayerStatementRule()) {
            return false;
        }
        m_rulesBeforeImports.insert(m_rulesBeforeImports.begin() + index, rule);
        return true;
    }
    index -= m_rulesBeforeImports.size();

    if (index < m_importRules.size() ||
        (index == m_importRules.size() && rule->isImportRule())) {
        if (!rule->isImportRule()) {
            return false;
        }

        StyleRuleImport* importRule = rule->asStyleRuleImport();
        m_importRules.insert(m_importRules.begin() + index, importRule);
        m_importRules[index]->setParentStyleSheet(this);
        m_importRules[index]->requestStyleSheet();

        return true;
    }

    if (rule->isImportRule()) {
        return false;
    }

    index -= m_importRules.size();

    {
        // TODO: need to handle @namespace at-rule
    }

    m_childRules.insert(m_childRules.begin() + index, rule);
    return true;
}

unsigned CSSStyleSheet::insertRule(String* ruleString, unsigned index)
{
    throwIfNotOriginClean(m_executionContext, m_originClean);
    if (index > length()) {
        StringBuilder msg;
        msg.appendString("The index provided (");
        msg.appendString(String::fromInt(index));
        msg.appendString(") is larger than the maximum index (");
        msg.appendString(String::fromInt(length()));
        msg.appendString(").");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(m_executionContext, DOMException::INDEX_SIZE_ERR,
                               s.data());
    }

    GCVector<StyleRuleBase*> rules;
    if (m_origin) {
        CSSParser parser(m_origin);
        parser.setStyleSheet(this);
        RefPtr<CSSToken> token = parser.makeToken(ruleString);
        parser.parseRules(token, rules,
                          CSSParser::RuleListType::TopLevelRuleList, true);
    } else {
        CSSParser parser(m_executionContext);
        parser.setStyleSheet(this);
        RefPtr<CSSToken> token = parser.makeToken(ruleString);
        parser.parseRules(token, rules,
                          CSSParser::RuleListType::TopLevelRuleList, true);
    }

    if (rules.size() != 1) {
        StringBuilder msg;
        msg.appendString("Failed to parse the rule '");
        msg.appendString(ruleString);
        msg.appendString("'.");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(m_executionContext, DOMException::SYNTAX_ERR,
                               s.data());
    }

    syncChildRuleWrappers();
    bool success = wrapperInsertRule(rules[0], index);
    if (!success) {
        throw new DOMException(m_executionContext,
                               DOMException::HIERARCHY_REQUEST_ERR,
                               "Failed to insert the rule.");
    }
    m_childRuleWrappers.insert(m_childRuleWrappers.begin() + index,
                               (CSSRule*)(nullptr));

    notifyStyleSheetChanged();

    return index;
}

bool CSSStyleSheet::wrapperDeleteRule(unsigned index)
{
    // TODO: We need to check security issues.
    STARFISH_ASSERT(index < length());

    if (index < m_rulesBeforeImports.size()) {
        m_rulesBeforeImports.erase(m_rulesBeforeImports.begin() + index);
        return true;
    }
    index -= m_rulesBeforeImports.size();

    if (index < m_importRules.size()) {
        m_importRules[index]->clearParentStyleSheet();
        m_importRules.erase(m_importRules.begin() + index);
        return true;
    }
    index -= m_importRules.size();

    {
        // TODO: need to handle @namespace at-rule
    }

    m_childRules.erase(m_childRules.begin() + index);
    return true;
}

void CSSStyleSheet::deleteRule(unsigned index)
{
    throwIfNotOriginClean(m_executionContext, m_originClean);
    if (index >= length()) {
        StringBuilder msg;
        msg.appendString("The index provided (");
        msg.appendString(String::fromInt(index));
        msg.appendString(") is larger than the maximum index (");
        msg.appendString(String::fromInt(length() - 1));
        msg.appendString(").");
        auto s = msg.finalize()->toUTF8NonGCString();
        throw new DOMException(m_executionContext, DOMException::INDEX_SIZE_ERR,
                               s.data());
    }

    syncChildRuleWrappers();
    bool success = wrapperDeleteRule(index);
    if (!success) {
        throw new DOMException(m_executionContext,
                               DOMException::INVALID_STATE_ERR,
                               "Failed to delete rule");
    }

    if (m_childRuleWrappers[index]) {
        m_childRuleWrappers[index]->setParentStyleSheet(nullptr);
    }
    m_childRuleWrappers.erase(m_childRuleWrappers.begin() + index);

    notifyStyleSheetChanged();
}

unsigned CSSStyleSheet::length() const
{
    return m_rulesBeforeImports.size() + m_importRules.size() +
           m_childRules.size();
}

StyleRuleBase* CSSStyleSheet::ruleAt(unsigned index) const
{
    STARFISH_ASSERT(index < length());

    if (index < m_rulesBeforeImports.size()) {
        return m_rulesBeforeImports[index];
    }
    index -= m_rulesBeforeImports.size();

    if (index < m_importRules.size()) {
        return m_importRules[index];
    }

    index -= m_importRules.size();
    return m_childRules[index];
}

void CSSStyleSheet::syncChildRuleWrappers()
{
    // CSSOM requires a stable CSSRule object per rule, so existing wrappers
    // are kept. Outside insertRule()/deleteRule() rules are only appended
    // (parsing, replace()), so new rules always get the trailing slots.
    STARFISH_ASSERT(m_childRuleWrappers.size() <= length());
    m_childRuleWrappers.resize(length());
}

void CSSStyleSheet::notifyStyleSheetChanged()
{
    // For constructable stylesheets (m_origin is nullptr), skip style recalc
    // as they are not associated with a document until adopted
    if (m_origin) {
        origin()->styleResolver().setNeedsRecalcRuleSet();
        scriptBindingInstance()
            ->ownerWindow()
            ->browsingContext()
            ->setNeedsStyleSheetsRecalcAndWholeDocumentNeedsStyleRecalc();
    }
}

CSSRule* CSSStyleSheet::item(unsigned index)
{
    unsigned ruleCount = length();
    if (index >= ruleCount) {
        return nullptr;
    }

    syncChildRuleWrappers();
    if (!m_childRuleWrappers[index]) {
        m_childRuleWrappers[index] =
            ruleAt(index)->createCSSOMWrapper(const_cast<CSSStyleSheet*>(this));
    }
    return m_childRuleWrappers[index];
}

bool CSSStyleSheet::disabled()
{
    return m_disabled;
}

void CSSStyleSheet::replaceSync(String* text)
{
    // Spec: https://drafts.csswg.org/cssom/#dom-cssstylesheet-replacesync
    // Step 1: Throw NotAllowedError if not a constructed stylesheet
    if (m_origin) {
        throw new DOMException(
            m_executionContext,
            String::fromUTF8(
                "Can't call replaceSync on non-constructed stylesheet"),
            String::fromUTF8("NotAllowedError"));
    }

    // Step 2: Constructor document validation deferred (adoptedStyleSheets not
    // implemented yet)

    // Step 3: Parse a stylesheet from text
    clearNamespaces();
    CSSParser parser(m_executionContext);
    parser.setStyleSheet(this);
    RefPtr<CSSToken> token = parser.makeToken(text);
    GCVector<StyleRuleBase*> newRules;
    parser.parseRules(token, newRules,
                      CSSParser::RuleListType::TopLevelRuleList, false);

    // Step 4: "parse a stylesheet" always returns a list of rules (possibly
    // empty). The "not a list of rules" case only applies to extreme edge cases
    // (e.g., encoding errors), not normal parse failures. No action needed.

    // Step 5: Remove all existing rules
    clearAllRules();

    // Step 6: Add each parsed rule
    for (size_t i = 0; i < newRules.size(); i++) {
        addRule(newRules[i]);
    }

    notifyStyleSheetChanged();
}

Promise* CSSStyleSheet::replace(String* text)
{
    // Spec: https://drafts.csswg.org/cssom/#dom-cssstylesheet-replace
    Promise* promise = new Promise(m_executionContext->scriptBindingInstance());

    // Step 1: Reject with NotAllowedError if not a constructed stylesheet
    if (m_origin) {
        auto exception = new DOMException(
            m_executionContext,
            String::fromUTF8(
                "Can't call replace on non-constructed stylesheet"),
            String::fromUTF8("NotAllowedError"));
        promise->reject(exception->scriptValue());
        return promise;
    }

    // Step 2: Constructor document validation deferred (adoptedStyleSheets not
    // implemented yet)

    // Step 3: Parse first to ensure atomic replacement
    clearNamespaces();
    CSSParser parser(m_executionContext);
    parser.setStyleSheet(this);
    RefPtr<CSSToken> token = parser.makeToken(text);
    GCVector<StyleRuleBase*> newRules;
    parser.parseRules(token, newRules,
                      CSSParser::RuleListType::TopLevelRuleList, false);

    // Step 4: "parse a stylesheet" always returns a list of rules

    // Step 5-6: Remove all existing rules, then add each parsed rule
    clearAllRules();
    for (size_t i = 0; i < newRules.size(); i++) {
        addRule(newRules[i]);
    }

    notifyStyleSheetChanged();

    // Resolve p with this CSSStyleSheet
    promise->fulfill(scriptValue());
    return promise;
}

void CSSStyleSheet::setDisabled(bool disabled)
{
    if (m_disabled == disabled) {
        return;
    }
    m_disabled = disabled;

    notifyStyleSheetChanged();
}

} /* namespace Starfish */
