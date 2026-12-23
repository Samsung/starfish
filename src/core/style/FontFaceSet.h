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

#ifndef __StarfishFontFaceSet__
#define __StarfishFontFaceSet__

#include "core/dom/EventTarget.h"

namespace Starfish {

class CSSStyleDeclaration;
class Document;
class FontFace;
class Promise;
class WebFont;

// https://drafts.csswg.org/css-font-loading/#fontfaceset-interface
// The CSS-connected fonts of the document plus the faces script added are
// tracked. loadingdone/loadingerror are plain Events rather than
// FontFaceSetLoadEvent carrying the font faces.
class FontFaceSet : public EventTarget {
public:
    FontFaceSet(Document* document);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual void postInit(ScriptBindingInstance* instance) override;
    DECLARE_BINDING_TYPE(FontFaceSet);
    virtual ExecutionContext* executionContext() const override;

    // https://drafts.csswg.org/css-font-loading/#set-entries
    // The faces of the @font-face rules in document order, then the added ones.
    GCVector<FontFace*> faces();
    uint32_t size();
    bool has(FontFace* face);

    FontFaceSet* add(FontFace* face);
    bool deleteFace(FontFace* face);
    void clear();

    String* status() const;
    Promise* ready();
    Promise* load(String* font, String* text);
    bool check(String* font, String* text);

    // Called when a web font starts or stops loading, and when the document
    // stops being pending on the environment.
    void didChangeFontLoadingState(bool fontLoadFailed = false);
    void didFinishLayout();
    bool hasAddedFont(WebFont& font);

    // Whether any CSS-connected or added font of the document has been
    // requested and not yet arrived: the "loading" half of fonts.ready,
    // answerable without creating the (lazily created) FontFaceSet.
    static bool isLoadingWebFonts(Document* document);

    // Settles promise once faces have loaded, with them or, when
    // resolveWithFace is set, with the only face; rejects it if any fails.
    // Without request, only waits for loads started elsewhere.
    static void loadFaces(Document* document, Promise* promise,
                          GCVector<FontFace*>&& faces, bool resolveWithFace,
                          bool request = true);

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(loading);
    DECLARE_EVENT_LISTENER(loadingdone);
    DECLARE_EVENT_LISTENER(loadingerror);
#undef VIRTUAL
#undef OVERRIDE

private:
    using RuleFont = std::pair<CSSStyleDeclaration*, WebFont>;

    GCVector<RuleFont> ruleFonts();
    FontFace* faceForRule(const RuleFont& rule);
    bool hasLoadingFonts() const;
    bool isPendingOnTheEnvironment() const;
    void fireEvent(String* type);
    void didChangeAddedFaces(FontFace* face);

    Document* m_document;
    Promise* m_readyPromise{ nullptr };
    GCUnorderedMap<CSSStyleDeclaration*, FontFace*> m_faces;
    // Faces script added, not CSS-connected.
    GCVector<FontFace*> m_addedFaces;
    bool m_isLoading : 1;
    bool m_isReadyPromiseFulfilled : 1;
    bool m_hasFailedFonts : 1;
    bool m_hasPendingLayoutTask : 1;
};

} // namespace Starfish

#endif
