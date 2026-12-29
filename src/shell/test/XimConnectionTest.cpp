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

#if defined(STARFISH_SHELL_X11) || defined(STARFISH_SHELL_X11_WEBCONTAINER)

#include "gtest/gtest.h"

#include "LWEWebView.h"
#include "Window.h"
#if defined(SHELL_ENABLE_BROWSER)
#include "browser/BrowserWindow.h"
#endif

#include <algorithm>
#include <chrono>
#include <clocale>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <glib.h>
#include <memory>
#include <set>
#include <string>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

// After gtest: Xlib defines None, Bool and Status as macros.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "XimConnection.h"

namespace StarfishShell {

namespace {

    const char* const kServerName = "starfishtest";

    // The part of the XIM protocol ("The Input Method Protocol", X11R6)
    // that one input context needs. It runs in a process of its own, so that
    // a test can kill it the way an input method goes away. While a context
    // has the focus a press of `a` commits "xim" and a press of `c` starts a
    // composition of "comp"; other keys are left to the client.
    class XimServer {
    public:
        void run(const std::string& locale, int readyFd)
        {
            m_display = XOpenDisplay(nullptr);
            if (!m_display) {
                return;
            }
            XSetErrorHandler([](Display*, XErrorEvent*) { return 0; });
            m_locale = locale;
            m_protocol = XInternAtom(m_display, "_XIM_PROTOCOL", False);
            m_connect = XInternAtom(m_display, "_XIM_XCONNECT", False);
            m_locales = XInternAtom(m_display, "LOCALES", False);
            m_transport = XInternAtom(m_display, "TRANSPORT", False);
            m_data = XInternAtom(m_display, "_STARFISH_XIM_DATA", False);
            m_window = XCreateSimpleWindow(
                m_display, DefaultRootWindow(m_display), 0, 0, 1, 1, 0, 0, 0);
            Atom name = XInternAtom(
                m_display, (std::string("@server=") + kServerName).c_str(),
                False);
            XSetSelectionOwner(m_display, name, m_window, CurrentTime);
            // Clients that wait for a server watch this property.
            XChangeProperty(m_display, DefaultRootWindow(m_display),
                            XInternAtom(m_display, "XIM_SERVERS", False),
                            XA_ATOM, 32, PropModeReplace,
                            reinterpret_cast<unsigned char*>(&name), 1);
            XSync(m_display, False);
            if (write(readyFd, "r", 1) != 1) {
                return;
            }
            while (true) {
                XEvent event;
                XNextEvent(m_display, &event);
                if (event.type == SelectionRequest) {
                    answerSelection(event.xselectionrequest);
                } else if (event.type == ClientMessage) {
                    handleMessage(event.xclient);
                }
            }
        }

    private:
        enum Opcode : uint8_t {
            Connect = 1,
            ConnectReply = 2,
            Disconnect = 3,
            DisconnectReply = 4,
            Open = 30,
            OpenReply = 31,
            Close = 32,
            CloseReply = 33,
            SetEventMask = 37,
            EncodingNegotiation = 38,
            EncodingNegotiationReply = 39,
            QueryExtension = 40,
            QueryExtensionReply = 41,
            GetIMValues = 44,
            GetIMValuesReply = 45,
            CreateIC = 50,
            CreateICReply = 51,
            DestroyIC = 52,
            DestroyICReply = 53,
            SetICValues = 54,
            SetICValuesReply = 55,
            GetICValues = 56,
            GetICValuesReply = 57,
            SetICFocus = 58,
            UnsetICFocus = 59,
            ForwardEvent = 60,
            Sync = 61,
            SyncReply = 62,
            Commit = 63,
            ResetIC = 64,
            ResetICReply = 65,
            PreeditStart = 73,
            PreeditDraw = 75,
        };

        // Every client here runs on this machine, so its byte order is ours.
        struct Packet {
            std::vector<uint8_t> bytes;

