/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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
#include <curl/curl.h>

#include "Starfish.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "core/dom/ExecutionContext.h"
#include "core/dom/WebOrigin.h"
#include "core/fileapi/Blob.h"
#include "core/util/Base64.h"
#include "platform/file/PlatformFile.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/modules/resource_request/ResourceRequestJob.h"
#include "core/modules/resource_request/NetworkURLResourceRequestJobDelegate.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/util/URL.h"
#include "core/page/WebBase.h"
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/serviceworker/host/ServiceWorkerAgent.h"
#include "core/modules/serviceworker/host/ServiceWorkerHostJobHandler.h"
#include "core/modules/serviceworker/host/ServiceWorkerServer.h"
#endif

namespace Starfish {

// [uriReserved] ; / ? : @ & = + $ ,
inline static bool isURIReservedOrSharp(char16_t ch)
{
    return ch == ';' || ch == '/' || ch == '?' || ch == ':' || ch == '@' ||
           ch == '&' || ch == '=' || ch == '+' || ch == '$' || ch == ',' ||
           ch == '#';
}

inline static bool isDecimalDigit(char16_t ch)
{
    return ('0' <= ch && ch <= '9');
}

inline static bool isHexadecimalDigit(char16_t ch)
{
    return isDecimalDigit(ch) || ('A' <= ch && ch <= 'F') ||
           ('a' <= ch && ch <= 'f');
}

inline static bool twocharToHexaDecimal(char16_t ch1, char16_t ch2,
                                        unsigned char* res)
{
    if (!isHexadecimalDigit(ch1) || !isHexadecimalDigit(ch2))
        return false;
    *res = (((ch1 & 0x10) ? (ch1 & 0xf) : ((ch1 & 0xf) + 9)) << 4) |
           ((ch2 & 0x10) ? (ch2 & 0xf) : ((ch2 & 0xf) + 9));
    return true;
}

inline static bool codeUnitToHexaDecimal(const UTF16StringDataNonGCStd& str,
                                         size_t start, unsigned char* res)
{
    STARFISH_ASSERT(str.length() > start + 2);
    if (str[start] != '%')
        return false;
    bool succeed = twocharToHexaDecimal(str[start + 1], str[start + 2], res);
    // The two most significant bits of res should be 10.
    return succeed && (*res & 0xC0) == 0x80;
}

static Optional<String*> decodeURI(String* uriString, bool noComponent = true)
{
    UTF16StringDataNonGCStd unescaped;
    auto u16String = uriString->toUTF16NonGCString();
    size_t strLen = u16String.length();

    for (size_t i = 0; i < strLen; i++) {
        char16_t t = u16String[i];
        if (t != '%') {
            unescaped += t;
        } else {
            size_t start = i;
            if (i + 2 >= strLen) {
                // error
                return Optional<String*>();
            }
            char16_t next = u16String[i + 1];
            char16_t nextnext = u16String[i + 2];

            // char to hex
            unsigned char b = 0;
            if (!twocharToHexaDecimal(next, nextnext, &b)) {
                // error
                return Optional<String*>();
            }
            i += 2;

            // most significant bit in b is 0
            if (!(b & 0x80)) {
                // let C be the character with code unit value B.
                // if C is not in reservedSet, then let S be the String
                // containing only the character C.
                // else, C is in reservedSet, Let S be the substring of string
                // from position start to position k included.
                const char16_t c = b & 0x7f;
                if (noComponent && isURIReservedOrSharp(c)) {
                    unescaped += u16String[start];
                    unescaped += u16String[start + 1];
                    unescaped += u16String[start + 2];
                } else {
                    unescaped += c;
                }
            } else { // most significant bit in b is 1
                unsigned char b_tmp = b;
                int n = 1;
                while (n < 5) {
                    b_tmp <<= 1;
                    if ((b_tmp & 0x80) == 0) {
                        break;
                    }
                    n++;
                }
                if (n == 1 || n == 5 || (i + (3 * (n - 1)) >= strLen)) {
                    // error
                    return Optional<String*>();
                }
                unsigned char octets[4];
                octets[0] = b;

                int j = 1;
                while (j < n) {
                    if (!codeUnitToHexaDecimal(u16String, ++i,
                                               &b)) { // "%XY" type
                        // error
                        return Optional<String*>();
                    }
                    i += 2;
                    octets[j] = b;
                    j++;
                }
                STARFISH_ASSERT(n == 2 || n == 3 || n == 4);
                unsigned int v = 0;
                if (n == 2) {
                    v = (octets[0] & 0x1F) << 6 | (octets[1] & 0x3F);
                    if ((octets[0] == 0xC0) || (octets[0] == 0xC1)) {
                        // error
                        return Optional<String*>();
                    }
                } else if (n == 3) {
                    v = (octets[0] & 0x0F) << 12 | (octets[1] & 0x3F) << 6 |
                        (octets[2] & 0x3F);
                    if ((0xD800 <= v && v <= 0xDFFF) ||
                        ((octets[0] == 0xE0) &&
                         ((octets[1] < 0xA0) || (octets[1] > 0xBF)))) {
                        // error
                        return Optional<String*>();
                    }
                } else if (n == 4) {
                    v = (octets[0] & 0x07) << 18 | (octets[1] & 0x3F) << 12 |
                        (octets[2] & 0x3F) << 6 | (octets[3] & 0x3F);
                    if ((octets[0] == 0xF0) &&
                        ((octets[1] < 0x90) || (octets[1] > 0xBF))) {
                        // error
                        return Optional<String*>();
                    }
                }
                if (v >= 0x10000) {
                    const char16_t l = (((v - 0x10000) & 0x3ff) + 0xdc00);
                    const char16_t h =
                        ((((v - 0x10000) >> 10) & 0x3ff) + 0xd800);
                    unescaped += h;
                    unescaped += l;
                } else {
                    const char16_t l = v & 0xFFFF;
                    unescaped += l;
                }
            }
        }
    }
    return Optional<String*>(
        String::fromUTF16(unescaped.data(), unescaped.size()));
}

void ResourceRequestJobInterface::dispatchWorker(
    ResourceRequest* request, String* arg,
    void (*worker)(ResourceRequest*, String*))
{
    if (request->isSync()) {
        MicroTaskExecutionManager m(request->executionContext()
                                        ->scriptBindingInstance()
                                        ->engineInstance());
        worker(request, arg);
    } else {
        size_t handle = request->webBase()->messageLoop()->addIdler(
            request->globalScope(),
            [](size_t handle, void* data, void* data1, void* data2) {
                ResourceRequest* request = (ResourceRequest*)data;
                request->removeIdlerHandle(handle);
                auto worker =
                    reinterpret_cast<void (*)(ResourceRequest*, String*)>(
                        data2);
                MicroTaskExecutionManager m(request->executionContext()
                                                ->scriptBindingInstance()
                                                ->engineInstance());
                worker(request, (String*)data1);
            },
            request, arg, (void*)worker);
        request->pushIdlerHandle(handle);
    }
}

ResourceRequestJobInterface* ResourceRequestJobDelegateFactory::createJob(
    ResourceRequest* proxy)
{
    if (proxy->url()->isFileURL()) {
        return new FileURLResourceRequestJobDelegate(proxy);
    } else if (proxy->url()->isDataURL()) {
        return new DataURLResourceRequestJobDelegate(proxy);
    } else if (proxy->url()->isBlobURL()) {
        return new BlobURLResourceRequestJobDelegate(proxy);
    } else if (proxy->url()->isAboutURL()) {
        return new AboutURLResourceRequestJobDelegate(proxy);
    } else if (proxy->url()->isHTTPFamilyURL()) {
        return new NetworkURLResourceRequestJobDelegate(proxy);
    } else if (proxy->url()->isJavascriptURL()) {
        return new JavaScriptURLResourceRequestJobDelegate(proxy);
    } else {
        return new UnknownURLResourceRequestJobDelegate(proxy);
    }
}

FileURLResourceRequestJobDelegate::FileURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void FileURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    STARFISH_ASSERT(m_orgProxy->url()->isFileURL());
    // this area doesn't require lock.
    // reading file does not require thread
    String* path = m_orgProxy->url()->getUrlPathString();
    auto decodedPath = decodeURI(path);
    if (decodedPath.hasValue()) {
        path = decodedPath.getValue();
    } else {
        auto s = m_orgProxy->url()->urlString()->toUTF8NonGCString();
        STARFISH_LOG_WARN("failed to open, %d: %s", __LINE__, s.data());
        m_orgProxy->m_responseData->m_status = 0;
        m_orgProxy->handleError(ProgressState::InError,
                                RequestErrorType::BadURLError);
        return;
    }

