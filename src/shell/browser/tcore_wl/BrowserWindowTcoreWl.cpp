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
#include "TcoreWlKey.h"

#include <tizen_core_imf.h>
#include <tizen_core_wl.h>

#include <cstdio>
#include <cstdlib>

namespace StarfishShell {
namespace {

    class BrowserWindowTcoreWl final : public BrowserWindow {
    public:
        explicit BrowserWindowTcoreWl(Client& client)
            : BrowserWindow(client)
        {
            m_isInputMethodActive = false;
        }

        ~BrowserWindowTcoreWl() override;

        bool init(const char* title, unsigned width, unsigned height,
                  bool isVisible) override;
        uintptr_t nativeDisplay() const override
        {
            return m_nativeDisplay;
        }
        uintptr_t nativeHandle() const override
        {
            return m_nativeWindow;
        }
        void setInputMethodActive(bool isActive) override;
        void resetInputMethod() override;
        void stopEvents() override;

    private:
        static void eventCallback(void* event, tizen_core_wl_event_type_e type,
                                  void* data);
        void handleEvent(void* event, tizen_core_wl_event_type_e type);
        void handleKey(tizen_core_wl_event_input_base_h event, bool isPressed);
        void resize();
        void initInputMethod();
        void updateInputMethod();

        bool m_initialized = false;
        bool m_connected = false;
        bool m_hasFocus = false;
        bool m_inputMethodFocused = false;
        tizen_core_wl_display_h m_display = nullptr;
        tizen_core_wl_window_h m_window = nullptr;
        tizen_core_wl_egl_window_h m_eglWindow = nullptr;
        tizen_core_event_h m_events = nullptr;
        tizen_core_imf_context_h m_inputMethod = nullptr;
        uintptr_t m_nativeDisplay = 0;
        uintptr_t m_nativeWindow = 0;

        static constexpr tizen_core_wl_event_type_e kEvents[] = {
            TIZEN_CORE_WL_EVENT_WINDOW_CONFIGURE,
            TIZEN_CORE_WL_EVENT_WINDOW_DESTROY,
            TIZEN_CORE_WL_EVENT_FOCUS_IN,
            TIZEN_CORE_WL_EVENT_FOCUS_OUT,
            TIZEN_CORE_WL_EVENT_MOUSE_MOVE,
            TIZEN_CORE_WL_EVENT_MOUSE_BUTTON_DOWN,
            TIZEN_CORE_WL_EVENT_MOUSE_BUTTON_UP,
            TIZEN_CORE_WL_EVENT_MOUSE_WHEEL,
            TIZEN_CORE_WL_EVENT_KEY_DOWN,
            TIZEN_CORE_WL_EVENT_KEY_UP,
        };
        tizen_core_wl_event_listener_h
            m_listeners[sizeof(kEvents) / sizeof(*kEvents)] = {};
    };

    constexpr tizen_core_wl_event_type_e BrowserWindowTcoreWl::kEvents[];

    BrowserWindowTcoreWl::~BrowserWindowTcoreWl()
    {
        stopEvents();
        if (m_inputMethod) {
            tizen_core_imf_context_set_client_window(m_inputMethod, nullptr);
            tizen_core_imf_context_destroy(m_inputMethod);
            tizen_core_imf_shutdown();
        }
        if (m_eglWindow) {
            tizen_core_wl_egl_window_destroy(m_eglWindow);
        }
        if (m_window) {
            tizen_core_wl_window_destroy(m_window);
        }
        if (m_connected) {
            tizen_core_wl_display_disconnect(m_display);
        }
        if (m_display) {
            tizen_core_wl_display_destroy(m_display);
        }
        if (m_initialized) {
            tizen_core_wl_shutdown();
        }
    }

