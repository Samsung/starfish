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

#include "browser/Browser.h"

#include "AppLoop.h"
#include "LWEWebView.h"

#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

namespace StarfishShell {

namespace {

    // The height of browser/ui/ui.html in CSS pixels: its tab row and its
    // toolbar.
    const unsigned kUIHeight = 76;

    bool hasScheme(const std::string& text)
    {
        for (const char* scheme : { "about:", "data:", "file:", "blob:" }) {
            if (text.compare(0, strlen(scheme), scheme) == 0) {
                return true;
            }
        }
        // Otherwise a scheme followed by "//", as in RFC 3986; neither
        // "host:8000/" nor a URL further inside the text is one.
        size_t end = text.find("://");
        if (end == std::string::npos || end == 0 ||
            !isalpha(static_cast<unsigned char>(text[0]))) {
            return false;
        }
        for (size_t i = 1; i < end; i++) {
            unsigned char c = text[i];
            if (!isalnum(c) && c != '+' && c != '-' && c != '.') {
                return false;
            }
        }
        return true;
    }

} // namespace

Browser::Browser()
    : m_uiChannel(*this)
{
    m_tabs.setObserver(this);
    m_inputRouter.setFocusObserver([this] {
        if (m_window) {
            m_window->resetInputMethod();
        }
        updateInputMethod();
    });
}

Browser::~Browser()
{
    // Destroying a view runs what is still queued for its page, on the
    // loop that also delivers the window's events and the commands of the
    // tab strip. Neither may reach a browser that is being taken apart.
    if (m_window) {
        m_window->stopEvents();
    }
    m_uiChannel.disconnect();
    // Views before the compositor they render with, the compositor before
    // the window it draws into.
    m_inputRouter.setVisibleViews({});
    std::vector<TabView> views;
    views.swap(m_views);
    views.clear();
    m_uiView.reset();
    m_compositor.reset();
    m_window.reset();
    if (m_isEngineInitialized) {
        LWE::LWE::Finalize();
    }
    if (m_appLoop) {
        m_appLoop->deinit();
    }
}

bool Browser::init(const Options& options)
{
    m_devicePixelRatio = options.devicePixelRatio;
    m_appLoop = AppLoop::create();
    m_appLoop->init();

    m_window = BrowserWindow::create(*this);
    if (!m_window->init("Starfish", options.width, options.height,
                        options.isWindowVisible)) {
        return false;
    }
    m_compositor.reset(new Compositor());
    if (!m_compositor->init(m_window->nativeDisplay(),
                            m_window->nativeHandle())) {
        return false;
    }

    LWE::LWE::SetVersionPreference(true);
    LWE::LWE::Initialize(options.storageDir.c_str(),
                         options.useIncrementalGC
                             ? LWE::InitializeOption::PreferIncrementalGC
                             : LWE::InitializeOption::None);
    m_configurePageSettings = options.configurePageSettings;
    m_isEngineInitialized = true;

    if (options.hasUI && !createUIView(options.uiDir)) {
        return false;
    }

    if (options.urls.empty()) {
        return newTab("about:blank") != TabModel::kNoTab;
    }
    for (const std::string& url : options.urls) {
        if (newTab(url) == TabModel::kNoTab) {
            return false;
        }
    }
    return true;
}

int Browser::run(double timeoutInSec)
{
    // The last tab may have been closed before the loop was started.
    if (m_tabs.tabs().empty()) {
        return 0;
    }
    return m_appLoop->start(timeoutInSec);
}

void Browser::quit()
{
    m_appLoop->stop();
}

std::string Browser::findUIDirectory()
{
    char executable[PATH_MAX];
    ssize_t length =
        readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length <= 0) {
        return std::string();
    }
    // The executable sits a few levels into the build directory of its
    // source tree; walk up until the sources show up.
    std::string directory(executable, length);
    size_t slash;
    while ((slash = directory.rfind('/')) != std::string::npos && slash > 0) {
        directory.erase(slash);
        std::string candidate = directory + "/src/shell/browser/ui";
        if (access((candidate + "/ui.html").c_str(), R_OK) == 0) {
            return candidate;
        }
    }
#ifdef STARFISH_BROWSER_UI_DIR
    if (access(STARFISH_BROWSER_UI_DIR "/ui.html", R_OK) == 0) {
        return STARFISH_BROWSER_UI_DIR;
    }
#endif
    return std::string();
}

