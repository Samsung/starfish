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
#include "core/fetch/Body.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/dom/DOMException.h"
#include "core/util/URL.h"
#include "core/fileapi/Blob.h"
#include "core/fetch/stream/ReadableStream.h"
#include "core/fetch/stream/ReadableStreamBuffer.h"
#include "core/fetch/stream/ReadableStreamDefaultReader.h"

namespace Starfish {

// TODO: find where the mine type should be placed
static const char kTextPlainContentType[] = "text/plain;charset=UTF-8";

class BodyResourceRequestClient : public ResourceRequestClient {
public:
    BodyResourceRequestClient(Body* body)
        : m_body(body)
    {
    }

    // NOTE: consider creating `ResourceRequestClient` class for Body
    virtual void onProgressEvent(ResourceRequest* request,
                                 bool isExplicitAction) override
    {
        ProgressState progState = request->progressState();

        if (progState == ProgressState::InError) {
            auto error = scriptTypeError(
                m_body->executionContext()->scriptBindingInstance(),
                String::fromUTF8("Body is locked"));

            m_body->m_promise->reject(createScriptValue(error));
        }
    }

    virtual void onReadyStateChange(ResourceRequest* request,
                                    bool fromExplicit) override
    {
        if (fromExplicit) {
            if (request->readyState() == ReadyState::Done) {
                // text() made this URL for the request alone; its entry would
                // keep the blob alive.
                URL::revokeObjectURL(m_body->executionContext(),
                                     request->url()->urlString());
                BodyInit body = m_body->m_bodyInit.getValue();

                if (body.isBlobValue()) {
                    String* text = String::fromUTF8(
                        m_body->m_resourceRequest->response().data(),
                        m_body->m_resourceRequest->response().size());
                    m_body->m_promise->fulfill(createScriptValue(text));
                    m_body->m_resourceRequest->response().clear();
                    m_body->m_resourceRequest->response().shrink_to_fit();
                }
            }
        }
    }

private:
    Body* m_body;
};

// The bytes of a Blob or a buffer source, which |body| keeps owning.
static std::pair<const char*, size_t> binaryBodyBytes(BodyInit& body)
{
    if (body.isBlobValue()) {
        auto* blob = body.getBlobValue();
        return { static_cast<const char*>(blob->data()), blob->size() };
    }
    auto byteBuffer = body.getArrayBufferViewOrArrayBufferValue();
    if (byteBuffer.isArrayBufferValue()) {
        auto arrayBuffer = byteBuffer.getArrayBufferValue();
        return { (const char*)arrayBufferRawData(arrayBuffer),
                 arrayBufferByteSize(arrayBuffer) };
    }
    auto arrayBufferView = byteBuffer.getArrayBufferViewValue();
    return { (const char*)arrayBufferViewRawData(arrayBufferView),
             arrayBufferViewByteSize(arrayBufferView) };
}

Body::Body(ExecutionContext* executionContext)
    : m_executionContext(executionContext)
    , m_bodyInit(nullptr)
    , m_contentType(String::emptyString)
    , m_resourceRequest(nullptr)
    , m_readableStream(nullptr)
    , m_promise(new Promise(executionContext->scriptBindingInstance()))
{
}

Body::Body(ExecutionContext* executionContext, Optional<BodyInit>& body)
    : Body(executionContext)
{
    if (body.hasValue()) {
        auto bodyValue = body.getValue();
        if (bodyValue.isReadableStreamValue()) {
            m_readableStream = bodyValue.getReadableStreamValue();
        }
    }
}

void Body::createReadableStream()
{
    if (m_readableStream == nullptr) {
        m_readableStream = new ReadableStream(executionContext());
    }
}

void Body::createStreamForBodyInit()
{
    m_readableStream = new ReadableStream(executionContext());
    m_readableStream->setUnreadBody(this);
}

// https://fetch.spec.whatwg.org/#concept-bodyinit-extract
void Body::fillStream()
{
    BodyInit body = m_bodyInit.getValue();
    auto* buffer = m_readableStream->streamBuffer();
    if (body.isUSVStringValue()) {
        auto text = body.getUSVStringValue()->toUTF8NonGCString();
        buffer->push(text.data(), text.length());
    } else if (body.isBlobValue() ||
               body.isArrayBufferViewOrArrayBufferValue()) {
        auto bytes = binaryBodyBytes(body);
        buffer->push(bytes.first, bytes.second);
    }
}

bool Body::bodyUsed()
{
    return m_readableStream ? m_readableStream->disturbed() : false;
}

bool Body::bodyDisturbedOrLocked()
{
    return m_readableStream ? m_readableStream->isDisturbedOrLocked() : false;
}

Promise* Body::arrayBuffer()
{
    createReadableStream();

    if (m_readableStream->isDisturbedOrLocked()) {
        auto error =
            scriptTypeError(executionContext()->scriptBindingInstance(),
                            String::fromUTF8("Body is locked"));

        m_promise->reject(createScriptValue(error));
        return m_promise;
    }

    m_readableStream->setDisturbed(true);
    m_readableStream->lock();

    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isReadableStreamValue()) {
            ReadableStream* stream = body.getReadableStreamValue();
            if (stream->bodyComplete()) {
                stream->resolveData(m_promise, executionContext(),
                                    BodyType::ArrayBuffer);
            } else {
                stream->addPendingBodyPromise(m_promise, executionContext(),
                                              BodyType::ArrayBuffer);
            }
            return m_promise;
        }

