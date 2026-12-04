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

#include "core/page/History.h"

#include "browser/history/HistoryManager.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/page/Location.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"

namespace Starfish {

History::History(Document* doc)
    : ScriptWrappable(this)
    , DocumentHoldable(doc)
{
}

ScriptBindingInstance* History::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

HistoryManager* History::historyManager()
{
    return document()->window()->browsingContext()->historyManager();
}

HistoryManager* History::activeHistoryManager()
{
    // A retained History belongs to its original document even after its
    // iframe has navigated. Only a fully active document can use this API.
    // https://html.spec.whatwg.org/multipage/nav-history-apis.html#the-history-interface
    if (!document()->isFullyActive()) {
        throw new DOMException(document()->executionContext(),
                               DOMException::SECURITY_ERR);
    }
    return historyManager();
}

void History::back()
{
    go(-1);
}

void History::forward()
{
    go(1);
}

void History::go(int delta)
{
    auto* manager = activeHistoryManager();
    if (delta == 0) {
        document()->window()->location()->reload();
    } else {
        manager->go(delta);
    }
}

bool History::canGoBack()
{
    return historyManager()->canGo(-1);
}

bool History::canGoForward()
{
    return historyManager()->canGo(1);
}

uint32_t History::length()
{
    return activeHistoryManager()->length();
}

ScriptValue History::state()
{
    return activeHistoryManager()->state(document());
}

void History::pushState(ScriptValue state, String* title, Optional<String*> url)
{
    activeHistoryManager()->pushState(document(), state, title, url);
}

void History::replaceState(ScriptValue state, String* title,
                           Optional<String*> url)
{
    activeHistoryManager()->replaceState(document(), state, title, url);
}
} // namespace Starfish
