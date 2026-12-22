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

#ifndef __StarfishShellBrowserConsoleChannel__
#define __StarfishShellBrowserConsoleChannel__

#include "browser/ConsoleLog.h"
#include "browser/PageChannel.h"

#include <string>
#include <vector>

namespace StarfishShell {

// The only way the shell and the console panel page (browser/ui/console.html)
// talk to each other, and the one place the messages are defined.
// browser/ui/console.js is the other end and must match.
//
// Panel to shell, as functions of the JavaScript object `shell` that take
// one string:
//   evaluate(source)  clearConsole("")  closeConsole("")
// Shell to panel, as functions of the page's `consoleUI` object:
//   reset(entries)  append(entries, keptCount)  focusInput()
// where an entry is { kind, text } and kind is one of
//   "log" "info" "warning" "error" "input" "result" "exception".
// keptCount is how many entries the log holds after the new ones; the panel
// drops its oldest beyond that, as the log did.
class BrowserConsoleChannel {
public:
    // What the panel asks for. Never called from inside a call into the
    // panel page; see PageChannel::addCommand().
    class Client {
    public:
        virtual ~Client() = default;
        // Run `source` as script in the page of the active tab.
        virtual void consoleRequestedEvaluate(const std::string& source) = 0;
        // Forget the log of the active tab.
        virtual void consoleRequestedClear() = 0;
        virtual void consoleRequestedClose() = 0;
    };

    // The client must outlive the channel.
    explicit BrowserConsoleChannel(Client& client);

    // Makes the commands available to the page of `container`. Call
    // before the page loads.
    void connect(LWE::WebContainer* container);

    void setReady(bool isReady)
    {
        m_channel.setReady(isReady);
    }

    void disconnect()
    {
        m_channel.disconnect();
    }

    // Runs `task` on a later turn of the main loop, unless the channel is
    // disconnected by then.
    void post(const std::function<void()>& task)
    {
        m_channel.post(task);
    }

    // Replaces what the panel shows with `log`.
    void sendReset(const ConsoleLog& log);
    // Adds the entries of `log` that come after `sequence`, and drops those
    // `log` no longer holds.
    void sendAppend(const ConsoleLog& log, uint64_t sequence);
    void sendFocusInput();

private:
    Client& m_client;
    PageChannel m_channel;
};

} // namespace StarfishShell

#endif
