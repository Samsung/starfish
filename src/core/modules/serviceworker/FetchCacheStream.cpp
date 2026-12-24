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

#include <chrono>
#include <map>

#include "core/modules/threading/Thread.h"
#include "core/modules/profiling/Profiling.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/modules/worker/WorkerConfig.h"
#include "core/modules/worker/util/LocalStorageHelper.h"
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/fetch/Response.h"
#include "core/fetch/ResponseData.h"
#include "core/fetch/Body.h"
#include "core/fetch/Headers.h"
#include "core/fetch/HeadersData.h"
#include "binding/ScriptBindingInstance.h"
#include "core/dom/ExecutionContext.h"
#include "core/fetch/Request.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/modules/serviceworker/FetchCacheStream.h"
#include "platform/network/http/HTTPUtil.h"

namespace Starfish {

// Names the layout below, so that a file in another one reads as absent.
static const char* const s_responseFormat = "response-2";
static const char* const s_temporarySuffix = ".tmp";

bool StoredResponse::read(const std::string& path)
{
    LocalStorageHelper::Reader reader(path);
    std::string format, number;
    if (!reader.readString(format) || format != s_responseFormat) {
        return false;
    }
    auto readNumber = [&]() {
        number.clear();
        reader.readString(number);
        return std::strtoul(number.data(), nullptr, 10);
    };
    // The time and the request URL, which only entryURLs() needs.
    std::string requestURL;
    readNumber();
    reader.readString(requestURL);
    type = static_cast<ResponseType>(readNumber());
    status = readNumber();
    redirected = readNumber();
    reader.readString(url);
    reader.readString(statusText);
    reader.readString(mimeType);
    for (size_t count = readNumber(); count > 0; count--) {
        std::string name, value;
        reader.readString(name);
        reader.readString(value);
        // Headers keeps its names in lower case, and the loader looks them up
        // as HTTPHeaderMap spells them.
        headers[HTTPUtil::tryToConvertToHeaderMapString(name)] = value;
    }
    return reader.readVector(body);
}

FetchCacheStream::FetchCacheStream(const std::string& rootPath,
                                   bool useComplexKey)
    : m_cacheDirPath(rootPath)
    , m_useComplexKey(useComplexKey)
{
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            FetchCacheStream* self = static_cast<FetchCacheStream*>(obj);
            self->~FetchCacheStream();
        },
        nullptr, nullptr, nullptr);
}

FetchCacheStream::~FetchCacheStream()
{
    //  Destructors should be called for members that allocate memory
    //  internally, such as std::string, but are not gc targets.
}

// A cache name is any string script chooses: it may hold "/" or "..", and may
// be longer than a file name can be. So it never becomes a path; the directory
// is named by its hash and this file in it keeps the name for keys().
// Names whose hashes collide share a cache, as URLs already do here.
static const char* const s_cacheNameFile = "/name";

bool FetchCacheStream::open(size_t originHashValue, String* cacheName)
{
    auto hashValue = std::to_string(originHashValue);
    m_cacheDirPath = m_cacheDirPath + "/" + hashValue;
    LocalStorageHelper::File::mkdirIfNotExists(m_cacheDirPath);

    m_cacheScopeDirPath = m_cacheDirPath;

    m_cacheDirPath =
        m_cacheDirPath + "/" + std::to_string(cacheName->hashValue());
    LocalStorageHelper::File::mkdirIfNotExists(m_cacheDirPath);

    LocalStorageHelper::Writer writer(m_cacheDirPath + s_cacheNameFile);
    return writer.writeString(cacheName->toUTF8NonGCString());
}

bool FetchCacheStream::open(const std::string& dirName)
{
    m_cacheDirPath = m_cacheDirPath + "/" + dirName;
    LocalStorageHelper::File::mkdirIfNotExists(m_cacheDirPath);

    return true;
}

#if defined(STARFISH_WEBWORKER_HOST)
// Orders the entries of a cache, so no two are the same.
static uint64_t nextEntryTime()
{
    static uint64_t s_lastTime = 0;
    uint64_t now = std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
    s_lastTime = std::max(now, s_lastTime + 1);
    return s_lastTime;
}

