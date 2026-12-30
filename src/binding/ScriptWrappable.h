/*
 * Copyright (c) 2015-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishScriptWrappable__
#define __StarfishScriptWrappable__

#include "binding/generated/Interfaces.h"
#include "binding/ScriptBindingSecurity.h"
#include "StarfishBase.h" // ASSERT, UNLIKELY, RELEASE_ASSERT_SHOULD_NOT_BE_HERE
#include <GCUtil.h>       // gc
#include <vector>

namespace Escargot {
class VMInstanceRef;
class ContextRef;
class StringRef;
class ValueRef;
class PointerValueRef;
class ObjectRef;
class GlobalObjectRef;
class FunctionObjectRef;
class ArrayObjectRef;
class ScriptRef;
class ScriptParserRef;
class ScriptSourceRef;
class ExecutionStateRef;
class ArrayBufferObjectRef;
class ArrayBufferViewRef;
class Uint8ArrayObjectRef;
class Int8ArrayObjectRef;
class Int16ArrayObjectRef;
class Uint16ArrayObjectRef;
class Uint32ArrayObjectRef;
class Int32ArrayObjectRef;
class Uint8ClampedArrayObjectRef;
class Float16ArrayObjectRef;
class Float32ArrayObjectRef;
class Float64ArrayObjectRef;
class BigInt64ArrayObjectRef;
class BigUint64ArrayObjectRef;
class SharedArrayBufferObjectRef;
class MapObjectRef;
class SetObjectRef;
class WeakMapObjectRef;
class ProxyObjectRef;

template <typename T>
class OptionalRef;
typedef ValueRef* (*ScriptNativeFunctionPointer)(ExecutionStateRef* state,
                                                 ValueRef* thisValue,
                                                 size_t argc, ValueRef** argv,
                                                 bool isNewExpression);
} // namespace Escargot

namespace Starfish {

class ScriptWrapple;
class Document;
class Element;
class Serializable;
class StaticStrings;
class Transferable;
class ScriptContext;
class WebBase;
class ExecutionContext;
class EventTarget;
class WebView;
class ScriptBindingInstance;
class ScriptEngineInstance;
class Window;
class String;
class Promise;
class WorkerGlobalScope;
class TextResource;
class RawTextResource;

// https://heycam.github.io/webidl/#common-DOMTimeStamp
typedef uint64_t DOMTimeStamp;

typedef Escargot::ValueRef* ScriptValue;
typedef Escargot::ObjectRef* ScriptObject;
typedef Escargot::StringRef* ScriptString;
typedef Escargot::ArrayObjectRef* ScriptArrayObject;
typedef Escargot::ArrayBufferObjectRef* ScriptArrayBuffer;
typedef Escargot::ArrayBufferViewRef* ScriptArrayBufferView;
typedef Escargot::Int8ArrayObjectRef* ScriptInt8Array;
typedef Escargot::Uint8ArrayObjectRef* ScriptUint8Array;
typedef Escargot::Int16ArrayObjectRef* ScriptInt16Array;
typedef Escargot::Uint16ArrayObjectRef* ScriptUint16Array;
typedef Escargot::Uint32ArrayObjectRef* ScriptUint32Array;
typedef Escargot::Int32ArrayObjectRef* ScriptInt32Array;
typedef Escargot::Uint8ClampedArrayObjectRef* ScriptUint8ClampedArray;
typedef Escargot::Float16ArrayObjectRef* ScriptFloat16Array;
typedef Escargot::Float32ArrayObjectRef* ScriptFloat32Array;
typedef Escargot::Float64ArrayObjectRef* ScriptFloat64Array;
typedef Escargot::BigInt64ArrayObjectRef* ScriptBigInt64Array;
typedef Escargot::BigUint64ArrayObjectRef* ScriptBigUint64Array;
typedef Escargot::SharedArrayBufferObjectRef* ScriptSharedArrayBuffer;
typedef Escargot::ExecutionStateRef* ScriptExecutionState;
typedef Escargot::OptionalRef<Escargot::ValueRef> ScriptOptionalValue;
typedef Escargot::ScriptRef* ScriptModule;
typedef Escargot::MapObjectRef* ScriptMap;
typedef Escargot::SetObjectRef* ScriptSet;
typedef Escargot::WeakMapObjectRef* ScriptWeakMap;
typedef Escargot::ProxyObjectRef* ScriptProxyObject;

void staticallyInitScriptEngine();
void staticallyDestroyScriptEngine();

ScriptValue scriptNull();
ScriptValue scriptUndefined();
ScriptValue scriptStringToScriptValue(ScriptString s);

bool isCallableScriptValue(ScriptValue v);
bool isConstructibleScriptValue(ScriptValue v);
bool isObjectScriptValue(ScriptValue v);
bool isNumberScriptValue(ScriptValue v);
bool isBooleanScriptValue(ScriptValue v);
bool isUndefinedScriptValue(ScriptValue v);
bool isNullOrUndefinedScriptValue(ScriptValue v);
bool isStringScriptValue(ScriptValue v);

bool scriptValueAsBoolean(ScriptValue v);
unsigned scriptValueAsNumber(ScriptValue v);
Optional<int32_t> scriptValueAsInt32(ScriptValue v);
ScriptObject scriptValueAsObject(ScriptValue v);
double scriptValueAsDouble(ScriptValue v);
double scriptValueToNumber(ScriptExecutionState state, ScriptValue v);
bool scriptValueToBoolean(ScriptExecutionState state, ScriptValue v);
ScriptValue getScriptValueProperty(ScriptExecutionState state, ScriptValue v,
                                   ScriptString key);
Optional<std::pair<const uint8_t*, size_t>> scriptBufferSourceBytes(
    ScriptValue value);

Optional<bool> scriptValueToBoolean(ScriptBindingInstance* instance,
                                    ScriptValue v,
                                    bool throwsException = false);

ScriptObject scriptError(ScriptBindingInstance*, String* msg);
ScriptObject scriptEvalError(ScriptBindingInstance*, String* msg);
ScriptObject scriptRangeError(ScriptBindingInstance*, String* msg);
ScriptObject scriptReferenceError(ScriptBindingInstance*, String* msg);
ScriptObject scriptSyntaxError(ScriptBindingInstance*, String* msg);
ScriptObject scriptTypeError(ScriptBindingInstance*, String* msg);
ScriptObject scriptURIError(ScriptBindingInstance*, String* msg);
void throwScriptTypeError(ScriptExecutionState state, ScriptString message);
void throwScriptRangeError(ScriptExecutionState state, ScriptString message);

// Converts |value| to a string and returns its code units. Unlike those of
// String::peekUTF16Buffer() they keep unpaired surrogates.
UTF16StringDataNonGCStd scriptValueCodeUnits(ScriptExecutionState state,
                                             ScriptValue value);

ScriptString scriptStringPrototype(ScriptBindingInstance*);
ScriptString scriptStringConstructor(ScriptBindingInstance*);
ScriptString scriptStringLength(ScriptBindingInstance*);
ScriptString scriptString__proto__(ScriptBindingInstance*);

Optional<GCVector<ScriptValue>> scriptReadIterableValue(
    ScriptBindingInstance*, ScriptValue iterable, bool throwsException = false);
inline GCVector<ScriptValue> scriptReadIterableValueThrowsException(
    ScriptBindingInstance* instance, ScriptValue iterable)
{
    return scriptReadIterableValue(instance, iterable, true).value();
}

void defineNativeAccessorPropertyButNeedToGenerateJSFunction(
    Escargot::ExecutionStateRef* state, Escargot::ObjectRef* obj,
    Escargot::StringRef* propertyName,
    Escargot::ScriptNativeFunctionPointer getter,
    Escargot::ScriptNativeFunctionPointer setter, bool isEnumerable = true,
    bool isConfigurable = true);

void defineBindingAttribute(
    Escargot::ExecutionStateRef* state, Escargot::ObjectRef* target,
    const char* name, Escargot::ScriptNativeFunctionPointer getter,
    Optional<Escargot::ScriptNativeFunctionPointer> setter, bool configurable);
void defineBindingOperation(Escargot::ExecutionStateRef* state,
                            Escargot::ContextRef* context,
                            Escargot::ObjectRef* target, const char* name,
                            Escargot::ScriptNativeFunctionPointer function,
                            size_t length, bool strict, bool unforgeable);
void defineBindingConstant(Escargot::ExecutionStateRef* state,
                           Escargot::ObjectRef* target,
                           Optional<Escargot::ObjectRef*> constructor,
                           const char* name, Escargot::ValueRef* value);
NO_RETURN void throwBindingTypeError(Escargot::ExecutionStateRef* state,
                                     const char* message, const char* file,
                                     int line);

ExecutionContext* fetchExecutionContext(Escargot::ContextRef* context);
WebBase* fetchWebBase(Escargot::ContextRef* context);
ScriptBindingInstance* fetchScriptBindingInstance(
    Escargot::ContextRef* context);

#if defined(STARFISH_WEBWORKER_NOT_HOST)
WebView* fetchWebView(Escargot::ContextRef* context);
Window* fetchWindow(Escargot::ContextRef* context);
Document* fetchDocument(Escargot::ContextRef* context);
Document* fetchResponsibleDocument(Escargot::ExecutionStateRef* state);
StaticStrings* fetchStaticStrings(Escargot::ContextRef* context);
#endif

String* toBrowserString(ScriptBindingInstance* instance, Escargot::ValueRef* v,
                        bool* result = nullptr);
String* toBrowserString(Escargot::ExecutionStateRef* state,
                        Escargot::ValueRef* v);
String* toBrowserString(Escargot::ExecutionStateRef* state,
                        Escargot::StringRef* v);
ScriptString toJSString(String* v);
ScriptObject toCalleeObject(Escargot::ExecutionStateRef* state);

ScriptValue errorOnConstructorFunction(Escargot::ExecutionStateRef* state,
                                       Escargot::ValueRef* thisValue,
                                       size_t argc, Escargot::ValueRef** argv,
                                       bool isNewExpression);

ScriptString createScriptString(String* str);
ScriptString createScriptString(const char* utf8Buffer, size_t len);
ScriptString createScriptASCIIString(const char* asciiBuffer, size_t len);
template <size_t N>
static ScriptString createScriptASCIIString(const char (&str)[N])
{
    return createScriptASCIIString(str, N - 1);
}
ScriptValue createScriptValue(ScriptObject object);
ScriptValue createScriptValue(ScriptString s);
ScriptValue createScriptValue(ScriptArrayBuffer buffer);
ScriptValue createScriptValue(ScriptArrayBufferView buffer);
ScriptValue createScriptValue(ScriptUint8Array array);
ScriptValue createScriptValue(ScriptUint8ClampedArray array);

ScriptValue createScriptValue(bool value);
ScriptValue createScriptValue(int value);
ScriptValue createScriptValue(unsigned int value);
ScriptValue createScriptValue(long value);
ScriptValue createScriptValue(unsigned long value);
ScriptValue createScriptValue(long long value);
ScriptValue createScriptValue(unsigned long long value);
ScriptValue createScriptValue(String* value);
ScriptValue createScriptValue(double value);

ScriptValue createScriptFunction(ScriptBindingInstance* instance,
                                 String** argNames, size_t argc,
                                 String* functionBody, bool& error);
ScriptValue createScriptFunction(
    ScriptBindingInstance* instance, const std::string& name,
    Escargot::ScriptNativeFunctionPointer nativeFunction, size_t argument,
    bool isStrict = true, bool isConstructor = true);
ScriptValue createAttributeStringEventFunction(EventTarget* instance,
                                               String* functionBody,
                                               bool& result);
ScriptValue callScriptFunction(ScriptBindingInstance* instance, ScriptValue fn,
                               ScriptValue* argv, size_t argc,
                               ScriptValue thisValue);
// These helpers operate within a script evaluation and preserve the thrown
// value. They leave microtask processing to the caller.
ScriptValue evaluateScript(ScriptBindingInstance* instance,
                           ScriptValue (*callback)(ScriptExecutionState, void*),
                           void* data, Optional<ScriptValue>& error);
ScriptValue callScriptFunction(ScriptExecutionState state, ScriptValue fn,
                               ScriptValue* argv, size_t argc,
                               ScriptValue thisValue);
ScriptValue createScriptArray(ScriptExecutionState state, ScriptValue* elements,
                              size_t size);
ScriptValue getScriptObjectOwnProperty(ScriptExecutionState state,
                                       ScriptObject object, unsigned index);
void setScriptFunctionExtraData(ScriptValue function, void* data);
void* scriptCalleeExtraData(ScriptExecutionState state);
void observeScriptPromiseResolution(ScriptBindingInstance* instance,
                                    ScriptValue value, ScriptValue fulfilled,
                                    ScriptValue rejected,
                                    Optional<ScriptValue>& error);
// A new promise resolved with |value|, following it when it is a thenable.
ScriptValue toScriptPromise(ScriptBindingInstance* instance, ScriptValue value);
// Calls a function whose Web IDL return type is a promise: its result becomes
// a promise and an exception a rejection.
ScriptValue callScriptPromiseFunction(ScriptBindingInstance* instance,
                                      ScriptValue fn, ScriptValue* argv,
                                      size_t argc, ScriptValue thisValue);
// Reacts to a promise object and returns the promise of the reaction.
ScriptValue thenScriptPromise(ScriptBindingInstance* instance,
                              ScriptValue promise, ScriptValue fulfilled,
                              ScriptValue rejected);
ScriptValue callScriptFunctionWithError(ScriptBindingInstance* instance,
                                        ScriptValue fn, ScriptValue* argv,
                                        size_t argc, ScriptValue thisValue,
                                        bool& error);
void callConstructor(ScriptBindingInstance* instance, ScriptValue fn,
                     ScriptValue* argv, size_t argc, ScriptObject thisValue);
// Construct a custom element constructor using [[Construct]] semantics.
// Unlike callConstructor, this uses ObjectRef::construct (new expression)
// so the constructor's return value is respected, which is required for
// transpiled code (Babel) that returns a new object from Reflect.construct.
// Returns the constructed result, or undefined on error (error event
// dispatched).
ScriptValue constructCustomElementConstructor(ScriptBindingInstance* instance,
                                              ScriptValue fn, ScriptValue* argv,
                                              size_t argc);
ScriptValue callHandleEventFunction(ScriptBindingInstance* instance,
                                    ScriptValue obj, ScriptValue* argv,
                                    size_t argc, ScriptValue thisValue);
ScriptValue callHandleNodeFilterFunction(ScriptBindingInstance* instance,
                                         ScriptValue obj, ScriptValue* argv,
                                         size_t argc, ScriptValue thisValue,
                                         bool& error);
enum class RequestCredentials;
enum class ReferrerPolicy;

struct ScriptFetchOptions : public gc {
    RequestCredentials credentials;
    ReferrerPolicy referrerPolicy;
    String* referrerURL;
    String* nonce;
    Optional<String*> baseURL;

    ScriptFetchOptions(RequestCredentials credentials, ReferrerPolicy policy,
                       String* referrerURL, String* nonce,
                       Optional<String*> baseURL = nullptr)
        : credentials(credentials)
        , referrerPolicy(policy)
        , referrerURL(referrerURL)
        , nonce(nonce)
        , baseURL(baseURL)
    {
    }
};

Optional<ScriptFetchOptions*> outerScriptFetchOptions(
    ScriptExecutionState state, String*& baseURL);
void setScriptFetchOptions(ScriptModule script, ScriptFetchOptions* options);

ScriptValue evaluateString(ScriptBindingInstance* instance, String* string,
                           String* fileName = String::emptyString,
                           Optional<bool*> result = nullptr,
                           Optional<ScriptFetchOptions*> options = nullptr);

ScriptValue evaluateScript(ScriptBindingInstance* instance,
                           Escargot::ScriptSourceRef* source,
                           String* fileName = String::emptyString,
                           Optional<bool*> result = nullptr,
                           Optional<ScriptFetchOptions*> options = nullptr);

Optional<ScriptModule> initModule(
    ScriptBindingInstance* instance, String* string,
    String* fileName = String::emptyString,
    Optional<Optional<ScriptValue>*> parseError = nullptr);

Optional<ScriptModule> initModule(
    ScriptBindingInstance* instance, Escargot::ScriptSourceRef* source,
    String* fileName = String::emptyString,
    Optional<Optional<ScriptValue>*> parseError = nullptr);

Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              String* str);
Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              const char* data, size_t length,
                                              String* encoding = nullptr);
Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              TextResource* resource);
Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              RawTextResource* resource);

String* moduleSourceURL(ScriptModule module);
GCVector<String*> moduleRequests(ScriptModule module);
bool executeModule(ScriptBindingInstance* instance, ScriptModule module,
                   uint32_t inlineLineOffset = 0);
bool isExecutableModule(ScriptModule module);
Optional<ScriptValue> moduleEvaluationError(ScriptModule module);
void reportModuleException(ScriptBindingInstance* instance, ScriptValue error,
                           String* url);
void notifyDynamicLoadedModuleResult(ScriptBindingInstance* instance,
                                     ScriptModule module, Promise* promise);
void notifyDynamicLoadedModuleError(ScriptBindingInstance* instance,
                                    Promise* promise,
                                    Optional<ScriptValue> exception = nullptr);

Optional<bool> setScriptObjectProperty(ScriptBindingInstance* instance,
                                       ScriptObject object, ScriptValue key,
                                       ScriptValue value,
                                       bool throwsException = false);
Optional<bool> setScriptObjectProperty(ScriptBindingInstance* instance,
                                       ScriptObject object, ScriptString key,
                                       ScriptValue value,
                                       bool throwsException = false);

bool setScriptObjectPropertyThrowsException(ScriptBindingInstance* instance,
                                            ScriptObject object,
                                            ScriptValue key, ScriptValue value);
bool setScriptObjectPropertyThrowsException(ScriptBindingInstance* instance,
                                            ScriptObject object,
                                            ScriptString key,
                                            ScriptValue value);

// CreateDataProperty: an own writable, enumerable, configurable property,
// defined without running setters on the prototype chain.
bool defineScriptObjectDataProperty(ScriptBindingInstance* instance,
                                    ScriptObject object, ScriptValue key,
                                    ScriptValue value);

ScriptWeakMap createScriptWeakMap(ScriptBindingInstance* instance);
void setScriptWeakMapValue(ScriptBindingInstance* instance, ScriptWeakMap map,
                           ScriptObject key, ScriptValue value);
// Undefined when key has no entry.
ScriptValue getScriptWeakMapValue(ScriptBindingInstance* instance,
                                  ScriptWeakMap map, ScriptObject key);

Optional<ScriptValue> getScriptObjectProperty(ScriptBindingInstance* instance,
                                              ScriptObject object,
                                              ScriptValue key);
Optional<ScriptValue> getScriptObjectProperty(ScriptBindingInstance* instance,
                                              ScriptObject object,
                                              ScriptString key);

ScriptValue getScriptObjectPropertyThrowsException(
    ScriptBindingInstance* instance, ScriptObject object, ScriptValue key);
ScriptValue getScriptObjectPropertyThrowsException(
    ScriptBindingInstance* instance, ScriptObject object, ScriptString key);

Optional<ScriptValue> getScriptObjectOwnProperty(
    ScriptBindingInstance* instance, ScriptObject object, ScriptValue key);

void jsGlobalObjectDefinePropertyIfNotExists(ScriptBindingInstance* instance,
                                             String* attrName,
                                             ScriptValue targetObject);

ScriptArrayBuffer createScriptArrayBuffer(ScriptBindingInstance* instance,
                                          void* bufferSrc, size_t len);
ScriptArrayBuffer createScriptArrayBuffer(ScriptBindingInstance* instance,
                                          size_t len);
ScriptArrayBuffer createScriptArrayBufferAdoptingVector(
    ScriptBindingInstance* instance, std::vector<char>&& source);

ScriptUint8Array createScriptUint8Array(ScriptBindingInstance* instance,
                                        void* scriptFreeableBuffer, size_t len);
ScriptUint8Array createScriptUint8ArrayAdoptingVector(
    ScriptBindingInstance* instance, std::vector<char>&& source);
ScriptInt8Array createEmptyInt8Array(ScriptBindingInstance* instance);
ScriptUint8Array createEmptyUint8Array(ScriptBindingInstance* instance);
ScriptInt16Array createEmptyInt16Array(ScriptBindingInstance* instance);
ScriptUint16Array createEmptyUint16Array(ScriptBindingInstance* instance);
ScriptUint8ClampedArray createEmptyUint8ClampedArray(
    ScriptBindingInstance* instance);
ScriptUint32Array createEmptyUint32Array(ScriptBindingInstance* instance);
ScriptInt32Array createEmptyInt32Array(ScriptBindingInstance* instance);
ScriptFloat16Array createEmptyFloat16Array(ScriptBindingInstance* instance);
ScriptFloat32Array createEmptyFloat32Array(ScriptBindingInstance* instance);
ScriptFloat64Array createEmptyFloat64Array(ScriptBindingInstance* instance);
ScriptBigInt64Array createEmptyBigInt64Array(ScriptBindingInstance* instance);
ScriptBigUint64Array createEmptyBigUint64Array(ScriptBindingInstance* instance);
ScriptObject createEmptyScriptObject(ScriptBindingInstance* instance);
ScriptObject createScriptObject(ScriptBindingInstance* instance,
                                ScriptObject constructor, void* extraData);
ScriptObject createScriptObject(ScriptBindingInstance* instance,
                                Escargot::FunctionObjectRef* constructor,
                                const std::string& name, void* extraData);

void registerJavaScriptNativeInterface(
    ScriptBindingInstance* instance, String* exposedObjectName,
    String* jsFunctionName, void* scriptObject,
    Escargot::ScriptNativeFunctionPointer scriptNativeFunctionPointer);
void unregisterJavaScriptNativeInterface(ScriptBindingInstance* instance,
                                         String* exposedObjectName,
                                         String* jsFunctionName);
void unregisterJavaScriptNativeInterface(ScriptBindingInstance* instance,
                                         String* exposedObjectName);

ScriptValue parseJSON(ScriptBindingInstance* instance, String* jsonData);
ScriptValue parseJSONOrError(ScriptBindingInstance* instance, String* jsonData,
                             Optional<ScriptValue>& error);
ScriptValue parseJSONStringToScriptValueOrNull(ScriptBindingInstance* instance,
                                               String* jsonData);
double parseDate(ScriptBindingInstance* instance, String* date);
String* timeToUTCString(ScriptBindingInstance* instance, int64_t time);

void throwScriptTypeError(ScriptBindingInstance* instance, String* message);
void throwScriptException(ScriptBindingInstance* instance, ScriptValue e);

uint8_t* arrayBufferRawData(ScriptArrayBuffer buffer);
uint8_t* arrayBufferViewRawData(ScriptArrayBufferView buffer);
unsigned arrayBufferByteSize(ScriptArrayBuffer buffer);
unsigned arrayBufferViewSize(ScriptArrayBufferView buffer);
unsigned arrayBufferViewByteSize(ScriptArrayBufferView buffer);
template <typename T, typename U>
ScriptArrayBufferView createTypedArray(ScriptBindingInstance* instance,
                                       const std::vector<U>& vector);
template <typename U>
ScriptArrayObject createArray(ScriptBindingInstance* instance,
                              const std::vector<U>& vector);

void detachArrayBuffer(ScriptBindingInstance* instance,
                       ScriptArrayBuffer buffer);

// https://webidl.spec.whatwg.org/#dfn-create-operation-function
// Runs a promise-returning operation's steps; whatever they throw (the this
// check, overload resolution, argument conversion or the operation itself)
// becomes a promise rejected with it.
Escargot::ValueRef* callPromiseOperation(
    Escargot::ExecutionStateRef* state, Escargot::ValueRef* thisValue,
    size_t argc, Escargot::ValueRef** argv, bool isNewExpression,
    Escargot::ScriptNativeFunctionPointer steps);

void enqueueMicrotask(ScriptBindingInstance* instance, void (*fn)(void*),
                      void* data);

#ifdef STARFISH_ENABLE_TEST
void invokeTestStartFunction(ScriptBindingInstance* instance);
#endif

// Each native interface contributes one bit. Derived C++ classes inherit the
// bits of their bases, including native classes without a separate Web IDL.
#define DECLARE_BINDING_TYPE(type)                 \
    static constexpr bool implements##type = true; \
    bool is##type() const                          \
    {                                              \
        return true;                               \
    }                                              \
    const BindingTypes& bindingTypes() const override

#define DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(className)                   \
    virtual void init(ScriptBindingInstance* instance, void* domObjectPointer) \
        override;                                                              \
    DECLARE_BINDING_TYPE(className);                                           \
    virtual ScriptBindingInstance* scriptBindingInstance() override;

#define FOR_EACH_FORWARD_DECLARATION(exportName) class exportName;
STARFISH_ENUM_BINDING_CLASSES(FOR_EACH_FORWARD_DECLARATION)
// Worklet-only interfaces (see ScriptBindingInstance.h).
STARFISH_BINDING_GROUPS_AUDIOWORKLET(FOR_EACH_FORWARD_DECLARATION)
#undef FOR_EACH_FORWARD_DECLARATION

#define THROW_EXCEPTION(MSG) \
    ::Starfish::throwBindingTypeError(state, MSG, __MODULE__, __LINE__)

#define _CHECK_TYPEOF(v, type)                        \
    (v->isObject() && (v->asObject()->extraData()) && \
     (((ScriptWrappable*)v->asObject()->extraData())->is##type()))

#define CHECK_TYPEOF(v, type)            \
    if (!_CHECK_TYPEOF(v, type)) {       \
        THROW_EXCEPTION(ILLEGAL_INVOKE); \
    }

#if defined(STARFISH_WEBWORKER_HOST)
#define CHECK_CROSS_ORIGIN_WINDOW_THIS(type)
#else
// EventTarget members reach a Window without GENERATE_WINDOW, so a
// cross-origin WindowProxy passed as |this| is checked here too.
#define CHECK_CROSS_ORIGIN_WINDOW_THIS(type)                                 \
    if (std::is_same<type, EventTarget>::value &&                            \
        static_cast<ScriptWrappable*>(thisValue->asObject()->extraData())    \
            ->isWindow()) {                                                  \
        ScriptBindingSecurity::checkWindowMemberAccess(                      \
            state, static_cast<Window*>(thisValue->asObject()->extraData()), \
            __func__);                                                       \
    }
#endif

#define GENERATE_THIS_AND_CHECK_TYPE(type)                                  \
    type* originalObj = requireBindingReceiver<&ScriptWrappable::is##type>( \
                            state, thisValue, __MODULE__, __LINE__)         \
                            ->as##type();                                   \
    CHECK_CROSS_ORIGIN_WINDOW_THIS(type)

#define GENERATE_WINDOW()                                                 \
    Window* window = nullptr;                                             \
    if (thisValue->isUndefinedOrNull()) {                                 \
        window = (Window*)state->context()->globalObject()->extraData();  \
    } else {                                                              \
        /* A plain object has no extra data. Check it before the call. */ \
        void* mayBeWindow = thisValue->toObject(state)->extraData();      \
        if (!mayBeWindow ||                                               \
            !static_cast<ScriptWrappable*>(mayBeWindow)->isWindow()) {    \
            THROW_EXCEPTION(ILLEGAL_INVOKE);                              \
        }                                                                 \
        window = static_cast<Window*>(mayBeWindow);                       \
        ScriptBindingSecurity::checkWindowMemberAccess(state, window,     \
                                                       __func__);         \
    }