    bool BrowserWindowTcoreWl::init(const char* title, unsigned width,
                                    unsigned height, bool isVisible)
    {
        // A hidden Wayland surface cannot be relied on to receive frame events.
        if (!isVisible) {
            fprintf(stderr,
                    "Browser: --hide-window is unavailable on tcore_wl\n");
            return false;
        }
        if (tizen_core_wl_init() != TIZEN_CORE_WL_ERROR_NONE) {
            fprintf(stderr, "Browser: cannot initialize Tizen Core Wayland\n");
            return false;
        }
        m_initialized = true;

        if (tizen_core_wl_display_create(&m_display) !=
                TIZEN_CORE_WL_ERROR_NONE ||
            tizen_core_wl_display_connect(m_display, nullptr) !=
                TIZEN_CORE_WL_ERROR_NONE) {
            fprintf(stderr, "Browser: cannot connect to the Wayland display\n");
            return false;
        }
        m_connected = true;

        if (tizen_core_wl_create_window(m_display, nullptr, 0, 0, width, height,
                                        &m_window) !=
            TIZEN_CORE_WL_ERROR_NONE) {
            fprintf(stderr, "Browser: cannot create the Wayland window\n");
            return false;
        }
        tizen_core_wl_window_set_title(m_window, title);
        tizen_core_wl_window_set_type(m_window,
                                      TIZEN_CORE_WL_WINDOW_TYPE_TOPLEVEL);
        if (tizen_core_wl_create_egl_window(m_window, width, height,
                                            &m_eglWindow) !=
            TIZEN_CORE_WL_ERROR_NONE) {
            fprintf(stderr, "Browser: cannot create the Wayland EGL window\n");
            return false;
        }

        tizen_core_wl_native_display_h display = nullptr;
        tizen_core_wl_native_egl_window_h window = nullptr;
        if (tizen_core_wl_display_get_native_display(m_display, &display) !=
                TIZEN_CORE_WL_ERROR_NONE ||
            tizen_core_wl_egl_window_get_native_egl_window(
                m_eglWindow, &window) != TIZEN_CORE_WL_ERROR_NONE ||
            !display || !window) {
            fprintf(stderr, "Browser: cannot get native Wayland EGL handles\n");
            return false;
        }
        m_nativeDisplay = reinterpret_cast<uintptr_t>(display);
        m_nativeWindow = reinterpret_cast<uintptr_t>(window);
        m_width = width;
        m_height = height;

        tizen_core_wl_display_get_event(m_display, &m_events);
        if (!m_events) {
            fprintf(stderr, "Browser: cannot get Wayland event source\n");
            return false;
        }
        for (size_t i = 0; i < sizeof(kEvents) / sizeof(*kEvents); ++i) {
            if (tizen_core_wl_event_add_listener(
                    m_events, kEvents[i], eventCallback, this,
                    &m_listeners[i]) != TIZEN_CORE_WL_ERROR_NONE) {
                fprintf(stderr,
                        "Browser: cannot register Wayland event listener\n");
                return false;
            }
        }
        initInputMethod();
        tizen_core_wl_window_set_title(m_window, title);
        tizen_core_wl_window_set_type(m_window,
                                      TIZEN_CORE_WL_WINDOW_TYPE_TOPLEVEL);
        tizen_core_wl_window_show(m_window);
        return true;
    }

    void BrowserWindowTcoreWl::stopEvents()
    {
        for (auto& listener : m_listeners) {
            if (listener) {
                tizen_core_wl_event_remove_listener(m_events, listener);
                listener = nullptr;
            }
        }
        m_hasFocus = false;
        updateInputMethod();
    }

    void BrowserWindowTcoreWl::initInputMethod()
    {
        if (tizen_core_imf_init() != TIZEN_CORE_IMF_ERROR_NONE) {
            fprintf(stderr, "Browser: cannot initialize Tizen input method\n");
            return;
        }
        if (tizen_core_imf_context_create(&m_inputMethod) !=
            TIZEN_CORE_IMF_ERROR_NONE) {
            fprintf(stderr,
                    "Browser: cannot create Tizen input method context\n");
            tizen_core_imf_shutdown();
            return;
        }
        tizen_core_imf_context_set_client_window(m_inputMethod, m_window);
        tizen_core_imf_context_add_event_cb(
            m_inputMethod, TIZEN_CORE_IMF_CALLBACK_COMMIT,
            [](tizen_core_imf_context_h, void* event, void* data) {
                auto& self = *static_cast<BrowserWindowTcoreWl*>(data);
                if (self.m_inputMethodFocused && event) {
                    self.m_client.textCommitted(
                        static_cast<const char*>(event));
                }
            },
            this);
        tizen_core_imf_context_add_event_cb(
            m_inputMethod, TIZEN_CORE_IMF_CALLBACK_PREEDIT_CHANGED,
            [](tizen_core_imf_context_h context, void*, void* data) {
                auto& self = *static_cast<BrowserWindowTcoreWl*>(data);
                if (!self.m_inputMethodFocused) {
                    return;
                }

                char* text = nullptr;
                tizen_core_imf_preedit_attr_h* attributes = nullptr;
                int attributeCount = 0;
                int cursor = 0;
                int result = tizen_core_imf_context_get_preedit_string(
                    context, &text, &attributes, &attributeCount, &cursor);
                std::unique_ptr<char, decltype(&free)> preedit(text, free);
                if (attributes) {
                    tizen_core_imf_preedit_attrs_destroy(attributes,
                                                         attributeCount);
                }
                if (result == TIZEN_CORE_IMF_ERROR_NONE) {
                    self.m_client.textComposing(preedit ? preedit.get() : "");
                }
            },
            this);
    }

    void BrowserWindowTcoreWl::setInputMethodActive(bool isActive)
    {
        m_isInputMethodActive = isActive;
        updateInputMethod();
    }

