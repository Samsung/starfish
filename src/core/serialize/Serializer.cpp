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
#include <EscargotPublic.h>
using namespace Escargot;
#include <unordered_set>
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/dom/ExecutionContext.h"
#include "core/serialize/Serializer.h"

namespace Starfish {

namespace {
    class SerializedRegExpData final : public SerializedData {
    public:
        explicit SerializedRegExpData(RegExpObjectRef* regexp)
            : m_source(regexp->source())
            , m_options(regexp->option())
        {
        }

        RegExpObjectRef* deserialize(ExecutionStateRef* state) const
        {
            return RegExpObjectRef::create(state, m_source.toScriptString(),
                                           m_options);
        }

    private:
        SerializedString m_source;
        RegExpObjectRef::RegExpObjectOption m_options;
    };
    Optional<ScriptValue> ownDataValue(ExecutionStateRef* state,
                                       ScriptObject object, const char* name)
    {
        auto* descriptor = object->getOwnPropertyDescriptor(
            state, StringRef::createFromASCII(name, strlen(name)));
        auto* key = StringRef::createFromASCII("value");
        if (descriptor->isObject() &&
            descriptor->asObject()->hasOwnProperty(state, key)) {
            return descriptor->asObject()->getOwnProperty(state, key);
        }
        return {};
    }

    ErrorObjectRef::Code serializedErrorCode(ScriptValue name)
    {
        if (name->isString()) {
            static constexpr struct {
                const char* name;
                ErrorObjectRef::Code code;
            } errors[] = { { "EvalError", ErrorObjectRef::EvalError },
                           { "RangeError", ErrorObjectRef::RangeError },
                           { "ReferenceError", ErrorObjectRef::ReferenceError },
                           { "SyntaxError", ErrorObjectRef::SyntaxError },
                           { "TypeError", ErrorObjectRef::TypeError },
                           { "URIError", ErrorObjectRef::URIError } };
            for (const auto& error : errors) {
                if (name->asString()->equals(StringRef::createFromASCII(
                        error.name, strlen(error.name)))) {
                    return error.code;
                }
            }
        }
        return ErrorObjectRef::None;
    }

    class SerializedErrorData final : public SerializedData {
    public:
        SerializedErrorData(ExecutionStateRef* state, ErrorObjectRef* error)
            : code(serializedErrorCode(
                  error->get(state, StringRef::createFromASCII("name"))))
        {
            if (auto value = ownDataValue(state, error, "message")) {
                message =
                    new SerializedStringData(value.value()->toString(state));
            }
            stack = new SerializedStringData(error->stackString(state));
        }

        Optional<SerializedTypedData*> nestedRecord(
            size_t index = 0) const override
        {
            return cause;
        }

        ErrorObjectRef* deserialize(ExecutionStateRef* state) const
        {
            auto* error =
                ErrorObjectRef::create(state, code, StringRef::emptyString());
            if (message) {
                error->defineDataProperty(
                    state, StringRef::createFromASCII("message"),
                    message.value()->toScriptString(), true, false, true);
            }
            error->defineDataProperty(
                state, StringRef::createFromASCII("stack"),
                stack->toScriptString(), true, false, true);
            return error;
        }

        Optional<SerializedTypedData*> cause;

    private:
        ErrorObjectRef::Code code;
        Optional<SerializedStringData*> message;
        SerializedStringData* stack;
    };

    // A power-of-two radix keeps conversion exact and linear in the digit
    // count.
    constexpr int bigIntRadix = 8;
} // namespace

void* TransferedTypedData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(TransferedTypedData));
    bool& typeInited = GCDescriptorCache<TransferedTypedData>::inited;
    GC_descr& descr = GCDescriptorCache<TransferedTypedData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(TransferedTypedData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(TransferedTypedData, m_data));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(TransferedTypedData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

SerializedString::SerializedString(ScriptString string)
{
    auto source = string->stringBufferAccessData();
    m_length = source.length;
    m_has8BitContent = source.has8BitContent;
    if (!m_length) {
        m_has8BitContent = true;
        m_characters = "";
        return;
    }
    size_t bytes = m_length * (m_has8BitContent ? 1 : sizeof(char16_t));
    void* characters = GC_MALLOC_ATOMIC(bytes);
    memcpy(characters, source.buffer, bytes);
    m_characters = characters;
}

ScriptString SerializedString::toScriptString() const
{
    if (m_has8BitContent) {
        return StringRef::createFromLatin1(
            static_cast<const unsigned char*>(m_characters), m_length);
    }
    return StringRef::createFromUTF16(
        static_cast<const char16_t*>(m_characters), m_length);
}

void* SerializedStringData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedStringData));
    bool& typeInited = GCDescriptorCache<SerializedStringData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedStringData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedStringData)] = { 0 };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(SerializedStringData, m_characters));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedStringData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void SerializedArrayData::appendElement(uint32_t index,
                                        SerializedTypedData* value)
{
    // Dense arrays need one pointer per element. Only materialize indexes if
    // a hole actually occurs before an enumerable index.
    if (!m_indices && index != m_elements.size()) {
        m_indices = new GCVector<uint32_t>();
        m_indices.value()->reserve(m_elements.size() + 1);
        for (size_t i = 0; i < m_elements.size(); ++i) {
            m_indices.value()->push_back(i);
        }
    }
    if (m_indices) {
        m_indices.value()->push_back(index);
    }
    m_elements.push_back(value);
}