    String* filePath = path->substring(7, path->length() - 7);
    dispatchWorker(m_orgProxy, filePath,
                   &FileURLResourceRequestJobDelegate::worker);
}

void FileURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                               String* filePath)
{
    // Navigate grants no file access. Check in the dispatched job so
    // asynchronous requests keep asynchronous error notification.
    if (!request->executionContext()->allowLocalFileAccess(request->url())) {
        request->m_responseData->m_status = 0;
        request->handleError(ProgressState::InError,
                             RequestErrorType::FileError);
        return;
    }

    // A file response has no HTTP Content-Type header. Recognize
    // JavaScript file extensions before script loaders check the MIME type.
    if (filePath->endsWith(".js", false) || filePath->endsWith(".mjs", false)) {
        request->m_responseData->m_mimeType =
            String::createASCIIString("text/javascript");
    }

    std::string u8Path = filePath->toUTF8NonGCString();
    if (request->webBase()->m_resolveFilePathCallback) {
        // custom I/O path
        u8Path = request->webBase()->m_resolveFilePathCallback(u8Path.data());

        auto handle = request->webBase()->m_fileOpenCallback(u8Path.data());
        if (!handle) {
            auto s = request->url()->urlString()->toUTF8NonGCString();
            STARFISH_LOG_WARN("failed to open, %d: %s", __LINE__, s.data());
            request->m_responseData->m_status = 0;
            request->handleError(ProgressState::InError,
                                 RequestErrorType::FileError);
            return;
        }

        request->m_responseData->m_status = 200;
        request->changeReadyState(ReadyState::HeadersReceived, true);
        request->changeReadyState(ReadyState::Loading, true);
        size_t responseLength =
            request->webBase()->m_fileLengthCallback(handle);
        request->response().resize(responseLength);
        request->webBase()->m_fileReadCallback(
            (uint8_t*)request->response().data(), request->response().size(),
            handle);
        request->webBase()->m_fileCloseCallback(handle);
        request->handleResponseEOF();
        return;
    }

    auto fio = PlatformFile::open(u8Path, PlatformFile::Read);
    if (fio) {
        request->m_responseData->m_status = 200;
        request->changeReadyState(ReadyState::HeadersReceived, true);
        request->changeReadyState(ReadyState::Loading, true);
        size_t responseLength = fio->size();
        request->response().resize(responseLength);
        fio->read(request->response().data(), sizeof(const char),
                  responseLength);
        fio.reset();
        request->handleResponseEOF();
    } else {
        auto s = request->url()->urlString()->toUTF8NonGCString();
        STARFISH_LOG_WARN("failed to open, %d: %s", __LINE__, s.data());
        request->m_responseData->m_status = 0;
        request->handleError(ProgressState::InError,
                             RequestErrorType::FileError);
    }
}