bool Browser::createUIView(const std::string& uiDir)
{
    std::string directory = uiDir.empty() ? findUIDirectory() : uiDir;
    std::string page = directory + "/ui.html";
    char resolved[PATH_MAX];
    if (directory.empty() || !realpath(page.c_str(), resolved)) {
        fprintf(stderr,
                "Browser: cannot find the UI page%s%s; pass --ui-dir=<path> "
                "or --no-ui\n",
                directory.empty() ? "" : " in ", directory.c_str());
        return false;
    }
    std::string url = std::string("file://") + resolved;

    m_uiView.reset(new View(*m_compositor));
    if (!m_uiView->init(uiRect(), m_devicePixelRatio,
                        [this](View*) { composite(); })) {
        return false;
    }
    LWE::WebContainer* container = m_uiView->container();
    m_uiChannel.connect(container);
    watchTextInput(m_uiView.get());
    // The UI view shows the UI page and nothing else.
    container->RegisterShouldOverrideUrlLoadingHandler(
        [url](LWE::WebContainer*, const std::string& target) {
            return target != url;
        });
    container->RegisterOnPageLoadedHandler(
        [this](LWE::WebContainer*, const std::string&) {
            m_uiChannel.setReady(true);
            m_uiChannel.sendTabsChanged(m_tabs);
        });
    container->LoadURL(url);
    return true;
}

TabModel::TabId Browser::newTab(const std::string& url)
{
    std::unique_ptr<View> view(new View(*m_compositor));
    bool isCreated =
        view->init(pageRect(), m_devicePixelRatio, [this](View* view) {
            // A page in the background still draws now and then.
            if (view == activeView()) {
                composite();
            }
        });
    if (!isCreated) {
        return TabModel::kNoTab;
    }

    TabModel::TabId tab = m_tabs.addTab(url);
    LWE::WebContainer* container = view->container();
    if (m_configurePageSettings) {
        LWE::Settings settings = container->GetSettings();
        m_configurePageSettings(settings);
        container->SetSettings(settings);
    }
    container->RegisterOnPageStartedHandler(
        [this, tab](LWE::WebContainer*, const std::string& url) {
            m_tabs.setURL(tab, url);
            m_tabs.setLoading(tab, true);
            updateHistoryState(tab);
        });
    container->RegisterOnPageLoadedHandler(
        [this, tab](LWE::WebContainer* container, const std::string& url) {
            m_tabs.setURL(tab, url);
            m_tabs.setTitle(tab, container->GetTitle());
            m_tabs.setLoading(tab, false);
            updateHistoryState(tab);
        });
    watchTextInput(view.get());
    container->LoadURL(url);

    m_views.push_back(TabView{ tab, std::move(view) });
    showActiveTab();
    return tab;
}

bool Browser::closeTab(TabModel::TabId tab)
{
    if (!m_tabs.closeTab(tab)) {
        return false;
    }
    std::unique_ptr<View> closedView;
    for (auto it = m_views.begin(); it != m_views.end(); ++it) {
        if (it->tab == tab) {
            closedView = std::move(it->view);
            m_views.erase(it);
            break;
        }
    }
    // Nothing refers to the view any more once the next tab is shown.
    // That has to hold before the view goes: destroying it runs what is
    // still queued for its page on the loop the window's events come from
    // too, so another command can be handled in the middle of this one.
    showActiveTab();
    closedView.reset();

    if (m_tabs.tabs().empty()) {
        quit();
    }
    return true;
}

