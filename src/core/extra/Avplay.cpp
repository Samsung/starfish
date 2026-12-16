
/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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
#if defined(STARFISH_TIZEN_TV) && defined(STARFISH_ENABLE_AVPLAY)

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/extra/Avplay.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/modules/renderer/Renderer.h"
#include <EscargotPublic.h>

#if !defined(STARFISH_TIZEN_TCORE)
#include <Elementary.h>

#ifndef STARFISH_SHELL_EFL
#error "You must need STARFISH_SHELL_EFL to use this"
#endif
#endif

#if !defined(STARFISH_TIZEN_USERAPP_SDK_API_ONLY)
#ifndef EFL_BETA_API_SUPPORT
#define EFL_BETA_API_SUPPORT
#endif
#include <media/player_internal.h>
#if defined(STARFISH_TIZEN_TV)
#include <media/player_product.h>
#endif
#endif

// PLAYER_DISPLAY_TYPE_OVERLAY2 is a player_display_type_e enumerator (value 6)
// added to capi-media-player in Tizen 11.0. Older SDK headers, such as the
// Tizen 10.0 userapp SDK player.h, do not declare it, so supply the same value
// to keep the build independent of the SDK header version. The preprocessor
// cannot see enumerators, so this is defined even when the header declares it;
// keep it below <media/player.h> so it never rewrites that declaration.
#ifndef PLAYER_DISPLAY_TYPE_OVERLAY2
#define PLAYER_DISPLAY_TYPE_OVERLAY2 (static_cast<player_display_type_e>(6))
#endif

namespace Starfish {

using namespace Escargot;

static BrowsingContext* browsingContext(void* user_data)
{
    Avplay* self = (Avplay*)user_data;
    return self->starfish()->renderer()->webView()->mainBrowsingContext();
}

static void _videoPlayerPrepareCB(void* user_data)
{
    STARFISH_LOG_INFO("avplay::_videoPlayerPrepareCB()");
    Avplay* self = (Avplay*)user_data;
    self->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
        browsingContext(self)->window(),
        [](size_t, void* data) {
            Avplay* self = (Avplay*)data;
            self->callJSCallback(Avplay::prepare_async_CALLBACK);
        },
        user_data);
}

static void _videoPlayerCompletedCB(void* user_data)
{
    STARFISH_LOG_INFO("avplay::_videoPlayerCompletedCB()");
    Avplay* self = (Avplay*)user_data;
    self->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
        browsingContext(self)->window(),
        [](size_t, void* data) {
            Avplay* self = (Avplay*)data;
            self->callJSCallback(Avplay::onstreamcompleted_CALLBACK);
        },
        user_data);
}

static void _videoPlayerbufferingCBNative(int percent, void* user_data)
{
    STARFISH_LOG_INFO("avplay::_videoPlayerbufferingCBNative() %d", percent);
    Avplay* self = (Avplay*)user_data;
    if (percent < 100) {
        self->setBufferingPercent(percent);
        self->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
            browsingContext(self)->window(),
            [](size_t, void* data) {
                Avplay* self = (Avplay*)data;
                self->callJSCallback(Avplay::onbufferingprogress_CALLBACK);
            },
            user_data);
    } else if (percent == 100) {
        self->setBufferingPercent(percent);
        self->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
            browsingContext(self)->window(),
            [](size_t, void* data) {
                Avplay* self = (Avplay*)data;
                self->callJSCallback(Avplay::onbufferingcomplete_CALLBACK);
            },
            user_data);
    }
}

static void _videoPlayerEventCBNative(int msg, void* msg_data, void* user_data)
{
    STARFISH_LOG_INFO("avplay::_videoPlayerEventCBNative()");
}

static void _videoPlayerErrorEventCBNative(int error_code, void* user_data)
{
    STARFISH_LOG_INFO("avplay::_videoPlayerErrorEventCBNative()");
    Avplay* self = (Avplay*)user_data;
    self->webView()->messageLoop()->addIdlerWithNoGCRootingInOtherThread(
        browsingContext(self)->window(),
        [](size_t, void* data) {
            Avplay* self = (Avplay*)data;
            self->callJSCallback(Avplay::onerror_CALLBACK);
        },
        user_data);
}

