/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/ScriptEngineInstance.h"
#include "platform/message_loop/TimerLibUV.h"
#include "platform/message_loop/TimerGLib.h"
#include "core/page/WebBase.h"

namespace Starfish {

Timer* Timer::create(WebBase* webBase)
{
#if defined(PORT_EVENTLOOP_BACKEND_LIBUV)
    return new TimerLibUV(webBase);
#elif defined(PORT_EVENTLOOP_BACKEND_GLIB)
    return new TimerGLib(webBase);
#else
#error "Unknown EventLoop back-end"
#endif
}

#if defined(STARFISH_ENABLE_WORKER)
Timer* Timer::createForWorker(WebBase* webBase)
{
#if defined(PORT_EVENTLOOP_BACKEND_LIBUV)
    return new TimerLibUV(webBase);
#elif defined(PORT_EVENTLOOP_BACKEND_GLIB)
    return new TimerGLib(webBase);
#endif
}
#endif

Timer::Timer(WebBase* webBase)
    : m_webBase(webBase)
    , m_timeoutCounter(0)
    , m_requestAnimationFrameCounter(0)
    , m_animationCounter(0)
{
}

uint32_t Timer::requestAnimationFrame(GlobalScope* globalScope,
                                      TimerHandler handler, void* data)
{
    Timer::RequestAnimationFrameData* ad = new Timer::RequestAnimationFrameData;
    ad->m_timer = this;
    uint32_t id = ++m_requestAnimationFrameCounter;
    ad->m_id = id;
    ad->m_data = data;
    ad->m_handler = handler;
    ad->m_globalScope = globalScope;
    m_requestAnimationFrameHandler.push_back(std::make_pair(id, ad));

    m_webBase->setNeedsRendering();

    return id;
}

void Timer::cancelAnimationFrame(size_t reqID)
{
    for (auto* callbacks :
         { &m_requestAnimationFrameHandler, &m_currentFrameHandler }) {
        for (size_t i = 0; i < callbacks->size(); i++) {
            if ((*callbacks)[i].first == reqID) {
                callbacks->erase(i);
                return;
            }
        }
    }
}

void Timer::removeAnimationFrameCallbacks(GlobalScope* globalScope)
{
    for (auto* callbacks :
         { &m_requestAnimationFrameHandler, &m_currentFrameHandler }) {
        auto iter = callbacks->begin();
        while (iter != callbacks->end()) {
            if (!globalScope || iter->second->m_globalScope == globalScope) {
                iter = callbacks->erase(iter);
            } else {
                iter++;
            }
        }
    }
}

// https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#run-the-animation-frame-callbacks
void Timer::runAnimationFrameCallbacks(ScriptEngineInstance* scriptEngine)
{
    // A callback can still cancel a later one of the frame, and one that it
    // adds waits for the next frame.
    m_currentFrameHandler.insert(m_currentFrameHandler.begin(),
                                 m_requestAnimationFrameHandler.rbegin(),
                                 m_requestAnimationFrameHandler.rend());
    m_requestAnimationFrameHandler.clear();
    while (!m_currentFrameHandler.empty()) {
        RequestAnimationFrameData* data = m_currentFrameHandler.back().second;
        m_currentFrameHandler.pop_back();
        MicroTaskExecutionManager microTasks(scriptEngine);
        data->m_handler(data->m_data);
    }
}
} // namespace Starfish