    void BrowserWindowTcoreWl::resetInputMethod()
    {
        if (m_inputMethodFocused) {
            tizen_core_imf_context_reset(m_inputMethod);
        }
    }

    void BrowserWindowTcoreWl::updateInputMethod()
    {
        bool focused = m_hasFocus && m_isInputMethodActive;
        if (!m_inputMethod || m_inputMethodFocused == focused) {
            return;
        }
        m_inputMethodFocused = focused;
        if (focused) {
            tizen_core_imf_context_focus_in(m_inputMethod);
            tizen_core_imf_context_input_panel_show(m_inputMethod);
        } else {
            tizen_core_imf_context_input_panel_hide(m_inputMethod);
            tizen_core_imf_context_focus_out(m_inputMethod);
        }
    }

    void BrowserWindowTcoreWl::eventCallback(void* event,
                                             tizen_core_wl_event_type_e type,
                                             void* data)
    {
        static_cast<BrowserWindowTcoreWl*>(data)->handleEvent(event, type);
    }

    void BrowserWindowTcoreWl::handleEvent(void* event,
                                           tizen_core_wl_event_type_e type)
    {
        auto input = static_cast<tizen_core_wl_event_input_base_h>(event);
        int x = 0;
        int y = 0;
        switch (type) {
        case TIZEN_CORE_WL_EVENT_WINDOW_CONFIGURE:
            resize();
            break;
        case TIZEN_CORE_WL_EVENT_WINDOW_DESTROY:
            m_client.windowCloseRequested();
            break;
        case TIZEN_CORE_WL_EVENT_FOCUS_IN:
        case TIZEN_CORE_WL_EVENT_FOCUS_OUT: {
            tizen_core_wl_window_h window = nullptr;
            tizen_core_wl_event_input_base_get_window(input, &window);
            if (window == m_window) {
                m_hasFocus = type == TIZEN_CORE_WL_EVENT_FOCUS_IN;
                updateInputMethod();
                if (!m_hasFocus) {
                    m_client.windowLostFocus();
                }
            }
            break;
        }
        case TIZEN_CORE_WL_EVENT_MOUSE_MOVE:
            if (tizen_core_wl_event_mouse_move_get_position(input, &x, &y) ==
                TIZEN_CORE_WL_ERROR_NONE) {
                m_client.pointerMoved(x, y);
            }
            break;
        case TIZEN_CORE_WL_EVENT_MOUSE_BUTTON_DOWN:
        case TIZEN_CORE_WL_EVENT_MOUSE_BUTTON_UP: {
            // Tizen reports primary as 1 and can report touch with no button.
            constexpr unsigned kPrimaryButton = 1;
            unsigned buttons = 0;
            if (tizen_core_wl_event_mouse_button_get_position(input, &x, &y) ==
                    TIZEN_CORE_WL_ERROR_NONE &&
                tizen_core_wl_event_mouse_button_get_buttons(input, &buttons) ==
                    TIZEN_CORE_WL_ERROR_NONE &&
                buttons <= kPrimaryButton) {
                m_client.pointerButtonChanged(
                    x, y, type == TIZEN_CORE_WL_EVENT_MOUSE_BUTTON_DOWN);
            }
            break;
        }
        case TIZEN_CORE_WL_EVENT_MOUSE_WHEEL: {
            constexpr int kVerticalWheel = 0;
            int direction = 0;
            int delta = 0;
            if (tizen_core_wl_event_mouse_wheel_get_direction(
                    input, &direction) == TIZEN_CORE_WL_ERROR_NONE &&
                direction == kVerticalWheel &&
                tizen_core_wl_event_mouse_wheel_get_position(input, &x, &y) ==
                    TIZEN_CORE_WL_ERROR_NONE &&
                tizen_core_wl_event_mouse_wheel_get_z(input, &delta) ==
                    TIZEN_CORE_WL_ERROR_NONE &&
                delta) {
                m_client.wheelScrolled(x, y, delta);
            }
            break;
        }
        case TIZEN_CORE_WL_EVENT_KEY_DOWN:
        case TIZEN_CORE_WL_EVENT_KEY_UP:
            handleKey(input, type == TIZEN_CORE_WL_EVENT_KEY_DOWN);
            break;
        default:
            break;
        }
    }

    void BrowserWindowTcoreWl::resize()
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        tizen_core_wl_window_get_geometry(m_window, &x, &y, &width, &height);
        if (width <= 0 || height <= 0) {
            return;
        }
        if (m_width != static_cast<unsigned>(width) ||
            m_height != static_cast<unsigned>(height)) {
            tizen_core_wl_egl_window_resize(m_eglWindow, width, height);
            m_width = width;
            m_height = height;
            m_client.windowResized(m_width, m_height);
        } else {
            m_client.windowExposed();
        }
    }