DataURLResourceRequestJobDelegate::DataURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void DataURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    STARFISH_ASSERT(m_orgProxy->url()->isDataURL());
    // this area doesn't require lock.
    // reading url does not require thread
    dispatchWorker(m_orgProxy, m_orgProxy->url()->urlString(),
                   &DataURLResourceRequestJobDelegate::worker);
}

void DataURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                               String* url)
{
    // Fetch's data: URL processor serializes the URL excluding its fragment.
    size_t fragment = url->indexOf('#');
    size_t end = fragment == SIZE_MAX ? url->length() : fragment;
    size_t idxColon = url->indexOf(':');
    size_t idx = url->indexOf(',');
    if (idx >= end || idxColon >= idx) {
        request->handleError(ProgressState::InError,
                             RequestErrorType::BadURLError);
        return;
    }
    String* mimeType =
        url->substring(idxColon + 1, idx - idxColon - 1)->toASCIILower();
    // Fetch permits spaces between the final semicolon and "base64".
    size_t typeEnd = mimeType->length();
    while (typeEnd && mimeType->charAt(typeEnd - 1) == ' ') {
        --typeEnd;
    }
    if (typeEnd < mimeType->length()) {
        mimeType = mimeType->substring(0, typeEnd);
    }
    bool base64 = false;
    if (mimeType->endsWith("base64")) {
        size_t semicolonEnd = typeEnd - 6;
        while (semicolonEnd && mimeType->charAt(semicolonEnd - 1) == ' ') {
            --semicolonEnd;
        }
        if (semicolonEnd && mimeType->charAt(semicolonEnd - 1) == ';') {
            base64 = true;
            mimeType = mimeType->substring(0, semicolonEnd - 1);
        }
    }

    // Fetch percent-decodes the UTF-8 bytes. An escape can represent any
    // octet (including an invalid UTF-8 byte), and a stray '%' is literal.
    auto bytes = url->substring(idx + 1, end - idx - 1)->toUTF8NonGCString();
    size_t written = 0;
    for (size_t i = 0; i < bytes.size(); ++i) {
        unsigned char octet = bytes[i];
        if (octet == '%' && bytes.size() - i >= 3 &&
            twocharToHexaDecimal(bytes[i + 1], bytes[i + 2], &octet)) {
            i += 2;
        }
        bytes[written++] = octet;
    }
    bytes.resize(written);
    if (base64 && !Base64Utils::forgivingBase64Decode(bytes)) {
        request->handleError(ProgressState::InError,
                             RequestErrorType::BadURLError);
        return;
    }
    request->m_responseData->m_status = 200;
    request->m_responseData->m_mimeType = mimeType;
    request->changeReadyState(ReadyState::HeadersReceived, true);
    request->changeReadyState(ReadyState::Loading, true);
    request->response().assign(bytes.begin(), bytes.end());

    request->handleResponseEOF();
}

