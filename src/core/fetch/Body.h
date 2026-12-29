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

#ifndef __StarfishFetchBody__
#define __StarfishFetchBody__

#include "binding/ScriptWrappable.h"
#include "binding/generated/BlobOrBufferSourceOrUSVStringOrReadableStreamUnion.h"
#include "core/modules/resource_request/ResourceRequest.h"

namespace Starfish {

typedef BlobOrBufferSourceOrUSVStringOrReadableStream BodyInit;

class DOMException;
class ReadableStream;
class ArrayBuffer;
class ArrayBufferView;

enum class BodyType {
    Empty,
    ArrayBuffer,
    Blob,
    Document,
    Json,
    Text,
};

class Body : public gc {
    friend class BodyResourceRequestClient;

public:
    Body(ExecutionContext* executionContext);
    Body(ExecutionContext* executionContext, Optional<BodyInit>& bodyInitValue);

    Promise* arrayBuffer();
    Promise* blob();
    Promise* formData();
    Promise* json();
    Promise* text();

    String* extract();
    // Exposes a buffer-source body (ArrayBuffer / ArrayBufferView) as raw
    // bytes so a caller can hand it to ResourceRequest as a binary entity
    // body. Returns false when the body is not a buffer source. As in
    // extract(), an already read body yields an empty range rather than its
    // bytes a second time, so *data is always a valid pointer.
    bool extractBinary(const char** data, size_t* size);

    bool isArrayBufferType();
    bool isArrayBufferViewType();
    bool isBlobType();
    bool isTextType();

    bool bodyUsed();
    bool bodyDisturbedOrLocked();

    Optional<BodyInit> bodyInit() const;
    void setBodyInit(const Optional<BodyInit>& bodyInit);
    void pushResponseData(ResourceRequest* request);

    String* contentType() const
    {
        return m_contentType;
    }

    void copyBody(Body* body);
    void createReadableStream();
    // Copies the bytes of m_bodyInit into the stream, on its first read.
    void fillStream();
    ReadableStream* body()
    {
        return m_readableStream;
    }

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

private:
    void createStreamForBodyInit();
    ArrayBuffer* extractArrayBuffer();
    ArrayBufferView* extractArrayBufferView();
    Blob* extractBlob();
    String* extractText();

    String* extractTextFromBodyInit();

protected:
    ExecutionContext* m_executionContext;
    Optional<BodyInit> m_bodyInit;
    String* m_contentType;
    ResourceRequest* m_resourceRequest;
    ReadableStream* m_readableStream;
    Promise* m_promise;
};
} // namespace Starfish

#endif
