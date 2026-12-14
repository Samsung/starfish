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

#ifndef __StarfishShellBrowser__
#define __StarfishShellBrowser__

#include "browser/BrowserConsoleChannel.h"
#include "browser/BrowserUIChannel.h"
#include "browser/BrowserWindow.h"
#include "browser/Compositor.h"
#include "browser/ConsoleLog.h"
#include "browser/InputRouter.h"
#include "browser/TabModel.h"
#include "browser/View.h"

#include "LWEWebView.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace StarfishShell {

class AppLoop;

// The tabbed browser behind `Starfish browser`: one window whose pages
// are views composited by the shell. Ties the window, the compositor, the
// tab model and the views together, and routes input to the views.
//
// Keyboard commands: Control+T opens a tab, Control+W closes the active
// one, Control+Tab and Control+Shift+Tab (or Control+PageDown and
// Control+PageUp) move to the next and the previous tab.
// Control+L moves to the address bar. F12 opens and closes the console
// panel.
class Browser : private BrowserWindow::Client,
                private BrowserUIChannel::Client,
                private BrowserConsoleChannel::Client,
                private TabModel::Observer {
public:
    struct Options {
        unsigned width = 1280;
        unsigned height = 720;
        // How many window pixels one CSS pixel covers.
        float devicePixelRatio = 1;
        // A hidden window still renders; test runs use it.
        bool isWindowVisible = true;
        // Where the engine keeps cookies, storage and caches.
        std::string storageDir;
        // The tab strip and toolbar above the pages. Without it a page
        // fills the window, which is what test runners want.
        bool hasUI = true;
        // The directory of the UI page; found next to the sources when
        // empty (see findUIDirectory()).
        std::string uiDir;
        // One tab per URL, the last one active. A blank tab when empty.
        std::vector<std::string> urls;
        // Adjusts the engine settings of each tab's page. The tab strip
        // keeps the defaults.
        std::function<void(LWE::Settings&)> configurePageSettings;
        bool useIncrementalGC = false;
    };

    Browser();
    ~Browser();

    // Initializes the engine and opens the window with its tabs.
    bool init(const Options& options);

    // Runs the main loop until quit(), or for `timeoutInSec` seconds when
    // that is not 0.
    int run(double timeoutInSec = 0);
    void quit();

    const TabModel& tabs() const
    {
        return m_tabs;
    }

    // Opens a tab showing `url` and makes it the active one. Returns
    // TabModel::kNoTab when the page view cannot be created.
    TabModel::TabId newTab(const std::string& url);
    // Closing the last tab ends run(). Returns false for an unknown id.
    bool closeTab(TabModel::TabId tab);
    // Returns false for an unknown id.
    bool activateTab(TabModel::TabId tab);

    // nullptr for an unknown id.
    View* viewOf(TabModel::TabId tab);
    // The view of the active tab.
    View* activeView();
    // The view of the tab strip and toolbar, nullptr without UI.
    View* uiView()
    {
        return m_uiView.get();
    }

    // The console panel: what the page of the active tab wrote to its
    // console, and a line to run script in that page from. Shown along
    // the bottom of the window, shared by all tabs, and part of the UI:
    // there is none without the tab strip. Returns false when the panel
    // cannot be shown.
    bool setConsoleOpen(bool isOpen);
    bool isConsoleOpen() const
    {
        return m_isConsoleOpen;
    }
    // The view of the console panel; nullptr until it is first opened.
    View* consoleView()
    {
        return m_consoleView.get();
    }
    // What the console panel shows for a tab, nullptr for an unknown id.
    const ConsoleLog* consoleLogOf(TabModel::TabId tab);

    // The directory holding the UI page of this build: browser/ui of the
    // source tree the executable was built in. Empty when not found.
    static std::string findUIDirectory();

    BrowserWindow& window()
    {
        return *m_window;
    }

    // Where the input of the window goes. Tests give it the text an input
    // method would report.
    InputRouter& inputRouter()
    {
        return m_inputRouter;
    }

private:
    struct TabView {
        TabModel::TabId tab;
        std::unique_ptr<View> view;
        ConsoleLog consoleLog;
    };

    // nullptr for an unknown id.
    TabView* tabViewOf(TabModel::TabId tab);
    bool createUIView(const std::string& uiDir);
    // Loads the console panel page into a view of its own. The panel is
    // made when it is first opened, so a run that never opens it does not
    // pay for the view.
    bool createConsoleView();
    // The strip along the bottom of the window the console panel is shown
    // in, and its height in window pixels (0 while it is closed).
    View::Rect consoleRect() const;
    unsigned consoleHeight() const;
    void addConsoleEntry(TabModel::TabId tab, ConsoleLog::Kind kind,
                         const std::string& text);
    // Sends the panel the entries of the active tab it has not been sent
    // yet, on a later turn of the main loop: entries are added while the
    // script of a page is running, and many may come in one turn.
    void scheduleConsoleFlush();
    void flushConsole();
    // Makes the panel show the log of the active tab from its start.
    void resetConsole();
    // The strip along the top of the window the UI is shown in, and its
    // height in window pixels (0 without UI).
    View::Rect uiRect() const;
    unsigned uiHeight() const;
    // The part of the window pages are shown in.
    View::Rect pageRect() const;
    // The views on screen, the bottom one first.
    std::vector<View*> visibleViews();
    // Puts the view of the active tab on screen, pauses the one it
    // replaces and moves the focus. Call after every change to m_tabs.
    void showActiveTab();
    void composite();
    // Moves `offset` tabs to the right of the active one, wrapping around.
    void activateNeighbourTab(int offset);
    // Puts the caret in the address bar of the UI.
    void focusAddress();
    // Follows what the page of `view` says about wanting text input.
    void watchTextInput(View* view);
    // The input method is on while the focused view wants text input.
    void updateInputMethod();
    void updateHistoryState(TabModel::TabId tab);
    // True when the key is one of the keyboard commands, which the page
    // then does not see.
    bool handleCommandKey(LWE::KeyValue key, bool isPressed,
                          unsigned modifiers);

    // TabModel::Observer
    void tabsChanged() override;
    void tabUpdated(const TabModel::Tab& tab) override;

    // BrowserUIChannel::Client
    void uiRequestedNewTab() override;
    void uiRequestedCloseTab(TabModel::TabId tab) override;
    void uiRequestedActivateTab(TabModel::TabId tab) override;
    void uiRequestedNavigate(const std::string& text) override;
    void uiRequestedGoBack() override;
    void uiRequestedGoForward() override;
    void uiRequestedReload() override;

    // BrowserConsoleChannel::Client
    void consoleRequestedEvaluate(const std::string& source) override;
    void consoleRequestedClear() override;
    void consoleRequestedClose() override;

    // BrowserWindow::Client
    void windowResized(unsigned width, unsigned height) override;
    void windowExposed() override;
    void windowCloseRequested() override;
    void windowLostFocus() override;
    void pointerMoved(int x, int y) override;
    void pointerButtonChanged(int x, int y, bool isPressed) override;
    void wheelScrolled(int x, int y, int delta) override;
    void keyChanged(LWE::KeyValue key, bool isPressed,
                    unsigned modifiers) override;
    void textCommitted(const std::string& text) override;
    void textComposing(const std::string& text) override;

    std::unique_ptr<AppLoop> m_appLoop;
    std::unique_ptr<BrowserWindow> m_window;
    std::unique_ptr<Compositor> m_compositor;
    TabModel m_tabs;
    std::vector<TabView> m_views;
    std::unique_ptr<View> m_uiView;
    BrowserUIChannel m_uiChannel;
    // Where the UI pages were found; empty without UI.
    std::string m_uiDirectory;
    std::unique_ptr<View> m_consoleView;
    BrowserConsoleChannel m_consoleChannel;
    // browser/ui/console_inspect.js: the function a line typed into the
    // console is run through in the page.
    std::string m_inspectScript;
    // The newest entry of the active tab's log the panel has been sent.
    uint64_t m_consoleSentSequence = 0;
    bool m_isConsoleOpen = false;
    bool m_isConsoleFlushScheduled = false;
    InputRouter m_inputRouter;
    // The tab whose view is on screen; follows m_tabs.activeTab().
    TabModel::TabId m_shownTab = TabModel::kNoTab;
    float m_devicePixelRatio = 1;
    std::function<void(LWE::Settings&)> m_configurePageSettings;
    bool m_isEngineInitialized = false;
};

} // namespace StarfishShell

#endif