#define GENERATE_WORKER_GLOBALSCOPE(Type)                                    \
    if (!(thisValue->isUndefinedOrNull() == true ||                          \
          thisValue->toObject(state) == state->context()->globalObject())) { \
        THROW_EXCEPTION(ILLEGAL_INVOKE);                                     \
    }                                                                        \
    Type* originalObj =                                                      \
        static_cast<Type*>(state->context()->globalObject()->extraData());

class ScriptWrappable : public gc {
protected:
    struct BindingTypes {
#define DECLARE_BINDING_BIT(name) bool name : 1;
        STARFISH_ENUM_BINDING_CLASSES(DECLARE_BINDING_BIT)
        STARFISH_BINDING_GROUPS_AUDIOWORKLET(DECLARE_BINDING_BIT)
#undef DECLARE_BINDING_BIT
    };

    template <typename T>
    static const BindingTypes& bindingTypesFor()
    {
#define BINDING_BIT(name) T::implements##name,
        static constexpr BindingTypes types = { STARFISH_ENUM_BINDING_CLASSES(
            BINDING_BIT) STARFISH_BINDING_GROUPS_AUDIOWORKLET(BINDING_BIT) };
#undef BINDING_BIT
        return types;
    }

    virtual const BindingTypes& bindingTypes() const;

public:
#define FOR_EACH_REFLECT_FN(name)                   \
    static constexpr bool implements##name = false; \
    bool is##name() const                           \
    {                                               \
        return bindingTypes().name;                 \
    }
    STARFISH_ENUM_BINDING_CLASSES(FOR_EACH_REFLECT_FN)
    STARFISH_BINDING_GROUPS_AUDIOWORKLET(FOR_EACH_REFLECT_FN)
#undef FOR_EACH_REFLECT_FN

#define FOR_EACH_CAST_FN(exportName)       \
    exportName* as##exportName() const     \
    {                                      \
        STARFISH_ASSERT(is##exportName()); \
        return (exportName*)this;          \
    }

    STARFISH_ENUM_BINDING_CLASSES(FOR_EACH_CAST_FN);
    STARFISH_BINDING_GROUPS_AUDIOWORKLET(FOR_EACH_CAST_FN);
#undef FOR_EACH_CAST_FN

    ScriptWrappable(void* extraPointerData);
    virtual ~ScriptWrappable()
    {
    }

    ScriptObject scriptObject()
    {
        if (UNLIKELY(isGivenUpScriptValue())) {
            return generateScriptObject();
        }
        return m_object;
    }

    void giveUpScriptValue()
    {
        m_object = (Escargot::ObjectRef*)1;
    }

    bool isGivenUpScriptValue()
    {
        return ((size_t)m_object & (size_t)1);
    }

    ScriptObject generateScriptObject();
    ScriptValue scriptValue();

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) = 0;
    virtual void postInit(ScriptBindingInstance* instance)
    {
    }
    virtual ScriptBindingInstance* scriptBindingInstance() = 0;