        if (body.isUSVStringValue()) {
            auto value = body.getUSVStringValue();
            auto str = value->toUTF8NonGCString();
            void* buffer = calloc(1, str.length() == 0 ? 1 : str.length());
            if (str.length() > 0) {
                memcpy(buffer, str.data(), str.length());
            }
            // The buffer holds UTF-8 bytes, which outnumber the characters for
            // any non-ASCII text.
            auto scriptArrayBuffer = createScriptArrayBuffer(
                executionContext()->scriptBindingInstance(), buffer,
                str.length());

            m_promise->fulfill(createScriptValue(scriptArrayBuffer));
        } else if (body.isArrayBufferViewOrArrayBufferValue()) {
            auto arrayValue = body.getArrayBufferViewOrArrayBufferValue();
            // FIXME getting ArrayBuffer of ArrayBufferView
            ScriptValue value =
                arrayValue.isArrayBufferValue()
                    ? createScriptValue(arrayValue.getArrayBufferValue())
                    : createScriptValue(arrayValue.getArrayBufferViewValue());
            m_promise->fulfill(value);
        } else if (body.isBlobValue()) {
            auto blob = body.getBlobValue();
            void* newBuffer = malloc(blob->size() == 0 ? 1 : blob->size());
            if (blob->size() > 0 && blob->data()) {
                memcpy(newBuffer, blob->data(), blob->size());
            }
            auto scriptArrayBuffer = createScriptArrayBuffer(
                executionContext()->scriptBindingInstance(), newBuffer,
                blob->size());
            m_promise->fulfill(createScriptValue(scriptArrayBuffer));
        } else if (body.isNoneValue()) {
            auto scriptArrayBuffer = createScriptArrayBuffer(
                executionContext()->scriptBindingInstance(), calloc(1, 1), 0);
            m_promise->fulfill(createScriptValue(scriptArrayBuffer));
        } else {
            STARFISH_UNSUPPORTED("Unsupported BodyInit type in arrayBuffer()");
        }
    } else {
        m_readableStream->resolveData(m_promise, executionContext(),
                                      BodyType::ArrayBuffer);
    }

    m_readableStream->close();
    return m_promise;
}

