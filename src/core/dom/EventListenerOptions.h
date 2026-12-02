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

#ifndef __StarfishEventListenerOptions__
#define __StarfishEventListenerOptions__

namespace Starfish {

class AbortSignal;

// https://dom.spec.whatwg.org/#dictdef-eventlisteneroptions
class EventListenerOptions {
public:
    STARFISH_MAKE_STACK_ALLOCATED()

    bool capture() const
    {
        return m_capture;
    }

    void setCapture(bool capture)
    {
        m_capture = capture;
    }

private:
    bool m_capture = false;
};

// https://dom.spec.whatwg.org/#dictdef-addeventlisteneroptions
class AddEventListenerOptions : public EventListenerOptions {
public:
    STARFISH_MAKE_STACK_ALLOCATED()

    // shortcut: an omitted passive is false; the default passive value for
    // touch and wheel listeners on Window, Document, html and body
    // (https://dom.spec.whatwg.org/#default-passive-value) is not applied.
    bool passive() const
    {
        return m_passive;
    }

    void setPassive(bool passive)
    {
        m_passive = passive;
    }

    bool once() const
    {
        return m_once;
    }

    void setOnce(bool once)
    {
        m_once = once;
    }

    // A plain pointer, null when absent: the generated dictionary binding
    // reads interface-typed members that way.
    AbortSignal* signal() const
    {
        return m_signal;
    }

    void setSignal(AbortSignal* signal)
    {
        m_signal = signal;
    }

private:
    bool m_passive = false;
    bool m_once = false;
    AbortSignal* m_signal = nullptr;
};

} // namespace Starfish

#endif
