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

#include "ShellConfig.h"

#if defined(SHELL_ENABLE_BROWSER)

#include "browser/BrowserConsoleChannel.h"

#include "LWEWebView.h"

namespace StarfishShell {

namespace {

    const char* const kConsoleObject = "consoleUI";

    const char* toKindName(ConsoleLog::Kind kind)
    {
        switch (kind) {
        case ConsoleLog::Kind::Log:
            return "log";
        case ConsoleLog::Kind::Info:
            return "info";
        case ConsoleLog::Kind::Warning:
            return "warning";
        case ConsoleLog::Kind::Error:
        // Shown like an error the page logged.
        case ConsoleLog::Kind::UncaughtException:
            return "error";
        case ConsoleLog::Kind::Input:
            return "input";
        case ConsoleLog::Kind::Result:
            return "result";
        case ConsoleLog::Kind::Exception:
            return "exception";
        }
        return "log";
    }

    // The entries after `sequence` as an array literal.
    std::string toJSArray(const ConsoleLog& log, uint64_t sequence)
    {
        std::string array = "[";
        for (const ConsoleLog::Entry& entry : log.entries()) {
            if (entry.sequence > sequence) {
                array += std::string("{kind:\"") + toKindName(entry.kind) +
                         "\",text:" + PageChannel::toJSString(entry.text) +
                         "},";
            }
        }
        return array + "]";
    }

} // namespace

BrowserConsoleChannel::BrowserConsoleChannel(Client& client)
    : m_client(client)
{
}

void BrowserConsoleChannel::connect(LWE::WebContainer* container)
{
    m_channel.connect(container);
    Client* client = &m_client;
    m_channel.addCommand("evaluate", [client](const std::string& source) {
        client->consoleRequestedEvaluate(source);
    });
    m_channel.addCommand("clearConsole", [client](const std::string&) {
        client->consoleRequestedClear();
    });
    m_channel.addCommand("closeConsole", [client](const std::string&) {
        client->consoleRequestedClose();
    });
}

void BrowserConsoleChannel::sendReset(const ConsoleLog& log)
{
    m_channel.evaluate(std::string(kConsoleObject) + ".reset(" +
                       toJSArray(log, 0) + ")");
}

void BrowserConsoleChannel::sendAppend(const ConsoleLog& log, uint64_t sequence)
{
    if (log.lastSequence() > sequence) {
        m_channel.evaluate(std::string(kConsoleObject) + ".append(" +
                           toJSArray(log, sequence) + ", " +
                           std::to_string(log.entries().size()) + ")");
    }
}

void BrowserConsoleChannel::sendFocusInput()
{
    m_channel.evaluate(std::string(kConsoleObject) + ".focusInput()");
}

} // namespace StarfishShell

#endif
