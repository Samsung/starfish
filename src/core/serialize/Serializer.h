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

#ifndef __StarfishSerializer__
#define __StarfishSerializer__

#include <climits>
#include <string>
#include "binding/ScriptWrappable.h"

// https://html.spec.whatwg.org/multipage/structured-data.html#safe-passing-of-structured-data

namespace Starfish {

using namespace Escargot;

class Blob;
class ExecutionContext;
class SerializedData;
class SerializedPrimitiveValueData;
class SerializedStringData;
class SerializedArrayData;
class SerializedPlatformObjectData;
class SerializedObjectData;
class SerializedMapData;
class SerializedSetData;
class SerializedTypedData;
class SerializedArrayBufferData;
class SerializedArrayBufferViewData;
class SerializedRawScriptValueData;
class SerializeWithTransferResult;
class DeserializeWithTransferResult;
class TransferedPlatformObjectData;
class TransferedTypedData;
class WorkerProxy;

typedef GCUnorderedMap<void*, SerializedTypedData*> SerializingMap;
typedef GCUnorderedMap<void*, ScriptValue> DeserializingMap;

using ScriptValueSerializer = void (*)(ExecutionContext*, ScriptValue,
                                       const GCVector<ScriptObject>&,
                                       SerializeWithTransferResult&);

using ScriptValueDeserializer = void (*)(ExecutionContext*,
                                         SerializeWithTransferResult&,
                                         DeserializeWithTransferResult&);

class Serializable {
public:
    virtual ~Serializable()
    {
    }
    // Returns nullptr when this type cannot be serialized yet; the clone then
    // fails with a DataCloneError before anything reaches the receiver.
    virtual SerializedData* serialize(SerializingMap& memory) = 0;
    virtual void deserialize(SerializedData* serialized,
                             DeserializingMap& memory) const = 0;
};

class SerializedData : public gc {
public:
    virtual ~SerializedData()
    {
    }
    virtual size_t nestedRecordCount() const
    {
        return 1;
    }
    virtual Optional<SerializedTypedData*> nestedRecord(size_t index = 0) const
    {
        return {};
    }

    virtual bool isSerializedValueData() const
    {
        return false;
    }

    virtual bool isSerializedStringData() const
    {
        return false;
    }

    virtual bool isSerializedArrayData() const
    {
        return false;
    }

    virtual bool isSerializedPlatformObjectData() const
    {
        return false;
    }

    virtual bool isSerializedObjectData() const
    {
        return false;
    }

    virtual bool isSerializedMapData() const
    {
        return false;
    }

    virtual bool isSerializedSetData() const
    {
        return false;
    }

    virtual bool isTransferedPlatformObjectData() const
    {
        return false;
    }

    virtual bool isSerializedArrayBufferData() const
    {
        return false;
    }

    virtual bool isSerializedArrayBufferViewData() const
    {
        return false;
    }

    virtual bool isSerializedRawScriptValueData() const
    {
        return false;
    }

    SerializedPrimitiveValueData* asSerializedPrimitiveValueData() const
    {
        STARFISH_ASSERT(isSerializedValueData());
        return (SerializedPrimitiveValueData*)this;
    }

    SerializedStringData* asSerializedStringData() const
    {
        STARFISH_ASSERT(isSerializedStringData());
        return (SerializedStringData*)this;
    }

    SerializedArrayData* asSerializedArrayData() const
    {
        STARFISH_ASSERT(isSerializedArrayData());
        return (SerializedArrayData*)this;
    }

    SerializedPlatformObjectData* asSerializedPlatformObjectData() const
    {
        STARFISH_ASSERT(isSerializedPlatformObjectData());
        return (SerializedPlatformObjectData*)this;
    }

    SerializedObjectData* asSerializedObjectData() const
    {
        STARFISH_ASSERT(isSerializedObjectData());
        return (SerializedObjectData*)this;
    }

    SerializedMapData* asSerializedMapData() const
    {
        STARFISH_ASSERT(isSerializedMapData());
        return (SerializedMapData*)this;
    }

    SerializedSetData* asSerializedSetData() const
    {
        STARFISH_ASSERT(isSerializedSetData());
        return (SerializedSetData*)this;
    }

    TransferedPlatformObjectData* asTransferedPlatformObjectData() const
    {
        STARFISH_ASSERT(isTransferedPlatformObjectData());
        return (TransferedPlatformObjectData*)this;
    }

    SerializedArrayBufferData* asArrayBufferData() const
    {
        STARFISH_ASSERT(isSerializedArrayBufferData());
        return (SerializedArrayBufferData*)this;
    }

    SerializedArrayBufferViewData* asArrayBufferViewData() const
    {
        STARFISH_ASSERT(isSerializedArrayBufferViewData());
        return (SerializedArrayBufferViewData*)this;
    }