            Packet& u16(uint16_t value)
            {
                return raw(&value, sizeof(value));
            }
            Packet& u32(uint32_t value)
            {
                return raw(&value, sizeof(value));
            }
            Packet& raw(const void* data, size_t size)
            {
                auto from = static_cast<const uint8_t*>(data);
                bytes.insert(bytes.end(), from, from + size);
                return *this;
            }
            Packet& text(const std::string& value)
            {
                return raw(value.data(), value.size());
            }
            Packet& pad()
            {
                bytes.resize((bytes.size() + 3) / 4 * 4);
                return *this;
            }
        };

        static uint16_t u16At(const std::vector<uint8_t>& bytes, size_t offset)
        {
            uint16_t value = 0;
            if (offset + sizeof(value) <= bytes.size()) {
                memcpy(&value, &bytes[offset], sizeof(value));
            }
            return value;
        }

        static void addAttribute(Packet& list, uint16_t id, uint16_t type,
                                 const std::string& name)
        {
            list.u16(id).u16(type).u16(name.size()).text(name).pad();
        }

        void answerSelection(const XSelectionRequestEvent& request)
        {
            std::string answer;
            if (request.target == m_locales) {
                answer = "@locale=" + m_locale + ",C,en,ko";
            } else if (request.target == m_transport) {
                answer = "@transport=X/";
            }
            XChangeProperty(
                m_display, request.requestor, request.property, request.target,
                8, PropModeReplace,
                reinterpret_cast<const unsigned char*>(answer.c_str()),
                answer.size());
            XEvent reply = {};
            reply.xselection.type = SelectionNotify;
            reply.xselection.requestor = request.requestor;
            reply.xselection.selection = request.selection;
            reply.xselection.target = request.target;
            reply.xselection.property = request.property;
            reply.xselection.time = request.time;
            XSendEvent(m_display, request.requestor, False, NoEventMask,
                       &reply);
            XFlush(m_display);
        }

        void handleMessage(const XClientMessageEvent& message)
        {
            if (message.message_type == m_connect) {
                m_client = message.data.l[0];
                XEvent reply = {};
                reply.xclient.type = ClientMessage;
                reply.xclient.window = m_client;
                reply.xclient.message_type = m_connect;
                reply.xclient.format = 32;
                // Version 0.0: messages of up to 20 bytes, longer data in a
                // property.
                reply.xclient.data.l[0] = m_window;
                reply.xclient.data.l[3] = 20;
                XSendEvent(m_display, m_client, False, NoEventMask, &reply);
                XFlush(m_display);
                return;
            }
            if (message.message_type != m_protocol) {
                return;
            }
            std::vector<uint8_t> bytes;
            if (message.format == 8) {
                bytes.assign(message.data.b, message.data.b + 20);
            } else {
                Atom type = 0;
                int format = 0;
                unsigned long count = 0;
                unsigned long left = 0;
                unsigned char* data = nullptr;
                XGetWindowProperty(m_display, m_window, message.data.l[1], 0,
                                   message.data.l[0], True, AnyPropertyType,
                                   &type, &format, &count, &left, &data);
                bytes.assign(data, data + count);
                XFree(data);
            }
            // One property can hold several packets.
            size_t offset = 0;
            while (offset + 4 <= bytes.size() && bytes[offset]) {
                size_t size = u16At(bytes, offset + 2) * 4;
                size_t end = std::min(bytes.size(), offset + 4 + size);
                handlePacket(bytes[offset],
                             std::vector<uint8_t>(bytes.begin() + offset + 4,
                                                  bytes.begin() + end));
                offset = end;
            }
        }

        void send(Opcode opcode, Packet body)
        {
            body.pad();
            Packet packet;
            packet.bytes = { opcode, 0 };
            packet.u16(body.bytes.size() / 4);
            packet.raw(body.bytes.data(), body.bytes.size());

            XEvent event = {};
            event.xclient.type = ClientMessage;
            event.xclient.window = m_client;
            event.xclient.message_type = m_protocol;
            if (packet.bytes.size() <= 20) {
                event.xclient.format = 8;
                memcpy(event.xclient.data.b, packet.bytes.data(),
                       packet.bytes.size());
            } else {
                XChangeProperty(m_display, m_client, m_data, XA_STRING, 8,
                                PropModeAppend, packet.bytes.data(),
                                packet.bytes.size());
                event.xclient.format = 32;
                event.xclient.data.l[0] = packet.bytes.size();
                event.xclient.data.l[1] = m_data;
            }
            XSendEvent(m_display, m_client, False, NoEventMask, &event);
            XFlush(m_display);
        }

