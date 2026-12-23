/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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
#include "core/dom/HTMLHtmlElement.h"
#include "core/dom/Traverse.h"
#include "core/layout/FrameBox.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/style/ComputedStyle.h"
#include "core/style/QueryContainers.h"

namespace Starfish {

// Containment makes the passes end, as they go from outer containers to inner
// ones. A container can also move those beside it by its height, which takes
// some more passes.
static const unsigned kMaxExtraPasses = 5;

// https://drafts.csswg.org/css-contain-2/#containment-size
static bool canBeContained(Frame* frame)
{
    return frame->isFrameBox() && !frame->isFrameSVGBox() &&
           (!frame->isFrameTableObjectBox() || frame->isFrameTableCaptionBox());
}

void QueryContainers::add(Element* element)
{
    auto iter = m_containers.find(element);
    if (iter == m_containers.end()) {
        Container* container = new Container();
        container->metrics = measure(element);
        m_containers.insert(std::make_pair(element, container));
    }
}

QueryResult QueryContainers::evaluate(Element* element,
                                      const ContainerQuery* query)
{
    auto iter = m_containers.find(element);
    if (iter == m_containers.end()) {
        return QueryResult::Unknown;
    }
    Container* container = iter.value();
    for (const Answer& answer : container->answers) {
        if (answer.query == query) {
            return answer.result;
        }
    }
    QueryResult result = query->evaluate(container->metrics);
    container->answers.push_back({ query, result });
    return result;
}

void QueryContainers::clearAnswers()
{
    for (auto iter = m_containers.begin(); iter != m_containers.end(); ++iter) {
        iter.value()->answers.clear();
    }
}

QueryContainerMetrics QueryContainers::measure(Element* element) const
{
    QueryContainerMetrics metrics;
    Frame* frame = element->frame();
    ComputedStyle* style = element->style();
    if (frame && canBeContained(frame)) {
        metrics.width = frame->asFrameBox()->contentWidth();
        if (style->containerType() ==
            ContainerTypeValue::SizeContainerTypeValue) {
            metrics.height = frame->asFrameBox()->contentHeight();
        }
    }
    metrics.fontSize = style->fixedFontSize();
    HTMLHtmlElement* root = m_document->rootElement();
    metrics.rootFontSize = root && root->style()
                               ? root->style()->fixedFontSize()
                               : m_document->webView()->defaultFontSize();
    metrics.viewportWidth = m_document->window()->innerWidth();
    metrics.viewportHeight = m_document->window()->innerHeight();
    return metrics;
}

bool QueryContainers::changesAnswer(const Container& container,
                                    const QueryContainerMetrics& metrics)
{
    for (const Answer& answer : container.answers) {
        if (answer.query->evaluate(metrics) != answer.result) {
            return true;
        }
    }
    return false;
}

unsigned QueryContainers::depth(Element* element) const
{
    unsigned depth = 0;
    for (Element* e = element->renderingParentElement(); e;
         e = e->renderingParentElement()) {
        depth += m_containers.count(e);
    }
    return depth;
}

// Marks the elements under the node whose style depends on a container query.
static bool markDependents(Node* node)
{
    bool marked = false;
    RenderingSiblingIterator iter(node->firstRenderingChild());
    while (Optional<Node*> child = iter.next()) {
        if (!child->isElement() || !child->style()) {
            continue;
        }
        if (child->style()->dependsOnContainerQuery()) {
            child->markNeedsStyleRecalc();
            marked = true;
        }
        marked |= markDependents(child.value());
    }
    if (marked) {
        node->markChildNeedsStyleRecalc();
    }
    return marked;
}

bool QueryContainers::update(unsigned pass)
{
    GCVector<Element*> changedContainers;
    for (auto iter = m_containers.begin(); iter != m_containers.end(); ++iter) {
        Element* element = iter.key();
        Container* container = iter.value();
        QueryContainerMetrics metrics = measure(element);
        if (metrics == container->metrics) {
            continue;
        }
        if (changesAnswer(*container, metrics)) {
            if (pass > kMaxExtraPasses &&
                pass - kMaxExtraPasses > depth(element)) {
                continue;
            }
            container->answers.clear();
            changedContainers.push_back(element);
        }
        container->metrics = metrics;
    }

    bool marked = false;
    for (Element* element : changedContainers) {
        bool markedHere = markDependents(element);
        // A pseudo-element can query the element it belongs to.
        if (element->style()->dependsOnContainerQuery()) {
            element->markNeedsStyleRecalc();
            markedHere = true;
        }
        if (markedHere) {
            element->renderingParentNode()->setChildNeedsStyleRecalc();
            marked = true;
        }
    }
    return marked;
}

void QueryContainers::didFinishUpdate()
{
    for (Element* element : m_firstStyledElements) {
        if (element->style()) {
            element->style()->setIsFirstStyle(false);
        }
    }
    m_firstStyledElements.clear();
}

} // namespace Starfish
