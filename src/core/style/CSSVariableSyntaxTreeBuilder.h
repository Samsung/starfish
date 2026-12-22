/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishCSSVariableSyntaxTreeBuilder__
#define __StarfishCSSVariableSyntaxTreeBuilder__

#include "Starfish.h"

#include "core/style/Style.h"

namespace Starfish {

class CSSVariableSyntaxTreeBuilder : public gc {
    // One var() of the value: its position in the source text, the custom
    // property name and the fallback as written.
    class VariableContainer {
    public:
        VariableContainer(size_t start = 0, size_t end = 0)
            : m_start(start)
            , m_end(end)
        {
        }
        size_t m_start;
        size_t m_end;
        AtomicString m_name;
        Optional<String*> m_fallback;
    };

public:
    STARFISH_MAKE_STACK_ALLOCATED();
    CSSVariableSyntaxTreeBuilder(Optional<Starfish*> sf)
        : m_valid(true)
        , m_starfish(sf)
    {
    }

    void build(const char* str, size_t length);

    typedef VectorWithInlineStorage<256, char, std::allocator<char>>
        StyleString;
    StyleString generateStyle(Node* node,
                              Optional<const MutablePropertyValueList*>,
                              bool* missing = nullptr);

    void dump();

    bool isValid()
    {
        return m_valid;
    }

    void reset()
    {
        m_valid = true;
        m_variableContainers.clear();
    }

private:
    void buildVariable(VariableContainer*, const char* str, size_t length);

    bool m_valid;
    // Null when only the syntax is checked: no name or fallback is kept.
    Optional<Starfish*> m_starfish;
    VectorWithInlineStorage<12, VariableContainer,
                            GCUtil::gc_malloc_allocator<VariableContainer>>
        m_variableContainers;
};
} // namespace Starfish

#endif /* __StarfishCSSVariableSyntaxTreeBuilder__ */
