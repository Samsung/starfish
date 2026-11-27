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

#include <EscargotPublic.h>
using namespace Escargot;

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "platform/network/http/HTTPUtil.h"
#include "core/fetch/Headers.h"
#include "core/fetch/HeadersData.h"
#include "core/dom/ExecutionContext.h"

#define THROW_SCRIPT_TYPE_ERROR_IF_NEEDS()                               \
    do {                                                                 \
        if (error) {                                                     \
            throw new DOMException(executionContext(),                   \
                                   DOMException::Code::SCRIPT_TYPE_ERR); \
        }                                                                \
    } while (0)

namespace Starfish {

class HeadersIterationSource final
    : public IterationSource<Optional<String*>, Optional<String*>> {
public:
    HeadersIterationSource(HTTPHeaderMap* headerMap)
    {
        cloneHeaderMap(headerMap);
        m_iterator = m_headerMap.begin();
    }

    virtual bool next(ExecutionStateRef* state, Optional<String*>& key,
                      Optional<String*>& value) override
    {
        if (m_iterator == m_headerMap.end()) {
            return false;
        }

        key = String::fromUTF8(m_iterator->first.data(),
                               m_iterator->first.size());
        value = String::fromUTF8(m_iterator->second.data(),
                                 m_iterator->second.size());
        m_iterator++;
        return true;
    }

    void cloneHeaderMap(HTTPHeaderMap* headerMap)
    {
        auto srcHeaderMap = headerMap->headerMap();
        for (auto it = srcHeaderMap.begin(); it != srcHeaderMap.end(); ++it) {
            m_headerMap.insert(
                std::pair<std::string, std::string>(it->first, it->second));
        }
    }

private:
    std::map<std::string, std::string> m_headerMap; // Should be sorted.
    std::map<std::string, std::string>::iterator m_iterator;
};

Headers::Headers(ExecutionContext* executionContext)
    : ScriptWrappable(this)
    , m_executionContext(executionContext)
    , m_headersData(new HeadersData())
{
}

Headers::Headers(ExecutionContext* executionContext, HeadersInit headersInit)
    : Headers(executionContext)
{
    fill(headersInit);
}

ScriptBindingInstance* Headers::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

void Headers::fill(HeadersInit headersInit)
{
    // TODO: Move to binding dir.
    if (_CHECK_TYPEOF(headersInit, Headers)) {
        Headers* headers = (Headers*)(headersInit->asObject()->extraData());
        initHeadersFromHeaders(headers);
    } else if (headersInit->isObject()) {
        auto object = headersInit->asObject();
        if (object->isArrayObject()) {
            // [["key1", "value1"], ["key2", "value2"]]
            initHeadersFromArrayObject(object);
        } else {
            // {"key1": "value1", "key2": "value2"}
            initHeadersFromObject(object);
        }
    }
}

void Headers::initHeadersFromHeaders(Headers* headers)
{
    auto srcHeaderMap = headers->m_headersData->httpHeaderMap()->headerMap();
    for (auto it = srcHeaderMap.begin(); it != srcHeaderMap.end(); ++it) {
        // Fill appends each header, so this list's guard applies to them.
        // https://fetch.spec.whatwg.org/#concept-headers-fill
        m_headersData->append(
            String::fromUTF8(it->first.data(), it->first.size()),
            String::fromUTF8(it->second.data(), it->second.size()));
    }
}

void Headers::initHeadersFromArrayObject(ScriptObject object)
{
    ContextRef* ctx = scriptBindingInstance()->scriptContext();

    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptObject object,
           Headers* self) -> ValueRef* {
            ValueVectorRef* values = object->ownPropertyKeys(state);

            for (size_t i = 0; i < values->size(); i++) {
                ValueRef* key = values->at(i);
                auto index = key->toIndex(state);
                if (index != ValueRef::InvalidIndexValue) {
                    ScriptValue subObject = object->get(state, key);
                    if (subObject->isObject()) {
                        ScriptObject element = subObject->asObject();
                        if (element->isArrayObject()) {
                            ScriptValue length = element->get(
                                state, StringRef::createFromASCII("length"));
                            if (length->toNumber(state) != 2.0) {
                                throw new DOMException(
                                    self->executionContext(),
                                    DOMException::Code::SCRIPT_TYPE_ERR);
                            }
                            auto elementKey =
                                element->get(state, ValueRef::create(0));
                            self->setHeader(
                                elementKey,
                                element->get(state, ValueRef::create(1)),
                                state);
                        }
                    }
                }
            }

            return ValueRef::createUndefined();
        },
        object, this);
}

void Headers::initHeadersFromObject(ScriptObject object)
{
    ContextRef* ctx = scriptBindingInstance()->scriptContext();

    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptObject object,
           Headers* self) -> ValueRef* {
            ValueVectorRef* values = object->ownPropertyKeys(state);

            for (size_t i = 0; i < values->size(); i++) {
                auto key = values->at(i);
                if (key->isString() && object->hasOwnProperty(state, key)) {
                    ScriptValue value = object->get(state, key);
                    self->setHeader(key, value, state);
                }
            }

            return ValueRef::createUndefined();
        },
        object, this);
}

void Headers::setHeader(ScriptValue keyValue, ScriptValue nameValue,
                        ExecutionStateRef* state)
{
    String* name = toBrowserString(state, keyValue->toString(state));
    String* value = toBrowserString(state, nameValue->toString(state));

    bool error = false;
    m_headersData->set(name, value, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
}

Optional<String*> Headers::get(String* name)
{
    bool error = false;
    auto nullable = m_headersData->get(name, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
    return nullable;
}

void Headers::append(String* name, String* value)
{
    bool error = false;
    m_headersData->append(name, value, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
}

void Headers::set(String* name, String* value)
{
    bool error = false;
    m_headersData->set(name, value, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
}

void Headers::noCheckValidSet(const std::string& lowerCaseName,
                              const std::string& value)
{
    m_headersData->noCheckValidSet(lowerCaseName, value);
}

bool Headers::has(String* name)
{
    bool error = false;
    bool ret = m_headersData->has(name, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
    return ret;
}

bool Headers::noCheckValidHas(const std::string& lowerCaseName)
{
    return m_headersData->noCheckValidHas(lowerCaseName);
}

void Headers::deleteHeader(String* name)
{
    bool error = false;
    m_headersData->deleteHeader(name, &error);
    THROW_SCRIPT_TYPE_ERROR_IF_NEEDS();
}

void Headers::setGuard(Guard guard)
{
    m_headersData->setGuard(guard);
}

Guard Headers::guard()
{
    return m_headersData->guard();
}

void Headers::copyHeaders(Headers* src)
{
    initHeadersFromHeaders(src);
    setGuard(src->guard());
}

String* Headers::extractMIMEType()
{
    return m_headersData->extractMIMEType();
}

IterationSource<Optional<String*>, Optional<String*>>* Headers::startIteration(
    ExecutionStateRef* state)
{
    return new HeadersIterationSource(m_headersData->httpHeaderMap());
}
} // namespace Starfish
