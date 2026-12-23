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

#ifndef __StarfishFontResource__
#define __StarfishFontResource__

#include "platform/loader/Resource.h"
#include "core/modules/canvas/font/Font.h"

namespace Starfish {

class FontFaceSrcData;

class FontResource : public Resource {
    friend class ResourceLoader;

protected:
    FontResource(ResourceURL* url, ResourceLoader* loader)
        : Resource(url, loader)
    {
        m_fontFace = nullptr;
    }

public:
    virtual void prepare()
    {
        if (m_resourceRequest != nullptr) {
            m_resourceRequest->setRequestHeader(
                String::createASCIIString(HTTPHeaderMap::kAccept,
                                          strlen(HTTPHeaderMap::kAccept)),
                String::createASCIIString(
                    "application/x-font-ttf,application/x-font-woff"));
        }
    }

    virtual bool isFontResource()
    {
        return true;
    }

    PlatformFontFace* fontFace()
    {
        return m_fontFace;
    }
    // The face for a weight (1-9 for 100-900), which differs from fontFace()
    // for a variable font only.
    PlatformFontFace* fontFace(char weight);
    void clearGlyphCaches();

    virtual size_t contentSize()
    {
        return m_fontFace ? m_fontFace->dataSize() : 0;
    }

    virtual Type type()
    {
        return Type::FontResourceType;
    }

    static FontResource* createSourceList(ResourceURL* base,
                                          ResourceLoader* loader,
                                          FontFaceSrcData* sources,
                                          String* family, char style,
                                          char weight);
    virtual bool matchesSource(ResourceURL* resolved, FontFaceSrcData* sources,
                               String* family, char style, char weight)
    {
        return !sources && url()->urlString()->equals(resolved->urlString());
    }

    void requestIfNeeded();
    // Requests from a later task. A request can complete inside
    // requestIfNeeded() (a cache hit, a refused request, a src list with no
    // usable source), and the resource's clients answer completion by
    // restyling the document and dropping its frame tree, which must not
    // happen under a caller that is laying out or painting that tree.
    void requestIfNeededLater();
    virtual void didLoadFinished();
    virtual void didCacheHit(Resource* cache)
    {
        m_fontFace = cache->asFontResource()->m_fontFace;
        m_requestErrorType = cache->asFontResource()->requestErrorType();
        Resource::didLoadFinished();
    }

protected:
    PlatformFontFace* m_fontFace;
    GCVector<std::pair<char, PlatformFontFace*>> m_weightFaces;
    bool m_isRequestScheduled = false;
};
} // namespace Starfish

#endif