bool Browser::activateTab(TabModel::TabId tab)
{
    if (!m_tabs.activateTab(tab)) {
        return false;
    }
    showActiveTab();
    return true;
}

View* Browser::viewOf(TabModel::TabId tab)
{
    for (TabView& tabView : m_views) {
        if (tabView.tab == tab) {
            return tabView.view.get();
        }
    }
    return nullptr;
}

View* Browser::activeView()
{
    return viewOf(m_tabs.activeTab());
}

unsigned Browser::uiHeight() const
{
    return m_uiView ? static_cast<unsigned>(kUIHeight * m_devicePixelRatio) : 0;
}

View::Rect Browser::uiRect() const
{
    View::Rect rect;
    rect.width = m_window->width();
    rect.height = uiHeight();
    return rect;
}

View::Rect Browser::pageRect() const
{
    View::Rect rect;
    rect.width = m_window->width();
    rect.height = m_window->height();
    if (unsigned height = uiHeight()) {
        // Pages get what the UI leaves; a window shorter than the UI
        // still gives them one row to render into.
        rect.y = height;
        rect.height = rect.height > height ? rect.height - height : 1;
    }
    return rect;
}

std::vector<View*> Browser::visibleViews()
{
    std::vector<View*> views;
    if (View* view = activeView()) {
        views.push_back(view);
    }
    if (m_uiView) {
        views.push_back(m_uiView.get());
    }
    return views;
}

void Browser::focusAddress()
{
    if (m_uiView) {
        m_inputRouter.setFocusedView(m_uiView.get());
        m_uiChannel.sendFocusAddress();
    }
}

void Browser::watchTextInput(View* view)
{
    // A page also reports these while another view has the focus, when it
    // navigates in a background tab for one.
    view->container()->RegisterOnShowSoftwareKeyboardIfPossibleHandler(
        [this, view](LWE::WebContainer*) {
            view->setWantsTextInput(true);
            updateInputMethod();
        });
    view->container()->RegisterOnHideSoftwareKeyboardIfPossibleHandler(
        [this, view](LWE::WebContainer*) {
            view->setWantsTextInput(false);
            updateInputMethod();
        });
}

void Browser::updateInputMethod()
{
    if (m_window) {
        View* view = m_inputRouter.focusedView();
        m_window->setInputMethodActive(view && view->wantsTextInput());
    }
}

void Browser::updateHistoryState(TabModel::TabId tab)
{
    if (View* view = viewOf(tab)) {
        m_tabs.setHistoryState(tab, view->container()->CanGoBack(),
                               view->container()->CanGoForward());
    }
}

void Browser::tabsChanged()
{
    m_uiChannel.sendTabsChanged(m_tabs);
}

void Browser::tabUpdated(const TabModel::Tab& tab)
{
    m_uiChannel.sendTabUpdated(tab);
}

void Browser::uiRequestedNewTab()
{
    newTab("about:blank");
    focusAddress();
}

void Browser::uiRequestedCloseTab(TabModel::TabId tab)
{
    closeTab(tab);
}

void Browser::uiRequestedActivateTab(TabModel::TabId tab)
{
    activateTab(tab);
}

void Browser::uiRequestedNavigate(const std::string& text)
{
    View* view = activeView();
    if (!view) {
        return;
    }
    // Typed text without a scheme is taken as a host name.
    view->container()->LoadURL(hasScheme(text) ? text : "http://" + text);
    m_inputRouter.setFocusedView(view);
}

void Browser::uiRequestedGoBack()
{
    if (View* view = activeView()) {
        view->container()->GoBack();
    }
}

void Browser::uiRequestedGoForward()
{
    if (View* view = activeView()) {
        view->container()->GoForward();
    }
}

void Browser::uiRequestedReload()
{
    if (View* view = activeView()) {
        view->container()->Reload();
    }
}

