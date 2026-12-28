/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishNodeListImpl__
#define __StarfishNodeListImpl__

namespace Starfish {

class Node;
class Element;

typedef bool (*NodeListFilterFunction)(Node*, void*, GCVector<Node*>*);
bool isChildNode(Node* node, void* data, GCVector<Node*>* collection);
bool isChildElement(Node* node, void* data, GCVector<Node*>* collection);
bool isSameXMLTagName(Node* node, void* data, GCVector<Node*>* collection);
bool isSameHTMLTagName(Node* node, void* data, GCVector<Node*>* collection);
bool isSameTagNameNS(Node* node, void* data, GCVector<Node*>* collection);
bool hasClassNames(Node* node, void* data, GCVector<Node*>* collection);
bool isSameNamedAccess(Node* node, void* data, GCVector<Node*>* collection);
bool hasNameAttribute(Node* node, void* data, GCVector<Node*>* collection);
bool isSameTableElement(Node* node, void* data, GCVector<Node*>* collection);
bool isTBodiesElement(Node* node, void* data, GCVector<Node*>* collection);
bool isTableCellsElement(Node* node, void* data, GCVector<Node*>* collection);
bool isOptionElement(Node* node, void* data, GCVector<Node*>* collection);
bool isSelectedOption(Node* node, void* data, GCVector<Node*>* collection);
bool isMapAreasElement(Node* node, void* data, GCVector<Node*>* collection);
bool isAssociatedLabelElement(Node* node, void* data,
                              GCVector<Node*>* collection);

class NodeListImpl : public gc {
public:
    enum FilterFunctionType : uint8_t {
        None,
        ChildNodeFilter,
        ChildElementFilter,
        HTMLTagNameFilter,
        XMLTagNameFilter,
        TagNameNSFilter,
        ClassNamesFilter,
        NamedAccessFilter,
        NameAttributeFilter,
        TableRowsFilter,
        TBodiesFilter,
        TableCellsFilter,
        FormElementsFilter,
        FormImagesFilter,
        OptionElementFilter,
        SelectedOptionsFilter,
        MapAreasElementFilter,
        AssociatedLabelElementFilter,
    };

    NodeListImpl(Node* root, FilterFunctionType filterType, void* data,
                 bool canCache = false, bool includeRoot = false)
        : m_canCache(canCache)
        , m_includeRoot(includeRoot)
        , m_isCacheValid(false)
        , m_formItemFilter(None)
        , m_root(root)
        , m_filter(nullptr)
        , m_data(data)
    {
        switch (filterType) {
        case ChildNodeFilter:
            m_filter = isChildNode;
            break;
        case ChildElementFilter:
            m_filter = isChildElement;
            break;
        case HTMLTagNameFilter:
            m_filter = isSameHTMLTagName;
            break;
        case XMLTagNameFilter:
            m_filter = isSameXMLTagName;
            break;
        case TagNameNSFilter:
            m_filter = isSameTagNameNS;
            break;
        case ClassNamesFilter:
            m_filter = hasClassNames;
            break;
        case NamedAccessFilter:
            m_filter = isSameNamedAccess;
            break;
        case NameAttributeFilter:
            m_filter = hasNameAttribute;
            break;
        case TableRowsFilter:
            m_filter = isSameTableElement;
            break;
        case TBodiesFilter:
            m_filter = isTBodiesElement;
            break;
        case TableCellsFilter:
            m_filter = isTableCellsElement;
            break;
        case FormElementsFilter:
        case FormImagesFilter:
            m_formItemFilter = filterType;
            break;
        case OptionElementFilter:
            m_filter = isOptionElement;
            break;
        case SelectedOptionsFilter:
            m_filter = isSelectedOption;
            break;
        case MapAreasElementFilter:
            m_filter = isMapAreasElement;
            break;
        case AssociatedLabelElementFilter:
            m_filter = isAssociatedLabelElement;
            break;
        case None:
            STARFISH_ASSERT_NOT_REACHED();
        }
    }

    NodeListImpl(Node* root, bool canCache = true, bool includeRoot = false)
        : m_canCache(canCache)
        , m_includeRoot(includeRoot)
        , m_isCacheValid(true)
        , m_formItemFilter(None)
        , m_root(root)
        , m_filter(nullptr)
        , m_data(nullptr)
    {
    }

    NodeListImpl(Node* root, NodeListFilterFunction filter, void* data,
                 bool canCache, bool includeRoot = false)
        : m_canCache(canCache)
        , m_includeRoot(includeRoot)
        , m_isCacheValid(false)
        , m_formItemFilter(None)
        , m_root(root)
        , m_filter(filter)
        , m_data(data)
    {
    }

    Optional<Element*> findFormItem(
        const std::function<bool(Element*)>& match) const;
    size_t length() const;
    Optional<Node*> item(size_t index) const;
    void invalidateCache() const
    {
        STARFISH_ASSERT(m_canCache);
        m_isCacheValid = false;
        m_cachedNodeList.clear();
    }

    void setItems(GCVector<Node*>& elements);
    void getherDescendant(GCVector<Node*>* collection, Node* root) const;
    void getherDescendantIncludingRoot(GCVector<Node*>* collection,
                                       Node* root) const;
    Node* root()
    {
        return m_root;
    }

private:
    void fillCacheIfNeed() const;
    bool m_canCache;
    bool m_includeRoot;
    mutable bool m_isCacheValid;
    FilterFunctionType m_formItemFilter;

    Node* m_root;
    NodeListFilterFunction m_filter;
    void* m_data;
    mutable GCVector<Node*> m_cachedNodeList;
};
} // namespace Starfish

#endif
