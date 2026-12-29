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

#if defined(STARFISH_ENABLE_CDP)

#include "StarfishConfig.h"
#include "Starfish.h"
#include "CDPCommand.h"
#include "CDPDispatcher.h"
#include "CDPServer.h"

#include "rapidjson/stringbuffer.h"
#include "rapidjson/writer.h"

namespace Starfish {

CDPCommand::CDPCommand(CDPDispatcher* d, Optional<int64_t> id,
                       const std::string& sessionId, rapidjson::Value* params,
                       Optional<uint64_t> connectionId)
    : m_dispatcher(d)
    , m_id(id)
    , m_sessionId(sessionId)
    , m_params(params)
    , m_connectionId(connectionId)
{
}

void CDPCommand::emit(rapidjson::Document& doc,
                      Optional<uint64_t> expectedConnection)
{
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    if (!m_sessionId.empty()) {
        addStringMember(doc, "sessionId", m_sessionId, alloc);
    }
    rapidjson::StringBuffer buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
    doc.Accept(writer);
    const std::string text(buf.GetString(), buf.GetSize());
    if (expectedConnection) {
        m_dispatcher->server()->sendTextIfConnection(expectedConnection, text);
    } else {
        m_dispatcher->server()->sendText(text);
    }
}

void CDPCommand::sendResult(rapidjson::Value& result, rapidjson::Document& doc)
{
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    doc.SetObject();
    if (m_id.hasValue()) {
        doc.AddMember("id", (int64_t)m_id.value(), alloc);
    }
    doc.AddMember("result", result, alloc);
    emit(doc);
}

bool CDPCommand::sendResultIfConnection(rapidjson::Value& result,
                                        rapidjson::Document& doc)
{
    if (!m_connectionId || !m_id) {
        return false;
    }
    auto& alloc = doc.GetAllocator();
    doc.SetObject();
    doc.AddMember("id", m_id.value(), alloc);
    doc.AddMember("result", result, alloc);
    if (!m_sessionId.empty()) {
        addStringMember(doc, "sessionId", m_sessionId, alloc);
    }
    rapidjson::StringBuffer buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
    doc.Accept(writer);
    return m_dispatcher->server()->sendTextIfConnection(
        m_connectionId, std::string(buf.GetString(), buf.GetSize()),
        /* requireWrite */ true);
}

void CDPCommand::sendResultEmpty()
{
    rapidjson::Document doc;
    rapidjson::Value empty(rapidjson::kObjectType);
    sendResult(empty, doc);
}

void CDPCommand::sendError(int code, const char* message)
{
    sendError(code, message, nullptr);
}

void CDPCommand::sendErrorIfConnection(int code, const char* message)
{
    if (m_id && m_connectionId) {
        sendError(code, message, m_connectionId);
    }
}

void CDPCommand::sendError(int code, const char* message,
                           Optional<uint64_t> expectedConnection)
{
    rapidjson::Document doc;
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    doc.SetObject();
    if (m_id.hasValue()) {
        doc.AddMember("id", (int64_t)m_id.value(), alloc);
    }
    rapidjson::Value error(rapidjson::kObjectType);
    error.AddMember("code", code, alloc);
    error.AddMember("message", rapidjson::Value(message, alloc), alloc);
    doc.AddMember("error", error, alloc);
    emit(doc, expectedConnection);
}

void CDPCommand::sendEvent(const char* method, rapidjson::Value& params,
                           rapidjson::Document& doc)
{
    if (auto connection = m_dispatcher->eventConnection()) {
        sendEventIfConnection(connection, method, params, doc);
        return;
    }
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    doc.SetObject();
    doc.AddMember("method", rapidjson::Value(method, alloc), alloc);
    doc.AddMember("params", params, alloc);
    emit(doc);
}

bool CDPCommand::sendEventIfConnection(Optional<uint64_t> connectionId,
                                       const char* method,
                                       rapidjson::Value& params,
                                       rapidjson::Document& doc)
{
    rapidjson::Document::AllocatorType& alloc = doc.GetAllocator();
    doc.SetObject();
    doc.AddMember("method", rapidjson::Value(method, alloc), alloc);
    doc.AddMember("params", params, alloc);
    if (!m_sessionId.empty()) {
        addStringMember(doc, "sessionId", m_sessionId, alloc);
    }
    rapidjson::StringBuffer buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
    doc.Accept(writer);
    return m_dispatcher->server()->sendTextIfConnection(
        connectionId, std::string(buf.GetString(), buf.GetSize()));
}

rapidjson::Value cdpQuad(double x, double y, double width, double height,
                         rapidjson::Document::AllocatorType& alloc)
{
    rapidjson::Value q(rapidjson::kArrayType);
    q.PushBack(x, alloc);
    q.PushBack(y, alloc);
    q.PushBack(x + width, alloc);
    q.PushBack(y, alloc);
    q.PushBack(x + width, alloc);
    q.PushBack(y + height, alloc);
    q.PushBack(x, alloc);
    q.PushBack(y + height, alloc);
    return q;
}

bool hasStringParam(CDPCommand& cmd, const char* name)
{
    return cmd.params() && cmd.params()->HasMember(name) &&
           (*cmd.params())[name].IsString();
}

std::string paramString(CDPCommand& cmd, const char* name,
                        const std::string& def)
{
    if (hasStringParam(cmd, name)) {
        return (*cmd.params())[name].GetString();
    }
    return def;
}

bool paramBool(CDPCommand& cmd, const char* name, bool def)
{
    if (cmd.params() && cmd.params()->HasMember(name) &&
        (*cmd.params())[name].IsBool()) {
        return (*cmd.params())[name].GetBool();
    }
    return def;
}

double paramNumber(CDPCommand& cmd, const char* name, double def)
{
    if (cmd.params() && cmd.params()->HasMember(name) &&
        (*cmd.params())[name].IsNumber()) {
        return (*cmd.params())[name].GetDouble();
    }
    return def;
}

int paramInt(CDPCommand& cmd, const char* name, int def)
{
    if (cmd.params() && cmd.params()->HasMember(name) &&
        (*cmd.params())[name].IsInt()) {
        return (*cmd.params())[name].GetInt();
    }
    return def;
}

} // namespace Starfish

#endif