Promise* Body::blob()
{
    createReadableStream();

    if (m_readableStream->isDisturbedOrLocked()) {
        auto error =
            scriptTypeError(executionContext()->scriptBindingInstance(),
                            String::fromUTF8("Body is locked"));

        m_promise->reject(createScriptValue(error));
        return m_promise;
    }

    m_readableStream->setDisturbed(true);
    m_readableStream->lock();

    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isReadableStreamValue()) {
            ReadableStream* stream = body.getReadableStreamValue();
            if (stream->bodyComplete()) {
                stream->resolveData(m_promise, executionContext(),
                                    BodyType::Blob);
            } else {
                stream->addPendingBodyPromise(m_promise, executionContext(),
                                              BodyType::Blob);
            }
            return m_promise;
        }

        if (body.isUSVStringValue()) {
            auto value = body.getUSVStringValue();
            auto str = value->toUTF8NonGCString();
            void* buffer = calloc(1, str.length() == 0 ? 1 : str.length());
            if (str.length() > 0) {
                memcpy(buffer, str.data(), str.length());
            }

            auto blob = new Blob(executionContext(), str.length(),
                                 contentType(), buffer, false, false, true);

            m_promise->fulfill(blob->scriptValue());
        } else if (body.isBlobValue()) {
            m_promise->fulfill(body.getBlobValue()->scriptValue());
        } else if (body.isArrayBufferViewOrArrayBufferValue()) {
            auto byteBuffer = body.getArrayBufferViewOrArrayBufferValue();
            size_t size = 0;
            void* data = nullptr;
            if (byteBuffer.isArrayBufferValue()) {
                auto ab = byteBuffer.getArrayBufferValue();
                size = arrayBufferByteSize(ab);
                data = arrayBufferRawData(ab);
            } else {
                auto abv = byteBuffer.getArrayBufferViewValue();
                size = arrayBufferViewByteSize(abv);
                data = arrayBufferViewRawData(abv);
            }
            void* buffer = calloc(1, size == 0 ? 1 : size);
            if (size > 0 && data) {
                memcpy(buffer, data, size);
            }
            auto blob = new Blob(executionContext(), size, contentType(),
                                 buffer, false, false, true);
            m_promise->fulfill(blob->scriptValue());
        } else if (body.isNoneValue()) {
            auto blob = new Blob(executionContext(), 0, contentType(),
                                 calloc(1, 1), false, false, true);
            m_promise->fulfill(blob->scriptValue());
        } else {
            STARFISH_UNSUPPORTED("Unsupported BodyInit type in blob()");
        }
    } else {
        m_readableStream->resolveData(m_promise, executionContext(),
                                      BodyType::Blob);
    }

    m_readableStream->close();
    return m_promise;
}

Promise* Body::json()
{
    createReadableStream();

    if (m_readableStream->isDisturbedOrLocked()) {
        auto error =
            scriptTypeError(executionContext()->scriptBindingInstance(),
                            String::fromUTF8("Body is locked"));

        m_promise->reject(createScriptValue(error));
        return m_promise;
    }

    m_readableStream->setDisturbed(true);
    m_readableStream->lock();

    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isReadableStreamValue()) {
            ReadableStream* stream = body.getReadableStreamValue();
            if (stream->bodyComplete()) {
                stream->resolveData(m_promise, executionContext(),
                                    BodyType::Json);
            } else {
                stream->addPendingBodyPromise(m_promise, executionContext(),
                                              BodyType::Json);
            }
            return m_promise;
        }

        if (body.isUSVStringValue() ||
            body.isArrayBufferViewOrArrayBufferValue()) {
            String* text = extractTextFromBodyInit();
            Optional<ScriptValue> parseError;
            ScriptValue jsonObject = parseJSONOrError(
                executionContext()->scriptBindingInstance(), text, parseError);
            if (parseError.hasValue()) {
                m_promise->reject(parseError.value());
            } else {
                m_promise->fulfill(jsonObject);
            }
        } else if (body.isNoneValue()) {
            auto error = scriptTypeError(
                executionContext()->scriptBindingInstance(),
                String::fromUTF8("Unexpected end of JSON input"));
            m_promise->reject(createScriptValue(error));
        } else if (body.isBlobValue()) {
            STARFISH_UNSUPPORTED("Blob to json()");
        } else {
            STARFISH_UNSUPPORTED("Unsupported BodyInit type in json()");
        }
    } else {
        m_readableStream->resolveData(m_promise, executionContext(),
                                      BodyType::Json);
    }

    m_readableStream->close();
    return m_promise;
}

Promise* Body::formData()
{
    STARFISH_UNSUPPORTED("A Promise that resolves with a FormData object.");
    auto promise = new Promise(executionContext()->scriptBindingInstance());
    promise->reject((new DOMException(executionContext(),
                                      DOMException::Code::SCRIPT_TYPE_ERR,
                                      "formData() is not supported"))
                        ->scriptValue());
    return promise;
}

struct BodyPromiseHandle : public gc {
    Body* body;
    Promise* promise;
    BodyPromiseHandle(Body* b, Promise* p)
    {
        body = b;
        promise = p;
    }
};