static bool writeFile(const std::string& path, uint64_t time,
                      const std::string& requestURL, Response* response,
                      const char* body, size_t size)
{
    Response* source = response->internalResponse()
                           ? response->internalResponse().value()
                           : response;
    // A page may be reading the entry this replaces.
    std::string temporaryPath = path + s_temporarySuffix;
    {
        LocalStorageHelper::Writer writer(temporaryPath);
        RETURN_FALSE_IF_FAILED(writer.writeString(s_responseFormat));
        writer.writeString(std::to_string(time));
        writer.writeString(requestURL);
        writer.writeString(
            std::to_string(static_cast<int>(response->typeValue())));
        writer.writeString(std::to_string(source->status()));
        writer.writeString(std::to_string(source->redirected()));
        writer.writeString(source->url()->toUTF8NonGCString());
        writer.writeString(source->statusText()->toUTF8NonGCString());
        writer.writeString(source->mimeType()->toUTF8NonGCString());
        auto& headers =
            source->headers()->headersData()->httpHeaderMap()->headerMap();
        writer.writeString(std::to_string(headers.size()));
        for (const auto& header : headers) {
            writer.writeString(header.first);
            writer.writeString(header.second);
        }
        writer.writeBuffer(body, size);
    }
    return rename(temporaryPath.data(), path.data()) == 0;
}

std::string FetchCacheStream::writeResponseHead(String* url, Response* response)
{
    auto path = getCachePath(url->hashValue());
    return writeFile(path, nextEntryTime(), url->toUTF8NonGCString(), response,
                     "", 0)
               ? path
               : std::string();
}

void FetchCacheStream::writeResponse(String* url, Response* response,
                                     WriteCallback callback, void* data)
{
    TRACE(SVCWORKER);
    auto path = getCachePath(url->hashValue());
    std::string requestURL = url->toUTF8NonGCString();
    // Taken here as bodies may end in another order than they were put.
    uint64_t time = nextEntryTime();

    if (response->internalResponse()) {
        // It has been received to its end, and script cannot have read it.
        auto buffer = response->internalResponse()
                          ->responseBody()
                          ->body()
                          ->streamBuffer();
        bool written = writeFile(path, time, requestURL, response,
                                 buffer->data(), buffer->size());
        callback(data, written ? path : std::string());
        return;
    }

    Body* body = response->responseBody();
    if (!body->bodyInit().hasValue() && !body->body()) {
        callback(data, writeFile(path, time, requestURL, response, "", 0)
                           ? path
                           : std::string());
        return;
    }
    if (body->bodyDisturbedOrLocked()) {
        callback(data, std::string());
        return;
    }

    struct Params : public gc {
        std::string* path;
        uint64_t time;
        String* requestURL;
        Response* response;
        WriteCallback callback;
        void* data;

        void finish(bool written)
        {
            std::string result;
            if (written) {
                result.swap(*path);
            }
            delete path;
            path = nullptr;
            callback(data, result);
        }
    };
    auto params = new Params;
    params->path = new std::string(path);
    params->time = time;
    params->requestURL = url;
    params->response = response;
    params->callback = callback;
    params->data = data;

    auto instance = response->executionContext()->scriptBindingInstance();
    auto onRead = createScriptFunction(
        instance, std::string(""),
        [](Escargot::ExecutionStateRef* state, ScriptValue thisValue,
           size_t argc, ScriptValue* argv,
           bool isNewExpression) -> ScriptValue {
            auto params = static_cast<Params*>(state->resolveCallee()
                                                   .value()
                                                   ->asFunctionObject()
                                                   ->extraData());
            auto bytes = scriptBufferSourceBytes(argv[0]);
            params->finish(
                bytes &&
                writeFile(*params->path, params->time,
                          params->requestURL->toUTF8NonGCString(),
                          params->response,
                          reinterpret_cast<const char*>(bytes.value().first),
                          bytes.value().second));
            return scriptUndefined();
        },
        1, true, false);
    onRead->asFunctionObject()->setExtraData(params);
    auto onError = createScriptFunction(
        instance, std::string(""),
        [](Escargot::ExecutionStateRef* state, ScriptValue thisValue,
           size_t argc, ScriptValue* argv,
           bool isNewExpression) -> ScriptValue {
            static_cast<Params*>(
                state->resolveCallee().value()->asFunctionObject()->extraData())
                ->finish(false);
            return scriptUndefined();
        },
        1, true, false);
    onError->asFunctionObject()->setExtraData(params);
    body->arrayBuffer()->then(onRead, onError);
}

