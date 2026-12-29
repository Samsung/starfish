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

#include "browser/BrowserWindow.h"
#include "XimConnection.h"
#include "browser/x11/XimPreedit.h"

#include <X11/Xlib.h>
#include <X11/Xlocale.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <glib.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace StarfishShell {

namespace {

    // UnidentifiedKey for a key that is neither listed nor printable ASCII.
    LWE::KeyValue toKeyValue(KeySym keysym)
    {
        switch (keysym) {
        case XK_BackSpace:
            return LWE::KeyValue::BackspaceKey;
        case XK_Tab:
        case XK_KP_Tab:
        // Shift+Tab.
        case XK_ISO_Left_Tab:
            return LWE::KeyValue::TabKey;
        case XK_Return:
        case XK_KP_Enter:
            return LWE::KeyValue::EnterKey;
        case XK_Escape:
            return LWE::KeyValue::EscapeKey;
        case XK_Left:
        case XK_KP_Left:
            return LWE::KeyValue::ArrowLeftKey;
        case XK_Up:
        case XK_KP_Up:
            return LWE::KeyValue::ArrowUpKey;
        case XK_Right:
        case XK_KP_Right:
            return LWE::KeyValue::ArrowRightKey;
        case XK_Down:
        case XK_KP_Down:
            return LWE::KeyValue::ArrowDownKey;
        case XK_Delete:
        case XK_KP_Delete:
            return LWE::KeyValue::DeleteKey;
        case XK_Insert:
        case XK_KP_Insert:
            return LWE::KeyValue::InsertKey;
        case XK_Home:
        case XK_KP_Home:
            return LWE::KeyValue::HomeKey;
        case XK_End:
        case XK_KP_End:
            return LWE::KeyValue::EndKey;
        case XK_Page_Up:
        case XK_KP_Page_Up:
            return LWE::KeyValue::PageUpKey;
        case XK_Page_Down:
        case XK_KP_Page_Down:
            return LWE::KeyValue::PageDownKey;
        case XK_Shift_L:
            return LWE::KeyValue::ShiftLeftKey;
        case XK_Shift_R:
            return LWE::KeyValue::ShiftRightKey;
        case XK_Control_L:
        case XK_Control_R:
            return LWE::KeyValue::ControlLeftKey;
        case XK_Alt_L:
        case XK_Alt_R:
            return LWE::KeyValue::AltLeftKey;
        case XK_F1:
            return LWE::KeyValue::F1Key;
        case XK_F2:
            return LWE::KeyValue::F2Key;
        case XK_F3:
            return LWE::KeyValue::F3Key;
        case XK_F4:
            return LWE::KeyValue::F4Key;
        case XK_F5:
            return LWE::KeyValue::F5Key;
        case XK_F6:
            return LWE::KeyValue::F6Key;
        case XK_F7:
            return LWE::KeyValue::F7Key;
        case XK_F8:
            return LWE::KeyValue::F8Key;
        case XK_F9:
            return LWE::KeyValue::F9Key;
        case XK_F10:
            return LWE::KeyValue::F10Key;
        case XK_F11:
            return LWE::KeyValue::F11Key;
        case XK_F12:
            return LWE::KeyValue::F12Key;
        default:
            break;
        }
        if (keysym >= 0x20 && keysym <= 0x7e) {
            return static_cast<LWE::KeyValue>(keysym);
        }
        return LWE::KeyValue::UnidentifiedKey;
    }

    unsigned toModifiers(unsigned state)
    {
        unsigned modifiers = 0;
        if (state & ShiftMask) {
            modifiers |= BrowserWindow::ShiftModifier;
        }
        if (state & ControlMask) {
            modifiers |= BrowserWindow::ControlModifier;
        }
        if (state & Mod1Mask) {
            modifiers |= BrowserWindow::AltModifier;
        }
        return modifiers;
    }

    const int kOffScreenPosition = -20000;

    bool isPrintableASCII(KeySym keysym)
    {
        return keysym >= 0x20 && keysym <= 0x7e;
    }

} // namespace

namespace {

    class BrowserWindowX11 final : public BrowserWindow {
    public:
        explicit BrowserWindowX11(Client& client)
            : BrowserWindow(client)
        {
        }
        ~BrowserWindowX11() override;

