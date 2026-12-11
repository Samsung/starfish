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
#include "StaticStrings.h"

namespace Starfish {

using QualifiedNameMember = QualifiedName StaticStrings::*;

static void initializeNames(StaticStrings& strings,
                            const QualifiedNameMember* members,
                            const char* names,
                            Optional<AtomicString> namespaceURI)
{
    while (*names) {
        size_t length = strlen(names);
        auto localName =
            AtomicString::createAtomicString(strings.m_starfish, names, length);
        strings.*(*members++) =
            namespaceURI ? QualifiedName(namespaceURI.value(), localName)
                         : QualifiedName(localName);
        names += length + 1;
    }
}

StaticStrings::StaticStrings(Starfish* starfish)
    : m_starfish(starfish)
    // https://infra.spec.whatwg.org/#namespaces
    , m_xhtmlNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/1999/xhtml"))
    , m_xlinkNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/1999/xlink"))
    , m_xmlNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/XML/1998/namespace"))
    , m_xmlnsNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/2000/xmlns/"))
    , m_svgNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/2000/svg"))
    , m_mathmlNamespaceURI(AtomicString::createAtomicString(
          starfish, "http://www.w3.org/1998/Math/MathML"))
    , m_xlink(AtomicString::createAtomicString(starfish, "xlink"))
    , m_xml(AtomicString::createAtomicString(starfish, "xml"))
    , m_xmlns(AtomicString::createAtomicString(starfish, "xmlns"))
    , m_documentLocalName(
          AtomicString::createAtomicString(starfish, "#document"))
    , m_documentFragmentLocalName(
          AtomicString::createAtomicString(starfish, "#document-fragment"))
    , m_textLocalName(AtomicString::createAtomicString(starfish, "#text"))
    , m_cdataSectionLocalName(
          AtomicString::createAtomicString(starfish, "#cdata-section"))
    , m_commentLocalName(AtomicString::createAtomicString(starfish, "#comment"))
    , m_true(AtomicString::createAtomicString(starfish, "true"))
    , m_false(AtomicString::createAtomicString(starfish, "false"))
    , m_asterisk(AtomicString::createAtomicString(starfish, "*"))
{
#define TAG_SPELLING(name) #name "\0"
#define TAG_MEMBER(name) &StaticStrings::m_##name##TagName,
    static constexpr QualifiedNameMember htmlMembers[] = {
        STARFISH_ENUM_HTML_TAG_NAMES(TAG_MEMBER)
    };
#undef TAG_MEMBER
    static constexpr char htmlNames[] =
        STARFISH_ENUM_HTML_TAG_NAMES(TAG_SPELLING);
    initializeNames(*this, htmlMembers, htmlNames, m_xhtmlNamespaceURI);

#define TAG_MEMBER(name) &StaticStrings::m_svg##name##TagName,
    static constexpr QualifiedNameMember svgMembers[] = {
        STARFISH_ENUM_SVG_TAG_NAMES(TAG_MEMBER)
    };
#undef TAG_MEMBER
    static constexpr char svgNames[] =
        STARFISH_ENUM_SVG_TAG_NAMES(TAG_SPELLING);
    initializeNames(*this, svgMembers, svgNames, m_svgNamespaceURI);

#undef TAG_SPELLING
#define DEFINE_MATHML_LOCAL_NAMES(name)     \
    m_mathml##name##TagName =               \
        QualifiedName(m_mathmlNamespaceURI, \
                      AtomicString::createAtomicString(starfish, #name));
    STARFISH_ENUM_MATHML_TAG_NAMES(DEFINE_MATHML_LOCAL_NAMES)
#undef DEFINE_MATHML_LOCAL_NAMES

#define DEFINE_PSEUDO_SELECTOR_LOCAL_NAMES(name, nameLower, selectorName) \
    m_##nameLower##Selector =                                             \
        AtomicString::createAtomicString(starfish, selectorName);
    STARFISH_ENUM_PSEUDO_SELECTORS(DEFINE_PSEUDO_SELECTOR_LOCAL_NAMES)
#undef DEFINE_PSEUDO_SELECTOR_LOCAL_NAMES

    static constexpr QualifiedNameMember localMembers[] = {
#define STATIC_LOCAL_NAME(member, spelling) &StaticStrings::m_##member,
#include "StaticLocalNames.inc"
#undef STATIC_LOCAL_NAME
    };
    static constexpr char localNames[] =
#define STATIC_LOCAL_NAME(member, spelling) spelling "\0"
#include "StaticLocalNames.inc"
#undef STATIC_LOCAL_NAME
        ;
    initializeNames(*this, localMembers, localNames, {});

    m_xmlBase =
        QualifiedName(AtomicString::createAtomicString(starfish, "xml"),
                      AtomicString::emptyAtomicString(),
                      AtomicString::createAtomicString(starfish, "base"));

#ifdef STARFISH_ENABLE_MULTIMEDIA
    m_removesourcebuffer = QualifiedName(
        AtomicString::emptyAtomicString(),
        AtomicString::createAtomicString(starfish, "removesourcebuffer"));
#endif
    m_compositionupdate = QualifiedName(
        AtomicString::emptyAtomicString(),
        AtomicString::createAtomicString(starfish, "compositionupdate"));

    m_xlinkType =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "type"));
    m_xlinkHref =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "href"));
    m_xlinkRole =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "role"));
    m_xlinkArcrole =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "arcrole"));
    m_xlinkTitle =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "title"));
    m_xlinkShow =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "show"));
    m_xlinkActuate =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "actuate"));
    m_xlinkLabel =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "label"));
    m_xlinkFrom =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "from"));
    m_xlinkTo = QualifiedName(m_xlink, m_xlinkNamespaceURI,
                              AtomicString::createAtomicString(starfish, "to"));
    m_close =
        QualifiedName(m_xlink, m_xlinkNamespaceURI,
                      AtomicString::createAtomicString(starfish, "close"));

#if defined(OS_WINDOWS)
    m_overflowString = String::fromUTF8("...");
#else
    m_overflowString = String::fromUTF8("\u2026");
#endif

    m_pointerTypeMouse = String::createASCIIString("mouse");
    m_pointerTypeTouch = String::createASCIIString("touch");
    m_optionDropdownMarkerMarkup = String::createASCIIString(
        "<svg style=\"float:right;\" height=\"1em\" width=\"1em\" "
        "viewBox=\"0 0 10 10\"><polygon points=\"2,3 8,3 5,8\" "
        "style=\"stroke:black;stroke-width:1;\"/></svg>");
}
} // namespace Starfish
