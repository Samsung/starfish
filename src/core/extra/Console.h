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

#ifndef __StarfishConsole__
#define __StarfishConsole__

#include <cstdint>

namespace Escargot {
class ValueRef;
} // namespace Escargot

namespace Starfish {

class WebBase;

#define CONSOLE_APIS(F) \
    F(time)             \
    F(timeLog)          \
    F(timeEnd)          \
    F(group)            \
    F(groupCollapsed)   \
    F(groupEnd)         \
    F(assert)           \
    F(log)              \
    F(info)             \
    F(error)            \
    F(warn)             \
    F(debug)

// https://console.spec.whatwg.org/#loglevel-severity
enum class LogLevel : uint8_t {
    Log, // log(), trace(), dir(), dirxml(), group(), groupCollapsed(), debug(),
         // timeLog()
    Info,  // count(), info(), timeEnd()
    Warn,  // warn(), countReset()
    Error, // error(), assert()
};

enum class ConsoleMessageKind : uint8_t {
    ConsoleAPI, // a call of the console API
    Exception,  // an exception or promise rejection nothing handled
};

// What the OnConsoleMessage handler of the embedder is called with.
struct ConsoleMessage {
    ConsoleMessageKind kind;
    LogLevel level;
    String* text;
};

class Console : public gc {
public:
    Console(WebBase* webBase);
    // `data` is the concatenated message string (shell print / Log.entryAdded).
    // Optional argv/argc carry the original JS console arguments so the CDP
    // bridge can emit Runtime.consoleAPICalled.args as per-arg typed
    // RemoteObjects. When omitted (internal callers), CDP falls back to a
    // single string arg holding `data`.
    void log(String* data, Escargot::ValueRef** argv = nullptr,
             size_t argc = 0);
    void info(String* data, Escargot::ValueRef** argv = nullptr,
              size_t argc = 0);
    void error(String* data, Escargot::ValueRef** argv = nullptr,
               size_t argc = 0);
    void warn(String* data, Escargot::ValueRef** argv = nullptr,
              size_t argc = 0);
    void debug(String* data, Escargot::ValueRef** argv = nullptr,
               size_t argc = 0);
    void time(String* label);
    void timeLog(String* label, Optional<String*> data);
    void timeEnd(String* label);
    void group(String* data);
    void groupCollapsed(String* data);
    void groupEnd();
    void assertion(bool condition, Optional<String*> data);
    // Whether the embedder takes console messages. Text that is made only
    // for it need not be made otherwise.
    bool hasEmbedderHandler();
    // An exception no script handled, which the developer console is told
    // of:
    // https://html.spec.whatwg.org/multipage/webappapis.html#report-an-exception
    // `message` is the text to show for it.
    void reportException(String* message);
    // A promise rejection no script handled:
    // https://html.spec.whatwg.org/multipage/webappapis.html#notify-about-rejected-promises
    // It goes where console.error() goes, and to the embedder as an
    // exception.
    void reportUnhandledRejection(String* message);

protected:
    String* makeTimeString(String* label, Optional<String*> data);
    // Writes the message to the log and tells the embedder.
    void printMessage(LogLevel level, const char* tag, String* message);
    // error() for a message of the given kind.
    void error(ConsoleMessageKind kind, String* data, Escargot::ValueRef** argv,
               size_t argc);
    // The message indented by the groups that are open.
    String* indentByGroups(String* message);
    void writeToLog(LogLevel level, const char* tag, String* message);
    void notifyEmbedder(ConsoleMessageKind kind, LogLevel level,
                        String* message);

    WebBase* m_webBase = nullptr;
    GCUnorderedMap<String*, uint64_t> m_times;
    GCVector<Optional<String*>> m_groupStack;
};
} // namespace Starfish

#endif
