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

#ifndef __StarfishHistoryManager__
#define __StarfishHistoryManager__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class SerializedTypedData;
class ResourceURL;
class WebView;
class HTMLIFrameElement;
class HTMLFormElement;

// Intact is a traversal to an entry that is already current. A reload leaves
// the entries alone too, but always loads the document again.
enum class HistoryManagerAction { Add, Replace, Intact, Reload };

class NavigationObserver;

class HistoryManager : public gc {
    friend class HTMLFormElement;

public:
    const uint32_t MAX_ENTRY_SIZE = 256;
    class HistoryEntry : public gc {
    public:
        HistoryEntry(Optional<SerializedTypedData*> state, String* title,
                     ResourceURL* url)
            : m_state(state)
            , m_title(title)
            , m_url(url)
        {
        }

        Optional<SerializedTypedData*> state()
        {
            return m_state;
        }

        String* title()
        {
            return m_title;
        }

        ResourceURL* url()
        {
            return m_url;
        }

        void init(Optional<SerializedTypedData*> state, String* title,
                  ResourceURL* url)
        {
            m_state = state;
            m_title = title;
            m_url = url;
        }

    private:
        Optional<SerializedTypedData*> m_state;
        String* m_title;
        ResourceURL* m_url;
    };

    static HistoryManager* create(WebView* webView);
    static HistoryManager* create(HTMLIFrameElement* iframe);

    bool go(int delta);
    bool canGo(int delta);
    void clear();

    // CDP Page.getNavigationHistory / navigateToHistoryEntry support.
    void pruneToCurrentEntry();
    size_t currentIndex();
    size_t entryCount();
    String* entryURL(size_t index);   // nullptr if out of range
    String* entryTitle(size_t index); // nullptr if out of range
    bool goToIndex(size_t index);     // navigate to an absolute entry index
    bool stageWebViewTraversal(size_t index,
                               Optional<NavigationObserver*> observer = {});

    uint32_t length();
    void pushState(Document* document, ScriptValue state, String* title,
                   Optional<String*> url);
    void replaceState(Document* document, ScriptValue state, String* title,
                      Optional<String*> url);
    ScriptValue state(Document* document);

    void push(ResourceURL* url);
    void replace(ResourceURL* url);

    Optional<HistoryEntry*> currentEntry();

private:
    enum class OperationType {
        kPush,
        kReplace,
    };

    HistoryManager(WebView* webView);
    HistoryManager(HTMLIFrameElement* iframe);
    struct Traversal;
    bool traverseTo(size_t index);
    void cancelQueuedTraversal();
    void addHistoryEntry(HistoryEntry* entry);
    void pushReplaceStateInternal(Document* document, ScriptValue state,
                                  String* title, Optional<String*> url,
                                  OperationType type);
    ResourceURL* resolveURL(Document* document, Optional<String*> url);

    enum HistoryManagerOwner {
        OwnerIsWebView,
        OwnerIsHTMLIFrame,
    };
    HistoryManagerOwner m_owner;

    union {
        WebView* m_webView;
        HTMLIFrameElement* m_iframe;
    };

    GCVector<HistoryEntry*> m_historyEntries;
    size_t m_curEntry;
    Optional<Traversal*> m_queuedTraversal;
};
} // namespace Starfish

#endif