void Browser::showActiveTab()
{
    TabModel::TabId active = m_tabs.activeTab();
    if (active != m_shownTab) {
        // Null when that tab was just closed.
        if (View* previous = viewOf(m_shownTab)) {
            previous->setPaused(true);
        }
        m_shownTab = active;
        if (View* view = viewOf(active)) {
            // The window may have changed size while the tab was in the
            // background.
            view->setRect(pageRect());
            view->setPaused(false);
        }
    }
    m_inputRouter.setVisibleViews(visibleViews());
    m_inputRouter.setFocusedView(activeView());
    composite();
}

void Browser::composite()
{
    m_compositor->composite(visibleViews(), m_window->height());
}

void Browser::activateNeighbourTab(int offset)
{
    const std::vector<TabModel::Tab>& tabs = m_tabs.tabs();
    int count = static_cast<int>(tabs.size());
    for (int i = 0; i < count; i++) {
        if (tabs[i].id == m_tabs.activeTab()) {
            activateTab(tabs[((i + offset) % count + count) % count].id);
            return;
        }
    }
}

bool Browser::handleCommandKey(LWE::KeyValue key, bool isPressed,
                               unsigned modifiers)
{
    if (!(modifiers & BrowserWindow::ControlModifier)) {
        return false;
    }
    enum {
        NoCommand,
        NewTab,
        CloseTab,
        NextTab,
        PreviousTab,
        FocusAddress
    } command = NoCommand;
    bool isShiftHeld = modifiers & BrowserWindow::ShiftModifier;
    switch (static_cast<int>(key)) {
    case 't':
    case 'T':
        command = NewTab;
        break;
    case 'w':
    case 'W':
        command = CloseTab;
        break;
    case 'l':
    case 'L':
        command = FocusAddress;
        break;
    case LWE::KeyValue::TabKey:
        command = isShiftHeld ? PreviousTab : NextTab;
        break;
    case LWE::KeyValue::PageDownKey:
        command = NextTab;
        break;
    case LWE::KeyValue::PageUpKey:
        command = PreviousTab;
        break;
    default:
        return false;
    }
    // The release of a command key is swallowed like its press.
    if (!isPressed) {
        return true;
    }
    switch (command) {
    case NewTab:
        uiRequestedNewTab();
        break;
    case FocusAddress:
        focusAddress();
        break;
    case CloseTab:
        closeTab(m_tabs.activeTab());
        break;
    case NextTab:
        activateNeighbourTab(1);
        break;
    case PreviousTab:
        activateNeighbourTab(-1);
        break;
    default:
        break;
    }
    return true;
}

void Browser::windowResized(unsigned, unsigned)
{
    if (m_uiView) {
        m_uiView->setRect(uiRect());
    }
    // Tabs in the background catch up when they are shown.
    if (View* view = activeView()) {
        view->setRect(pageRect());
    }
    composite();
}

void Browser::windowExposed()
{
    composite();
}

void Browser::windowCloseRequested()
{
    quit();
}

void Browser::windowLostFocus()
{
    m_inputRouter.releaseModifiers();
}

void Browser::pointerMoved(int x, int y)
{
    m_inputRouter.pointerMoved(x, y);
}

void Browser::pointerButtonChanged(int x, int y, bool isPressed)
{
    m_inputRouter.pointerButtonChanged(x, y, isPressed);
    if (isPressed && m_window) {
        // The router has ended the composition; the input method must
        // drop it too, or the next key continues it.
        m_window->resetInputMethod();
    }
}

void Browser::wheelScrolled(int x, int y, int delta)
{
    m_inputRouter.wheelScrolled(x, y, delta);
}

void Browser::keyChanged(LWE::KeyValue key, bool isPressed, unsigned modifiers)
{
    if (!handleCommandKey(key, isPressed, modifiers)) {
        m_inputRouter.keyChanged(key, isPressed);
    }
}

void Browser::textCommitted(const std::string& text)
{
    m_inputRouter.textCommitted(text);
}

void Browser::textComposing(const std::string& text)
{
    m_inputRouter.textComposing(text);
}

} // namespace StarfishShell

#endif
