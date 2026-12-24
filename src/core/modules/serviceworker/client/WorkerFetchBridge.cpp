/*
 * Copyright (c) 2022-present Samsung Electronics Co., Ltd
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

#if defined(STARFISH_ENABLE_SERVICE_WORKER)
#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/util/Archivable.h"
#include "core/util/Archiver.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/serviceworker/FetchEventData.h"
#include "core/modules/serviceworker/Message.h"
#include "core/modules/serviceworker/client/FetchEventHandler.h"
#include "core/modules/serviceworker/client/ServiceWorkerProcessManager.h"
#include "core/modules/serviceworker/client/WorkerFetchBridge.h"

namespace Starfish {

void WorkerFetchBridge::receive(ServiceWorkerFetchKey taskId,
                                const std::string& message)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_workerLoop) {
        return;
    }
    m_answers.push_back({ taskId, message });
    m_changed.notify_all();
    // One task for each answer, though waitFor() may take the answer first.
    m_workerLoop->addIdlerWithNoGCRootingInOtherThread(
        nullptr,
        [](size_t, void* data) {
            auto self = static_cast<WorkerFetchBridge*>(data);
            std::string message;
            {
                std::lock_guard<std::mutex> lock(self->m_mutex);
                if (self->m_answers.empty()) {
                    return;
                }
                message = std::move(self->m_answers.front().message);
                self->m_answers.pop_front();
            }
            self->deliver(message);
        },
        this);
}

void WorkerFetchBridge::close()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_isClosed = true;
    m_changed.notify_all();
}

void WorkerFetchBridge::setWorkerLoop(MessageLoop* workerLoop)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_workerLoop = workerLoop;
}

void WorkerFetchBridge::send(FetchEventRequestData* data)
{
    data->contextId = m_clientId;
    Message message("fetchEvent");
    message.addParam(data);
    JsonWriter writer;
    message.archive(writer);

    m_pageLoop->addIdlerWithNoGCRootingInOtherThread(
        nullptr,
        [](size_t, void* data) {
            auto message = static_cast<std::string*>(data);
            ServiceWorkerProcessManager::instance()->sendMessage(*message);
            delete message;
        },
        [](void* data) { delete static_cast<std::string*>(data); },
        new std::string(writer.GetString(), writer.GetSize()));
}

bool WorkerFetchBridge::waitFor(ServiceWorkerFetchKey taskId)
{
    std::string message;
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        auto answer = m_answers.end();
        m_changed.wait(lock, [&] {
            answer = std::find_if(
                m_answers.begin(), m_answers.end(),
                [&](const Answer& a) { return a.taskId == taskId; });
            return m_isClosed || answer != m_answers.end();
        });
        if (m_isClosed) {
            return false;
        }
        message = std::move(answer->message);
        m_answers.erase(answer);
    }
    deliver(message);
    return true;
}

void WorkerFetchBridge::deliver(const std::string& text)
{
    JsonReader reader(text.c_str());
    Message message;
    message.archive(reader);
    if (message.name() == "respondFetchEvent") {
        m_handler->respondFetchEvent(
            downcast<FetchEventResponseData*>(message.param(0)));
    } else {
        m_handler->receiveFetchEventBody(
            downcast<FetchEventBodyData*>(message.param(0)));
    }
}

} // namespace Starfish

#endif