        Packet ids(uint16_t im, uint16_t ic) const
        {
            Packet packet;
            packet.u16(im).u16(ic);
            return packet;
        }

        void handlePacket(uint8_t opcode, const std::vector<uint8_t>& body)
        {
            uint16_t im = 1;
            uint16_t ic = 1;
            switch (opcode) {
            case Connect:
                send(ConnectReply, Packet().u16(1).u16(0));
                break;
            case Open: {
                Packet imList;
                addAttribute(imList, 0, 10, "queryInputStyle");
                Packet icList;
                addAttribute(icList, 0, 3, "inputStyle");
                addAttribute(icList, 1, 5, "clientWindow");
                addAttribute(icList, 2, 5, "focusWindow");
                addAttribute(icList, 3, 3, "filterEvents");
                addAttribute(icList, 4, 0x7fff, "preeditAttributes");
                addAttribute(icList, 5, 0x7fff, "statusAttributes");
                addAttribute(icList, 6, 0, "separatorofNestedList");
                Packet reply;
                reply.u16(im).u16(imList.bytes.size());
                reply.raw(imList.bytes.data(), imList.bytes.size());
                reply.u16(icList.bytes.size()).u16(0);
                reply.raw(icList.bytes.data(), icList.bytes.size());
                send(OpenReply, reply);
                break;
            }
            case QueryExtension:
                send(QueryExtensionReply, Packet().u16(im).u16(0));
                break;
            case EncodingNegotiation:
                // -1: the default encoding, compound text.
                send(EncodingNegotiationReply,
                     Packet().u16(im).u16(0).u16(0xffff).u16(0));
                break;
            case GetIMValues: {
                Packet styles;
                styles.u16(2).u16(0);
                styles.u32(XIMPreeditCallbacks | XIMStatusNothing);
                styles.u32(XIMPreeditNothing | XIMStatusNothing);
                Packet reply;
                reply.u16(im).u16(styles.bytes.size() + 4);
                reply.u16(0).u16(styles.bytes.size());
                reply.raw(styles.bytes.data(), styles.bytes.size());
                send(GetIMValuesReply, reply);
                break;
            }
            case CreateIC:
                m_hasFocus = false;
                send(CreateICReply, ids(im, ic));
                send(SetEventMask, ids(im, ic).u32(KeyPressMask).u32(0));
                break;
            case GetICValues:
                send(GetICValuesReply, ids(im, ic).u16(0).u16(0));
                break;
            case SetICValues:
                send(SetICValuesReply, ids(im, ic));
                break;
            case SetICFocus:
                m_hasFocus = true;
                break;
            case UnsetICFocus:
                m_hasFocus = false;
                break;
            case ForwardEvent:
                handleKey(body);
                break;
            case Sync:
                send(SyncReply, ids(im, ic));
                break;
            case ResetIC:
                send(ResetICReply, ids(im, ic).u16(0).u16(0));
                break;
            case DestroyIC:
                send(DestroyICReply, ids(im, ic));
                break;
            case Close:
                send(CloseReply, Packet().u16(im).u16(0));
                break;
            case Disconnect:
                send(DisconnectReply, Packet());
                break;
            default:
                break;
            }
        }