AboutURLResourceRequestJobDelegate::AboutURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void AboutURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    STARFISH_ASSERT(m_orgProxy->url()->isAboutURL());
    // this area doesn't require lock.
    dispatchWorker(m_orgProxy, m_orgProxy->url()->urlString(),
                   &AboutURLResourceRequestJobDelegate::worker);
}

void AboutURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                                String* url)
{
    if (request->url()->pathname()->equalsIgnoreCase("blank")) {
        request->m_responseData->m_status = 200;
    } else {
        request->m_responseData->m_status = 404;
    }

    request->changeReadyState(ReadyState::HeadersReceived, true);
    request->changeReadyState(ReadyState::Loading, true);
    request->handleResponseEOF();
}

JavaScriptURLResourceRequestJobDelegate::
    JavaScriptURLResourceRequestJobDelegate(ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void JavaScriptURLResourceRequestJobDelegate::send(String* body,
                                                   bool allowCache)
{
    STARFISH_ASSERT(m_orgProxy->url()->isJavascriptURL());
    // this area doesn't require lock.
    dispatchWorker(m_orgProxy, m_orgProxy->url()->urlString(),
                   &JavaScriptURLResourceRequestJobDelegate::worker);
}

void JavaScriptURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                                     String* url)
{
    request->m_responseData->m_status = 200;
    request->changeReadyState(ReadyState::HeadersReceived, true);
    request->changeReadyState(ReadyState::Loading, true);
    request->handleResponseEOF();
}

