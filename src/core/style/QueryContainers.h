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

#ifndef __StarfishQueryContainers__
#define __StarfishQueryContainers__

#include "core/style/ContainerQuery.h"

namespace Starfish {

class Document;
class Element;

// The rendered query containers of a document. Styles are resolved against
// their sizes in the last layout. When those change, so that a container
// query has another result, the elements that depend on it are restyled and
// laid out again before anything can observe the first layout.
// https://drafts.csswg.org/css-conditional-5/#container-queries
class QueryContainers : public gc {
public:
    explicit QueryContainers(Document* document)
        : m_document(document)
    {
    }

    void add(Element* element);
    void remove(Element* element)
    {
        m_containers.erase(element);
    }

    QueryResult evaluate(Element* container, const ContainerQuery* query);

    // To be called before all styles are resolved again.
    void clearAnswers();

    // Measures the containers after a layout, the |pass|-th in a row, and
    // marks the elements that need another style. Returns whether there are
    // any.
    bool update(unsigned pass);

    // An element that was not rendered before starts no transition, also not
    // from the style that an earlier pass gave it.
    // https://drafts.csswg.org/css-transitions-2/#defining-before-change-style
    void didStyleFirstTime(Element* element)
    {
        m_firstStyledElements.push_back(element);
    }
    void didFinishUpdate();

private:
    struct Answer {
        const ContainerQuery* query;
        QueryResult result;
    };

    struct Container : public gc {
        QueryContainerMetrics metrics;
        // The queries answered for elements in the container.
        GCVector<Answer> answers;
    };

    QueryContainerMetrics measure(Element* element) const;
    // Whether the metrics give a query another result than the one in use.
    static bool changesAnswer(const Container& container,
                              const QueryContainerMetrics& metrics);
    unsigned depth(Element* element) const;

    Document* m_document;
    GCUnorderedMap<Element*, Container*> m_containers;
    GCVector<Element*> m_firstStyledElements;
};

} // namespace Starfish

#endif
