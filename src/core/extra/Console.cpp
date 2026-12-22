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
#include "core/extra/Console.h"
#include "core/inspector/Inspector.h"
#include "core/page/WebBase.h"
#include "core/modules/profiling/Profiling.h"
#if defined(STARFISH_ENABLE_CDP)
#include "core/page/WebView.h"
#include "core/cdp/CDPServer.h"
#include "core/cdp/CDPDispatcher.h"
#endif

#if defined(STARFISH_ENABLE_TEST) && defined(STARFISH_WEBWORKER_NOT_HOST)
void starfishRecordTestFailure();
#endif

namespace Starfish {

#if defined(STARFISH_ENABLE_CDP)
static void emitCDPConsole(WebBase* webBase, const char* level, String* data,
                           Escargot::ValueRef** argv, size_t argc)
{
    if (!webBase->isWebView()) {
        return;
    }
    WebView* webView = static_cast<WebView*>(webBase);
    // Spawned tabs share the initial WebView's CDP server (set via
    // setSharedCDPServer); the dispatcher routes to this WebView's session.
    CDPServer* server = webView->cdpServer();
    if (server && server->dispatcher()) {
        server->dispatcher()->emitConsoleForWebView(
            webView, level, data->toUTF8NonGCString(), argv, argc);
    }
}
#endif

Console::Console(WebBase* webBase)
    : m_webBase(webBase)
{
}

void Console::log(String* data, Escargot::ValueRef** argv, size_t argc)
{
#if defined(STARFISH_ENABLE_INSPECTOR)
    if (m_webBase->inspector()) {
        m_webBase->inspector()->sendInfoMessage(data);
    }
#endif
#if defined(STARFISH_ENABLE_CDP)
    emitCDPConsole(m_webBase, "log", data, argv, argc);
#endif
    printMessage(LogLevel::Log, "console.log", data);
}

void Console::info(String* data, Escargot::ValueRef** argv, size_t argc)
{
#if defined(STARFISH_ENABLE_INSPECTOR)
    if (m_webBase->inspector()) {
        m_webBase->inspector()->sendInfoMessage(data);
    }
#endif
#if defined(STARFISH_ENABLE_CDP)
    emitCDPConsole(m_webBase, "info", data, argv, argc);
#endif
    printMessage(LogLevel::Info, "console.info", data);
}

void Console::error(String* data, Escargot::ValueRef** argv, size_t argc)
{
    error(ConsoleMessageKind::ConsoleAPI, data, argv, argc);
}

void Console::error(ConsoleMessageKind kind, String* data,
                    Escargot::ValueRef** argv, size_t argc)
{
#if defined(STARFISH_ENABLE_INSPECTOR)
    if (m_webBase->inspector()) {
        m_webBase->inspector()->sendErrorMessage(data);
    }
#endif
#if defined(STARFISH_ENABLE_CDP)
    emitCDPConsole(m_webBase, "error", data, argv, argc);
#endif
    String* indented = indentByGroups(data);
    writeToLog(LogLevel::Error, "console.error", indented);
    // The groups a script has open indent what that script logs, not
    // what the engine reports for it.
    notifyEmbedder(kind, LogLevel::Error,
                   kind == ConsoleMessageKind::ConsoleAPI ? indented : data);
}

void Console::warn(String* data, Escargot::ValueRef** argv, size_t argc)
{
#if defined(STARFISH_ENABLE_INSPECTOR)
    if (m_webBase->inspector()) {
        m_webBase->inspector()->sendWarnMessage(data);
    }
#endif
#if defined(STARFISH_ENABLE_CDP)
    emitCDPConsole(m_webBase, "warning", data, argv, argc);
#endif
    printMessage(LogLevel::Warn, "console.warn", data);
}

void Console::debug(String* data, Escargot::ValueRef** argv, size_t argc)
{
#if defined(STARFISH_ENABLE_INSPECTOR)
    if (m_webBase->inspector()) {
        m_webBase->inspector()->sendDebugMessage(data);
    }
#endif
#if defined(STARFISH_ENABLE_CDP)
    emitCDPConsole(m_webBase, "verbose", data, argv, argc);
#endif
    printMessage(LogLevel::Log, "console.debug", data);
}

void Console::time(String* label)
{
    if (m_times.find(label) != m_times.end()) {
        STARFISH_LOG_ERROR("Timer %s has already been started",
                           label->toUTF8NonGCString().c_str());
        return;
    }

    m_times[label] = longTickCount();
}

void Console::timeLog(String* label, Optional<String*> data)
{
    if (m_times.find(label) == m_times.end()) {
        STARFISH_LOG_ERROR("Timer '%s' does not exist",
                           label->toUTF8NonGCString().c_str());
        return;
    }

    String* timeString = makeTimeString(label, data);
    printMessage(LogLevel::Log, "console.timeLog", timeString);
}

void Console::timeEnd(String* label)
{
    if (m_times.find(label) == m_times.end()) {
        STARFISH_LOG_ERROR("Timer '%s' does not exist",
                           label->toUTF8NonGCString().c_str());
        return;
    }

    String* timeString = makeTimeString(label, nullptr);
    printMessage(LogLevel::Info, "console.timeEnd", timeString);

    m_times.erase(label);
}

void Console::group(String* data)
{
    // Insert indentation only until supprot interactive groups.
    //
    // Interactive groups are only meaningful if the interactive console view is
    // supported. In our case the Inspector represents it. but this currently
    // doesn't work properly and needs further improvement.

    m_groupStack.push_back(data);
    printMessage(LogLevel::Log, "console.group", data);
}

void Console::groupCollapsed(String* data)
{
    // Forward to group() until supprot interactive groups.
    group(data);
}

void Console::groupEnd()
{
    if (m_groupStack.size()) {
        m_groupStack.pop_back();
    }
}

void Console::assertion(bool condition, Optional<String*> data)
{
    if (!condition) {
        writeToLog(LogLevel::Error, "Assertion failed",
                   indentByGroups(data.hasValue() ? data.value()
                                                  : String::createASCIIString(
                                                        "console.assert")));
        if (hasEmbedderHandler()) {
            // https://console.spec.whatwg.org/#assert
            String* message = String::createASCIIString("Assertion failed");
            if (data) {
                message = message->concat(": ")->concat(data.value());
            }
            notifyEmbedder(ConsoleMessageKind::ConsoleAPI, LogLevel::Error,
                           indentByGroups(message));
        }
#if defined(STARFISH_ENABLE_TEST) && defined(STARFISH_WEBWORKER_NOT_HOST)
        starfishRecordTestFailure();
#endif
    } else {
#if defined(STARFISH_ENABLE_TEST)
        // A line for test runners, not something the page reported.
        writeToLog(LogLevel::Error, "Assertion ok",
                   indentByGroups(data.hasValue() ? data.value()
                                                  : String::createASCIIString(
                                                        "console.assert")));
#endif
    }
}

bool Console::hasEmbedderHandler()
{
    return m_webBase->containsPublicWebViewHandler(OnConsoleMessage);
}

void Console::reportException(String* message)
{
    notifyEmbedder(ConsoleMessageKind::Exception, LogLevel::Error, message);
}

void Console::reportUnhandledRejection(String* message)
{
    error(ConsoleMessageKind::Exception, message, nullptr, 0);
}

String* Console::makeTimeString(String* label, Optional<String*> data)
{
    uint64_t now = longTickCount();
    uint64_t start = m_times[label];
    double elapsed = (now - start) / 1000.0;
    std::string elapsedStr = std::to_string(elapsed);

    StringBuilder builder;
    builder.appendString(label);
    builder.appendString(": ");
    builder.appendString(elapsedStr.c_str(), elapsedStr.length());
    builder.appendString("ms");

    if (data) {
        builder.appendChar(' ');
        builder.appendString(data.value());
    }

    return builder.finalize();
}

void Console::printMessage(LogLevel level, const char* tag, String* message)
{
    String* indented = indentByGroups(message);
    writeToLog(level, tag, indented);
    notifyEmbedder(ConsoleMessageKind::ConsoleAPI, level, indented);
}

String* Console::indentByGroups(String* message)
{
    // The label of a group is printed inside the group, so the first
    // level is not indented.
    if (m_groupStack.size() < 2) {
        return message;
    }
    StringBuilder builder;
    for (size_t i = 1; i < m_groupStack.size(); ++i) {
        builder.appendString("  ");
    }
    builder.appendString(message);
    return builder.finalize();
}

void Console::notifyEmbedder(ConsoleMessageKind kind, LogLevel level,
                             String* message)
{
    ConsoleMessage param = { kind, level, message };
    // Synchronously, so that messages reach the embedder in the order
    // they were written, also relative to the result of the script that
    // wrote them.
    m_webBase->callPublicWebViewHandler(OnConsoleMessage, &param, true);
}

void Console::writeToLog(LogLevel level, const char* tag, String* message)
{
    StringBuilder builder;
    builder.appendString(tag, strlen(tag));
    builder.appendChar(':');
    builder.appendChar(' ');
    builder.appendString(message);
    String* finalMessage = builder.finalize();

#if defined(STARFISH_TIZEN_PROD_TV) && !defined(STARFISH_ENABLE_TEST)
    finalMessage->peekUTF8Buffer(
        [](const char* buf, size_t len, void* data) -> size_t {
            STARFISH_LOG_ERROR("%s", buf);
            return 0;
        },
        nullptr);
#else
    switch (level) {
    case LogLevel::Log:
    case LogLevel::Info:
        finalMessage->peekUTF8Buffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                STARFISH_LOG_INFO("%s", buf);
                return 0;
            },
            nullptr);
        break;
    case LogLevel::Warn:
        finalMessage->peekUTF8Buffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                STARFISH_LOG_WARN("%s", buf);
                return 0;
            },
            nullptr);
        break;
    case LogLevel::Error:
        finalMessage->peekUTF8Buffer(
            [](const char* buf, size_t len, void* data) -> size_t {
                STARFISH_LOG_ERROR("%s", buf);
                return 0;
            },
            nullptr);
        break;
    }
#endif
}

} // namespace Starfish