bool FetchCacheStream::readResponse(String* url, Response* response)
{
    STARFISH_ASSERT(isMainThread());
    TRACE(SVCWORKER);

    auto path = getCachePath(url->hashValue());
    StoredResponse stored;
    RETURN_FALSE_IF_FAILED(stored.read(path));

    response->setType(stored.type);
    response->setCachePath(path);
    Response* target = response;
    if (stored.type == ResponseType::Opaque ||
        stored.type == ResponseType::Opaqueredirect) {
        target = new Response(response->executionContext());
        response->setStatus(0);
        response->setInternalResponse(target);
    }
    target->setUrl(String::fromUTF8(stored.url.data(), stored.url.size()));
    target->setStatus(stored.status);
    target->setStatusText(
        String::fromUTF8(stored.statusText.data(), stored.statusText.size()));
    target->setRedirected(stored.redirected);
    target->setMimeType(
        String::fromUTF8(stored.mimeType.data(), stored.mimeType.size()));
    target->setHeadersFromHeaderMap(stored.headers);
    response->headers()->setGuard(Guard::Immutable);
    target->createReadableStream();
    auto buffer = target->responseBody()->body()->streamBuffer();
    buffer->setMimeType(target->mimeType());
    buffer->push(stored.body.data(), stored.body.size());

    return true;
}

std::vector<std::string> FetchCacheStream::entryURLs()
{
    std::vector<std::string> names;
    LocalStorageHelper::File::getFileNamesInDirectory(
        names, m_cacheDirPath, LocalStorageHelper::File::Type::REGULAR);
    std::map<uint64_t, std::string> entries;
    for (const auto& name : names) {
        // A file whose writing was interrupted.
        if (name.find(s_temporarySuffix) != std::string::npos) {
            continue;
        }
        // Reads no further than it needs, as the bodies may be large.
        LocalStorageHelper::Reader reader(m_cacheDirPath + "/" + name);
        std::string format, time, url;
        if (reader.readString(format) && format == s_responseFormat &&
            reader.readString(time) && reader.readString(url)) {
            entries[std::strtoull(time.data(), nullptr, 10)] = url;
        }
    }
    std::vector<std::string> urls;
    for (const auto& entry : entries) {
        urls.push_back(entry.second);
    }
    return urls;
}

bool FetchCacheStream::deleteEntry(String* url)
{
    auto path = getCachePath(url->hashValue());
    if (!LocalStorageHelper::File::exists(path)) {
        return false;
    }
    LocalStorageHelper::File::remove(path);
    return true;
}
#endif

bool FetchCacheStream::getKeys(size_t cacheScopeDirHash,
                               Escargot::ValueVectorRef* result)
{
    STARFISH_ASSERT(result != nullptr);

    std::vector<std::string> entries;

    std::string cacheScopeDirPath =
        m_cacheDirPath + "/" + std::to_string(cacheScopeDirHash);

    if (!LocalStorageHelper::File::getFileNamesInDirectory(
            entries, cacheScopeDirPath,
            LocalStorageHelper::File::Type::DIRECTORY)) {
        return false;
    }

    for (const auto& entry : entries) {
        std::string name;
        LocalStorageHelper::Reader reader(cacheScopeDirPath + "/" + entry +
                                          s_cacheNameFile);
        if (reader.readString(name)) {
            result->pushBack(Escargot::StringRef::createFromUTF8(
                name.data(), name.length()));
        }
    }
    return true;
}

bool FetchCacheStream::deleteCache(size_t cacheScopeDirHash, String* cacheName)
{
    std::string path = m_cacheDirPath + "/" +
                       std::to_string(cacheScopeDirHash) + "/" +
                       std::to_string(cacheName->hashValue());
    if (!LocalStorageHelper::File::exists(path + s_cacheNameFile)) {
        return false;
    }

    std::vector<std::string> entries;
    LocalStorageHelper::File::getFileNamesInDirectory(
        entries, path, LocalStorageHelper::File::Type::REGULAR);
    for (const auto& entry : entries) {
        LocalStorageHelper::File::remove(path + "/" + entry);
    }
    LocalStorageHelper::File::remove(path);
    return true;
}

std::string FetchCacheStream::getCachePath(size_t urlHashValue)
{
    auto path = m_cacheDirPath + "/" + std::to_string(urlHashValue);
    if (m_useComplexKey) {
        path.append("_").append(std::to_string(longTickCount()));
    }

    return path;
}

} // namespace Starfish

#endif
