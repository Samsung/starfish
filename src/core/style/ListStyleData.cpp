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

#include "StarfishConfig.h"
#include "core/style/ListStyleData.h"
#include "core/style/CounterStyle.h"

namespace Starfish {

String* ListStyleData::type() const
{
    if (!m_counterStyle) {
        return String::createASCIIString("disc");
    }
    return m_counterStyle->name();
}

void ListStyleData::setType(String* v)
{
    StringBuilder sb;
    sb.appendChar('"');
    sb.appendString(v);
    sb.appendChar('"');
    auto counter = new CounterStyle(sb.finalize(), CounterStyle::CyclicSystem);
    counter->setSuffix(String::spaceString);

    GCVector<String*> symbols;
    symbols.push_back(v);
    counter->setSymbols(symbols);

    m_counterStyle = counter;
}

void ListStyleData::setType(const CounterStyle* v)
{
    STARFISH_ASSERT(v);
    m_counterStyle = v;
}
} /* namespace Starfish */