    SerializedRawScriptValueData* asSerializedRawScriptValueData() const
    {
        STARFISH_ASSERT(isSerializedRawScriptValueData());
        return (SerializedRawScriptValueData*)this;
    }
};

class SerializedPrimitiveValueData : public SerializedData {
public:
    SerializedPrimitiveValueData(bool booleanData)
    {
        setBooleanData(booleanData);
    }

    SerializedPrimitiveValueData(int32_t int32Data)
    {
        setInt32Data(int32Data);
    }

    SerializedPrimitiveValueData(uint32_t uint32Data)
    {
        setUint32Data(uint32Data);
    }

    SerializedPrimitiveValueData(double numberData)
    {
        setNumberData(numberData);
    }

    bool isSerializedValueData() const override
    {
        return true;
    }

    bool booleanData() const
    {
        return m_data.m_booleanData;
    }

    void setBooleanData(bool booleanData)
    {
        m_data.m_booleanData = booleanData;
    }

    int32_t int32Data() const
    {
        return m_data.m_int32Data;
    }

    void setInt32Data(int32_t int32Data)
    {
        m_data.m_int32Data = int32Data;
    }

    uint32_t uint32Data() const
    {
        return m_data.m_uint32Data;
    }

    void setUint32Data(uint32_t uint32Data)
    {
        m_data.m_uint32Data = uint32Data;
    }

    double numberData() const
    {
        return m_data.m_numberData;
    }

    void setNumberData(double numberData)
    {
        m_data.m_numberData = numberData;
    }

private:
    union Data {
        bool m_booleanData;
        int32_t m_int32Data;
        uint32_t m_uint32Data;
        double m_numberData;
    };

    Data m_data;
};

// An owned copy of ECMAScript string code units, independent of the JS heap.
class SerializedString {
public:
    explicit SerializedString(ScriptString string);
    ScriptString toScriptString() const;

protected:
    const void* m_characters;
    size_t m_length : sizeof(size_t) * CHAR_BIT - 1;
    size_t m_has8BitContent : 1;
};

class SerializedStringData : public SerializedData, public SerializedString {
public:
    explicit SerializedStringData(ScriptString string)
        : SerializedString(string)
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSerializedStringData() const override
    {
        return true;
    }
};

class SerializedPlatformObjectData : public SerializedData {
public:
    SerializedPlatformObjectData()
    {
    }

    bool isSerializedPlatformObjectData() const override
    {
        return true;
    }

    virtual ScriptWrappable* createDeserializingInstance(
        ExecutionContext* executionContext, DeserializingMap& memory) const = 0;
};

class SerializedObjectData : public SerializedData {
public:
    SerializedObjectData()
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSerializedObjectData() const override
    {
        return true;
    }

    void setKeyAndValue(ScriptString key, SerializedTypedData* value)
    {
        m_data.emplace_back(SerializedString(key), value);
    }

    const std::pair<SerializedString, SerializedTypedData*>& keyAndValue(
        size_t idx) const
    {
        return m_data[idx];
    }

    size_t length() const
    {
        return m_data.size();
    }

protected:
    GCVector<std::pair<SerializedString, SerializedTypedData*>> m_data;
};

class SerializedArrayData : public SerializedObjectData {
public:
    explicit SerializedArrayData(uint32_t length)
        : m_arrayLength(length)
    {
    }

    void* operator new(size_t size);

    uint32_t arrayLength() const
    {
        return m_arrayLength;
    }
    size_t elementCount() const
    {
        return m_elements.size();
    }
    SerializedTypedData* element(size_t i) const
    {
        return m_elements[i];
    }
    uint32_t index(size_t i) const
    {
        return m_indices ? (*m_indices.value())[i] : static_cast<uint32_t>(i);
    }
    void appendElement(uint32_t index, SerializedTypedData* value);
    bool isSerializedArrayData() const override
    {
        return true;
    }

private:
    uint32_t m_arrayLength;
    GCVector<SerializedTypedData*> m_elements;
    Optional<GCVector<uint32_t>*> m_indices;
};

class SerializedMapData : public SerializedData {
public:
    SerializedMapData()
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSerializedMapData() const override
    {
        return true;
    }

    void setKeyAndValue(SerializedTypedData* key, SerializedTypedData* value)
    {
        m_data.emplace_back(key, value);
    }

    const std::pair<SerializedTypedData*, SerializedTypedData*>& keyAndValue(
        size_t idx) const
    {
        return m_data[idx];
    }