void* SerializedArrayData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedArrayData));
    bool& typeInited = GCDescriptorCache<SerializedArrayData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedArrayData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedArrayData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedArrayData, m_data));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedArrayData, m_elements));
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedArrayData, m_indices));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedArrayData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedObjectData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedObjectData));
    bool& typeInited = GCDescriptorCache<SerializedObjectData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedObjectData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedObjectData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedObjectData, m_data));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedObjectData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedMapData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedMapData));
    bool& typeInited = GCDescriptorCache<SerializedMapData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedMapData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedMapData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedMapData, m_data));
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedMapData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedSetData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedSetData));
    bool& typeInited = GCDescriptorCache<SerializedSetData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedSetData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedSetData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedSetData, m_data));
        descr = GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedSetData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedArrayBufferData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedArrayBufferData));
    bool& typeInited = GCDescriptorCache<SerializedArrayBufferData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedArrayBufferData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedArrayBufferData)] = { 0 };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(SerializedArrayBufferData, m_data));
        descr = GC_make_descriptor(obj_bitmap,
                                   GC_WORD_LEN(SerializedArrayBufferData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedArrayBufferViewData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedArrayBufferViewData));
    bool& typeInited = GCDescriptorCache<SerializedArrayBufferViewData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedArrayBufferViewData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedArrayBufferViewData)] = {
            0
        };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(SerializedArrayBufferViewData, m_buffer));
        descr = GC_make_descriptor(obj_bitmap,
                                   GC_WORD_LEN(SerializedArrayBufferViewData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedTypedData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedTypedData));
    bool& typeInited = GCDescriptorCache<SerializedTypedData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedTypedData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedTypedData)] = { 0 };
        GC_set_bit(obj_bitmap, GC_WORD_OFFSET(SerializedTypedData, m_data));
        descr =
            GC_make_descriptor(obj_bitmap, GC_WORD_LEN(SerializedTypedData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

void* SerializedRawScriptValueData::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(SerializedRawScriptValueData));
    bool& typeInited = GCDescriptorCache<SerializedRawScriptValueData>::inited;
    GC_descr& descr = GCDescriptorCache<SerializedRawScriptValueData>::descr;
    if (!typeInited) {
        GC_word obj_bitmap[GC_BITMAP_SIZE(SerializedRawScriptValueData)] = {
            0
        };
        GC_set_bit(obj_bitmap,
                   GC_WORD_OFFSET(SerializedRawScriptValueData, m_internal));
        descr = GC_make_descriptor(obj_bitmap,
                                   GC_WORD_LEN(SerializedRawScriptValueData));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

SerializedArrayBufferData::SerializedArrayBufferData(
    ExecutionContext* executionContext, ScriptArrayBuffer arrayBuffer)
{
    if (arrayBuffer->isDetachedBuffer()) {
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               "ArrayBuffer is already detached.");
    }

    if (arrayBuffer->isResizable()) {
        m_maxByteLength = arrayBuffer->maxByteLength();
    }
    if (size_t length = arrayBuffer->byteLength()) {
        auto* bytes = arrayBuffer->rawBuffer();
        m_data.insert(m_data.end(), bytes, bytes + length);
    }
}

ScriptArrayBuffer SerializedArrayBufferData::createDeserializedValue(
    ScriptExecutionState state)
{
    ArrayBufferObjectRef* arrayBuffer = ArrayBufferObjectRef::create(state);
    if (m_maxByteLength) {
        arrayBuffer->allocateResizableBuffer(state, m_data.size(),
                                             m_maxByteLength.value());
    } else {
        arrayBuffer->allocateBuffer(state, m_data.size());
    }
    if (!m_data.empty()) {
        memcpy(arrayBuffer->rawBuffer(), m_data.data(), m_data.size());
    }

    return arrayBuffer;
}

SerializedArrayBufferViewData::SerializedArrayBufferViewData(
    ExecutionContext* executionContext, ScriptArrayBufferView arrayBufferView,
    SerializedTypedData* buffer)
    : m_buffer(buffer)
    , m_lengthTracking(arrayBufferView->isLengthTracking())
{
    if (arrayBufferView->isInt8ArrayObject()) {
        m_type = Type::Int8Array;
    } else if (arrayBufferView->isUint8ArrayObject()) {
        m_type = Type::Uint8Array;
    } else if (arrayBufferView->isInt16ArrayObject()) {
        m_type = Type::Int16Array;
    } else if (arrayBufferView->isUint16ArrayObject()) {
        m_type = Type::Uint16Array;
    } else if (arrayBufferView->isInt32ArrayObject()) {
        m_type = Type::Int32Array;
    } else if (arrayBufferView->isUint32ArrayObject()) {
        m_type = Type::Uint32Array;
    } else if (arrayBufferView->isUint8ClampedArrayObject()) {
        m_type = Type::Uint8ClampedArray;
    } else if (arrayBufferView->isFloat16ArrayObject()) {
        m_type = Type::Float16Array;
    } else if (arrayBufferView->isFloat32ArrayObject()) {
        m_type = Type::Float32Array;
    } else if (arrayBufferView->isFloat64ArrayObject()) {
        m_type = Type::Float64Array;
    } else if (arrayBufferView->isBigInt64ArrayObject()) {
        m_type = Type::BigInt64Array;
    } else if (arrayBufferView->isBigUint64ArrayObject()) {
        m_type = Type::BigUint64Array;
    } else if (arrayBufferView->isDataViewObject()) {
        m_type = Type::DataView;
    } else {
        STARFISH_UNSUPPORTED("serialize: unknown ArrayBufferView type");
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               "Data clone error");
    }

    m_byteLength = arrayBufferView->byteLength();
    m_byteOffset = arrayBufferView->byteOffset();
    m_arrayLength = arrayBufferView->arrayLength();
}

