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

#include "browser/PageChannel.h"

#include "LWEWebView.h"

#include <glib.h>

#include <cstdio>

namespace StarfishShell {

namespace {

    const char* const kShellObject = "shell";

    struct PendingTask {
        std::shared_ptr<bool> isAlive;
        std::function<void()> run;
    };

    void postTask(const std::shared_ptr<bool>& isAlive,
                  const std::function<void()>& task)
    {
        auto* pending = new PendingTask{ isAlive, task };
        g_idle_add_full(
            G_PRIORITY_DEFAULT,
            [](gpointer data) -> gboolean {
                auto* pending = static_cast<PendingTask*>(data);
                if (*pending->isAlive) {
                    pending->run();
                }
                return G_SOURCE_REMOVE;
            },
            pending,
            [](gpointer data) { delete static_cast<PendingTask*>(data); });
    }

} // namespace

PageChannel::PageChannel()
    : m_isAlive(new bool(true))
{
}

PageChannel::~PageChannel()
{
    *m_isAlive = false;
}

void PageChannel::connect(LWE::WebContainer* container)
{
    m_container = container;
}

void PageChannel::addCommand(
    const char* name, const std::function<void(const std::string&)>& handler)
{
    // The page may outlive the channel, so its function keeps the flag
    // and not the channel.
    std::shared_ptr<bool> isAlive = m_isAlive;
    m_container->AddJavaScriptInterface(
        kShellObject, name,
        [isAlive, handler](const std::string& argument) -> std::string {
            // Still inside the page's script here.
            postTask(isAlive, [handler, argument] { handler(argument); });
            return std::string();
        });
}

void PageChannel::post(const std::function<void()>& task)
{
    postTask(m_isAlive, task);
}

void PageChannel::evaluate(const std::string& script)
{
    if (m_isReady && m_container) {
        m_container->EvaluateJavaScript(script, [](const std::string&) {});
    }
}

std::string PageChannel::toJSString(const std::string& text)
{
    std::string result = "\"";
    for (unsigned char c : text) {
        if (c < 0x20 || c == '"' || c == '\\' || c == '<' || c == '>' ||
            c == '&' || c == '\'') {
            char escape[8];
            snprintf(escape, sizeof(escape), "\\u%04x", c);
            result += escape;
        } else {
            result += static_cast<char>(c);
        }
    }
    // U+2028 and U+2029 end a line inside a string literal.
    const char* const lineSeparators[] = { "\xe2\x80\xa8", "\xe2\x80\xa9" };
    const char* const escapes[] = { "\\u2028", "\\u2029" };
    for (int i = 0; i < 2; i++) {
        size_t position = 0;
        while ((position = result.find(lineSeparators[i], position)) !=
               std::string::npos) {
            result.replace(position, 3, escapes[i]);
        }
    }
    return result + "\"";
}

} // namespace StarfishShell

#endif