        bool init(const char* title, unsigned width, unsigned height,
                  bool isVisible) override;
        // Keep the existing X11 EGL display selection.
        uintptr_t nativeDisplay() const override
        {
            return 0;
        }
        uintptr_t nativeHandle() const override
        {
            return m_window;
        }
        // Mesa's software EGL path on an X server without MIT-SHM, such as
        // a remote display, keeps the old surface height after the window
        // grows: everything below it stays blank (seen with Mesa 25.2).
        // A new surface presents at the new size; LWEWebViewX11 also makes
        // one on every resize. Limited to x64 builds, the development hosts
        // that show the shell on such servers; other targets keep the
        // surface that follows the window by itself.
#if defined(SHELL_X86_64)
        bool needsNewSurfaceOnResize() const override
        {
            return true;
        }
#endif
        void setInputMethodActive(bool isActive) override;
        void resetInputMethod() override;
        void stopEvents() override;

    private:
        struct EventSource;

        void dispatchPendingEvents();
        void handleKeyEvent(XEvent& event);

        Display* m_display = nullptr;
        ::Window m_window = 0;
        Atom m_wmDeleteWindow = 0;
        StarfishX11::XimConnection m_xim;
        // The composition text the input method asked to be drawn.
        std::wstring m_preedit;

        XIC createInputContext(XIM inputMethod);
        void inputMethodLost();
        static int preeditStarted(XIC, XPointer, XPointer);
        static void preeditDone(XIC, XPointer, XPointer);
        static void preeditDrawn(XIC, XPointer, XIMPreeditDrawCallbackStruct*);
        static void preeditCaretMoved(XIC, XPointer, XPointer);
        std::string preeditText() const;
        void reportPreedit();
        GSource* m_eventSource = nullptr;
    };

    // Runs dispatchPendingEvents() from the GLib main loop. Xlib reads ahead
    // while it waits for a reply, so events can sit in its queue with nothing
    // left to read on the connection; prepare() and check() look at the queue
    // as well as the descriptor.
    struct BrowserWindowX11::EventSource {
        GSource base;
        BrowserWindowX11* window;

        static gboolean prepare(GSource* source, gint* timeout)
        {
            *timeout = -1;
            return XPending(reinterpret_cast<EventSource*>(source)
                                ->window->m_display) > 0;
        }

        static gboolean check(GSource* source)
        {
            return XPending(reinterpret_cast<EventSource*>(source)
                                ->window->m_display) > 0;
        }

        static gboolean dispatch(GSource* source, GSourceFunc, gpointer)
        {
            reinterpret_cast<EventSource*>(source)
                ->window->dispatchPendingEvents();
            return G_SOURCE_CONTINUE;
        }

        static GSourceFuncs s_functions;
    };

    GSourceFuncs BrowserWindowX11::EventSource::s_functions = {
        EventSource::prepare,
        EventSource::check,
        EventSource::dispatch,
        nullptr,
        nullptr,
        nullptr,
    };

    BrowserWindowX11::~BrowserWindowX11()
    {
        stopEvents();
        m_xim.close();
        if (m_display) {
            if (m_window) {
                XDestroyWindow(m_display, m_window);
            }
            XCloseDisplay(m_display);
        }
    }

    bool BrowserWindowX11::init(const char* title, unsigned width,
                                unsigned height, bool isVisible)
    {
        // The input method follows the user's locale.
        if (!setlocale(LC_ALL, "")) {
            fprintf(stderr, "Browser: cannot set the system locale\n");
        }

        m_display = XOpenDisplay(nullptr);
        if (!m_display) {
            fprintf(stderr, "Browser: cannot open the X display\n");
            return false;
        }

        const char* modifiers = getenv("XMODIFIERS");
        if (!XSetLocaleModifiers(modifiers ? modifiers : "")) {
            fprintf(stderr, "Browser: cannot set the X locale modifiers\n");
        }

        int position = isVisible ? 0 : kOffScreenPosition;
        m_window = XCreateSimpleWindow(m_display, DefaultRootWindow(m_display),
                                       position, position, width, height, 0, 0,
                                       WhitePixel(m_display, 0));
        if (!isVisible) {
            // Keeps a window manager from moving the window back on screen.
            XSetWindowAttributes attributes = {};
            attributes.override_redirect = True;
            XChangeWindowAttributes(m_display, m_window, CWOverrideRedirect,
                                    &attributes);
        }
        m_width = width;
        m_height = height;
        XSelectInput(m_display, m_window,
                     StructureNotifyMask | ExposureMask | ButtonPressMask |
                         ButtonReleaseMask | PointerMotionMask | KeyPressMask |
                         KeyReleaseMask | FocusChangeMask);
        XStoreName(m_display, m_window, title);

        // Lets the window manager ask for a close instead of killing the
        // connection.
        m_wmDeleteWindow = XInternAtom(m_display, "WM_DELETE_WINDOW", False);
        Atom protocols[] = { m_wmDeleteWindow };
        XSetWMProtocols(m_display, m_window, protocols, 1);

        XMapWindow(m_display, m_window);

        m_xim.setFocused(m_isInputMethodActive);
        if (!m_xim.open(
                m_display,
                [this](XIM inputMethod) {
                    return createInputContext(inputMethod);
                },
                [this] { inputMethodLost(); })) {
            // Keys still work, as plain key events.
            fprintf(stderr, "Browser: no X input method\n");
        }
        XSync(m_display, False);

        m_eventSource =
            g_source_new(&EventSource::s_functions, sizeof(EventSource));
        reinterpret_cast<EventSource*>(m_eventSource)->window = this;
        g_source_add_unix_fd(
            m_eventSource, ConnectionNumber(m_display),
            static_cast<GIOCondition>(G_IO_IN | G_IO_HUP | G_IO_ERR));
        g_source_attach(m_eventSource, nullptr);
        return true;
    }

