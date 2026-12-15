/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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

#include "Shell.h"

#include "LWEWebView.h"
#include "MiniBrowser.h"
#include "UnitTestRunner.h"
#if defined(STARFISH_ENABLE_TEST)
#include "APIReplayer.h"
#endif
#if defined(SHELL_ENABLE_BROWSER)
#include "browser/Browser.h"
#endif

#if defined(SHELL_ENABLE_BACKTRACE)
#include <execinfo.h>
#include <backtrace.h>
#endif

#undef SHELL_ENABLE_GOOGLE_PERF
#if defined(SHELL_ENABLE_GOOGLE_PERF)
#include <gperftools/profiler.h>
#endif

#include <cstring>
#include <memory>
#include <pthread.h>
#include <malloc.h>
#include <unistd.h>
#include <signal.h>

#include <vector>

namespace {
constexpr uint32_t kDefaultWidth = 1920;
constexpr uint32_t kDefaultHeight = 1080;

} // namespace

namespace StarfishShell {

Shell::Shell()
{
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    // Changing these options can reducing {malloc, free} internal memory pool
    // usage
    // for big chunk ex) packets for MSE
    mallopt(M_MMAP_THRESHOLD, 2048);
    mallopt(M_MMAP_MAX, 1024 * 1024);
}

Shell::~Shell()
{
}

int Shell::run(int argc, char* argv[])
{
    if (argc == 1) {
        printUsage();
        return 1;
    }

    std::string argv1 = argv[1];
    if (argv1 == "--version" || argv1 == "-v") {
        printf("Starfish version: %s\n", STARFISH_VERSION_STR);
        return 0;
    } else if (argv1 == "--build-info") {
#if defined(STARFISH_HEADLESS_ACCURATE_LAYOUT)
        constexpr int accurateLayout = 1;
#else
        constexpr int accurateLayout = 0;
#endif
        printf("{\"BACKEND\":\"%s\",\"HEADLESS_ACCURATE_LAYOUT\":%d}\n",
               STARFISH_BACKEND_STR, accurateLayout);
        return 0;
    } else if (argv1 == "--help" || argv1 == "-h") {
        printUsage();
        return 0;
    }

    if (argv1 == "unit-test") {
        return runUnitTest(argc, argv, UnitTestRunner::Suites::PublicAPI);
    } else if (argv1 == "shell-test") {
        return runUnitTest(argc, argv, UnitTestRunner::Suites::Shell);
    } else if (argv1 == "create-destroy-test") {
        // Usage: ./Starfish create-destroy-test {repeat-count} {interval} {URL}
        return runCreateDestroyTest(argc, argv);
#if defined(STARFISH_ENABLE_TEST)
    } else if (argv1 == "replay") {
        // Usage: ./Starfish replay <recording.jsonl> [--speed=<factor>]
        return runReplay(argc, argv);
#endif
#if defined(SHELL_ENABLE_BROWSER)
    } else if (argv1 == "browser") {
        // Usage: ./Starfish browser [URL...] [options]
        return runBrowser(argc, argv);
#endif
    } else {
        return runMiniBrowser(argc, argv);
    }
}

int Shell::runUnitTest(int argc, char* argv[], UnitTestRunner::Suites suites)
{
    UnitTestRunner runner;
    runner.initialize(argc, argv, suites);
    return runner.runAllTests();
}

int Shell::runCreateDestroyTest(int argc, char* argv[])
{
    if (argc != 5) {
        printf(
            "Usage: ./Starfish create-destroy-test {repeat-count} {interval} "
            "{URL}\n");
        return 1;
    }

    int repeatCount = std::atoi(argv[2]);
    int interval = std::atoi(argv[3]); // seconds
    std::string timeout = "--timeout=" + std::string(argv[3]);
    std::string url = argv[4];
    std::vector<const char*> newArgv;

    newArgv.push_back("Starfish");
    newArgv.push_back(url.c_str());
    newArgv.push_back(timeout.c_str());

    while (repeatCount--) {
        int ret =
            runMiniBrowser(newArgv.size(), const_cast<char**>(newArgv.data()));
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}

int Shell::runMiniBrowser(int argc, char* argv[])
{
#if defined(SHELL_ENABLE_BACKTRACE)
    setBacktraceHandler();
#endif

#if defined(SHELL_ENABLE_GOOGLE_PERF)
    ProfilerStart("gperf_result");
#endif

    MiniBrowser::EnvironmentValues env;
    MiniBrowser::InitOption init;
    MiniBrowser::Settings settings;
    MiniBrowser::OtherOptions others;

    init.geometry = { 0, 0, kDefaultWidth, kDefaultHeight };
    MiniBrowser::parseArgs(argc, argv, env, init, settings, others);

    MiniBrowser::setEnvironmentValues(env);

    auto browser = std::unique_ptr<MiniBrowser>(new MiniBrowser());
    LWE::InitializeOption initOption = LWE::InitializeOption::None;
    if (others.preferSeparateThread) {
        initOption = initOption | LWE::InitializeOption::PreferSeparateThread;
    }
    if (others.preferIncrementalGC) {
        initOption = initOption | LWE::InitializeOption::PreferIncrementalGC;
    }
    if (init.headless) {
        initOption = initOption | LWE::InitializeOption::Headless;
    }
    browser->setStorageDirOverride(others.storageDir);
    if (!browser->init(init, initOption)) {
        return 1;
    }

    browser->setSettings(settings);
    browser->loadURL(argv[1]);
    browser->focus();

    if (!others.disableConsole) {
        browser->runConsole();
    }

    if (others.crashTest) {
        runCrashTestThread();
    }
    int ret = 0;
    if (others.timeout > 0.0) {
        ret = browser->runMainLoopWithTimeout(others.timeout);
    } else {
        ret = browser->runMainLoop();
    }
    if (ret != 0) {
        return ret;
    }

#if defined(SHELL_ENABLE_GOOGLE_PERF)
    ProfilerStop();
#endif

    return getExitCode();
}

#if defined(SHELL_ENABLE_BROWSER)
int Shell::runBrowser(int argc, char* argv[])
{
#if defined(SHELL_ENABLE_BACKTRACE)
    setBacktraceHandler();
#endif

    // Each argument up to the first "--" option is the URL of a tab.
    int firstOption = 2;
    Browser::Options options;
    while (firstOption < argc && strncmp(argv[firstOption], "--", 2) != 0) {
        options.urls.push_back(argv[firstOption++]);
    }

    // Options are written as for the mini browser, whose parser expects
    // the program name and the URL in front of them.
    std::vector<char*> miniBrowserArgv = { argv[0], argv[1] };
    miniBrowserArgv.insert(miniBrowserArgv.end(), argv + firstOption,
                           argv + argc);
    MiniBrowser::EnvironmentValues env;
    MiniBrowser::InitOption init;
    MiniBrowser::Settings settings;
    MiniBrowser::OtherOptions others;
    init.geometry = { 0, 0, options.width, options.height };
    MiniBrowser::parseArgs(static_cast<int>(miniBrowserArgv.size()),
                           miniBrowserArgv.data(), env, init, settings, others);
    // The views all render on the thread that owns the window, and there
    // is no mode without one.
    if (others.preferSeparateThread || others.crashTest || init.headless) {
        fprintf(stderr,
                "browser: --prefer-isolated-thread, --crash-test and "
                "--headless are not supported\n");
        return 1;
    }
    // The engine keeps a requested capture in one place for the process
    // and takes it from whichever view renders next, so a run that
    // captures has a single view: one tab and no tab strip.
    bool isCapturing = !env.screenShot.empty() || env.referenceTestState;
    if (isCapturing && options.urls.size() > 1) {
        fprintf(stderr,
                "browser: --screen-shot and --ref-test take a single URL\n");
        return 1;
    }
    // Engine options (--screen-shot, --regression-test, ...) work as in
    // the mini browser.
    MiniBrowser::setEnvironmentValues(env);
    // The options only the browser mode has.
    for (int i = firstOption; i < argc; i++) {
        if (strcmp(argv[i], "--no-ui") == 0) {
            options.hasUI = false;
        } else if (strncmp(argv[i], "--ui-dir=", 9) == 0) {
            options.uiDir = argv[i] + 9;
        }
    }
    if (isCapturing) {
        options.hasUI = false;
    }
    options.width = init.geometry.width;
    options.height = init.geometry.height;
    options.devicePixelRatio = init.scaleFactor;
#if defined(STARFISH_SHELL_TCORE_WL)
    // Capture from a mapped Wayland surface.
    options.isWindowVisible = !env.hideWindow;
#else
    options.isWindowVisible = !env.hideWindow && env.screenShot.empty();
#endif
    options.useIncrementalGC = others.preferIncrementalGC;
    options.configurePageSettings = [settings](LWE::Settings& lweSettings) {
        MiniBrowser::applySettings(settings, lweSettings);
    };
    options.storageDir = others.storageDir.empty()
                             ? MiniBrowser::defaultStorageDir()
                             : others.storageDir;

    Browser browser;
    if (!browser.init(options)) {
        return 1;
    }
    return browser.run(others.timeout);
}
#endif

#if defined(SHELL_ENABLE_BACKTRACE)
static struct backtrace_state* g_backtraceState = nullptr;

static void backtraceErrorCallback(void* data, const char* msg, int errnum)
{
    fprintf(stderr, "[bt] Error: %s (errnum: %d)\n", msg, errnum);
}

static int backtraceFullCallback(void* data, uintptr_t pc, const char* filename,
                                 int lineno, const char* function)
{
    int* frameIndex = static_cast<int*>(data);
    if (function && filename) {
        printf("[bt] #%d %s (%s:%d)\n", *frameIndex, function, filename,
               lineno);
    } else if (function) {
        printf("[bt] #%d %s (?)\n", *frameIndex, function);
    } else if (filename) {
        printf("[bt] #%d ?? (%s:%d)\n", *frameIndex, filename, lineno);
    } else {
        printf("[bt] #%d ?? ??:?\n", *frameIndex);
    }
    (*frameIndex)++;
    return 0;
}

static void sigHandler(int sig, struct sigcontext ctx)
{
    // `[STARFISH_TEST] Got signal` string is used by test case runner
    // don't change!
    if (sig == SIGSEGV) {
        printf(
            "[STARFISH_TEST] Got signal %d, pid %d, faulty address is %p, from "
            "%p\n",
            sig, (int)getpid(), (void*)ctx.cr2, (void*)ctx.rip);
    } else {
        printf("[STARFISH_TEST] Got signal %d, pid %d\n", sig, (int)getpid());
    }

    printf("[bt] Execution path:\n");

    if (g_backtraceState) {
        int frameIndex = 0;
        backtrace_full(g_backtraceState, 0, backtraceFullCallback,
                       backtraceErrorCallback, &frameIndex);
    } else {
        // Fallback to basic backtrace if state is not initialized
        void* trace[128];
        int trace_size = backtrace(trace, 128);
        trace[1] = (void*)ctx.rip;
        char** messages = backtrace_symbols(trace, trace_size);
        for (int i = 1; i < trace_size; ++i) {
            printf("[bt] #%d %s\n", i, messages[i]);
        }
    }

    fflush(stdout);

    // this is the trick: it will trigger the core dump
    signal(sig, SIG_DFL);
    kill(getpid(), sig);
}

void Shell::setBacktraceHandler()
{
    /* Initialize backtrace state for fast symbol resolution */
    if (!g_backtraceState) {
        g_backtraceState =
            backtrace_create_state(nullptr, 1, backtraceErrorCallback, nullptr);
    }

    /* Install our signal handler */
    struct sigaction sa;

    sa.sa_handler = (void (*)(int))sigHandler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;

    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
}
#endif

void Shell::printUsage()
{
    puts("Usage:");
    puts("  ./Starfish <URL> [options]");
    puts("  ./Starfish unit-test [options]");
    puts("  ./Starfish shell-test [options]");
    puts("  ./Starfish create-destroy-test {repeat-count} {interval} {URL}");
#if defined(SHELL_ENABLE_BROWSER)
    puts(
        "  ./Starfish browser [URL...] [options] [--no-ui] "
        "[--ui-dir=<path>]");
#endif
#if defined(STARFISH_ENABLE_TEST)
    puts("  ./Starfish replay <recording.jsonl> [--speed=<factor>] [options]");
#endif
    puts("");
    puts("Options:");
    puts("  -v, --version                          Print version and exit");
    puts(
        "  --build-info                           Show build settings as JSON");
    puts("  -h, --help                             Show help and exit");
    puts(
        "  --width=<value>                        Set window width (default: "
        "1920)");
    puts(
        "  --height=<value>                       Set window height (default: "
        "1080)");
    puts("  --posX=<value>                         Set window X position");
    puts("  --posY=<value>                         Set window Y position");
    puts("  --device-pixel-ratio=<value>           Set device pixel ratio");
    puts(
        "  --useragent=<value>                    Set custom User-Agent "
        "string");
    puts(
        "  --timeout=<value>                      Set execution timeout in "
        "seconds");
    puts("  --storage-dir=<value>                  Set storage directory path");
    puts("  --proxy=<URL>                          Use an explicit proxy URL");
    puts(
        "  --proxy-from-env                       Read a proxy URL from the "
        "environment");
    puts(
        "  --headless                             Run without a window, "
        "display or GPU; nothing is painted (not on efl or x11_webcontainer "
        "shells)");
    puts(
        "  --max-video-decode-size=<WxH>          Largest video frame to "
        "decode (default: 1920x1080)");
    puts("  --hide-window                          Run with window hidden");
    puts(
        "  --regression-test                      Test mode: substitute "
        "SamsungOne for non-Ahem fonts and load images synchronously");
}

void Shell::runCrashTestThread()
{
    pthread_t t;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_create(
        &t, &attr,
        [](void* data) -> void* {
            sleep(5);
            puts("raise SIGINT for crash test");
            puts(
                "if there is no crash until process exit, there "
                "is no problem");
            raise(SIGINT);
            return NULL;
        },
        nullptr);
}

int Shell::getExitCode()
{
    int exitCode = 0;
    if (getenv("EXIT_CODE")) {
        exitCode = std::atoi(getenv("EXIT_CODE"));
    }
    return exitCode;
}

#if defined(STARFISH_ENABLE_TEST)
int Shell::runReplay(int argc, char* argv[])
{
    // Usage: ./Starfish replay <recording.jsonl> [--speed=<factor>]
    // [MiniBrowser options...]
    if (argc < 3) {
        printf(
            "Usage: ./Starfish replay <recording.jsonl> "
            "[--speed=<factor>] [--timeout=<sec>] ...\n");
        return 1;
    }

    float speedFactor = 1.0f;
    std::vector<const char*> extraArgs;

    for (int i = 3; i < argc; i++) {
        if (strstr(argv[i], "--speed=") == argv[i])
            speedFactor = std::atof(argv[i] + strlen("--speed="));
        else
            extraArgs.push_back(
                argv[i]); // forward to MiniBrowser (e.g. --timeout=)
    }

    // Pass the recording path via env var so MiniBrowser::createLWE can pick
    // it up after the WebContainer is ready.
    setenv("STARFISH_API_REPLAY", argv[2], 1);

    char speedBuf[32];
    snprintf(speedBuf, sizeof(speedBuf), "%.6f", (double)speedFactor);
    setenv("STARFISH_API_REPLAY_SPEED", speedBuf, 1);

    // Use about:blank as the initial URL; the replay will issue LoadURL itself.
    std::vector<const char*> replayArgv;
    replayArgv.push_back(argv[0]);
    replayArgv.push_back("about:blank");
    replayArgv.push_back("--disable-console");
    for (const char* arg : extraArgs)
        replayArgv.push_back(arg);
    replayArgv.push_back(nullptr);

    return runMiniBrowser((int)replayArgv.size() - 1,
                          const_cast<char**>(replayArgv.data()));
}
#endif

} // namespace StarfishShell

using namespace StarfishShell;

int main(int argc, char* argv[])
{
    Shell shell;
    return shell.run(argc, argv);
}