Promise* Body::text()
{
    createReadableStream();

    if (m_readableStream->isDisturbedOrLocked()) {
        auto error =
            scriptTypeError(executionContext()->scriptBindingInstance(),
                            String::fromUTF8("Body is locked"));

        m_promise->reject(createScriptValue(error));
        return m_promise;
    }

    m_readableStream->setDisturbed(true);
    m_readableStream->lock();

    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isReadableStreamValue()) {
            ReadableStream* stream = body.getReadableStreamValue();
            if (stream->bodyComplete()) {
                stream->resolveData(m_promise, executionContext(),
                                    BodyType::Text);
            } else {
                stream->addPendingBodyPromise(m_promise, executionContext(),
                                              BodyType::Text);
            }
            return m_promise;
        }

        if (body.isUSVStringValue() ||
            body.isArrayBufferViewOrArrayBufferValue()) {
            String* text = extractTextFromBodyInit();
            m_promise->fulfill(createScriptValue(text));
        } else if (body.isBlobValue()) {
            String* url = URL::createObjectURL(body.getBlobValue());
            if (!m_resourceRequest) {
                m_resourceRequest = new ResourceRequest(executionContext());
            }
            m_resourceRequest->addResourceRequestClient(
                new BodyResourceRequestClient(this));

            RequestData* reqData = new RequestData();
            reqData->m_url =
                new ResourceURL(url, executionContext()->baseURL()->baseURI());
            reqData->m_syncLevel = RequestSyncLevel::NeverSync;
            m_resourceRequest->open(reqData, new HeadersData());
            m_resourceRequest->send();
        } else if (body.isNoneValue()) {
            m_promise->fulfill(createScriptValue(String::emptyString));
        } else {
            STARFISH_UNSUPPORTED("Unsupported BodyInit type in text()");
        }
    } else {
        m_readableStream->resolveData(m_promise, executionContext(),
                                      BodyType::Text);
    }
    m_readableStream->close();
    return m_promise;
}

ArrayBuffer* Body::extractArrayBuffer()
{
    STARFISH_UNIMPLEMENTED();
    return nullptr;
}

ArrayBufferView* Body::extractArrayBufferView()
{
    STARFISH_UNIMPLEMENTED();
    return nullptr;
}

Blob* Body::extractBlob()
{
    STARFISH_UNIMPLEMENTED();
    return nullptr;
}

String* Body::extractText()
{
    String* result = String::emptyString;
    createReadableStream();
    if (m_readableStream->isDisturbedOrLocked()) {
        return result;
    }
    m_readableStream->lock();
    result = extractTextFromBodyInit();
    m_readableStream->close();
    return result;
}

String* Body::extract()
{
    String* result = String::emptyString;
    if (isTextType()) {
        // Currently, it is possible only in case of text because resource
        // request supports only string type.
        result = extractText();
    } else if (isArrayBufferType()) {
        STARFISH_UNSUPPORTED("Resolving body as ArrayBuffer");
    } else if (isArrayBufferViewType()) {
        STARFISH_UNSUPPORTED("Resolving body as ArrayBufferView");
    } else if (isBlobType()) {
        STARFISH_UNSUPPORTED("Resolving body as Blob");
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
    return result;
}

bool Body::extractBinary(const char** data, size_t* size)
{
    *data = "";
    *size = 0;

    if (!m_bodyInit.hasValue()) {
        return false;
    }
    BodyInit body = m_bodyInit.getValue();
    if (!body.isArrayBufferViewOrArrayBufferValue() && !body.isBlobValue()) {
        return false;
    }

    createReadableStream();
    if (m_readableStream->isDisturbedOrLocked()) {
        // As in extractText(): an already read body extracts to nothing.
        return true;
    }
    m_readableStream->lock();

    auto bytes = binaryBodyBytes(body);
    *data = bytes.first;
    *size = bytes.second;

    m_readableStream->close();
    return true;
}

String* Body::extractTextFromBodyInit()
{
    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isUSVStringValue()) {
            return body.getUSVStringValue();
        } else if (body.isArrayBufferViewOrArrayBufferValue()) {
            auto byteBuffer = body.getArrayBufferViewOrArrayBufferValue();
            if (byteBuffer.isArrayBufferValue()) {
                auto arrayBuffer = byteBuffer.getArrayBufferValue();
                auto buffer = arrayBufferRawData(arrayBuffer);
                auto size = arrayBufferByteSize(arrayBuffer);
                return String::fromUTF8((const char*)buffer, size);
            } else {
                auto arrayBufferView = byteBuffer.getArrayBufferViewValue();
                auto buffer = arrayBufferViewRawData(arrayBufferView);
                auto size = arrayBufferViewByteSize(arrayBufferView);
                return String::fromUTF8((const char*)buffer, size);
            }
        }
    }
    return String::emptyString;
}

Optional<BodyInit> Body::bodyInit() const
{
    // TODO: in case that m_bodyUsed is True
    return m_bodyInit;
}

