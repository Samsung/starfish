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

#if defined(STARFISH_ENABLE_CDP) && !defined(__StarfishCDPCommand__)
#define __StarfishCDPCommand__

#include "rapidjson/document.h"
#include <cstdint>
#include <string>

namespace Starfish {

class CDPDispatcher;

// Request context handed to a domain handler. Main-thread only, stack/short
// lived. GC: not inherited.
class CDPCommand {
public:
    CDPCommand(CDPDispatcher* d, Optional<int64_t> id,
               const std::string& sessionId, rapidjson::Value* params,
               Optional<uint64_t> connectionId = nullptr);

    CDPDispatcher* dispatcher()
    {
        return m_dispatcher;
    }
    rapidjson::Value* params()
    {
        return m_params;
    } // nullable
    const std::string& sessionId() const
    {
        return m_sessionId;
    }
    Optional<uint64_t> connectionId() const
    {
        return m_connectionId;
    }
    bool hasId() const
    {
        return m_id.hasValue();
    }
    int64_t id() const
    {
        return m_id.value();
    }

    void sendResult(rapidjson::Value& result, rapidjson::Document& doc);
    void sendResultIfConnection(rapidjson::Value& result,
                                rapidjson::Document& doc);
    void sendResultEmpty();
    void sendError(int code, const char* message);
    void sendErrorIfConnection(int code, const char* message);

    // Emit an event (no id). sessionId of this command is attached if present.
    void sendEvent(const char* method, rapidjson::Value& params,
                   rapidjson::Document& doc);

    // For Fetch events owned by the connection that enabled Network.
    bool sendEventIfConnection(Optional<uint64_t> connectionId,
                               const char* method, rapidjson::Value& params,
                               rapidjson::Document& doc);

private:
    void emit(rapidjson::Document& doc,
              Optional<uint64_t> expectedConnection = nullptr);
    void sendError(int code, const char* message,
                   Optional<uint64_t> expectedConnection);

    CDPDispatcher* m_dispatcher;
    Optional<int64_t> m_id;
    std::string m_sessionId;
    rapidjson::Value* m_params;
    Optional<uint64_t> m_connectionId;
};

// Adds name: value, copying value into the document. Only a string literal
// can be the name: the member keeps a reference to it.
template <size_t N>
void addStringMember(rapidjson::Value& object, const char (&name)[N],
                     const std::string& value,
                     rapidjson::Document::AllocatorType& alloc)
{
    object.AddMember(rapidjson::StringRef(name),
                     rapidjson::Value(value.c_str(), value.size(), alloc),
                     alloc);
}

// The clockwise quad [x1,y1, x2,y2, x3,y3, x4,y4] of a box.
rapidjson::Value cdpQuad(double x, double y, double width, double height,
                         rapidjson::Document::AllocatorType& alloc);

// Typed reads of a command parameter. A parameter that is missing or of
// another type gives the default.
bool hasStringParam(CDPCommand& cmd, const char* name);
std::string paramString(CDPCommand& cmd, const char* name,
                        const std::string& def = std::string());
bool paramBool(CDPCommand& cmd, const char* name, bool def);
double paramNumber(CDPCommand& cmd, const char* name, double def);
int paramInt(CDPCommand& cmd, const char* name, int def);
inline int paramNodeId(CDPCommand& cmd)
{
    return paramInt(cmd, "nodeId", 0);
}

} // namespace Starfish

#endif