    XIC BrowserWindowX11::createInputContext(XIM inputMethod)
    {
        // The composition text is asked for, so that the page shows it and
        // the engine knows a composition is in progress.
        XIMCallback started = { reinterpret_cast<XPointer>(this),
                                reinterpret_cast<XIMProc>(preeditStarted) };
        XIMCallback done = { reinterpret_cast<XPointer>(this),
                             reinterpret_cast<XIMProc>(preeditDone) };
        XIMCallback drawn = { reinterpret_cast<XPointer>(this),
                              reinterpret_cast<XIMProc>(preeditDrawn) };
        XIMCallback caretMoved = { reinterpret_cast<XPointer>(this),
                                   reinterpret_cast<XIMProc>(
                                       preeditCaretMoved) };
        XVaNestedList preedit = XVaCreateNestedList(
            0, XNPreeditStartCallback, &started, XNPreeditDoneCallback, &done,
            XNPreeditDrawCallback, &drawn, XNPreeditCaretCallback, &caretMoved,
            nullptr);
        XIC context = XCreateIC(
            inputMethod, XNInputStyle, XIMPreeditCallbacks | XIMStatusNothing,
            XNClientWindow, m_window, XNFocusWindow, m_window,
            XNPreeditAttributes, preedit, nullptr);
        XFree(preedit);
        if (!context) {
            // An input method that only draws the composition itself.
            context = XCreateIC(
                inputMethod, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                XNClientWindow, m_window, XNFocusWindow, m_window, nullptr);
        }
        return context;
    }

    void BrowserWindowX11::inputMethodLost()
    {
        if (m_preedit.empty()) {
            return;
        }
        // Nobody is left to end the composition, so what the page shows
        // becomes its text.
        std::string text = preeditText();
        m_preedit.clear();
        m_client.textCommitted(text);
    }

    void BrowserWindowX11::stopEvents()
    {
        if (m_eventSource) {
            g_source_destroy(m_eventSource);
            g_source_unref(m_eventSource);
            m_eventSource = nullptr;
        }
    }

    void BrowserWindowX11::setInputMethodActive(bool isActive)
    {
        m_isInputMethodActive = isActive;
        m_xim.setFocused(isActive);
    }

    void BrowserWindowX11::resetInputMethod()
    {
        m_preedit.clear();
        m_xim.reset();
    }

    int BrowserWindowX11::preeditStarted(XIC, XPointer, XPointer)
    {
        // No limit on the length of the composition text.
        return -1;
    }

    void BrowserWindowX11::preeditDone(XIC, XPointer data, XPointer)
    {
        auto& self = *reinterpret_cast<BrowserWindowX11*>(data);
        self.m_preedit.clear();
        self.reportPreedit();
    }

    void BrowserWindowX11::preeditDrawn(XIC, XPointer data,
                                        XIMPreeditDrawCallbackStruct* draw)
    {
        auto& self = *reinterpret_cast<BrowserWindowX11*>(data);
        if (applyPreeditDraw(self.m_preedit, *draw)) {
            self.reportPreedit();
        }
    }

    void BrowserWindowX11::preeditCaretMoved(XIC, XPointer, XPointer)
    {
    }

    std::string BrowserWindowX11::preeditText() const
    {
        std::string text;
        size_t length = wcstombs(nullptr, m_preedit.c_str(), 0);
        if (length != static_cast<size_t>(-1)) {
            text.resize(length);
            wcstombs(&text[0], m_preedit.c_str(), length);
        }
        return text;
    }