static ScriptValue deserializeInternal(ExecutionContext* executionContext,
                                       Escargot::ExecutionStateRef* state,
                                       SerializedTypedData* value,
                                       DeserializingMap& memory);

ScriptArrayBufferView SerializedArrayBufferViewData::createDeserializedValue(
    ExecutionContext* executionContext, ScriptExecutionState state,
    DeserializingMap& memory)
{
    ArrayBufferViewRef* arrayBufferView = nullptr;
    if (m_type == Type::Int8Array) {
        arrayBufferView = Int8ArrayObjectRef::create(state);
    } else if (m_type == Type::Uint8Array) {
        arrayBufferView = Uint8ArrayObjectRef::create(state);
    } else if (m_type == Type::Int16Array) {
        arrayBufferView = Int16ArrayObjectRef::create(state);
    } else if (m_type == Type::Uint16Array) {
        arrayBufferView = Uint16ArrayObjectRef::create(state);
    } else if (m_type == Type::Int32Array) {
        arrayBufferView = Int32ArrayObjectRef::create(state);
    } else if (m_type == Type::Uint32Array) {
        arrayBufferView = Uint32ArrayObjectRef::create(state);
    } else if (m_type == Type::Uint8ClampedArray) {
        arrayBufferView = Uint8ClampedArrayObjectRef::create(state);
    } else if (m_type == Type::Float16Array) {
        arrayBufferView = Float16ArrayObjectRef::create(state);
    } else if (m_type == Type::Float32Array) {
        arrayBufferView = Float32ArrayObjectRef::create(state);
    } else if (m_type == Type::Float64Array) {
        arrayBufferView = Float64ArrayObjectRef::create(state);
    } else if (m_type == Type::BigInt64Array) {
        arrayBufferView = BigInt64ArrayObjectRef::create(state);
    } else if (m_type == Type::BigUint64Array) {
        arrayBufferView = BigUint64ArrayObjectRef::create(state);
    } else if (m_type == Type::DataView) {
        arrayBufferView = DataViewObjectRef::create(state);
    } else {
        STARFISH_UNSUPPORTED("deserialize: unknown ArrayBufferView type");
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               "Data clone error");
    }

    auto* arrayBuffer =
        deserializeInternal(executionContext, state, m_buffer, memory)
            ->asObject()
            ->asArrayBufferObject();
    if (m_byteOffset > arrayBuffer->byteLength() ||
        m_byteLength > arrayBuffer->byteLength() - m_byteOffset) {
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               "ArrayBufferView is out of bounds.");
    }

    if (m_lengthTracking) {
        arrayBufferView->setLengthTrackingBuffer(arrayBuffer, m_byteOffset,
                                                 m_byteLength, m_arrayLength);
    } else {
        arrayBufferView->setBuffer(arrayBuffer, m_byteOffset, m_byteLength,
                                   m_arrayLength);
    }

    return arrayBufferView;
}

SerializedRawScriptValueData::SerializedRawScriptValueData(
    SerializedRawScriptValueDataInternal* internal)
    : m_internal(internal)
{
}

static SerializedTypedData* serializeInternal(
    ExecutionContext* executionContext, ExecutionStateRef* state,
    ScriptValue value, SerializingMap& memory);