        // The IDs, a flag and a serial number, then the 32 bytes of the
        // event as they are on the wire: its type and key code come first.
        void handleKey(const std::vector<uint8_t>& body)
        {
            if (body.size() < 40) {
                return;
            }
            KeySym key = keySymOf(body[9]);
            if (m_hasFocus && key == XK_a) {
                // 2: characters, no key symbol.
                send(Commit, ids(1, 1).u16(2).u16(3).text("xim"));
            } else if (m_hasFocus && key == XK_c) {
                send(PreeditStart, ids(1, 1));
                Packet draw = ids(1, 1);
                // The caret, the changed range, no status bits, the text.
                draw.u32(4).u32(0).u32(0).u32(0).u16(4).text("comp").pad();
                draw.u16(16).u16(0);
                for (int i = 0; i < 4; i++) {
                    draw.u32(XIMUnderline);
                }
                send(PreeditDraw, draw);
            } else {
                Packet same;
                same.raw(body.data(), body.size());
                // Not synchronous.
                same.bytes[4] = 0;
                send(ForwardEvent, same);
            }
            if (u16At(body, 4) & 1) {
                send(SyncReply, ids(1, 1));
            }
        }

        KeySym keySymOf(uint8_t keycode)
        {
            XKeyEvent event = {};
            event.display = m_display;
            event.keycode = keycode;
            return XLookupKeysym(&event, 0);
        }

        Display* m_display = nullptr;
        std::string m_locale;
        ::Window m_window = 0;
        ::Window m_client = 0;
        bool m_hasFocus = false;
        Atom m_protocol = 0;
        Atom m_connect = 0;
        Atom m_locales = 0;
        Atom m_transport = 0;
        Atom m_data = 0;
    };

    class ShellXimTest : public ::testing::Test {
    protected:
        void SetUp() override
        {
            const char* modifiers = getenv("XMODIFIERS");
            m_hadModifiers = modifiers;
            m_oldModifiers = modifiers ? modifiers : "";
            setenv("XMODIFIERS", (std::string("@im=") + kServerName).c_str(),
                   1);
            m_oldLocale = setlocale(LC_ALL, nullptr);
            setlocale(LC_ALL, "");
        }

        void TearDown() override
        {
            stopServer();
            setlocale(LC_ALL, m_oldLocale.c_str());
            if (m_hadModifiers) {
                setenv("XMODIFIERS", m_oldModifiers.c_str(), 1);
            } else {
                unsetenv("XMODIFIERS");
            }
        }

        void startServer()
        {
            int ready[2];
            ASSERT_EQ(0, pipe(ready));
            std::string locale = setlocale(LC_CTYPE, nullptr);
            m_server = fork();
            ASSERT_NE(-1, m_server);
            if (!m_server) {
                prctl(PR_SET_PDEATHSIG, SIGKILL);
                close(ready[0]);
                XimServer().run(locale, ready[1]);
                _exit(1);
            }
            close(ready[1]);
            char byte;
            EXPECT_EQ(1, read(ready[0], &byte, 1));
            close(ready[0]);
        }

        void stopServer()
        {
            if (m_server > 0) {
                kill(m_server, SIGKILL);
                waitpid(m_server, nullptr, 0);
                m_server = 0;
            }
        }

        // Runs `step` until `isDone`, for at most 5 seconds.
        static bool waitUntil(const std::function<void()>& step,
                              const std::function<bool()>& isDone)
        {
            auto end =
                std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!isDone()) {
                if (std::chrono::steady_clock::now() > end) {
                    return false;
                }
                step();
                usleep(2000);
            }
            return true;
        }

        static void pressKey(Display* display, ::Window window, KeySym key)
        {
            XEvent event = {};
            event.xkey.type = KeyPress;
            event.xkey.display = display;
            event.xkey.window = window;
            event.xkey.root = DefaultRootWindow(display);
            event.xkey.same_screen = True;
            event.xkey.keycode = XKeysymToKeycode(display, key);
            XSendEvent(display, window, False, KeyPressMask, &event);
            XFlush(display);
        }

    private:
        pid_t m_server = 0;
        bool m_hadModifiers = false;
        std::string m_oldModifiers;
        std::string m_oldLocale;
    };

} // namespace

class ShellXimConnectionTest : public ShellXimTest {
protected:
    void SetUp() override
    {
        ShellXimTest::SetUp();
        m_display = XOpenDisplay(nullptr);
        ASSERT_TRUE(m_display);
        XSetLocaleModifiers(getenv("XMODIFIERS"));
        m_window = XCreateSimpleWindow(m_display, DefaultRootWindow(m_display),
                                       0, 0, 10, 10, 0, 0, 0);
        XSelectInput(m_display, m_window, KeyPressMask);
    }