void printNativePlayerError(int errorCode)
{
    switch (errorCode) {
#define GEN_ERROR_PRINTS(errorenum)          \
    case errorenum:                          \
        STARFISH_LOG_INFO("%s", #errorenum); \
        return;
        GEN_ERROR_PRINTS(PLAYER_ERROR_OUT_OF_MEMORY)
        GEN_ERROR_PRINTS(PLAYER_ERROR_INVALID_PARAMETER)
        GEN_ERROR_PRINTS(PLAYER_ERROR_NO_SUCH_FILE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_INVALID_OPERATION)
        GEN_ERROR_PRINTS(PLAYER_ERROR_FILE_NO_SPACE_ON_DEVICE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_FEATURE_NOT_SUPPORTED_ON_DEVICE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_SEEK_FAILED)
        GEN_ERROR_PRINTS(PLAYER_ERROR_INVALID_STATE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_NOT_SUPPORTED_FILE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_INVALID_URI)
        GEN_ERROR_PRINTS(PLAYER_ERROR_SOUND_POLICY)
        GEN_ERROR_PRINTS(PLAYER_ERROR_CONNECTION_FAILED)
        GEN_ERROR_PRINTS(PLAYER_ERROR_VIDEO_CAPTURE_FAILED)
        GEN_ERROR_PRINTS(PLAYER_ERROR_DRM_EXPIRED)
        GEN_ERROR_PRINTS(PLAYER_ERROR_DRM_NO_LICENSE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_DRM_FUTURE_USE)
        GEN_ERROR_PRINTS(PLAYER_ERROR_DRM_NOT_PERMITTED)
        GEN_ERROR_PRINTS(PLAYER_ERROR_RESOURCE_LIMIT)
        GEN_ERROR_PRINTS(PLAYER_ERROR_PERMISSION_DENIED)
#undef GEN_ERROR_PRINTS
    default:
        STARFISH_LOG_INFO("Unknown error");
        return;
    }
}

Avplay::Avplay(WebView* wv)
    : WebViewHoldable(wv)
    , m_offsetLeft(0)
    , m_offsetTop(0)
    , m_offsetWidth(0)
    , m_offsetHeight(0)
    , m_bufferingPercent(0)
    , m_nativePlayer(nullptr)
    , m_prepare_async(scriptNull())
    , m_listener(scriptNull())
{
}

Avplay::~Avplay()
{
    close();
}

void Avplay::open(String* url)
{
    auto s = url->toUTF8NonGCString();
    STARFISH_LOG_INFO("avplay::open() :: URL %s", s.data());
    if (m_nativePlayer) {
        player_destroy(m_nativePlayer);
        m_nativePlayer = nullptr;
    }
    int ret = player_create(&m_nativePlayer);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }

    ret =
        player_set_completed_cb(m_nativePlayer, _videoPlayerCompletedCB, this);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }

    // ret = player_set_others_event_cb(m_nativePlayer,
    // _videoPlayerEventCBNative, this);
    // if (ret != PLAYER_ERROR_NONE) {
    //     printNativePlayerError(ret);
    // }

    ret = player_set_error_cb(m_nativePlayer, _videoPlayerErrorEventCBNative,
                              this);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }

    ret = player_set_buffering_cb(m_nativePlayer, _videoPlayerbufferingCBNative,
                                  this);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }

#if defined(STARFISH_TIZEN_TCORE)
    void* tcoreWaylandHandle = starfish()->publicLayerUserDataMap()
                                   ["__internalLWEWebViewTcoreWaylandHandle"];
    STARFISH_RELEASE_ASSERT(tcoreWaylandHandle);

    player_display_h display_handle = GET_DISPLAY(tcoreWaylandHandle);
    player_display_type_e display_type =
        (player_display_type_e)PLAYER_DISPLAY_TYPE_OVERLAY2;
    player_display_mode_e display_mode = PLAYER_DISPLAY_MODE_DST_ROI;
    player_set_display(m_nativePlayer, display_type, display_handle);
    player_set_display_mode(m_nativePlayer, display_mode);
    player_set_display_roi_area(m_nativePlayer, 0, 0, 1, 1);
