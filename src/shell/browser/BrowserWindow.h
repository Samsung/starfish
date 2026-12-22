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

#ifndef __StarfishShellBrowserWindow__
#define __StarfishShellBrowserWindow__

#include "PlatformIntegrationData.h"

#include <cstdint>
#include <memory>
#include <string>

namespace StarfishShell {

// Owns the native window and translates platform events into Client calls.
class BrowserWindow {
public:
    enum Modifier : unsigned {
        ShiftModifier = 1 << 0,
        ControlModifier = 1 << 1,
        AltModifier = 1 << 2,
    };

    // Positions are in window pixels, origin at the top left.
    class Client {
    public:
        virtual ~Client() = default;
        // Also draws the whole window again: a window may leave out the
        // exposures that come with a resize.
        virtual void windowResized(unsigned width, unsigned height) = 0;
        // The window content was lost and must be drawn again.
        virtual void windowExposed() = 0;
        virtual void windowCloseRequested() = 0;
        // Keys go to another window from now on.
        virtual void windowLostFocus() = 0;
        virtual void pointerMoved(int x, int y) = 0;
        // The primary button.
        virtual void pointerButtonChanged(int x, int y, bool isPressed) = 0;
        // `delta` is -1 for one step up, 1 for one step down.
        virtual void wheelScrolled(int x, int y, int delta) = 0;
        // `modifiers` are the Modifier bits held with the key. A letter
        // typed with Control or Alt arrives as its unmodified key.
        virtual void keyChanged(LWE::KeyValue key, bool isPressed,
                                unsigned modifiers) = 0;
        // Text from the input method that no single key stands for.
        virtual void textCommitted(const std::string& text) = 0;
        // The text of the composition in progress; empty when it is gone.
        virtual void textComposing(const std::string& text) = 0;
    };

    // The client must outlive the window.
    static std::unique_ptr<BrowserWindow> create(Client& client);
    virtual ~BrowserWindow() = default;

    virtual bool init(const char* title, unsigned width, unsigned height,
                      bool isVisible) = 0;

    virtual uintptr_t nativeDisplay() const = 0;
    virtual uintptr_t nativeHandle() const = 0;
    // Whether an EGL surface made for the window keeps presenting at its
    // old size after the window is resized, so that a new one is needed.
    virtual bool needsNewSurfaceOnResize() const
    {
        return false;
    }

    unsigned width() const
    {
        return m_width;
    }
    unsigned height() const
    {
        return m_height;
    }

    virtual void setInputMethodActive(bool isActive) = 0;
    // Makes the input method let go of the composition in progress. It
    // may still commit that text afterwards.
    virtual void resetInputMethod()
    {
    }
    bool isInputMethodActive() const
    {
        return m_isInputMethodActive;
    }

    // No event reaches the client after this.
    virtual void stopEvents() = 0;

protected:
    explicit BrowserWindow(Client& client)
        : m_client(client)
    {
    }

    Client& m_client;
    unsigned m_width = 0;
    unsigned m_height = 0;
    bool m_isInputMethodActive = true;
};

} // namespace StarfishShell

#endif
