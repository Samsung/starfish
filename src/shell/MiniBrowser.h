/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishShellMiniBrowser__
#define __StarfishShellMiniBrowser__

#include <string>
#include <cstdint>

#include "ShellConfig.h"
#include "LWEWebView.h"

#if defined(STARFISH_ENABLE_CDP) && defined(STARFISH_SHELL_GLIB_HEADLESS)
#include "../core/cdp/CDPBrowserClose.h"
#endif

namespace LWE {
class WebContainer;
class WebView;
} // namespace LWE

namespace StarfishShell {

class Window;
class Console;

#if defined(SHELL_HOST_WEBVIEW)
typedef LWE::WebView* LWEType;
#elif defined(SHELL_HOST_HEADLESS_WEBCONTAINER) || \
    defined(SHELL_HOST_GL_WEBCONTAINER)
typedef LWE::WebContainer* LWEType;
#endif

class AppLoop;

class MiniBrowser {
public:
    struct Geometry {
        Geometry() = default;
        Geometry(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
            : x(x)
            , y(y)
            , width(width)
            , height(height)
        {
        }

        uint32_t x = 0, y = 0, width = 0, height = 0;
    };

    struct InitOption {
        Geometry geometry;
        float scaleFactor = 1;
        bool headless = false;
    };

    struct EnvironmentValues {
        bool pixelTest = false;
        bool referenceTestState = false;
        bool hideWindow = false;
        bool networkLogVerbose = false;
        int flag = 0;
        std::string screenShot;
        std::string screenShotWidth;
        std::string screenShotHeight;
        std::string glCompositorScale;
    };

    struct Settings {
        bool enableSecurity = true;
        bool needsDownloadWebFontsEarly = false;
        bool scrollbarVisible = true;
        bool useExternalPopup = false;
        bool useSpatialNavigation = false;
        bool useHTTP2 = false;
        bool proxyFromEnv = false;
        bool showFps = false;
        bool videoOverlayEnabled = false;
        uint32_t needsDownScaleImageResourceLargerThan = 0;
        uint32_t maxVideoDecodeWidth = 0;
        uint32_t maxVideoDecodeHeight = 0;
        LWE::TTSMode ttsMode = LWE::TTSMode::Default;
        std::string customUserAgentString;
        std::string proxyURL;
        std::string language;
    };

    struct OtherOptions {
        bool crashTest = false;
        bool disableConsole = false;
        bool preferSeparateThread = false;
        bool preferIncrementalGC = false;
        double timeout = 0; // seconds, 0 means no timeout.
        // Overrides the localStorage/cookies/HTTP-cache/worker-storage
        // directory (default: $HOME/Starfish-storage, shared by every
        // Starfish process on the machine -- including a real user's
        // browsing profile). Test drivers should always set this to a
        // fresh throwaway directory per run so tests never read/write
        // stale state left behind by a previous run (or the user's own
        // profile), and never pollute either one. Empty means "use the
        // default".
        std::string storageDir;
    };

    static void parseArgs(int argc, char* argv[],
                          MiniBrowser::EnvironmentValues& env,
                          MiniBrowser::InitOption& init,
                          MiniBrowser::Settings& settings,
                          MiniBrowser::OtherOptions& others);
    static void setEnvironmentValues(const EnvironmentValues& env);
    // Writes the settings options into the engine settings of a view.
    static void applySettings(const Settings& settings,
                              LWE::Settings& lweSettings);
    // $HOME/Starfish-storage, the storage directory of a run that names
    // none.
    static std::string defaultStorageDir();

    MiniBrowser();
    ~MiniBrowser();

    bool init(
        const InitOption& initOption,
        LWE::InitializeOption initializeOption = LWE::InitializeOption::None);
    // Must be called before init() to take effect (init() is what reads
    // storageDir()). See OtherOptions::storageDir.
    void setStorageDirOverride(const std::string& dir)
    {
        m_storageDirOverride = dir;
    }
    void setSettings(const Settings& settings);

    void loadURL(const std::string& url);

    std::string evaluateJavaScript(const std::string& script);

    void reload();

    void focus();

    void setRotate(int degree);

    void setDevicePixelRatio(float dpr);

    int runMainLoop();

    int runMainLoopWithTimeout(double timeoutInSec);

    AppLoop* appLoop();

    void runConsole();

private:
    bool createWindow(const InitOption& initOption);

    bool createLWE(const InitOption& initOption);
#if defined(SHELL_HOST_GL_WEBCONTAINER)
    bool createGLWebContainer(const InitOption& initOption);
    // Forwards the window's input, resize and exit events to the container.
    void connectWindowEvents();
#endif
#if defined(SHELL_HOST_WEBVIEW)
    void createWebView(const InitOption& initOption);
#endif
#if defined(SHELL_CAN_REPLAY_API)
    void startReplayIfRequested();
#endif

    std::string storageDir();

    std::string m_storageDirOverride;

#if defined(SHELL_HOST_GL_WEBCONTAINER)
    bool m_isMouseLbuttonDown = false;
#endif

    Window* m_window = nullptr;
#if defined(STARFISH_ENABLE_CDP) && defined(STARFISH_SHELL_GLIB_HEADLESS)
    Starfish::CDPBrowserCloseHandler m_cdpBrowserCloseHandler;
#endif
    LWEType m_lwe = nullptr;
#if defined(SHELL_HOST_WEBVIEW)
    // Set instead of m_lwe when started with --headless.
    LWE::WebContainer* m_headlessLwe = nullptr;
#endif
    Console* m_console = nullptr;
};
} // namespace StarfishShell

#endif