static bool deserializingDeep(ExecutionContext* executionContext,
                              Escargot::ExecutionStateRef* state,
                              ScriptValue dst, SerializedTypedData* src,
                              DeserializingMap& memory)
{
    if (src->isArray() || src->isObject()) {
        ScriptObject obj = dst->asObject();
        if (src->isArray()) {
            auto* array = src->data()->asSerializedArrayData();
            for (size_t i = 0; i < array->elementCount(); ++i) {
                auto* value = deserializeInternal(executionContext, state,
                                                  array->element(i), memory);
                if (!value) {
                    return false;
                }
                obj->defineDataProperty(state,
                                        ValueRef::create(array->index(i)),
                                        value, true, true, true);
            }
        }
        SerializedObjectData* serializedObject =
            src->data()->asSerializedObjectData();
        size_t len = serializedObject->length();
        for (size_t i = 0; i < len; i++) {
            auto& propertyAndValue = serializedObject->keyAndValue(i);
            ScriptValue deserialized = deserializeInternal(
                executionContext, state, propertyAndValue.second, memory);
            if (!deserialized) {
                return false;
            }
            ScriptString property = propertyAndValue.first.toScriptString();
            obj->defineDataProperty(state, property, deserialized, true, true,
                                    true);
        }
    } else if (src->isMap()) {
        ScriptMap obj = dst->asMapObject();
        SerializedMapData* serializedObject =
            src->data()->asSerializedMapData();
        size_t len = serializedObject->length();
        for (size_t i = 0; i < len; i++) {
            auto& propertyAndValue = serializedObject->keyAndValue(i);
            ScriptValue deserializedKey = deserializeInternal(
                executionContext, state, propertyAndValue.first, memory);
            if (!deserializedKey) {
                return false;
            }
            ScriptValue deserializedValue = deserializeInternal(
                executionContext, state, propertyAndValue.second, memory);
            if (!deserializedValue) {
                return false;
            }
            obj->set(state, deserializedKey, deserializedValue);
        }
    } else if (src->isSet()) {
        ScriptSet obj = dst->asSetObject();
        SerializedSetData* serializedObject =
            src->data()->asSerializedSetData();
        size_t len = serializedObject->length();
        for (size_t i = 0; i < len; i++) {
            auto value = serializedObject->value(i);
            ScriptValue deserialized =
                deserializeInternal(executionContext, state, value, memory);
            if (!deserialized) {
                return false;
            }
            obj->add(state, deserialized);
        }
    } else if (src->isError()) {
        auto cause = src->data()->nestedRecord();
        if (cause) {
            auto* value = deserializeInternal(executionContext, state,
                                              cause.value(), memory);
            if (!value) {
                return false;
            }
            dst->asObject()->defineDataProperty(
                state, StringRef::createFromASCII("cause"), value, true, false,
                true);
        }
    } else if (src->isPlatformObject()) {
        ScriptWrappable* sw = (ScriptWrappable*)(dst->asObject()->extraData());
        STARFISH_ASSERT(sw->isSerializable());
        sw->toSerializable()->deserialize(src->data(), memory);
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
    return true;
}

static bool serializingDeep(ExecutionContext* executionContext,
                            Escargot::ExecutionStateRef* state,
                            SerializedTypedData* dst, ScriptValue src,
                            SerializingMap& memory)
{
    if (dst->isArray() || dst->isObject()) {
        ScriptObject obj = src->asObject();
        // Snapshot EnumerableOwnProperties before any getter can mutate the
        // object. OrdinaryOwnPropertyKeys orders array indices numerically
        // before other string keys, which stay in creation order.
        // https://html.spec.whatwg.org/multipage/structured-data.html#structuredserializeinternal
        GCVector<ScriptValue> keys;
        GCVector<ScriptValue> indices;
        obj->enumerateObjectOwnProperties(state, [&](ExecutionStateRef* state,
                                                     ValueRef* key, bool,
                                                     bool enumerable, bool) {
            if (enumerable && !key->isSymbol()) {
                auto index = key->tryToUseAsIndexProperty(state);
                if (index == ValueRef::InvalidIndexPropertyValue) {
                    keys.push_back(key);
                } else {
                    indices.push_back(ValueRef::create(index));
                }
            }
            return true;
        });
        if (!indices.empty()) {
            std::sort(indices.begin(), indices.end(),
                      [](ValueRef* a, ValueRef* b) {
                          return a->asNumber() < b->asNumber();
                      });
            keys.insert(keys.begin(), indices.begin(), indices.end());
        }
        SerializedObjectData* serializedObject =
            dst->data()->asSerializedObjectData();
        for (auto* key : keys) {
            if (obj->hasOwnProperty(state, key)) {
                SerializedTypedData* serialized = serializeInternal(
                    executionContext, state, obj->get(state, key), memory);
                if (!serialized) {
                    return false;
                }
                if (dst->isArray() && key->isNumber()) {
                    dst->data()->asSerializedArrayData()->appendElement(
                        key->asUInt32(), serialized);
                } else {
                    serializedObject->setKeyAndValue(key->toString(state),
                                                     serialized);
                }
            }
        }
    } else if (dst->isMap()) {
        ScriptObject obj = src->asObject();
        SerializedMapData* serializedObject =
            dst->data()->asSerializedMapData();
        GCVector<ScriptValue> keyValues =
            scriptReadIterableValue(executionContext->scriptBindingInstance(),
                                    obj, false)
                .value();
        for (auto keyValue : keyValues) {
            ScriptObject keyValuePairObj = keyValue->asObject();
            ValueRef* keyIndex = ValueRef::create(0);
            ValueRef* valueIndex = ValueRef::create(1);
            if (keyValuePairObj->hasOwnProperty(state, keyIndex) &&
                keyValuePairObj->hasOwnProperty(state, valueIndex)) {
                SerializedTypedData* serializedKey = serializeInternal(
                    executionContext, state,
                    keyValuePairObj->get(state, keyIndex), memory);
                if (!serializedKey) {
                    return false;
                }
                SerializedTypedData* serializedValue = serializeInternal(
                    executionContext, state,
                    keyValuePairObj->get(state, valueIndex), memory);
                if (!serializedValue) {
                    return false;
                }
                serializedObject->setKeyAndValue(serializedKey,
                                                 serializedValue);
            } else {
                return false;
            }
        }
    } else if (dst->isSet()) {
        ScriptObject obj = src->asObject();
        SerializedSetData* serializedObject =
            dst->data()->asSerializedSetData();
        GCVector<ScriptValue> values =
            scriptReadIterableValue(executionContext->scriptBindingInstance(),
                                    obj, false)
                .value();
        for (auto v : values) {
            SerializedTypedData* serialized =
                serializeInternal(executionContext, state, v, memory);
            if (!serialized) {
                return false;
            }
            serializedObject->setValue(serialized);
        }
    } else if (dst->isError()) {
        // Serialize cause after recording the Error so causes may be cyclic.
        if (auto cause = ownDataValue(state, src->asObject(), "cause")) {
            auto* data = static_cast<SerializedErrorData*>(dst->data());
            data->cause = serializeInternal(executionContext, state,
                                            cause.value(), memory);
            if (!data->cause) {
                return false;
            }
        }
    } else if (dst->isPlatformObject()) {
        ScriptWrappable* sw = (ScriptWrappable*)(src->asObject()->extraData());
        STARFISH_ASSERT(sw->isSerializable());
        SerializedData* result = sw->toSerializable()->serialize(memory);
        if (!result) {
            return false;
        }
        dst->setPlatformObjectData(result);
    } else {
        STARFISH_ASSERT_NOT_REACHED();
    }
    return true;
}

static thread_local size_t s_depth = 0;

struct CloneDepthScope {
    CloneDepthScope()
    {
        s_depth++;
    }
    ~CloneDepthScope()
    {
        s_depth--;
    }
};

static SerializedTypedData* serializeInternal(
    ExecutionContext* executionContext, ExecutionStateRef* state,
    ScriptValue value, SerializingMap& memory)
{
    CloneDepthScope depth;
    if (s_depth > SERIALIZE_MAX_DEPTH) {
        return nullptr;
    }
    auto checkCycle = memory.find(value);
    if (checkCycle != memory.end()) {
        return checkCycle->second;
    }
    uint8_t type = SerializedTypedData::Undefined;
    SerializedData* data = nullptr;
    bool deep = false;
    bool primitive = true;

    if (value->isUndefined()) {
        type = SerializedTypedData::Undefined;
    } else if (value->isNull()) {
        type = SerializedTypedData::Null;
    } else if (value->isBoolean()) {
        type = SerializedTypedData::BooleanPrimitive;
        data = new SerializedPrimitiveValueData(value->asBoolean());
    } else if (value->isNumber()) {
        if (value->isInt32()) {
            type = SerializedTypedData::Int32Primitive;
            data = new SerializedPrimitiveValueData(value->asInt32());
        } else if (value->isUInt32()) {
            type = SerializedTypedData::Uint32Primitive;
            data = new SerializedPrimitiveValueData(value->asUInt32());
        } else if (value->isNumber()) {
            type = SerializedTypedData::NumberPrimitive;
            data = new SerializedPrimitiveValueData(value->asNumber());
        }
    } else if (value->isString()) {
        type = SerializedTypedData::StringPrimitive;
        data = new SerializedStringData(value->asString());
    } else if (value->isBigInt()) {
        type = SerializedTypedData::BigIntPrimitive;
        data =
            new SerializedStringData(value->asBigInt()->toString(bigIntRadix));
    } else if (value->isSymbol()) {
        // "If value is a Symbol, then throw a DataCloneError."
        return nullptr;
    } else if (value->isObject()) {
        primitive = false;
        ScriptObject obj = value->asObject();
        if (obj->isProxyObject()) {
            // An exotic object that is not a platform object is a
            // DataCloneError, found without running a trap.
            return nullptr;
        } else if (obj->isBooleanObject()) {
            type = SerializedTypedData::Boolean;
            data = new SerializedPrimitiveValueData(
                obj->asBooleanObject()->primitiveValue());
        } else if (obj->isNumberObject()) {
            type = SerializedTypedData::Number;
            data = new SerializedPrimitiveValueData(
                obj->asNumberObject()->primitiveValue());
        } else if (obj->isStringObject()) {
            type = SerializedTypedData::String;
            data = new SerializedStringData(
                obj->asStringObject()->primitiveValue());
        } else if (obj->isBigIntObject()) {
            // StructuredSerializeInternal copies [[BigIntData]] without
            // invoking valueOf or reading the wrapper's own properties.
            type = SerializedTypedData::BigInt;
            data = new SerializedStringData(
                obj->asBigIntObject()->primitiveValue()->toString(bigIntRadix));
        } else if (obj->isSymbolObject()) {
            return nullptr;
        } else if (obj->isDateObject()) {
            type = SerializedTypedData::Date;
            data = new SerializedPrimitiveValueData(
                obj->asDateObject()->primitiveValue());
        } else if (obj->isRegExpObject()) {
            // StructuredSerializeInternal copies the RegExp internal slots.
            // Own properties, including lastIndex, are not part of the record.
            type = SerializedTypedData::RegExp;
            data = new SerializedRegExpData(obj->asRegExpObject());
        } else if (obj->isMapObject()) {
            type = SerializedTypedData::Map;
            data = new SerializedMapData();
            deep = true;
        } else if (obj->isSetObject()) {
            type = SerializedTypedData::Set;
            data = new SerializedSetData();
            deep = true;
        } else if (obj->isArrayObject()) {
            type = SerializedTypedData::Array;
            ValueRef* length = obj->getOwnProperty(
                state, StringRef::createFromASCII("length"));
            data = new SerializedArrayData(length->asUInt32());
            deep = true;
        } else if (obj->extraData()) {
            ScriptWrappable* scriptWrappable =
                (ScriptWrappable*)(obj->extraData());
            if (scriptWrappable->isSerializable()) {
                if (scriptWrappable->isTransferable() &&
                    scriptWrappable->toTransferable()->isDetached()) {
                    return nullptr;
                }
                type = SerializedTypedData::PlatformObject;
                deep = true;
            } else {
                return nullptr;
            }
        } else if (obj->isErrorObject()) {
            type = SerializedTypedData::Error;
            data = new SerializedErrorData(state, obj->asErrorObject());
            deep = true;
        } else if (obj->isFunctionObject() || obj->isGlobalObject()) {
            return nullptr;
        } else if (obj->isPromiseObject() || obj->isSharedArrayBufferObject()) {
            // Starfish does not implement cross-origin-isolated agent clusters.
            return nullptr;
        } else if (obj->isArrayBufferObject()) {
            type = SerializedTypedData::ArrayBuffer;
            data = new SerializedArrayBufferData(executionContext,
                                                 obj->asArrayBufferObject());
        } else if (obj->isArrayBufferView()) {
            type = SerializedTypedData::ArrayBufferView;
            auto* view = obj->asArrayBufferView();
            if (view->isOutOfBounds()) {
                return nullptr;
            }
            auto* buffer = view->buffer();
            auto* serializedBuffer =
                serializeInternal(executionContext, state, buffer, memory);
            if (!serializedBuffer) {
                return nullptr;
            }
            data = new SerializedArrayBufferViewData(executionContext, view,
                                                     serializedBuffer);
        } else {
            type = SerializedTypedData::Object;
            data = new SerializedObjectData();
            deep = true;
        }
    }

    SerializedTypedData* serialized = new SerializedTypedData(type, data);
    if (!primitive) {
        memory.insert(std::make_pair(value, serialized));
    }
    if (deep &&
        !serializingDeep(executionContext, state, serialized, value, memory)) {
        return nullptr;
    }
    return serialized;
}

static ScriptValue deserializeInternal(ExecutionContext* executionContext,
                                       Escargot::ExecutionStateRef* state,
                                       SerializedTypedData* value,
                                       DeserializingMap& memory)
{
    CloneDepthScope depth;
    if (s_depth > SERIALIZE_MAX_DEPTH) {
        return nullptr;
    }
    auto checkCycle = memory.find(value);
    if (checkCycle != memory.end()) {
        return checkCycle->second;
    }

    // NOTE result of nullptr indicates error
    ScriptValue result = nullptr;
    bool deep = false;

    if (value->isTransferedTypedData()) {
        TransferedTypedData* transfered = value->asTransferedTypedData();
        STARFISH_ASSERT(!transfered->isTransferConsumed());
        transfered->setTransferConsumed();
        if (transfered->isPlatformObject()) {
            TransferedData* data = transfered->data();
            STARFISH_ASSERT(data->isTransferedPlatformObjectData());
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
            if (executionContext->isWorklet() &&
                !data->asTransferedPlatformObjectData()
                     ->isExposedToWorklets()) {
                return nullptr;
            }
#endif
            ScriptWrappable* sw =
                data->asTransferedPlatformObjectData()
                    ->createTransferReceivingInstance(executionContext);
            STARFISH_ASSERT(sw->isTransferable());
            sw->toTransferable()->transferReceive(data);
            result = sw->scriptValue();
        } else if (transfered->isArrayBuffer()) {
            // TODO Handle SharedArrayBuffer case (ECMAScript2018)
            STARFISH_ASSERT_NOT_REACHED();
        }
    } else if (value->isUndefined()) {
        result = ValueRef::createUndefined();
    } else if (value->isNull()) {
        result = ValueRef::createNull();
    } else if (value->isBooleanPrimitive()) {
        result = ValueRef::create(
            value->data()->asSerializedPrimitiveValueData()->booleanData());
    } else if (value->isInt32Primitive()) {
        result = ValueRef::create(
            value->data()->asSerializedPrimitiveValueData()->int32Data());
    } else if (value->isUint32Primitive()) {
        result = ValueRef::create(
            value->data()->asSerializedPrimitiveValueData()->uint32Data());
    } else if (value->isNumberPrimitive()) {
        result = ValueRef::create(
            value->data()->asSerializedPrimitiveValueData()->numberData());
    } else if (value->isStringPrimitive()) {
        result = value->data()->asSerializedStringData()->toScriptString();
    } else if (value->isBigIntPrimitive() || value->isBigInt()) {
        auto* digits =
            value->data()->asSerializedStringData()->toScriptString();
        auto* integer = BigIntRef::create(digits, bigIntRadix);
        result = integer;
        if (value->isBigInt()) {
            result = integer->toObject(state);
        }
    } else if (value->isBoolean()) {
        BooleanObjectRef* booleanObj = BooleanObjectRef::create(state);
        booleanObj->setPrimitiveValue(
            state, ValueRef::create(value->data()
                                        ->asSerializedPrimitiveValueData()
                                        ->booleanData()));
        result = booleanObj;
    } else if (value->isNumber()) {
        NumberObjectRef* numberObj = NumberObjectRef::create(state);
        numberObj->setPrimitiveValue(
            state,
            ValueRef::create(
                value->data()->asSerializedPrimitiveValueData()->numberData()));
        result = numberObj;
    } else if (value->isString()) {
        StringObjectRef* stringObj = StringObjectRef::create(state);
        stringObj->setPrimitiveValue(
            state, value->data()->asSerializedStringData()->toScriptString());
        result = stringObj;
    } else if (value->isDate()) {
        DateObjectRef* dateObj = DateObjectRef::create(state);
        dateObj->setTimeValue(
            state,
            ValueRef::create(
                value->data()->asSerializedPrimitiveValueData()->numberData()));
        result = dateObj;
    } else if (value->isError()) {
        result = static_cast<SerializedErrorData*>(value->data())
                     ->deserialize(state);
        deep = true;
    } else if (value->isRegExp()) {
        result = static_cast<SerializedRegExpData*>(value->data())
                     ->deserialize(state);
    } else if (value->isMap()) {
        result = MapObjectRef::create(state);
        deep = true;
    } else if (value->isSet()) {
        result = SetObjectRef::create(state);
        deep = true;
    } else if (value->isArray()) {
        ArrayObjectRef* array = ArrayObjectRef::create(state);
        array->set(state, StringRef::createFromASCII("length"),
                   ValueRef::create(
                       value->data()->asSerializedArrayData()->arrayLength()));
        result = array;
        deep = true;
    } else if (value->isObject()) {
        result = ObjectRef::create(state);
        deep = true;
    } else if (value->isPlatformObject()) {
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
        // StructuredDeserialize: none of the serializable platform objects
        // Starfish implements is exposed to worklets (DataCloneError).
        if (executionContext->isWorklet()) {
            return nullptr;
        }
#endif
        result = value->data()
                     ->asSerializedPlatformObjectData()
                     ->createDeserializingInstance(executionContext, memory)
                     ->scriptValue();
    } else if (value->isArrayBuffer()) {
        result =
            value->data()->asArrayBufferData()->createDeserializedValue(state);
    } else if (value->isArrayBufferView()) {
        result =
            value->data()->asArrayBufferViewData()->createDeserializedValue(
                executionContext, state, memory);
    } else {
        STARFISH_UNSUPPORTED("deserialize: unsupported value");
    }
    if (result) {
        memory.insert(std::make_pair(value, result));
    }
    if (deep &&
        !deserializingDeep(executionContext, state, result, value, memory)) {
        return nullptr;
    }
    return result;
}

SerializedTypedData* Serializer::serialize(ExecutionContext* executionContext,
                                           ScriptValue value)
{
    SerializingMap initialMap;
    return serialize(executionContext, value, initialMap);
}

SerializedTypedData* Serializer::serialize(ExecutionContext* executionContext,
                                           ScriptValue value,
                                           SerializingMap& memory)
{
    SerializedTypedData* data = nullptr;
    auto result = Evaluator::execute(
        executionContext->scriptBindingInstance()->scriptContext(),
        [](ExecutionStateRef* state, SerializedTypedData** data,
           ExecutionContext* executionContext, ScriptValue value,
           SerializingMap* memory) -> ValueRef* {
            *data = serializeInternal(executionContext, state, value, *memory);
            return ValueRef::createNull();
        },
        &data, executionContext, value, &memory);

    if (result.error.hasValue()) {
        // "? value.[[Get]](key, value)" lets an abrupt completion through as
        // it is.
        throwScriptException(executionContext->scriptBindingInstance(),
                             result.error.value());
    }
    if (data) {
        return data;
    } else {
        COMPOSE_MESSAGE(
            reason, INVALID_DATA_CLONE,
            result
                .resultOrErrorToString(
                    executionContext->scriptBindingInstance()->scriptContext())
                ->toStdUTF8String()
                .data());
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               reason);
    }
}