#else
    Evas_Object* wndObject =
        (Evas_Object*)starfish()->publicLayerUserDataMap()
            ["__internalLWEWebViewEFLNativeWindowEvasObject"];
    STARFISH_RELEASE_ASSERT(wndObject);

    player_display_h display_handle = GET_DISPLAY(wndObject);
    player_display_type_e display_type = PLAYER_DISPLAY_TYPE_OVERLAY;
    player_display_mode_e display_mode = PLAYER_DISPLAY_MODE_DST_ROI;
    player_set_display(m_nativePlayer, (player_display_type_e)display_type,
                       display_handle);
    player_set_display_mode(m_nativePlayer, display_mode);
    player_set_display_roi_area(m_nativePlayer, 0, 0, 1, 1);
#endif

    ret = player_set_uri(m_nativePlayer, s.data());
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }
}

void Avplay::prepare()
{
    int ret = player_prepare(m_nativePlayer);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }
}

void Avplay::setDisplayRect(double offsetLeft, double offsetTop,
                            double offsetWidth, double offsetHeight)
{
    if (!isnan(offsetLeft)) {
        m_offsetLeft = offsetLeft;
    }
    if (!isnan(offsetTop)) {
        m_offsetTop = offsetTop;
    }
    if (!isnan(offsetWidth)) {
        m_offsetWidth = offsetWidth;
    }
    if (!isnan(offsetHeight)) {
        m_offsetHeight = offsetHeight;
    }

    STARFISH_LOG_INFO("avplay::setDisplayRect() %lf %lf %lf %lf !!!",
                      m_offsetLeft, m_offsetTop, m_offsetWidth, m_offsetHeight);
}

void Avplay::play()
{
    STARFISH_LOG_INFO("avplay::play() ");
    player_set_display_roi_area(m_nativePlayer, m_offsetLeft, m_offsetTop,
                                m_offsetWidth, m_offsetHeight);
    int ret = player_start(m_nativePlayer);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }
}

void Avplay::close()
{
    STARFISH_LOG_INFO("avplay::close()");
    if (m_nativePlayer) {
        player_unset_buffering_cb(m_nativePlayer);

        player_unset_completed_cb(m_nativePlayer);

        // player_unset_others_event_cb(m_nativePlayer);

        player_unset_error_cb(m_nativePlayer);

        player_destroy(m_nativePlayer);
        m_nativePlayer = nullptr;
    }
}

void Avplay::pause()
{
    STARFISH_LOG_INFO("avplay::pause()");
    player_state_e state;
    player_get_state(m_nativePlayer, &state);

    if (state >= PLAYER_STATE_READY) {
        int ret = player_pause(m_nativePlayer);
        if (ret != PLAYER_ERROR_NONE) {
            printNativePlayerError(ret);
        }
    }
}

void Avplay::stop()
{
    STARFISH_LOG_INFO("avplay::stop()");
    int ret = player_stop(m_nativePlayer);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }
    close();
}

String* Avplay::getState()
{
    player_state_e state;
    player_get_state(m_nativePlayer, &state);
    if (state == PLAYER_STATE_NONE) {
        return String::fromUTF8("NONE");
    } else if (state == PLAYER_STATE_IDLE) {
        return String::fromUTF8("IDLE");
    } else if (state == PLAYER_STATE_READY) {
        return String::fromUTF8("READY");
    } else if (state == PLAYER_STATE_PLAYING) {
        return String::fromUTF8("PLAYING");
    } else if (state == PLAYER_STATE_PAUSED) {
        return String::fromUTF8("PAUSED");
    }
    return nullptr;
}

double Avplay::getCurrentTime()
{
    STARFISH_LOG_INFO("avplay::getCurrentTime()");
    int position = 0;
    player_get_play_position(m_nativePlayer, &position);
    return (double)position;
}