    size_t length() const
    {
        return m_data.size();
    }

private:
    GCVector<std::pair<SerializedTypedData*, SerializedTypedData*>> m_data;
};

class SerializedSetData : public SerializedData {
public:
    SerializedSetData()
    {
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSerializedSetData() const override
    {
        return true;
    }

    void setValue(SerializedTypedData* value)
    {
        m_data.emplace_back(value);
    }

    SerializedTypedData* value(size_t idx) const
    {
        return m_data[idx];
    }

    size_t length() const
    {
        return m_data.size();
    }

private:
    GCVector<SerializedTypedData*> m_data;
};

class SerializedArrayBufferData : public SerializedData {
public:
    SerializedArrayBufferData(ExecutionContext* executionContext,
                              ScriptArrayBuffer arrayBuffer);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual bool isSerializedArrayBufferData() const override
    {
        return true;
    }

    ScriptArrayBuffer createDeserializedValue(ScriptExecutionState state);

private:
    GCVector<uint8_t> m_data;
    Optional<size_t> m_maxByteLength;
};

class SerializedArrayBufferViewData : public SerializedData {
public:
    enum Type {
        None,
        Int8Array,
        Uint8Array,
        Int16Array,
        Uint16Array,
        Int32Array,
        Uint32Array,
        Uint8ClampedArray,
        Float16Array,
        Float32Array,
        Float64Array,
        BigInt64Array,
        BigUint64Array,
        DataView,
    };

    SerializedArrayBufferViewData(ExecutionContext* executionContext,
                                  ScriptArrayBufferView arrayBufferView,
                                  SerializedTypedData* buffer);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual bool isSerializedArrayBufferViewData() const override
    {
        return true;
    }

    Optional<SerializedTypedData*> nestedRecord(size_t index = 0) const override
    {
        return m_buffer;
    }

    ScriptArrayBufferView createDeserializedValue(
        ExecutionContext* executionContext, ScriptExecutionState state,
        DeserializingMap& memory);

protected:
    SerializedTypedData* m_buffer;
    Type m_type{ Type::None };
    bool m_lengthTracking;
    size_t m_byteLength{ 0 };
    size_t m_byteOffset{ 0 };
    size_t m_arrayLength{ 0 };
};

// ScriptValue is stored in a char buffer. This is used when transmitting
// ScriptValue via IPC.
class SerializedRawScriptValueDataInternal : public gc {
public:
    virtual const char* data() const = 0;
    virtual size_t size() const = 0;
};

class SerializedRawScriptValueData : public SerializedData {
public:
    SerializedRawScriptValueData(
        SerializedRawScriptValueDataInternal* internal);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isSerializedRawScriptValueData() const override
    {
        return true;
    }

    SerializedRawScriptValueDataInternal* internal()
    {
        return m_internal;
    }

protected:
    SerializedRawScriptValueDataInternal* m_internal;
};

class SerializedTypedData : public gc {
public:
    SerializedTypedData(uint8_t type, SerializedData* data)
        : m_type(type)
        , m_data(data)
    {
    }
    virtual ~SerializedTypedData()
    {
    }

    virtual bool isTransferedTypedData() const
    {
        return false;
    }

    TransferedTypedData* asTransferedTypedData() const
    {
        STARFISH_ASSERT(isTransferedTypedData());
        return (TransferedTypedData*)this;
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    bool isUndefined() const
    {
        return m_type == Undefined;
    }

    bool isNull() const
    {
        return m_type == Null;
    }

    bool isBooleanPrimitive() const
    {
        return m_type == BooleanPrimitive;
    }

    bool isInt32Primitive() const
    {
        return m_type == Int32Primitive;
    }

    bool isUint32Primitive() const
    {
        return m_type == Uint32Primitive;
    }

    bool isNumberPrimitive() const
    {
        return m_type == NumberPrimitive;
    }

    bool isBigIntPrimitive() const
    {
        return m_type == BigIntPrimitive;
    }

    bool isStringPrimitive() const
    {
        return m_type == StringPrimitive;
    }

    bool isBoolean() const
    {
        return m_type == Boolean;
    }

    bool isNumber() const
    {
        return m_type == Number;
    }

    bool isString() const
    {
        return m_type == String;
    }

    bool isBigInt() const
    {
        return m_type == BigInt;
    }

    bool isDate() const
    {
        return m_type == Date;
    }

    bool isRegExp() const
    {
        return m_type == RegExp;
    }
    bool isSharedArrayBuffer() const
    {
        return m_type == SharedArrayBuffer;
    }

    bool isArrayBuffer() const
    {
        return m_type == ArrayBuffer;
    }

    bool isArrayBufferView() const
    {
        return m_type == ArrayBufferView;
    }
    bool isMap() const
    {
        return m_type == Map;
    }

    bool isSet() const
    {
        return m_type == Set;
    }

    bool isError() const
    {
        return m_type == Error;
    }

    bool isArray() const
    {
        return m_type == Array;
    }

    bool isPlatformObject() const
    {
        return m_type == PlatformObject;
    }

    bool isObject() const
    {
        return m_type == Object;
    }

    bool isRawScriptValue() const
    {
        return m_type == RawScriptValue;
    }

    SerializedData* data() const
    {
        return m_data;
    }

    void setPlatformObjectData(SerializedData* data)
    {
        STARFISH_ASSERT(m_type == PlatformObject);
        m_data = data;
    }

    void setArrayBufferData(SerializedArrayBufferData* data)
    {
        STARFISH_ASSERT(m_type == ArrayBuffer);
        m_data = data;
    }

    enum Type {
        Undefined,
        Null,
        BooleanPrimitive,
        Int32Primitive,
        Uint32Primitive,
        NumberPrimitive,
        StringPrimitive,
        Boolean,
        Number,
        String,
        Date,
        RegExp,
        SharedArrayBuffer,
        ArrayBuffer,
        ArrayBufferView,
        Map,
        Set,
        Array,
        PlatformObject,
        Object,
        RawScriptValue,
        BigIntPrimitive,
        BigInt,
        Error,
    };

protected:
    uint8_t m_type;
    SerializedData* m_data;
};

typedef SerializedData TransferedData;

class Transferable {
public:
    Transferable()
        : m_detached(false)
    {
    }
    virtual ~Transferable()
    {
    }