UnknownURLResourceRequestJobDelegate::UnknownURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void UnknownURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    // this area doesn't require lock.
    dispatchWorker(m_orgProxy, m_orgProxy->url()->urlString(),
                   &UnknownURLResourceRequestJobDelegate::worker);
}

void UnknownURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                                  String* url)
{
    request->m_responseData->m_status = 404;
    request->changeReadyState(ReadyState::HeadersReceived, true);
    request->changeReadyState(ReadyState::Loading, true);
    request->handleResponseEOF();
}

BlobURLResourceRequestJobDelegate::BlobURLResourceRequestJobDelegate(
    ResourceRequest* proxy)
    : m_orgProxy(proxy)
{
}

void BlobURLResourceRequestJobDelegate::send(String* body, bool allowCache)
{
    auto* request = m_orgProxy;
    STARFISH_ASSERT(request->url()->isBlobURL());

    // Fetch captures its blob URL entry before the caller can revoke the URL.
    // https://fetch.spec.whatwg.org/#scheme-fetch
    Optional<Blob*> blob;
    BlobURLStore store;
    auto* context = request->executionContext();
    auto* webBase = context->webBase();
    if (WebBase::stringToBlobURLString(request->url()->urlString(), store)) {
        if (webBase->isValidBlobURL(store)) {
            if (request->requestMode() == RequestMode::Navigate ||
                !store.m_environmentOrigin->isOpaque() ||
                store.m_environmentOrigin->isSameOrigin(context->webOrigin())) {
                blob = static_cast<Blob*>(store.m_blob);
            }
        }
#if defined(STARFISH_ENABLE_WORKER)
        else if (auto snapshot = webBase->workerBlobURLSnapshot(
                     store, context->webOrigin())) {
            auto size = snapshot->bytes.size();
            auto* bytes = GC_MALLOC_ATOMIC_IGNORE_OFF_PAGE(size);
            if (size) {
                memcpy(bytes, snapshot->bytes.data(), size);
            }
            auto* mimeType = String::fromUTF8(snapshot->mimeType.data(),
                                              snapshot->mimeType.size());
            blob = new Blob(context, size, mimeType, bytes, false, false);
        }
#endif
    }

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
    if (!blob && !request->isSync() &&
        ServiceWorkerAgent::instance()
            ->serviceWorkerServer()
            ->jobHandler()
            ->fetchBlobURL(request)) {
        return;
    }
#endif

    if (request->isSync()) {
        worker(request, blob);
    } else {
        auto handle = request->webBase()->messageLoop()->addIdler(
            request->globalScope(),
            [](size_t id, void* data, void* entry) {
                auto* request = static_cast<ResourceRequest*>(data);
                request->removeIdlerHandle(id);
                worker(request, static_cast<Blob*>(entry));
            },
            request, blob.valueOr(nullptr));
        request->pushIdlerHandle(handle);
    }
}

void BlobURLResourceRequestJobDelegate::worker(ResourceRequest* request,
                                               Optional<Blob*> blob)
{
    MicroTaskExecutionManager scope(
        request->executionContext()->scriptBindingInstance()->engineInstance());
    if (!blob) {
        request->handleError(ProgressState::InError,
                             RequestErrorType::BadURLError);
        return;
    }

    request->m_responseData->m_status = 200;
    request->m_responseData->m_mimeType = blob->type();
    request->changeReadyState(ReadyState::HeadersReceived, true);
    request->changeReadyState(ReadyState::Loading, true);
    if (blob->size()) {
        auto* bytes = static_cast<const char*>(blob->data());
        request->response().assign(bytes, bytes + blob->size());
    }

    request->handleResponseEOF();
}

} // namespace Starfish
