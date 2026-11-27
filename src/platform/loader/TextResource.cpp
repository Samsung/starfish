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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "platform/loader/TextResource.h"
#include "core/extra/MimeType.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "PlatformIntegrationData.h"

namespace Starfish {

void TextResource::didDataReceived(const char* buffer, size_t length)
{
    if (!m_converter) {
        if (m_preferredEncoding->equals(String::emptyString)) {
            m_converter = new TextConverter(
                m_resourceRequest ? m_resourceRequest->responseMimeType()
                                  : String::emptyString,
                m_resourceRequest && m_resourceRequest->executionContext()
                    ? m_resourceRequest->executionContext()->characterSet()
                    : nullptr,
                buffer, length);
        } else {
            m_converter = new TextConverter(m_preferredEncoding);
        }
    }
    if (length != 0) {
        m_text = m_text->concat(m_converter->convert(buffer, length, true));
    }

    Resource::didDataReceived(buffer, length);
}

void TextResource::didLoadFinished()
{
    if (m_resourceRequest) {
        ExecutionContext* context = m_resourceRequest->executionContext();
        // shortcut: style requests are not CORS-checked yet, so a crossorigin
        // sheet from another origin is never CORS-same-origin here; this
        // follows once the network job checks CORS for them.
        m_responseIsCrossOrigin = !m_resourceRequest->isCORSSameOrigin() &&
                                  context->webBase()->getWebSecurityMode() !=
                                      LWE::WebSecurityMode::Disable;

        // Fetch's main fetch turns a response blocked due to nosniff into a
        // network error, before HTML's quirks-mode style sheet exception.
        if (m_resourceRequest->isBlockedByNosniff()) {
            Resource::didLoadFailed();
            return;
        }

        // https://html.spec.whatwg.org/multipage/links.html#link-type-stylesheet
        // Only a text/css response is a style sheet, except a same-origin
        // one in a quirks mode document; a data: URL is opaque, so never
        // same-origin. A missing or unparsable Content-Type (file:) is
        // accepted, as other engines do. This covers <link> and @import.
        MimeType mimeType =
            MimeType::parseFromString(m_resourceRequest->responseMimeType());
        if (m_resourceRequest->requestDestination() ==
                RequestDestination::Style &&
            mimeType.isValid() &&
            !mimeType.stringWithoutParameter()->equalsIgnoreCase("text/css") &&
            !(context->document()->inQuirksMode() && !m_responseIsCrossOrigin &&
              !m_resourceRequest->url()->isDataURL())) {
            Resource::didLoadFailed();
            return;
        }
    }
    Resource::didLoadFinished();
}
} // namespace Starfish