    void TearDown() override
    {
        m_connection.close();
        if (m_display) {
            XCloseDisplay(m_display);
        }
        ShellXimTest::TearDown();
    }

    bool open()
    {
        return m_connection.open(
            m_display,
            [this](XIM inputMethod) {
                return XCreateIC(inputMethod, XNInputStyle,
                                 XIMPreeditNothing | XIMStatusNothing,
                                 XNClientWindow, m_window, XNFocusWindow,
                                 m_window, nullptr);
            },
            [this] { m_lostCount++; });
    }

    void dispatch()
    {
        while (XPending(m_display)) {
            XEvent event;
            XNextEvent(m_display, &event);
            if (m_connection.filterEvent(event) || event.type != KeyPress) {
                continue;
            }
            char text[32];
            KeySym key = 0;
            Status status = 0;
            int length =
                m_connection.context()
                    ? XmbLookupString(m_connection.context(), &event.xkey, text,
                                      sizeof(text), &key, &status)
                    : XLookupString(&event.xkey, text, sizeof(text), &key,
                                    nullptr);
            m_text.append(text, length);
        }
    }

    bool waitFor(const std::function<bool()>& isDone)
    {
        return waitUntil([this] { dispatch(); }, isDone);
    }

    bool types(KeySym key, const std::string& expected)
    {
        m_text.clear();
        pressKey(m_display, m_window, key);
        return waitFor([&] { return m_text == expected; });
    }

    Display* m_display = nullptr;
    ::Window m_window = 0;
    StarfishX11::XimConnection m_connection;
    std::string m_text;
    int m_lostCount = 0;
};

TEST_F(ShellXimConnectionTest, FollowsServerThatIsReplaced)
{
    startServer();
    m_connection.setFocused(true);
    ASSERT_TRUE(open());
    EXPECT_TRUE(types(XK_a, "xim"));

    // More than once: each loss has to wait for the next server again.
    for (int i = 1; i <= 3; i++) {
        stopServer();
        ASSERT_TRUE(waitFor([this] { return !m_connection.context(); }));
        EXPECT_EQ(i, m_lostCount);
        // On handles that Xlib has freed, these crash.
        m_connection.setFocused(false);
        m_connection.setFocused(true);
        EXPECT_TRUE(types(XK_a, "a"));

        startServer();
        ASSERT_TRUE(waitFor([this] { return m_connection.context(); }));
        // The server only converts for a context with the focus.
        EXPECT_TRUE(types(XK_a, "xim"));
    }
}

TEST_F(ShellXimConnectionTest, FollowsServerReplacedBeforeItIsNoticed)
{
    startServer();
    m_connection.setFocused(true);
    ASSERT_TRUE(open());
    stopServer();
    startServer();
    ASSERT_TRUE(waitFor([this] { return m_lostCount == 1; }));
    ASSERT_TRUE(waitFor([this] { return m_connection.context(); }));
    EXPECT_TRUE(types(XK_a, "xim"));
}

// Xlib learns of the exit from an event that is not dispatched yet, and
// would wait for an answer that never comes.
TEST_F(ShellXimConnectionTest, SurvivesRequestToServerThatExited)
{
    for (auto request : std::vector<std::function<void()>>{
             [this] { m_connection.setFocused(true); },
             [this] { m_connection.reset(); },
             [this] { m_connection.close(); } }) {
        startServer();
        ASSERT_TRUE(open());
        stopServer();
        request();
        EXPECT_FALSE(m_connection.context());
        m_connection.close();
    }
}

TEST_F(ShellXimConnectionTest, TypesKeyPressedBeforeServerExits)
{
    startServer();
    m_connection.setFocused(true);
    ASSERT_TRUE(open());
    pressKey(m_display, m_window, XK_a);
    XSync(m_display, False);
    stopServer();
    // The key comes first in the queue, the exit after it.
    EXPECT_TRUE(waitFor([this] { return m_text == "a"; }));
}