    void BrowserWindowTcoreWl::handleKey(tizen_core_wl_event_input_base_h event,
                                         bool isPressed)
    {
        tizen_core_wl_window_h window = nullptr;
        tizen_core_wl_event_input_base_get_window(event, &window);
        if (window != m_window) {
            return;
        }

        char* name = nullptr;
        char* symbol = nullptr;
        char* text = nullptr;
        tizen_core_wl_event_key_get_keyname(event, &name);
        tizen_core_wl_event_key_get_keysymbol(event, &symbol);
        tizen_core_wl_event_key_get_compose(event, &text);
        std::unique_ptr<char, decltype(&free)> keyName(name, free);
        std::unique_ptr<char, decltype(&free)> keySymbol(symbol, free);
        std::unique_ptr<char, decltype(&free)> composed(text, free);

        unsigned state = 0;
        tizen_core_wl_event_key_get_modifiers(event, &state);
        unsigned modifiers = 0;
        if (state & TIZEN_CORE_WL_MODIFIER_SHIFT) {
            modifiers |= ShiftModifier;
        }
        if (state & TIZEN_CORE_WL_MODIFIER_CTRL) {
            modifiers |= ControlModifier;
        }
        if (state & TIZEN_CORE_WL_MODIFIER_ALT) {
            modifiers |= AltModifier;
        }

        unsigned code = 0;
        tizen_core_wl_event_key_get_keycode(event, &code);
        if (Starfish::isTcoreBrowserF12(code, symbol) ||
            Starfish::isTcoreBrowserF12(code, name)) {
            m_client.keyChanged(LWE::F12Key, isPressed, modifiers);
            return;
        }

        if (m_inputMethodFocused &&
            !(modifiers & (ControlModifier | AltModifier))) {
            tizen_core_imf_event_key_h key = nullptr;
            tizen_core_imf_event_key_create(&key);
            if (key) {
                if (name) {
                    tizen_core_imf_event_key_set_keyname(key, name);
                }
                if (symbol) {
                    tizen_core_imf_event_key_set_key(key, symbol);
                }
                if (text) {
                    tizen_core_imf_event_key_set_string(key, text);
                    tizen_core_imf_event_key_set_compose(key, text);
                }
                tizen_core_imf_event_key_set_keycode(key, code);
                uint32_t timestamp = 0;
                tizen_core_wl_event_input_base_get_timestamp(event, &timestamp);
                tizen_core_imf_event_key_set_timestamp(key, timestamp);

                unsigned imfModifiers = TIZEN_CORE_IMF_KEYBOARD_MODIFIERS_NONE;
                if (state & TIZEN_CORE_WL_MODIFIER_SHIFT) {
                    imfModifiers |= TIZEN_CORE_IMF_KEYBOARD_MODIFIERS_SHIFT;
                }
                if (state & TIZEN_CORE_WL_MODIFIER_ALTGR) {
                    imfModifiers |= TIZEN_CORE_IMF_KEYBOARD_MODIFIERS_ALTGR;
                }
                tizen_core_imf_event_key_set_modifiers(
                    key, static_cast<tizen_core_imf_keyboard_modifiers_e>(
                             imfModifiers));

                char* device = nullptr;
                tizen_core_wl_event_input_base_get_device_identifier(event,
                                                                     &device);
                std::unique_ptr<char, decltype(&free)> deviceName(device, free);
                if (device) {
                    tizen_core_imf_event_key_set_device_name(key, device);
                }
                tizen_core_imf_event_key_set_device_class(
                    key, TIZEN_CORE_IMF_DEVICE_CLASS_KEYBOARD);
                bool filtered = false;
                tizen_core_imf_context_filter_event(
                    m_inputMethod,
                    isPressed ? TIZEN_CORE_IMF_EVENT_TYPE_KEY_DOWN
                              : TIZEN_CORE_IMF_EVENT_TYPE_KEY_UP,
                    key, &filtered);
                tizen_core_imf_event_key_destroy(key);
                if (filtered) {
                    return;
                }
            }
        }

        LWE::KeyValue key = Starfish::keyValueFromTcoreKeyname(symbol);
        if (key == LWE::UnidentifiedKey) {
            key = Starfish::keyValueFromTcoreKeyname(name);
        }
        if (key != LWE::UnidentifiedKey) {
            m_client.keyChanged(key, isPressed, modifiers);
        } else if (isPressed && text && *text &&
                   !(modifiers & (ControlModifier | AltModifier))) {
            // Preserve composed text without a corresponding LWE key.
            m_client.textCommitted(text);
        }
    }

} // namespace

std::unique_ptr<BrowserWindow> BrowserWindow::create(Client& client)
{
    return std::unique_ptr<BrowserWindow>(new BrowserWindowTcoreWl(client));
}

} // namespace StarfishShell

#endif