    bool isDetached()
    {
        return m_detached;
    }
    void setDetached()
    {
        m_detached = true;
    }
    // Returns nullptr when this type cannot be transferred yet
    // (DataCloneError).
    virtual TransferedData* transfer() = 0;
    virtual void transferReceive(TransferedData* transfered) = 0;

protected:
    bool m_detached;
};

class TransferedPlatformObjectData : public TransferedData {
public:
    TransferedPlatformObjectData()
    {
    }

    bool isTransferedPlatformObjectData() const override
    {
        return true;
    }

#if defined(STARFISH_ENABLE_WORKER)
    virtual void prepareForWorkerTransfer(WorkerProxy* sender)
    {
    }
    virtual void sendQueuedWorkerMessages()
    {
    }
#endif
    virtual ScriptWrappable* createTransferReceivingInstance(
        ExecutionContext* executionContext) const = 0;
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
    // https://html.spec.whatwg.org/multipage/structured-data.html#structureddeserialize
    // An interface not exposed in the target realm fails with
    // DataCloneError; MessagePort is the only transferable that worklets
    // expose.
    virtual bool isExposedToWorklets() const
    {
        return false;
    }
#endif
};

class TransferedTypedData : public SerializedTypedData {
public:
    TransferedTypedData(uint8_t type, TransferedData* data)
        : SerializedTypedData(type, data)
        , m_transferConsumed(false)
    {
        STARFISH_ASSERT(type == SharedArrayBuffer || type == PlatformObject);
    }

    TransferedTypedData(uint8_t type)
        : TransferedTypedData(type, nullptr)
    {
    }

    bool isTransferedTypedData() const override
    {
        return true;
    }

    bool isTransferConsumed() const
    {
        return m_transferConsumed;
    }

    void setTransferConsumed()
    {
        m_transferConsumed = true;
    }

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

protected:
    bool m_transferConsumed;
};

class SerializeWithTransferResult : public gc {
public:
    SerializeWithTransferResult() = default;
    virtual ~SerializeWithTransferResult();

    void destroy();

    SerializedTypedData* m_serialized{ nullptr };
    GCVector<TransferedTypedData*> m_serializedTransfer;
    ScriptValueDeserializer m_deserializer{ nullptr };
};

class DeserializeWithTransferResult : public gc {
public:
    ScriptValue m_deserialized;
    GCVector<ScriptValue> m_deserializedTransfer;
};

// The structured clone algorithm has no nesting limit, but every level of a
// non-cyclic graph costs native stack in both serializers, so a deep enough
// value overflows it. Past this depth both throw "DataCloneError" instead.
static constexpr size_t SERIALIZE_MAX_DEPTH = 1024;

class Serializer {
public:
    static SerializedTypedData* serialize(ExecutionContext* executionContext,
                                          ScriptValue value,
                                          SerializingMap& memory);
    static SerializedTypedData* serialize(ExecutionContext* executionContext,
                                          ScriptValue value);
    static ScriptValue deserialize(ExecutionContext* executionContext,
                                   SerializedTypedData* value,
                                   DeserializingMap& memory);
    static ScriptValue deserialize(ExecutionContext* executionContext,
                                   SerializedTypedData* value);
    static void serializeWithTransfer(
        ExecutionContext* executionContext, ScriptValue value,
        const GCVector<ScriptObject>& transferValues,
        SerializeWithTransferResult& result);
    static void deserializeWithTransfer(ExecutionContext* executionContext,
                                        SerializeWithTransferResult& serialized,
                                        DeserializeWithTransferResult& result);
};
} // namespace Starfish

#endif
