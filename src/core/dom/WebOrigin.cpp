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
#include "core/dom/WebOrigin.h"
#include "platform/loader/ResourceURL.h"

namespace Starfish {
WebOrigin::WebOrigin()
    : WebOrigin(nullptr, true)
{
}

WebOrigin::WebOrigin(ResourceURL* url, bool isOpaque)
    : m_originalURL(url)
    , m_isOpaque(isOpaque)
{
}

WebOrigin* WebOrigin::createDocumentOrigin(ResourceURL* url)
{
    if (url && url->isHTTPFamilyURL()) {
        return new WebOrigin(url, false);
    }
    if (url && url->isBlobURL()) {
        String* urlString = url->urlString();
        ResourceURL* inner = new ResourceURL(
            urlString->substring(5, urlString->length() - 5)); // "blob:"
        if (inner->isHTTPFamilyURL()) {
            return new WebOrigin(inner, false);
        }
    }
    return new WebOrigin(url, true);
}

// file:// apps rely on their documents and the blob: URLs they mint sharing
// one origin for canvas reads and same-origin loads.
bool WebOrigin::isLocal() const
{
    return isFileOrigin() ||
           (m_originalURL && m_originalURL->isBlobURL() &&
            m_originalURL->urlString()->startsWith("blob:file:"));
}

// A file: document serializes to "null" like any opaque origin; its blob:
// URLs say "file://" instead so they stay apart from other opaque origins'.
String* WebOrigin::blobURLOrigin() const
{
    if (isOpaque() && isLocal()) {
        return String::createASCIIString("file://");
    }
    return serialize();
}

// https://html.spec.whatwg.org/multipage/origin.html#ascii-serialisation-of-an-origin
String* WebOrigin::serialize() const
{
    if (isOpaque()) {
        return String::createASCIIString("null");
    }
    // m_originalURL should not be null unless isOpaque is true
    STARFISH_ASSERT(m_originalURL);
    return m_originalURL->origin();
}

// https://html.spec.whatwg.org/multipage/browsers.html#concept-origin-effective-domain
Optional<String*> WebOrigin::domain() const
{
    if (isOpaque()) {
        return nullptr;
    }
    // m_originalURL should not be null unless isOpaque is true
    STARFISH_ASSERT(m_originalURL);

    // TODO domain can be changed through the document.domain API.
    // If origin's domain is non-null, then return origin's domain.

    return m_originalURL->hostname();
}

// https://w3c.github.io/html/browsers.html#same-origin
bool WebOrigin::isSameOrigin(const WebOrigin* otherWebOrigin) const
{
    if (this == otherWebOrigin) {
        return true;
    }

    // An opaque origin is same origin only with itself, except that local
    // documents share one origin (see isLocal).
    if ((isOpaque()) && (otherWebOrigin->isOpaque())) {
        return isLocal() && otherWebOrigin->isLocal();
    }

    if ((isOpaque()) || (otherWebOrigin->isOpaque())) {
        return false;
    }

    // m_originalURL should not be null unless isOpaque is true
    STARFISH_ASSERT(m_originalURL);
    STARFISH_ASSERT(otherWebOrigin->m_originalURL);

    if ((m_originalURL->protocol()->equals(
            otherWebOrigin->m_originalURL->protocol())) &&
        (m_originalURL->host()->equals(otherWebOrigin->m_originalURL->host()) ==
         true) &&
        (m_originalURL->port()->equals(otherWebOrigin->m_originalURL->port()) ==
         true)) {
        return true;
    }

    return false;
}

// https://w3c.github.io/html/browsers.html#same-origin-domain
bool WebOrigin::isSameOriginDomain(const WebOrigin* otherWebOrigin) const
{
    if (this == otherWebOrigin) {
        return true;
    }

    if (isOpaque() || otherWebOrigin->isOpaque()) {
        return false;
    }

    // document.domain is not settable, so an origin's domain is always null
    // and same origin-domain reduces to same origin.
    return isSameOrigin(otherWebOrigin);
}

// The origin of a file: URL is left to the implementation
// (https://url.spec.whatwg.org/#concept-url-origin). Here it is opaque, yet
// every file: document has the same one, as do the about:blank and srcdoc
// documents that inherit it.
bool WebOrigin::isFileOrigin() const
{
    return m_originalURL && m_originalURL->isFileURL();
}

bool WebOrigin::canAccessLocalFiles() const
{
    // Fetch leaves file: policy to the implementation. Local app origins,
    // including inherited about:blank origins, retain their file access.
    // https://fetch.spec.whatwg.org/#scheme-fetch
    return isFileOrigin();
}

} // namespace Starfish