    virtual bool isGlobalScope() const
    {
        return false;
    }

    virtual bool isAttributeEventFunction() const
    {
        return false;
    }

    virtual bool isSerializable() const
    {
        return false;
    }

    virtual bool isTransferable() const
    {
        return false;
    }

    virtual Serializable* toSerializable() const
    {
        return nullptr;
    }

    virtual Transferable* toTransferable() const
    {
        return nullptr;
    }

    virtual bool isJavaScriptNativeHandler() const
    {
        return false;
    }

protected:
    ScriptValue createScriptCallback(
        const std::string& name, Escargot::ScriptNativeFunctionPointer callback,
        size_t argumentCount);
    void overrideScriptObject(ScriptObject obj)
    {
        m_object = obj;
    }
    Escargot::ObjectRef* m_object;
};

ScriptWrappable* scriptCalleeWrappable(ScriptExecutionState state);
ScriptWrappable* toScriptWrappable(ScriptValue v);
ScriptWrappable* toScriptWrappable(ScriptObject v);
template <bool (ScriptWrappable::*isInterface)() const>
ScriptWrappable* requireBindingReceiver(Escargot::ExecutionStateRef* state,
                                        ScriptValue value, const char* file,
                                        int line);

class AttributeEventFunction : public ScriptWrappable {
public:
    AttributeEventFunction(EventTarget* target);
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override
    {
    }
    virtual ScriptBindingInstance* scriptBindingInstance() override
    {
        return nullptr;
    }

