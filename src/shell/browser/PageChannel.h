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

#ifndef __StarfishShellBrowserPageChannel__
#define __StarfishShellBrowserPageChannel__

#include <functional>
#include <memory>
#include <string>

namespace LWE {
class WebContainer;
}

namespace StarfishShell {

// What the shell and one of its own pages (browser/ui) exchange messages
// through: functions of the page's `shell` object for the page to call,
// and scripts the shell evaluates in the page. Which messages there are
// is up to the channel built on this.
class PageChannel {
public:
    PageChannel();
    ~PageChannel();

    // Call before the page of `container` loads, and before addCommand().
    void connect(LWE::WebContainer* container);

    // Scripts evaluated before the page is ready are dropped; send the
    // whole state once it is.
    void setReady(bool isReady)
    {
        m_isReady = isReady;
    }

    // Commands and tasks still waiting for their turn are dropped, and so
    // are the ones that come from now on.
    void disconnect()
    {
        *m_isAlive = false;
        m_container = nullptr;
    }

    // Gives the page `shell.<name>(string)`. The handler is never called
    // from inside the page's call: it runs on a later turn of the main
    // loop, so it may freely create and destroy views.
    void addCommand(const char* name,
                    const std::function<void(const std::string&)>& handler);

    // Runs `task` on a later turn of the main loop.
    void post(const std::function<void()>& task);

    void evaluate(const std::string& script);

    // A JavaScript string literal. Everything that could end the literal
    // or the script it is embedded in is written as an escape, so the text
    // may come from a page.
    static std::string toJSString(const std::string& text);

private:
    LWE::WebContainer* m_container = nullptr;
    bool m_isReady = false;
    // Cleared by disconnect() and on destruction; what is still waiting
    // for its turn sees it and does nothing.
    std::shared_ptr<bool> m_isAlive;
};

} // namespace StarfishShell

#endif