TEST_F(ShellXimConnectionTest, LeavesOtherErrorsToPreviousHandler)
{
    static int s_errorCount;
    s_errorCount = 0;
    XErrorHandler ours = [](Display*, XErrorEvent*) {
        s_errorCount++;
        return 0;
    };
    XErrorHandler original = XSetErrorHandler(ours);
    EXPECT_FALSE(open());

    // The same request on a window that is gone, then another request.
    ::Window gone = XCreateSimpleWindow(m_display, DefaultRootWindow(m_display),
                                        0, 0, 1, 1, 0, 0, 0);
    XDestroyWindow(m_display, gone);
    pressKey(m_display, gone, XK_a);
    XSync(m_display, False);
    EXPECT_EQ(0, s_errorCount);
    XMapWindow(m_display, gone);
    XSync(m_display, False);
    EXPECT_EQ(1, s_errorCount);

    // Errors on the display of someone else are not ours to take.
    Display* other = XOpenDisplay(nullptr);
    ASSERT_TRUE(other);
    pressKey(other, gone, XK_a);
    XSync(other, False);
    EXPECT_EQ(2, s_errorCount);
    XCloseDisplay(other);

    m_connection.close();
    EXPECT_EQ(ours, XSetErrorHandler(original));
}

TEST_F(ShellXimConnectionTest, ConnectsToServerStartedLater)
{
    m_connection.setFocused(true);
    EXPECT_FALSE(open());
    EXPECT_TRUE(types(XK_a, "a"));
    startServer();
    ASSERT_TRUE(waitFor([this] { return m_connection.context(); }));
    EXPECT_TRUE(types(XK_a, "xim"));
    EXPECT_EQ(0, m_lostCount);
}

TEST_F(ShellXimConnectionTest, KeepsLostFocusForNextServer)
{
    startServer();
    m_connection.setFocused(true);
    ASSERT_TRUE(open());
    stopServer();
    ASSERT_TRUE(waitFor([this] { return !m_connection.context(); }));
    m_connection.setFocused(false);
    startServer();
    ASSERT_TRUE(waitFor([this] { return m_connection.context(); }));
    EXPECT_TRUE(types(XK_a, "a"));
}

TEST_F(ShellXimConnectionTest, StopsWaitingWhenClosed)
{
    EXPECT_FALSE(open());
    m_connection.close();
    startServer();
    EXPECT_TRUE(types(XK_a, "a"));
    EXPECT_FALSE(m_connection.context());
}

#if defined(SHELL_ENABLE_BROWSER)

// The browser window, without a browser behind it.
class ShellXimBrowserWindowTest : public ShellXimTest,
                                  public BrowserWindow::Client {
protected:
    void SetUp() override
    {
        ShellXimTest::SetUp();
        startServer();
        m_window = BrowserWindow::create(*this);
        ASSERT_TRUE(m_window->init("XimTest", 100, 100, false));
        m_display = XOpenDisplay(nullptr);
        ASSERT_TRUE(m_display);
    }

    void TearDown() override
    {
        m_window = nullptr;
        if (m_display) {
            XCloseDisplay(m_display);
        }
        ShellXimTest::TearDown();
    }

    void windowResized(unsigned, unsigned) override
    {
    }
    void windowExposed() override
    {
    }
    void windowCloseRequested() override
    {
    }
    void windowLostFocus() override
    {
    }
    void pointerMoved(int, int) override
    {
    }
    void pointerButtonChanged(int, int, bool) override
    {
    }
    void wheelScrolled(int, int, int) override
    {
    }
    void keyChanged(LWE::KeyValue key, bool, unsigned) override
    {
        m_log += "key:" + std::string(1, static_cast<char>(key)) + ";";
    }
    void textCommitted(const std::string& text) override
    {
        m_log += "commit:" + text + ";";
    }
    void textComposing(const std::string& text) override
    {
        m_log += "compose:" + text + ";";
    }

    bool waitForLog(const std::string& expected)
    {
        bool isDone =
            waitUntil([] { g_main_context_iteration(nullptr, FALSE); },
                      [&] { return m_log == expected; });
        EXPECT_EQ(expected, m_log);
        m_log.clear();
        return isDone;
    }

    void press(KeySym key)
    {
        pressKey(m_display, m_window->nativeHandle(), key);
    }

    std::unique_ptr<BrowserWindow> m_window;
    Display* m_display = nullptr;
    std::string m_log;
};