double Avplay::getDuration()
{
    STARFISH_LOG_INFO("avplay::getDuration()");
    int duration = 0;
    player_state_e state;
    player_get_state(m_nativePlayer, &state);
    if (state >= PLAYER_STATE_READY) {
        player_get_duration(m_nativePlayer, &duration);
    }
    return (double)duration;
}

void Avplay::seekTo(double seekTime)
{
    // TODO
    STARFISH_LOG_INFO("avplay::seekTo()");
    player_state_e state;
    player_get_state(m_nativePlayer, &state);

    if (state >= PLAYER_STATE_READY) {
        int ret = player_set_play_position(m_nativePlayer, seekTime, false,
                                           NULL, NULL);
        if (ret != PLAYER_ERROR_NONE) {
            printNativePlayerError(ret);
        }
    }
}

void Avplay::suspend()
{
    // TODO
}

void Avplay::restore()
{
    // TODO
}

void Avplay::prepareAsync(ScriptValue listener)
{
    callJSCallback(onbufferingstart_CALLBACK);

    STARFISH_LOG_INFO("avplay::prepareAsync()");
    m_prepare_async = listener;
    int ret = player_prepare_async(m_nativePlayer, _videoPlayerPrepareCB, this);
    if (ret != PLAYER_ERROR_NONE) {
        printNativePlayerError(ret);
    }
    // TODO
}

void Avplay::setListener(ScriptValue listener)
{
    // TODO
    m_listener = listener;

    // Test Code
    /*
    {
        callJSCallback(onbufferingstart_CALLBACK);
        callJSCallback(onbufferingprogress_CALLBACK);
        callJSCallback(onbufferingcomplete_CALLBACK);
        callJSCallback(oncurrentplaytime_CALLBACK);
        callJSCallback(onevent_CALLBACK);
        callJSCallback(onerror_CALLBACK);
        callJSCallback(onsubtitlechange_CALLBACK);
        callJSCallback(ondrmevent_CALLBACK);
        callJSCallback(onstreamcompleted_CALLBACK);
    }
    */
}

void Avplay::setStreamingProperty(String* arg1, String* arg2)
{
    // TODO
}

void Avplay::callJSCallback(AVPLAY_CALLBACK_TYPE type)
{
    ScriptBindingInstance* instance =
        browsingContext(this)->document()->scriptBindingInstance();

    ScriptValue fn = scriptNull();
    ScriptValue argv[1] = {};
    size_t argc = 0;

    Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, Avplay* self, ScriptValue* fn,
           ScriptValue argv, size_t* argc) -> ValueRef* {
            ScriptValue thisValue =
                ValueRef::create(state->context()->globalObject());

            switch (type) {
            case prepare_async_CALLBACK:
                *fn = self->m_prepare_async;
                break;

            case onbufferingstart_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(
                               StringRef::createFromASCII("onbufferingstart")));
                break;

            case onbufferingprogress_CALLBACK:
                argv[0] = { ValueRef::create(m_bufferingPercent) };
                *argc = 1;
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(StringRef::createFromASCII(
                               "onbufferingprogress")));
                break;

            case onbufferingcomplete_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(StringRef::createFromASCII(
                               "onbufferingcomplete")));
                break;

            case oncurrentplaytime_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(StringRef::createFromASCII(
                               "oncurrentplaytime")));
                break;

            case onevent_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state,
                    ValueRef::create(StringRef::createFromASCII("onevent")));
                break;

            case onerror_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state,
                    ValueRef::create(StringRef::createFromASCII("onerror")));
                break;

            case onsubtitlechange_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(
                               StringRef::createFromASCII("onsubtitlechange")));
                break;

            case ondrmevent_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state,
                    ValueRef::create(StringRef::createFromASCII("ondrmevent")));
                break;

            case onstreamcompleted_CALLBACK:
                *fn = self->m_listener->asObject()->get(
                    state, ValueRef::create(StringRef::createFromASCII(
                               "onstreamcompleted")));
                break;

            default:
                STARFISH_LOG_INFO("avplay::callJSCallback() ERROR!");
            }
            return ValueRef::createUndefined();
        },
        this, &fn, argv, &argc);

    callScriptFunction(instance, fn, argv, argc, thisValue);
}
} // namespace Starfish
#endif
