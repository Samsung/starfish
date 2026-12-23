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

#ifndef __StarfishCascadeLayer__
#define __StarfishCascadeLayer__

namespace Starfish {

class StyleRuleBase;

// The segments of a <layer-name>. An anonymous layer has none.
using CascadeLayerName = GCAtomicVector<AtomicString>;

String* cascadeLayerNameText(const CascadeLayerName& name);

// A cascade layer of a tree's style sheets, or their implicit outer layer,
// which is the root of the others.
// https://drafts.csswg.org/css-cascade-5/#layer-ordering
class CascadeLayer : public gc {
public:
    CascadeLayer()
        : CascadeLayer(AtomicString::emptyAtomicString(), nullptr)
    {
    }

    // The layer |rule| declares in this one. An empty name stands for a new
    // anonymous layer each time.
    CascadeLayer* declare(const CascadeLayerName& name, StyleRuleBase* rule);

    bool hasSublayers() const
    {
        return !m_sublayers.empty();
    }

    // Normal declarations of a layer with a greater order win.
    unsigned order() const
    {
        return m_order;
    }

    // Numbers the layers under this root.
    void updateOrder();

    // Whether the layers under both roots are certain to come in the same
    // order in both.
    static bool haveSameOrder(const CascadeLayer* a, const CascadeLayer* b);

private:
    CascadeLayer(AtomicString name, StyleRuleBase* rule);

    static bool contains(const CascadeLayer* outer, const CascadeLayer* inner);

    AtomicString m_name;
    // What tells one anonymous layer from another.
    StyleRuleBase* m_anonymousRule;
    GCVector<CascadeLayer*> m_sublayers;
    unsigned m_order;
};

} // namespace Starfish

#endif
