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

#ifndef __StarfishBlob__
#define __StarfishBlob__

#include <string>
#include <vector>
#include "binding/ScriptWrappable.h"
#include "core/serialize/Serializer.h"
#include "binding/generated/BufferSourceOrBlobOrDOMStringUnion.h"
#include "core/fileapi/BlobPropertyBag.h"

namespace Starfish {

class ExecutionContext;
class Promise;

class Blob : public ScriptWrappable, public Serializable {
public:
    struct BlobData {
        uint64_t m_size = 0;
        String* m_type = String::emptyString;
        void* m_data = nullptr;
        bool m_isClosed = false;
        bool m_isEntryOfBlobURLStore = false;
        bool m_isAllocatedByMalloc = false;

        BlobData()
        {
        }

        BlobData(uint64_t size, String* type, void* data, bool isClosed,
                 bool isEntryOfBlobURLStore, bool isAllocatedByMalloc = false)
            : m_size(size)
            , m_type(type)
            , m_data(data)
            , m_isClosed(isClosed)
            , m_isEntryOfBlobURLStore(isEntryOfBlobURLStore)
            , m_isAllocatedByMalloc(isAllocatedByMalloc)
        {
        }
    };

    // idl constructors.
    Blob(ExecutionContext* executionContext);
    Blob(ExecutionContext* executionContext,
         const GCVector<BufferSourceOrBlobOrDOMString>& blobParts);
    Blob(ExecutionContext* executionContext,
         const GCVector<BufferSourceOrBlobOrDOMString>& blobParts,
         const BlobPropertyBag& options);

    // lagacy constructors.
    Blob(ExecutionContext* executionContext, uint64_t size, String* type,
         void* data, bool isClosed, bool isEntryOfBlobURLStore,
         bool isAllocatedByMalloc = false);
    Blob(ExecutionContext* executionContext, BlobData blobData);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(Blob)

    virtual bool isSerializable() const override;
    virtual Serializable* toSerializable() const override;

    virtual SerializedData* serialize(SerializingMap& memory) override;
    virtual void deserialize(SerializedData* serialized,
                             DeserializingMap& memory) const override
    {
    }

    void finalize()
    {
        if (m_blobData.m_isAllocatedByMalloc) {
            free(m_blobData.m_data);
        }
    }

    void* data()
    {
        return m_blobData.m_data;
    }

    uint64_t size()
    {
        return m_blobData.m_size;
    }

    String* type()
    {
        return m_blobData.m_type;
    }

    bool isClosed()
    {
        return m_blobData.m_isClosed;
    }

    bool isEntryOfBlobURLStore()
    {
        return m_blobData.m_isEntryOfBlobURLStore;
    }

    void close()
    {
        if (m_blobData.m_isClosed) {
            return;
        } else {
            m_blobData.m_isClosed = true;
        }
        if (m_blobData.m_isEntryOfBlobURLStore) {
            removeBlobFromBlobURLStore();
            m_blobData.m_isEntryOfBlobURLStore = false;
        }
    }

    Blob* slice(int64_t start = 0);
    Blob* slice(int64_t start, int64_t end,
                String* contentType = String::emptyString);

    Promise* text();
    Promise* arrayBuffer();

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

protected:
    Blob(ExecutionContext* context, Blob& source)
        : Blob(context, source.size(), source.type(), source.data(), false,
               false)
    {
        m_dataOwner = source.m_dataOwner;
    }

    void initialize(const GCVector<BufferSourceOrBlobOrDOMString>& blobParts,
                    const BlobPropertyBag& options = {});
    void addBlobToBlobURLStore();
    void removeBlobFromBlobURLStore();

    ExecutionContext* m_executionContext;
    BlobData m_blobData;
    // The blob whose allocation m_blobData.m_data points into. A slice
    // shares its owner's bytes, so it must keep that allocation alive.
    Blob* m_dataOwner = this;
};

class SerializedBlobData : public SerializedPlatformObjectData {
public:
    SerializedBlobData(const std::string& type, const uint8_t* data,
                       size_t size, bool isClosed)
        : m_type(type)
        , m_isClosed(isClosed)
    {
        if (data && size) {
            m_data.assign(data, data + size);
        }
    }

    virtual ~SerializedBlobData() override
    {
    }

    ScriptWrappable* createDeserializingInstance(
        ExecutionContext* executionContext,
        DeserializingMap& memory) const override;

    Blob::BlobData restoreBlobData() const;

    const std::string& type() const
    {
        return m_type;
    }

    const std::vector<uint8_t>& data() const
    {
        return m_data;
    }

    bool isClosed() const
    {
        return m_isClosed;
    }

private:
    std::string m_type;
    std::vector<uint8_t> m_data;
    bool m_isClosed{ false };
};
} // namespace Starfish

#endif
