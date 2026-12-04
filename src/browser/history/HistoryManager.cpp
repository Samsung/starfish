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

#include "core/dom/Document.h"
#include "core/util/TextConverter.h"
#include "core/dom/HTMLIFrameElement.h"
#include "HistoryManager.h"
#include "core/page/WebView.h"
#include "platform/loader/ResourceURL.h"
#include "core/page/BrowsingContext.h"
#include "core/serialize/Serializer.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/dom/DOMException.h"

namespace Starfish {

HistoryManager::HistoryManager(WebView* webView)
    : m_owner(HistoryManagerOwner::OwnerIsWebView)
    , m_webView(webView)
    , m_curEntry(0)
{
}

HistoryManager::HistoryManager(HTMLIFrameElement* element)
    : m_owner(HistoryManagerOwner::OwnerIsHTMLIFrame)
    , m_iframe(element)
    , m_curEntry(0)
{
}

HistoryManager* HistoryManager::create(WebView* webView)
{
    return new HistoryManager(webView);
}

HistoryManager* HistoryManager::create(HTMLIFrameElement* iframe)
{
    return new HistoryManager(iframe);
}

void HistoryManager::push(ResourceURL* url)
{
    if (m_curEntry + 1 < m_historyEntries.size()) {
        m_historyEntries.erase(m_curEntry + 1, m_historyEntries.size());
    }
    addHistoryEntry(new HistoryEntry({}, String::emptyString, url));
}

void HistoryManager::replace(ResourceURL* url)
{
    if (m_historyEntries.empty()) {
        push(url);
    } else {
        currentEntry()->init({}, String::emptyString, url);
    }
}

bool HistoryManager::checkHistoryEntry(int delta, bool changeCurrentEntry)
{
    STARFISH_ASSERT(delta != 0);

    if (m_historyEntries.size() == 0) {
        return false;
    }

    int count = delta;
    auto itr = m_curEntry;
    if (delta > 0) {
        auto lastItem = m_historyEntries.size() - 1;
        while (itr != lastItem) {
            if (count == 0) {
                break;
            } else {
                count--;
                ++itr;
            }
        }
    } else {
        while (itr != 0) {
            if (count == 0) {
                break;
            } else {
                count++;
                --itr;
            }
        }
    }

    if (count != 0) {
        // delta is out of range
        return false;
    }

    if (changeCurrentEntry) {
        m_curEntry = itr;
    }

    return true;
}

bool HistoryManager::go(int delta)
{
    if (checkHistoryEntry(delta, true)) {
        switch (m_owner) {
        case OwnerIsWebView:
            m_webView->navigateAsync(
                currentEntry()->url(), HistoryManagerAction::Intact,
                new ReferrerURL(m_webView->mainBrowsingContext()
                                    ->document()
                                    ->documentURI()));
            break;
        case OwnerIsHTMLIFrame:
            m_iframe->navigate(
                currentEntry()->url(), HistoryManagerAction::Intact,
                new ReferrerURL(
                    m_iframe->browsingContext()->document()->documentURI()));
            break;
        }
        return true;
    }
    return false;
}

bool HistoryManager::canGo(int delta)
{
    return checkHistoryEntry(delta, false);
}

void HistoryManager::clear()
{
    m_historyEntries.clear();
    m_curEntry = 0;
}

void HistoryManager::pruneToCurrentEntry()
{
    if (m_historyEntries.size() < 2) {
        return;
    }

    m_historyEntries.front() = m_historyEntries[m_curEntry];
    m_historyEntries.resize(1);
    m_curEntry = 0;
}

size_t HistoryManager::currentIndex()
{
    return m_curEntry;
}

size_t HistoryManager::entryCount()
{
    return m_historyEntries.size();
}

String* HistoryManager::entryURL(size_t index)
{
    if (index >= m_historyEntries.size()) {
        return nullptr;
    }
    return m_historyEntries[index]->url()->urlString();
}

String* HistoryManager::entryTitle(size_t index)
{
    if (index >= m_historyEntries.size()) {
        return nullptr;
    }
    return m_historyEntries[index]->title();
}

bool HistoryManager::goToIndex(size_t index)
{
    if (index >= m_historyEntries.size()) {
        return false;
    }
    int delta = (int)index - (int)m_curEntry;
    if (delta == 0) {
        return true;
    }
    return go(delta);
}

uint32_t HistoryManager::length()
{
    return m_historyEntries.size();
}

ScriptValue HistoryManager::state(Document* document)
{
    if (auto entry = currentEntry()) {
        if (auto state = entry->state()) {
            return Serializer::deserialize(document->executionContext(),
                                           state.value());
        }
    }
    return scriptNull();
}

void HistoryManager::pushState(Document* document, ScriptValue state,
                               String* title, Optional<String*> url)
{
    pushReplaceStateInternal(document, state, title, url, OperationType::kPush);
}

void HistoryManager::replaceState(Document* document, ScriptValue state,
                                  String* title, Optional<String*> url)
{
    pushReplaceStateInternal(document, state, title, url,
                             OperationType::kReplace);
}

// Compares URL components, not origins: an opaque-origin document (data:,
// about:blank) may still rewrite its own URL's fragment.
// https://html.spec.whatwg.org/multipage/nav-history-apis.html#can-have-its-url-rewritten
static bool canHaveItsURLRewritten(ResourceURL* documentURL,
                                   ResourceURL* targetURL)
{
    if (!documentURL->protocol()->equals(targetURL->protocol()) ||
        !documentURL->username()->equals(targetURL->username()) ||
        !documentURL->password()->equals(targetURL->password()) ||
        !documentURL->host()->equals(targetURL->host()) ||
        !documentURL->port()->equals(targetURL->port())) {
        return false;
    }
    if (targetURL->isHTTPFamilyURL()) {
        return true;
    }
    if (!documentURL->pathname()->equals(targetURL->pathname())) {
        return false;
    }
    return targetURL->isFileURL() ||
           documentURL->search()->equals(targetURL->search());
}

// https://html.spec.whatwg.org/multipage/nav-history-apis.html#shared-history-push/replace-state-steps
void HistoryManager::pushReplaceStateInternal(Document* document,
                                              ScriptValue state, String* title,
                                              Optional<String*> url,
                                              OperationType type)
{
    // An empty string means "no URL change", like null (whatwg/html#9343).
    if (url && url.value()->isEmpty()) {
        url = nullptr;
    }
    ResourceURL* newURL = resolveURL(document, url);

    // Without a URL the document keeps its own, so nothing is checked.
    if (url && (!newURL->isValid() ||
                !canHaveItsURLRewritten(document->documentURI(), newURL))) {
        throw new DOMException(document->executionContext(),
                               DOMException::Code::SECURITY_ERR, "Invalid URL");
        return;
    }

    auto serializedState =
        Serializer::serialize(document->executionContext(), state);
    if (type == OperationType::kPush || m_historyEntries.empty()) {
        if (m_curEntry + 1 < m_historyEntries.size()) {
            m_historyEntries.erase(m_curEntry + 1, m_historyEntries.size());
        }
        addHistoryEntry(new HistoryEntry(serializedState, title, newURL));
    } else {
        currentEntry()->init(serializedState, title, newURL);
    }
    // Set exactly the URL that passed the can-have-its-URL-rewritten check.
    if (url) {
        document->setDocumentURI(newURL);
    }
}

ResourceURL* HistoryManager::resolveURL(Document* document,
                                        Optional<String*> url)
{
    if (!url) {
        return document->documentURI();
    }
    String* input = scalarValueString(url.value());
    auto* base = document->baseURL();
    if (input->startsWith("#")) {
        return base->setHash(input);
    }
    return new ResourceURL(input, base->urlString(), document->characterSet());
}

Optional<HistoryManager::HistoryEntry*> HistoryManager::currentEntry()
{
    if (m_curEntry == m_historyEntries.size()) {
        return nullptr;
    } else {
        return m_historyEntries[m_curEntry];
    }
}

void HistoryManager::addHistoryEntry(HistoryEntry* entry)
{
    if (m_historyEntries.size() == MAX_ENTRY_SIZE) {
        m_historyEntries.erase(m_historyEntries.begin());
    }
    m_historyEntries.push_back(entry);

    m_curEntry = m_historyEntries.size() - 1;
}

} // namespace Starfish