ScriptValue Serializer::deserialize(ExecutionContext* executionContext,
                                    SerializedTypedData* value)
{
    DeserializingMap initialMap;
    return deserialize(executionContext, value, initialMap);
}

ScriptValue Serializer::deserialize(ExecutionContext* executionContext,
                                    SerializedTypedData* value,
                                    DeserializingMap& memory)
{
    ScriptValue data = ValueRef::createUndefined();
    auto result = Evaluator::execute(
        executionContext->scriptBindingInstance()->scriptContext(),
        [](ExecutionStateRef* state, ExecutionContext* executionContext,
           SerializedTypedData* value, DeserializingMap* memory,
           ScriptValue* data) -> ValueRef* {
            *data =
                deserializeInternal(executionContext, state, value, *memory);
            return ValueRef::createNull();
        },
        executionContext, value, &memory, &data);

    if (!result.error.hasValue() && data) {
        return data;
    } else {
        COMPOSE_MESSAGE(
            reason, INVALID_DATA_CLONE,
            result
                .resultOrErrorToString(
                    executionContext->scriptBindingInstance()->scriptContext())
                ->toStdUTF8String()
                .data());
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR,
                               reason);
    }
}

void Serializer::serializeWithTransfer(
    ExecutionContext* executionContext, ScriptValue value,
    const GCVector<ScriptObject>& transferValues,
    SerializeWithTransferResult& result)
{
    STARFISH_ASSERT(result.m_serializedTransfer.size() == 0);
    SerializingMap initialMap;
    for (size_t i = 0; i < transferValues.size(); i++) {
        ScriptObject item = transferValues[i];
        // https://html.spec.whatwg.org/multipage/structured-data.html#structuredserializewithtransfer
        // Anything but a transferable platform object or an ArrayBuffer, or
        // an object listed twice, is a DataCloneError.
        if (initialMap.find(item) != initialMap.end()) {
            throw new DOMException(executionContext,
                                   DOMException::DATA_CLONE_ERR,
                                   "Object listed twice in transfer");
        }
        if (item->extraData()) {
            ScriptWrappable* sw =
                static_cast<ScriptWrappable*>(item->extraData());
            if (!sw->isTransferable()) {
                throw new DOMException(executionContext,
                                       DOMException::DATA_CLONE_ERR,
                                       "Object cannot be transferred");
            }
            TransferedTypedData* placeHolder =
                new TransferedTypedData(TransferedTypedData::PlatformObject);
            initialMap.insert(std::make_pair(item, placeHolder));
            result.m_serializedTransfer.push_back(placeHolder);
        } else if (item->isArrayBufferObject()) {
            // Its bytes are taken after serialization, as the transfer step.
            initialMap.insert(std::make_pair(
                item, new SerializedTypedData(SerializedTypedData::ArrayBuffer,
                                              nullptr)));
            result.m_serializedTransfer.push_back(nullptr);
        } else {
            throw new DOMException(executionContext,
                                   DOMException::DATA_CLONE_ERR,
                                   "Object cannot be transferred");
        }
    }
    SerializedTypedData* serialized =
        serialize(executionContext, value, initialMap);
    STARFISH_ASSERT(transferValues.size() ==
                    result.m_serializedTransfer.size());
    for (size_t i = 0; i < transferValues.size(); i++) {
        ScriptObject item = transferValues[i];
        if (result.m_serializedTransfer[i]) {
            TransferedTypedData* placeHolder = result.m_serializedTransfer[i];
            if (placeHolder->isPlatformObject()) {
                STARFISH_ASSERT(item->extraData());
                Transferable* tf =
                    (static_cast<ScriptWrappable*>(item->extraData()))
                        ->toTransferable();
                // Checked after serialization, which may have detached it.
                if (tf->isDetached()) {
                    throw new DOMException(executionContext,
                                           DOMException::DATA_CLONE_ERR,
                                           "Object is already detached");
                }
                TransferedData* dataHolder = tf->transfer();
                if (!dataHolder) {
                    throw new DOMException(executionContext,
                                           DOMException::DATA_CLONE_ERR,
                                           "Object cannot be transferred");
                }
                tf->setDetached();
                placeHolder->setPlatformObjectData(dataHolder);
            }
        } else {
            // Serialization may have detached or rewritten it, so it is
            // checked and copied only now; the copy throws DataCloneError for
            // a detached buffer.
            ScriptArrayBuffer buffer = item->asArrayBufferObject();
            initialMap.find(item)->second->setArrayBufferData(
                new SerializedArrayBufferData(executionContext, buffer));
            buffer->detachArrayBuffer();
        }
    }
    result.m_serialized = serialized;
    result.m_deserializer = Serializer::deserializeWithTransfer;
}