void Body::setBodyInit(const Optional<BodyInit>& bodyInitValue)
{
    m_bodyInit = bodyInitValue;

    if (!m_bodyInit.hasValue()) {
        m_readableStream = nullptr;
        return;
    }

    auto bodyInit = m_bodyInit.getValue();
    if (bodyInit.isReadableStreamValue()) {
        m_readableStream = bodyInit.getReadableStreamValue();
        return;
    }

    // extract Body : https://fetch.spec.whatwg.org/#body-mixin
    createStreamForBodyInit();

    if (bodyInit.isUSVStringValue()) {
        m_contentType = String::createASCIIString(kTextPlainContentType);
    } else if (bodyInit.isBlobValue()) {
        m_contentType = bodyInit.getBlobValue()->type();
    } else if (bodyInit.isArrayBufferViewOrArrayBufferValue()) {
        // https://fetch.spec.whatwg.org/#bodyinit-safely-extract - a buffer
        // source has no associated Content-Type.
    } else if (bodyInit.isNoneValue()) {
        // NoneValue has no associated Content-Type.
    } else {
        STARFISH_UNSUPPORTED("BodyInit for types other than String and Blob");
    }
}

void Body::pushResponseData(ResourceRequest* request)
{
    createReadableStream();
    auto response = request->response();
    auto responseType = request->bodyType();

    auto streamBuffer = m_readableStream->streamBuffer();
    streamBuffer->setType(responseType);
    streamBuffer->setMimeType(request->responseMimeType());
    streamBuffer->push(response.data(), response.size());
}

void Body::copyBody(Body* body)
{
    auto contentType = body->contentType()->toUTF8NonGCString();
    m_contentType = String::fromUTF8(contentType.data(), contentType.size());

    auto srcBody = body->bodyInit();
    if (srcBody.hasValue()) {
        BodyInit srcBodyValue = srcBody.getValue();
        if (srcBodyValue.isUSVStringValue()) {
            // A String is immutable, so both bodies can share it.
            m_bodyInit =
                BodyInit::createUSVString(srcBodyValue.getUSVStringValue());
        } else if (srcBodyValue.isArrayBufferViewOrArrayBufferValue()) {
            m_bodyInit = BodyInit::createArrayBufferViewOrArrayBuffer(
                srcBodyValue.getArrayBufferViewOrArrayBufferValue());
        } else if (srcBodyValue.isBlobValue()) {
            // A Blob is immutable, so both bodies can share it.
            m_bodyInit = BodyInit::createBlob(srcBodyValue.getBlobValue());
        } else if (srcBodyValue.isReadableStreamValue()) {
            // shortcut: a stream body is neither moved (new Request(request))
            // nor teed (clone()) as the spec does, and would be lost, so it
            // is refused; carry it once streams can be teed.
            throw new DOMException(executionContext(),
                                   DOMException::Code::SCRIPT_TYPE_ERR,
                                   "A ReadableStream body cannot be copied");
        } else {
            STARFISH_UNSUPPORTED("Copying this BodyInit type");
        }
        createStreamForBodyInit();
    } else {
        if (body->body()) {
            createReadableStream();
            auto srcBuffer = body->body()->streamBuffer();
            auto destBuffer = m_readableStream->streamBuffer();

            if (destBuffer->size() > 0) {
                destBuffer->clear();
            }

            destBuffer->push(srcBuffer->data(), srcBuffer->size());
            destBuffer->setType(srcBuffer->type());
            destBuffer->setMimeType(srcBuffer->mineType());
        }
    }
}

bool Body::isArrayBufferType()
{
    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isArrayBufferViewOrArrayBufferValue()) {
            if (body.getArrayBufferViewOrArrayBufferValue()
                    .isArrayBufferValue()) {
                return true;
            }
        }
    }
    return false;
}

bool Body::isArrayBufferViewType()
{
    if (m_bodyInit.hasValue()) {
        BodyInit body = m_bodyInit.getValue();
        if (body.isArrayBufferViewOrArrayBufferValue()) {
            if (body.getArrayBufferViewOrArrayBufferValue()
                    .isArrayBufferViewValue()) {
                return true;
            }
        }
    }
    return false;
}

bool Body::isBlobType()
{
    if (m_bodyInit.hasValue() && m_bodyInit.getValue().isBlobValue()) {
        return true;
    }
    return false;
}

bool Body::isTextType()
{
    String* contentTypeStr = contentType();
    if (contentTypeStr) {
        return contentTypeStr->equals(kTextPlainContentType);
    }
    return false;
}
}; // namespace Starfish
