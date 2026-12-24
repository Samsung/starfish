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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    !defined(__StarfishServiceWorkerFetchCacheStream__)
#define __StarfishServiceWorkerFetchCacheStream__

#include "platform/network/http/HTTPUtil.h"

namespace Escargot {
class ValueVectorRef;
}

namespace Starfish {

class Response;
class String;
enum class ResponseType;

// A response as it is kept in a file, which is how a cache stores one and how
// the service worker process hands one to the page.
// https://fetch.spec.whatwg.org/#concept-response
struct StoredResponse {
    // The type script sees. The other members are the internal response's, so
    // an opaque response keeps what the page needs to use it.
    ResponseType type;
    std::string url;
    uint32_t status{ 0 };
    std::string statusText;
    bool redirected{ false };
    std::string mimeType;
    HeaderMap headers;
    std::vector<char> body;

    // False when there is no such file, or it has another format.
    bool read(const std::string& path);
};

class FetchCacheStream : public gc {
public:
    FetchCacheStream(const std::string& rootPath, bool useComplexKey = false);
    virtual ~FetchCacheStream();

    bool open(size_t originHashValue, String* cacheName);
    bool open(const std::string& dirName);

#if defined(STARFISH_WEBWORKER_HOST)
    // Stores the response without its body. Returns an empty path on failure.
    std::string writeResponseHead(String* url, Response* response);

    // |path| is empty if the response could not be stored.
    typedef void (*WriteCallback)(void* data, const std::string& path);
    // Reads the response's body to its end, then stores the response.
    void writeResponse(String* url, Response* response, WriteCallback callback,
                       void* data);

    bool readResponse(String* url, Response* response);

    // The request URLs of the cache's entries, in the order they were added.
    std::vector<std::string> entryURLs();
    // False when there is no such entry.
    bool deleteEntry(String* url);
#endif

    bool getKeys(size_t cacheScopeDirHash, Escargot::ValueVectorRef* result);
    bool deleteCache(size_t cacheScopeDirHash, String* cacheName);

    DEFINE_GETTER(bool, useComplexKey);

    const std::string& cacheDirPath()
    {
        return m_cacheDirPath;
    }

private:
    std::string m_cacheDirPath;
    std::string m_cacheScopeDirPath;
    bool m_useComplexKey;

    std::string getCachePath(size_t urlHashValue);
};
} // namespace Starfish

#endif