void Serializer::deserializeWithTransfer(
    ExecutionContext* executionContext, SerializeWithTransferResult& serialized,
    DeserializeWithTransferResult& result)
{
    STARFISH_ASSERT(result.m_deserializedTransfer.size() == 0);
    DeserializingMap initialMap;
    ScriptValue deserialized = nullptr;
    bool errorFound = false;
    auto sandBoxResult = Evaluator::execute(
        executionContext->scriptBindingInstance()->scriptContext(),
        [](ExecutionStateRef* state, ExecutionContext* executionContext,
           SerializeWithTransferResult* serialized,
           DeserializeWithTransferResult* result, ScriptValue* deserialized,
           DeserializingMap* initialMap, bool* errorFound) -> ValueRef* {
            *deserialized = deserializeInternal(
                executionContext, state, serialized->m_serialized, *initialMap);
            if (*deserialized) {
                for (size_t i = 0; i < serialized->m_serializedTransfer.size();
                     i++) {
                    if (!serialized->m_serializedTransfer[i]) {
                        continue;
                    }
                    ScriptValue v = deserializeInternal(
                        executionContext, state,
                        serialized->m_serializedTransfer[i], *initialMap);
                    if (v) {
                        result->m_deserializedTransfer.push_back(v);
                    } else {
                        *errorFound = true;
                        break;
                    }
                }
            } else {
                *errorFound = true;
            }
            return ValueRef::createNull();
        },
        executionContext, &serialized, &result, &deserialized, &initialMap,
        &errorFound);

    if (!sandBoxResult.error.hasValue() && !errorFound) {
        result.m_deserialized = deserialized;
    } else {
        throw new DOMException(executionContext, DOMException::DATA_CLONE_ERR);
    }
}

