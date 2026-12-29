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

#ifndef __StarfishXimConnection__
#define __StarfishXimConnection__

#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>

#include <functional>

namespace StarfishX11 {

// The input method and input context of one window. The input method server
// is another process that can exit or be replaced at any time. Xlib then
// frees both handles itself, so they are dropped here before anything uses
// them again, and opened again when a server is back.
//
// Header only: the engine library and the shells that own a window each
// compile it. Everything runs on the thread that reads the X events, inside
// XFilterEvent() for a server that goes away or comes back.
class XimConnection {
public:
    // Returns null when the input method cannot serve the window.
    using ContextFactory = std::function<XIC(XIM)>;

    XimConnection() = default;
    ~XimConnection()
    {
        close();
    }
    XimConnection(const XimConnection&) = delete;
    XimConnection& operator=(const XimConnection&) = delete;

    // The locale and its modifiers must be set before. Returns whether an
    // input context is there now; without a server one is made later.
    // `onLost` runs after the server went away with a context in use.
    bool open(Display* display, ContextFactory createContext,
              std::function<void()> onLost = nullptr)
    {
        m_display = display;
        m_createContext = std::move(createContext);
        m_onLost = std::move(onLost);
        addToErrorHandler();
        connect();
        if (!m_inputMethod) {
            waitForServer();
        }
        return m_context;
    }

    // Must run before the display is closed.
    void close()
    {
        if (!m_display) {
            return;
        }
        m_onLost = nullptr;
        noticeServerExit();
        stopWaiting();
        if (m_context) {
            XDestroyIC(m_context);
            m_context = nullptr;
        }
        if (m_inputMethod) {
            XCloseIM(m_inputMethod);
            m_inputMethod = nullptr;
        }
        // The errors of what was sent last still belong to the handler.
        XSync(m_display, False);
        removeFromErrorHandler();
        m_display = nullptr;
    }

    // Null while there is no server.
    XIC context() const
    {
        return m_context;
    }

    // Kept for the contexts made later.
    void setFocused(bool isFocused)
    {
        m_isFocused = isFocused;
        noticeServerExit();
        if (!m_context) {
            return;
        }
        if (isFocused) {
            XSetICFocus(m_context);
        } else {
            XUnsetICFocus(m_context);
        }
    }

    // Makes the input method let go of the composition in progress.
    void reset()
    {
        noticeServerExit();
        if (!m_context) {
            return;
        }
        if (char* text = XmbResetIC(m_context)) {
            XFree(text);
        }
    }

    // Stands in for XFilterEvent(). The context can be another one, or
    // gone, afterwards.
    bool filterEvent(XEvent& event)
    {
        if (event.type == KeyPress || event.type == KeyRelease) {
            noticeServerExit();
        }
        return XFilterEvent(&event, 0);
    }

private:
    // Xlib waits without a limit for the answer of the server to most
    // requests. The event that tells of its exit can be queued behind the
    // one being handled, so it is taken first, before anything is asked.
    void noticeServerExit()
    {
        if (!m_inputMethod) {
            return;
        }
        XSync(m_display, False);
        XEvent event;
        while (XCheckTypedEvent(m_display, DestroyNotify, &event)) {
            XFilterEvent(&event, 0);
        }
    }

    // A message sent between the exit of the server and the event that tells
    // of it goes to a window that is gone, and by default an X error ends the
    // process. The handler is one for the whole process, so it only takes
    // this error, on the displays of open connections, and leaves the others
    // to the handler that was there. It is removed with the last connection,
    // as the code it is in can be unloaded.
    struct ErrorHandler {
        XErrorHandler previous;
        XimConnection* first;
    };

    static ErrorHandler& errorHandler()
    {
        static ErrorHandler handler = { nullptr, nullptr };
        return handler;
    }

    static int handleError(Display* display, XErrorEvent* error)
    {
        ErrorHandler& handler = errorHandler();
        if (error->error_code == BadWindow &&
            error->request_code == X_SendEvent) {
            for (XimConnection* it = handler.first; it; it = it->m_next) {
                if (it->m_display == display) {
                    return 0;
                }
            }
        }
        return handler.previous ? handler.previous(display, error) : 0;
    }

    void addToErrorHandler()
    {
        ErrorHandler& handler = errorHandler();
        if (!handler.first) {
            handler.previous = XSetErrorHandler(handleError);
        }
        m_next = handler.first;
        handler.first = this;
    }

    void removeFromErrorHandler()
    {
        ErrorHandler& handler = errorHandler();
        XimConnection** link = &handler.first;
        while (*link != this) {
            link = &(*link)->m_next;
        }
        *link = m_next;
        m_next = nullptr;
        if (!handler.first) {
            XErrorHandler current = XSetErrorHandler(handler.previous);
            if (current != handleError) {
                // Someone else's by now.
                XSetErrorHandler(current);
            }
        }
    }

    void connect()
    {
        m_inputMethod = XOpenIM(m_display, nullptr, nullptr, nullptr);
        if (!m_inputMethod) {
            return;
        }
        XIMCallback destroyed = { reinterpret_cast<XPointer>(this),
                                  serverDestroyed };
        XSetIMValues(m_inputMethod, XNDestroyCallback, &destroyed, nullptr);
        m_context = m_createContext(m_inputMethod);
        if (!m_context) {
            // Kept open: it tells when this server is replaced by one that
            // may serve the window.
            return;
        }
        if (m_isFocused) {
            XSetICFocus(m_context);
        }
    }

    void waitForServer()
    {
        // Xlib calls back at once if a server is already there, so the
        // state is set first.
        m_isWaiting = true;
        if (!XRegisterIMInstantiateCallback(m_display, nullptr, nullptr,
                                            nullptr, serverStarted,
                                            reinterpret_cast<XPointer>(this))) {
            m_isWaiting = false;
        }
    }

    void stopWaiting()
    {
        if (m_isWaiting) {
            m_isWaiting = false;
            XUnregisterIMInstantiateCallback(m_display, nullptr, nullptr,
                                             nullptr, serverStarted,
                                             reinterpret_cast<XPointer>(this));
        }
    }

    static void serverStarted(Display*, XPointer data, XPointer)
    {
        auto& self = *reinterpret_cast<XimConnection*>(data);
        if (self.m_inputMethod) {
            return;
        }
        self.connect();
        if (self.m_inputMethod) {
            self.stopWaiting();
        }
    }

    static void serverDestroyed(XIM, XPointer data, XPointer)
    {
        auto& self = *reinterpret_cast<XimConnection*>(data);
        bool hadContext = self.m_context;
        // Xlib frees both when this returns.
        self.m_context = nullptr;
        self.m_inputMethod = nullptr;
        if (hadContext && self.m_onLost) {
            self.m_onLost();
        }
        self.waitForServer();
    }

    Display* m_display = nullptr;
    XIM m_inputMethod = nullptr;
    XIC m_context = nullptr;
    bool m_isFocused = false;
    bool m_isWaiting = false;
    XimConnection* m_next = nullptr;
    ContextFactory m_createContext;
    std::function<void()> m_onLost;
};

} // namespace StarfishX11

#endif
