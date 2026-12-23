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

#include <climits>

#include "core/style/CascadeLayer.h"
#include "core/style/CSSParser.h"

namespace Starfish {

String* cascadeLayerNameText(const CascadeLayerName& name)
{
    StringBuilder text;
    for (size_t i = 0; i < name.size(); i++) {
        if (i) {
            text.appendChar('.');
        }
        text.appendString(CSSPropertyParser::serializeIdent(name[i].string()));
    }
    return text.finalize();
}

CascadeLayer::CascadeLayer(AtomicString name, StyleRuleBase* rule)
    : m_name(name)
    , m_anonymousRule(rule)
    , m_order(UINT_MAX)
{
}

CascadeLayer* CascadeLayer::declare(const CascadeLayerName& name,
                                    StyleRuleBase* rule)
{
    if (name.empty()) {
        m_sublayers.push_back(
            new CascadeLayer(AtomicString::emptyAtomicString(), rule));
        return m_sublayers.back();
    }

    CascadeLayer* layer = this;
    for (const AtomicString& segment : name) {
        auto& sublayers = layer->m_sublayers;
        auto iter = std::find_if(sublayers.begin(), sublayers.end(),
                                 [&](const CascadeLayer* sublayer) {
                                     return sublayer->m_name == segment;
                                 });
        if (iter == sublayers.end()) {
            sublayers.push_back(new CascadeLayer(segment, nullptr));
            layer = sublayers.back();
        } else {
            layer = *iter;
        }
    }
    return layer;
}

// The walks below are not recursive because CSS does not limit how deep
// layers nest.
void CascadeLayer::updateOrder()
{
    // A layer comes after its sublayers, so count down from the root.
    unsigned order = UINT_MAX;
    GCVector<CascadeLayer*> rest;
    rest.push_back(this);
    while (!rest.empty()) {
        CascadeLayer* layer = rest.back();
        rest.pop_back();
        layer->m_order = order--;
        for (CascadeLayer* sublayer : layer->m_sublayers) {
            rest.push_back(sublayer);
        }
    }
}

bool CascadeLayer::contains(const CascadeLayer* outer,
                            const CascadeLayer* inner)
{
    GCVector<std::pair<const CascadeLayer*, const CascadeLayer*>> rest;
    rest.push_back(std::make_pair(outer, inner));
    while (!rest.empty()) {
        const auto& candidates = rest.back().first->m_sublayers;
        const auto& sublayers = rest.back().second->m_sublayers;
        rest.pop_back();
        size_t i = 0;
        for (const CascadeLayer* sublayer : sublayers) {
            while (
                i < candidates.size() &&
                (candidates[i]->m_name != sublayer->m_name ||
                 candidates[i]->m_anonymousRule != sublayer->m_anonymousRule)) {
                i++;
            }
            if (i == candidates.size()) {
                return false;
            }
            rest.push_back(std::make_pair(candidates[i++], sublayer));
        }
    }
    return true;
}

bool CascadeLayer::haveSameOrder(const CascadeLayer* a, const CascadeLayer* b)
{
    return contains(a, b) || contains(b, a);
}

} // namespace Starfish
