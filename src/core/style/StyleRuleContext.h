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

#ifndef __StarfishStyleRuleContext__
#define __StarfishStyleRuleContext__

#include "core/style/CascadeLayer.h"

namespace Starfish {

class ResourceURL;
class StyleRule;
class StyleRuleContainer;

// The @container rules around a place of a style sheet, from the inside out.
struct ContainerRuleChain : public gc {
    ContainerRuleChain(StyleRuleContainer* rule,
                       Optional<ContainerRuleChain*> outer)
        : rule(rule)
        , outer(outer)
    {
    }

    StyleRuleContainer* rule;
    Optional<ContainerRuleChain*> outer;
};

// What applies to all style rules at one place of a style sheet.
class StyleRuleContext : public gc {
public:
    StyleRuleContext(ResourceURL* url, CascadeLayer* layer,
                     Optional<ContainerRuleChain*> containerRules = {})
        : m_url(url)
        , m_layer(layer)
        , m_containerRules(containerRules)
    {
    }

    ResourceURL* url() const
    {
        return m_url;
    }

    CascadeLayer* layer() const
    {
        return m_layer;
    }

    Optional<ContainerRuleChain*> containerRules() const
    {
        return m_containerRules;
    }

private:
    ResourceURL* m_url;
    CascadeLayer* m_layer;
    Optional<ContainerRuleChain*> m_containerRules;
};

using CollectedStyleRule = std::pair<StyleRule*, StyleRuleContext*>;

// An at-rule that defines a name, with its layer. The last rule of a name in
// layer order wins.
// https://drafts.csswg.org/css-cascade-5/#layering
template <typename RuleType>
using CollectedNameRule = std::pair<RuleType*, CascadeLayer*>;

} // namespace Starfish

#endif
