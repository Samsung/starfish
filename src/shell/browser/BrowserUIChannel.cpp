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

#include "browser/BrowserUIChannel.h"

#include "LWEWebView.h"

#include <cstdlib>

namespace StarfishShell {

namespace {

    const char* const kUIObject = "browserUI";

    std::string toJSObject(const TabModel::Tab& tab)
    {
        return "{id:" + std::to_string(tab.id) +
               ",url:" + PageChannel::toJSString(tab.url) +
               ",title:" + PageChannel::toJSString(tab.title) +
               ",isLoading:" + (tab.isLoading ? "true" : "false") +
               ",canGoBack:" + (tab.canGoBack ? "true" : "false") +
               ",canGoForward:" + (tab.canGoForward ? "true" : "false") + "}";
    }

    TabModel::TabId toTabId(const std::string& text)
    {
        return static_cast<TabModel::TabId>(strtoul(text.c_str(), nullptr, 10));
    }

} // namespace

BrowserUIChannel::BrowserUIChannel(Client& client)
    : m_client(client)
{
}

void BrowserUIChannel::connect(LWE::WebContainer* container)
{
    m_channel.connect(container);
    Client* client = &m_client;
    m_channel.addCommand("newTab", [client](const std::string&) {
        client->uiRequestedNewTab();
    });
    m_channel.addCommand("closeTab", [client](const std::string& id) {
        client->uiRequestedCloseTab(toTabId(id));
    });
    m_channel.addCommand("activateTab", [client](const std::string& id) {
        client->uiRequestedActivateTab(toTabId(id));
    });
    m_channel.addCommand("navigate", [client](const std::string& text) {
        client->uiRequestedNavigate(text);
    });
    m_channel.addCommand("goBack", [client](const std::string&) {
        client->uiRequestedGoBack();
    });
    m_channel.addCommand("goForward", [client](const std::string&) {
        client->uiRequestedGoForward();
    });
    m_channel.addCommand("reload", [client](const std::string&) {
        client->uiRequestedReload();
    });
}

void BrowserUIChannel::sendTabsChanged(const TabModel& tabs)
{
    std::string script = std::string(kUIObject) + ".tabsChanged([";
    for (const TabModel::Tab& tab : tabs.tabs()) {
        script += toJSObject(tab) + ",";
    }
    script += "]," + std::to_string(tabs.activeTab()) + ")";
    m_channel.evaluate(script);
}

void BrowserUIChannel::sendTabUpdated(const TabModel::Tab& tab)
{
    m_channel.evaluate(std::string(kUIObject) + ".tabUpdated(" +
                       toJSObject(tab) + ")");
}

void BrowserUIChannel::sendFocusAddress()
{
    m_channel.evaluate(std::string(kUIObject) + ".focusAddress()");
}

} // namespace StarfishShell

#endif