static void destroySerializedTypedData(
    SerializedTypedData* typedData,
    std::unordered_set<SerializedTypedData*>& visitedTyped,
    std::unordered_set<SerializedData*>& visitedData);

static void destroySerializedData(
    SerializedData* data,
    std::unordered_set<SerializedTypedData*>& visitedTyped,
    std::unordered_set<SerializedData*>& visitedData)
{
    if (!data || !visitedData.insert(data).second) {
        return;
    }

    if (data->isSerializedObjectData()) {
        if (data->isSerializedArrayData()) {
            auto* array = data->asSerializedArrayData();
            for (size_t i = 0; i < array->elementCount(); ++i) {
                destroySerializedTypedData(array->element(i), visitedTyped,
                                           visitedData);
            }
        }
        auto* objData = data->asSerializedObjectData();
        for (size_t i = 0; i < objData->length(); i++) {
            destroySerializedTypedData(objData->keyAndValue(i).second,
                                       visitedTyped, visitedData);
        }
    } else if (data->isSerializedMapData()) {
        auto* mapData = data->asSerializedMapData();
        for (size_t i = 0; i < mapData->length(); i++) {
            destroySerializedTypedData(mapData->keyAndValue(i).first,
                                       visitedTyped, visitedData);
            destroySerializedTypedData(mapData->keyAndValue(i).second,
                                       visitedTyped, visitedData);
        }
    } else if (data->isSerializedSetData()) {
        auto* setData = data->asSerializedSetData();
        for (size_t i = 0; i < setData->length(); i++) {
            destroySerializedTypedData(setData->value(i), visitedTyped,
                                       visitedData);
        }
    } else {
        for (size_t i = 0; i < data->nestedRecordCount(); ++i) {
            if (auto nested = data->nestedRecord(i)) {
                destroySerializedTypedData(nested.value(), visitedTyped,
                                           visitedData);
            }
        }
    }

    delete data;
}

static void destroySerializedTypedData(
    SerializedTypedData* typedData,
    std::unordered_set<SerializedTypedData*>& visitedTyped,
    std::unordered_set<SerializedData*>& visitedData)
{
    if (!typedData || !visitedTyped.insert(typedData).second) {
        return;
    }

    destroySerializedData(typedData->data(), visitedTyped, visitedData);
    delete typedData;
}

void SerializeWithTransferResult::destroy()
{
    std::unordered_set<SerializedTypedData*> visitedTyped;
    std::unordered_set<SerializedData*> visitedData;

    if (m_serialized) {
        destroySerializedTypedData(m_serialized, visitedTyped, visitedData);
        m_serialized = nullptr;
    }

    for (auto* transfer : m_serializedTransfer) {
        destroySerializedTypedData(transfer, visitedTyped, visitedData);
    }
    m_serializedTransfer.clear();
}

SerializeWithTransferResult::~SerializeWithTransferResult()
{
    destroy();
}
} // namespace Starfish