TEST_F(ShellXimBrowserWindowTest, KeepsCompositionOfServerThatExits)
{
    press(XK_c);
    ASSERT_TRUE(waitForLog("compose:comp;"));
    stopServer();
    ASSERT_TRUE(waitForLog("commit:comp;"));

    // On handles that Xlib has freed, these crash.
    m_window->resetInputMethod();
    m_window->setInputMethodActive(false);
    m_window->setInputMethodActive(true);
    press(XK_a);
    ASSERT_TRUE(waitForLog("key:a;"));

    startServer();
    // Nothing reports the new connection, so type until it is used.
    EXPECT_TRUE(waitUntil(
        [this] {
            m_log.clear();
            press(XK_a);
            for (int i = 0; i < 20 && m_log.empty(); i++) {
                g_main_context_iteration(nullptr, FALSE);
                usleep(2000);
            }
        },
        [this] { return m_log == "commit:xim;"; }));
}

#endif

#if defined(STARFISH_SHELL_X11)

// The window that the engine makes for a view of the plain shell.
class ShellXimWebViewTest : public ShellXimTest {
protected:
    static std::set<::Window> topLevelWindows(Display* display)
    {
        ::Window root = 0;
        ::Window parent = 0;
        ::Window* children = nullptr;
        unsigned count = 0;
        XQueryTree(display, DefaultRootWindow(display), &root, &parent,
                   &children, &count);
        std::set<::Window> windows(children, children + count);
        XFree(children);
        return windows;
    }

    // Those that show a page: input methods add small helper windows.
    static ::Window findViewWindow(Display* display,
                                   const std::set<::Window>& before)
    {
        for (::Window window : topLevelWindows(display)) {
            XWindowAttributes attributes;
            if (!before.count(window) &&
                XGetWindowAttributes(display, window, &attributes) &&
                attributes.width == 320 && attributes.height == 240) {
                return window;
            }
        }
        return 0;
    }
};

TEST_F(ShellXimWebViewTest, FollowsServerThatIsReplaced)
{
    startServer();
    LWE::LWE::Initialize("/tmp/starfish_storage/");
    // Only for its app loop; the view creates its own X window.
    Window* window = Window::create();
    window->setInitHint(HINT_VISIBLE, 0);
    window->init("Starfish", 200, 100);
    Display* display = XOpenDisplay(nullptr);
    ASSERT_TRUE(display);
    std::set<::Window> before = topLevelWindows(display);
    LWE::WebView* view = LWE::WebView::Create(nullptr, 0, 0, 320, 240, 1,
                                              "serif", "ko-KR", "Asia/Seoul");
    ASSERT_TRUE(view);
    ::Window viewWindow = findViewWindow(display, before);
    ASSERT_TRUE(viewWindow);
    view->LoadData("<textarea id=t></textarea>");
    window->appLoop()->start(1);

    auto typed = [&](const char* expected) {
        view->EvaluateJavaScript("t.blur(); t.value = ''; t.focus()");
        pressKey(display, viewWindow, XK_a);
        window->appLoop()->start(1);
        EXPECT_EQ(expected, view->EvaluateJavaScript("t.value"));
    };
    typed("xim");
    stopServer();
    window->appLoop()->start(1);
    // On handles that Xlib has freed, moving the focus crashes.
    typed("a");
    startServer();
    window->appLoop()->start(1);
    typed("xim");

    view->Destroy();
    XCloseDisplay(display);
    delete window;
    LWE::LWE::Finalize();
}

#endif

} // namespace StarfishShell

#endif