    void BrowserWindowX11::reportPreedit()
    {
        m_client.textComposing(preeditText());
    }

    void BrowserWindowX11::dispatchPendingEvents()
    {
        // A window manager sends a stream of sizes while the window is
        // dragged; of those already queued only the last is reported, as
        // each resize lays out and paints the page again. It is reported
        // before any other event, which may depend on the new size. The
        // Expose events that come with each size are left out: the client
        // paints the whole window when it is resized.
        bool isResizePending = false;
        auto reportPendingResize = [&] {
            if (isResizePending) {
                isResizePending = false;
                m_client.windowResized(m_width, m_height);
            }
        };

        while (XPending(m_display)) {
            XEvent event;
            XNextEvent(m_display, &event);
            if (event.type == Expose && isResizePending) {
                continue;
            }
            if (event.type != ConfigureNotify) {
                reportPendingResize();
            }
            // The input method consumes the key events of a composition.
            if (m_xim.filterEvent(event)) {
                continue;
            }

            switch (event.type) {
            case ConfigureNotify: {
                unsigned width = event.xconfigure.width;
                unsigned height = event.xconfigure.height;
                // Also sent when the window only moves.
                if (width != m_width || height != m_height) {
                    m_width = width;
                    m_height = height;
                    isResizePending = true;
                }
                break;
            }
            case Expose:
                // The last of a run of Expose events carries count 0.
                if (!event.xexpose.count) {
                    m_client.windowExposed();
                }
                break;
            case MotionNotify:
                m_client.pointerMoved(event.xmotion.x, event.xmotion.y);
                break;
            case ButtonPress:
            case ButtonRelease:
                if (event.xbutton.button == Button1) {
                    m_client.pointerButtonChanged(event.xbutton.x,
                                                  event.xbutton.y,
                                                  event.type == ButtonPress);
                } else if (event.type == ButtonPress &&
                           (event.xbutton.button == Button4 ||
                            event.xbutton.button == Button5)) {
                    // X reports the wheel as buttons 4 (up) and 5 (down).
                    m_client.wheelScrolled(event.xbutton.x, event.xbutton.y,
                                           event.xbutton.button == Button4 ? -1
                                                                           : 1);
                }
                break;
            case KeyPress:
            case KeyRelease:
                handleKeyEvent(event);
                break;
            case FocusOut:
                m_client.windowLostFocus();
                break;
            case ClientMessage:
                if (static_cast<unsigned long>(event.xclient.data.l[0]) ==
                    m_wmDeleteWindow) {
                    m_client.windowCloseRequested();
                }
                break;
            default:
                break;
            }
        }
        reportPendingResize();
    }

    void BrowserWindowX11::handleKeyEvent(XEvent& event)
    {
        bool isPressed = event.type == KeyPress;
        char text[128];
        KeySym keysym = 0;
        int length =
            XLookupString(&event.xkey, text, sizeof(text), &keysym, nullptr);

        // Keys that produce no text never involve the input method, and
        // neither does a letter held with Control or Alt: that is a command,
        // for which X would report a control character.
        unsigned modifiers = toModifiers(event.xkey.state);
        LWE::KeyValue key = toKeyValue(keysym);
        if (key != LWE::KeyValue::UnidentifiedKey &&
            (!isPrintableASCII(keysym) ||
             (modifiers & (ControlModifier | AltModifier)))) {
            m_client.keyChanged(key, isPressed, modifiers);
            return;
        }

        // XmbLookupString is only defined for key presses.
        if (m_xim.context() && isPressed) {
            Status status = 0;
            length = XmbLookupString(m_xim.context(), &event.xkey, text,
                                     sizeof(text), &keysym, &status);
            if (status != XLookupChars && status != XLookupBoth) {
                return;
            }
        }
        if (length == 1 && isprint(static_cast<unsigned char>(text[0]))) {
            m_client.keyChanged(
                static_cast<LWE::KeyValue>(static_cast<unsigned char>(text[0])),
                isPressed, modifiers);
        } else if (length > 0 && isPressed &&
                   !iscntrl(static_cast<unsigned char>(text[0]))) {
            // Not a control character: that is a key this table does not
            // know, not text.
            m_client.textCommitted(std::string(text, length));
        }
    }

} // namespace

std::unique_ptr<BrowserWindow> BrowserWindow::create(Client& client)
{
    return std::unique_ptr<BrowserWindow>(new BrowserWindowX11(client));
}

} // namespace StarfishShell

#endif