    virtual bool isAttributeEventFunction() const override
    {
        return true;
    }

    EventTarget* target()
    {
        return m_target;
    }

    EventTarget* m_target;
};

// A ScriptWrappable so that its script object's extraData, read by every
// binding type check, always points at a ScriptWrappable.
class Promise : public ScriptWrappable {
public:
    Promise(ScriptBindingInstance* instance);
    Promise(ScriptBindingInstance* instance, ScriptValue scriptValue);
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override
    {
    }
    virtual ScriptBindingInstance* scriptBindingInstance() override
    {
        return m_instance;
    }
    void fulfill(ScriptValue v);
    void reject(ScriptValue v);
    // Unlike fulfill(), follows |v| when it is a thenable.
    void resolve(ScriptValue v);
    ScriptValue then(ScriptValue handler);
    ScriptValue then(ScriptValue onFulfilled, ScriptValue onRejected);
    // Sets [[PromiseIsHandled]]: a rejection that is reported in another way
    // as well is not an unhandled one.
    void markHandled();
    ScriptValue promiseResult();

    void onSettled()
    {
        m_isSettled = true;
        if (m_onSettled) {
            m_onSettled(m_onSettledData);
        }
    }

    void setOnSettled(void (*onSettled)(void*), void* data)
    {
        m_onSettled = onSettled;
        m_onSettledData = data;
    }

    bool isSettled()
    {
        return m_isSettled;
    }

protected:
    ScriptBindingInstance* m_instance = nullptr;
    void (*m_onSettled)(void*) = nullptr;
    void* m_onSettledData = nullptr;
    bool m_isSettled = false;
};

Promise* toPromise(ScriptBindingInstance* instance, ScriptValue scriptValue);

// Freeze ArrayObjectRef per Web IDL FrozenArray<T> spec
void freezeArray(Escargot::ExecutionStateRef* state,
                 Escargot::ArrayObjectRef* array);

} // namespace Starfish

#endif
