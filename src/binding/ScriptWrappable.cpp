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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "binding/ScriptWrappable.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"
#include "core/util/TextConverter.h"
#include "platform/loader/TextResource.h"
#include "platform/loader/RawTextResource.h"

#include "core/dom/ExecutionContext.h"
#include "core/dom/ErrorEvent.h"
#include "core/util/Messages.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/GlobalScope.h"

#if defined(STARFISH_ENABLE_DEBUGGER)
#include "core/page/BrowsingContext.h"
#endif

#include "core/extra/Console.h"
#include "core/page/WebBase.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/dom/Document.h"
#if defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/worker/WebWorker.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/modules/serviceworker/host/ServiceWorkerGlobalScope.h"
#else
#include "core/dom/HTMLScriptElement.h"
#endif /* defined(STARFISH_WEBWORKER_HOST) */

#if defined(STARFISH_ENABLE_WORKER)
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/modules/worker/WorkerScriptController.h"
#endif

#include <EscargotPublic.h>

using namespace Escargot;

namespace Starfish {

// HTML's entry realm is established when the host starts a script or invokes
// a Web IDL callback. Synchronous calls into other realms keep that entry.
// https://html.spec.whatwg.org/multipage/webappapis.html#entry-realm
class ScriptEntryScope {
public:
    ScriptEntryScope(ExecutionStateRef* state,
                     Optional<ValueRef*> callback = {})
        : m_state(state)
        , m_callback(callback)
        , m_webView(webViewFor(state))
    {
        if (m_webView) {
            m_previous = m_webView.value()->m_scriptEntryScope;
            m_webView.value()->m_scriptEntryScope = this;
        }
    }

    ~ScriptEntryScope()
    {
        if (m_webView) {
            m_webView.value()->m_scriptEntryScope = m_previous;
        }
    }

    static Optional<ContextRef*> contextFor(ExecutionStateRef* state)
    {
        // Use the evaluation's WebView even when JavaScript enters a realm
        // associated with another view. A fresh evaluation has a distinct root.
        auto* root = rootState(state);
        auto webView = webViewFor(root);
        if (!webView) {
            return {};
        }
        auto current = webView.value()->m_scriptEntryScope;
        if (!current || root != current.value()->m_state) {
            return {};
        }
        auto* scope = current.value();
        if (!scope->m_callback) {
            return root->context();
        }
        // Escargot records the defining context on an ordinary function's
        // code block. Looking up an arbitrary object's prototype here would
        // let author code influence the document used for the origin check.
        auto* callback = scope->m_callback.value();
        if (callback->isFunctionObject()) {
            auto realm = callback->asFunctionObject()->creationContext();
            if (realm) {
                return realm.value();
            }
        }
        return {};
    }

private:
    static ExecutionStateRef* rootState(ExecutionStateRef* state)
    {
        while (auto parent = state->parent()) {
            state = parent.value();
        }
        return state;
    }

    static Optional<WebView*> webViewFor(ExecutionStateRef* state)
    {
        auto* webBase = fetchWebBase(state->context());
        return webBase->isWebView() ? webBase->asWebView() : nullptr;
    }

    ExecutionStateRef* m_state;
    Optional<ValueRef*> m_callback;
    Optional<WebView*> m_webView;
    Optional<ScriptEntryScope*> m_previous;
};

static GCVector<Document::ScriptModuleData*>& fetchModuleScripts(
    ExecutionContext* executionContext)
{
#if defined(STARFISH_ENABLE_WORKER)
    if (executionContext->hasWorkerGlobalScope()) {
        return executionContext->workerGlobalScope()
            ->workerScriptController()
            ->moduleScripts();
    }
#endif
    return executionContext->document()->moduleScripts();
}

class EscargotStarfishPlatform : public Escargot::PlatformRef {
public:
    EscargotStarfishPlatform()
    {
    }

    virtual void customInfoLogger(const char* format, va_list arg) override
    {
        char buf[1024];
        vsnprintf(buf, sizeof(buf), format, arg);
        STARFISH_LOG_INFO("%s", buf);
    }

    virtual void customErrorLogger(const char* format, va_list arg) override
    {
        char buf[1024];
        vsnprintf(buf, sizeof(buf), format, arg);
        STARFISH_LOG_ERROR("%s", buf);
    }

    virtual void markJSJobEnqueued(
        Escargot::ContextRef* relatedContext) override
    {
#if defined(STARFISH_ENABLE_TEST)
        auto bi = fetchScriptBindingInstance(relatedContext);
        if (bi->engineInstance()->macroTaskCounter() == 0 &&
            !bi->engineInstance()->inDrainMicroTaskQueue()) {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
#endif
    }

    virtual void markFinalizationRegistryCleanupJobEnqueued(
        Escargot::ContextRef* relatedContext) override
    {
        // A GC finalizer calls this at an arbitrary allocation point, possibly
        // outside any macro-task, so it only records the pending job; the job
        // runs from a later task (HTML's
        // HostEnqueueFinalizationRegistryCleanupJob queues a global task).
        fetchScriptBindingInstance(relatedContext)
            ->engineInstance()
            ->markFinalizationRegistryCleanupJobPending();
    }

    Escargot::StringRef* makeModuleLoadErrorString(String* srcString)
    {
        StringBuilder sb;
        sb.appendString("failed to load module : ");
        sb.appendString(srcString);
        return toJSString(sb.finalize());
    }

    std::tuple<LoadModuleResult, Optional<ResourceURL*>, bool> loadModule(
        Escargot::ContextRef* relatedContext,
        Optional<Escargot::ScriptRef*> whereRequestFrom,
        Escargot::StringRef* moduleSrc, ModuleType type)
    {
        bool existOnLoadedModuleList = false;
        auto executionContext = fetchExecutionContext(relatedContext);
        auto& moduleScripts = fetchModuleScripts(executionContext);

        String* srcString = toBrowserString(
            executionContext->scriptBindingInstance(), moduleSrc);

        auto* base =
            // String compilation can call the host without a referring script.
            whereRequestFrom && whereRequestFrom->src()->length()
                ? toBrowserString(executionContext->scriptBindingInstance(),
                                  whereRequestFrom->src())
                : executionContext->baseURL()->urlString();
        if (whereRequestFrom) {
            Optional<ScriptFetchOptions*> options =
                static_cast<ScriptFetchOptions*>(
                    whereRequestFrom->hostDefinedData());
            if (options && options->baseURL) {
                base = options->baseURL.value();
            }
        }
        ResourceURL* src;
#if defined(STARFISH_WEBWORKER_NOT_HOST)
        if (executionContext->hasDocument()) {
            auto resolved =
                executionContext->document()->resolveModuleSpecifier(srcString,
                                                                     base);
            if (!resolved) {
                return std::make_tuple(
                    LoadModuleResult(Escargot::ErrorObjectRef::Code::TypeError,
                                     makeModuleLoadErrorString(srcString)),
                    nullptr, false);
            }
            src = resolved.value();
        } else
#endif
        {
            auto resolved = ResourceURL::parseModuleSpecifier(srcString, base);
            if (!resolved) {
                return std::make_tuple(
                    LoadModuleResult(Escargot::ErrorObjectRef::Code::TypeError,
                                     makeModuleLoadErrorString(srcString)),
                    nullptr, false);
            }
            src = resolved.value();
        }

        for (size_t i = 0; i < moduleScripts.size(); i++) {
            Document::ScriptModuleData* data = moduleScripts[i];
            if (data->url.hasValue() && *data->url.value() == *src) {
                existOnLoadedModuleList = true;
                if (!data->module.hasValue()) {
                    auto code = data->hasLoadingError
                                    ? Escargot::ErrorObjectRef::Code::TypeError
                                    : Escargot::ErrorObjectRef::Code::None;
                    return std::make_tuple(
                        LoadModuleResult(code,
                                         makeModuleLoadErrorString(srcString)),
                        src, existOnLoadedModuleList);
                }
                return std::make_tuple(LoadModuleResult(data->module.value()),
                                       src, existOnLoadedModuleList);
            }
        }

        return std::make_tuple(
            LoadModuleResult(Escargot::ErrorObjectRef::Code::None,
                             makeModuleLoadErrorString(srcString)),
            src, existOnLoadedModuleList);
    }

    virtual LoadModuleResult onLoadModule(Escargot::ContextRef* relatedContext,
                                          Escargot::ScriptRef* whereRequestFrom,
                                          Escargot::StringRef* moduleSrc,
                                          ModuleType type) override
    {
        auto loadedModuleResult =
            loadModule(relatedContext, whereRequestFrom, moduleSrc, type);
        return std::get<0>(loadedModuleResult);
    }

    virtual void didLoadModule(
        Escargot::ContextRef* relatedContext,
        Escargot::OptionalRef<Escargot::ScriptRef> referrer,
        Escargot::ScriptRef* loadedModule) override
    {
    }

    void finalizeImportMeta(ExecutionStateRef* state, ScriptRef* script,
                            ObjectRef* importMeta) override
    {
        // https://html.spec.whatwg.org/#hostgetimportmetaproperties
        auto* name = AtomicStringRef::create(state->context(), "resolve", 7);
        auto* resolve = FunctionObjectRef::create(
            state,
            FunctionObjectRef::NativeFunctionInfo(
                name,
                [](ExecutionStateRef* state, ValueRef*, size_t argc,
                   ValueRef** argv, bool) -> ValueRef* {
                    auto* executionContext =
                        fetchExecutionContext(state->context());
                    auto* instance = executionContext->scriptBindingInstance();
                    auto* argument =
                        argc ? argv[0] : ValueRef::createUndefined();
                    auto* specifier =
                        toBrowserString(instance, argument->toString(state));
                    auto* base = static_cast<String*>(
                        state->resolveCallee().value()->extraData());
                    Optional<ResourceURL*> resolved;
#if defined(STARFISH_WEBWORKER_NOT_HOST)
                    if (executionContext->hasDocument()) {
                        resolved =
                            executionContext->document()
                                ->resolveModuleSpecifier(specifier, base);
                    } else
#endif
                    {
                        resolved =
                            ResourceURL::parseModuleSpecifier(specifier, base);
                    }
                    if (!resolved) {
                        state->throwException(TypeErrorObjectRef::create(
                            state, StringRef::createFromASCII(
                                       "Failed to resolve module specifier")));
                        return ValueRef::createUndefined();
                    }
                    return toJSString(resolved.value()->urlString());
                },
                1, true, false));
        resolve->setExtraData(toBrowserString(
            fetchScriptBindingInstance(state->context()), script->src()));
        importMeta->defineDataProperty(state, name->string(), resolve, true,
                                       true, true);
    }

    virtual void hostImportModuleDynamically(ContextRef* relatedContext,
                                             ScriptRef* referrer,
                                             StringRef* src, ModuleType type,
                                             PromiseObjectRef* promise) override
    {
#if defined(STARFISH_ENABLE_SERVICE_WORKER) && defined(STARFISH_WEBWORKER_HOST)
        // https://html.spec.whatwg.org/multipage/webappapis.html#hostloadimportedmodule
        notifyHostImportModuleDynamicallyResult(
            relatedContext, referrer, src, promise,
            LoadModuleResult(
                Escargot::ErrorObjectRef::Code::TypeError,
                StringRef::createFromASCII(
                    "import() is not allowed in service workers")));
        return;
#endif
#if defined(STARFISH_ENABLE_AUDIO_WORKLET)
        // https://html.spec.whatwg.org/multipage/webappapis.html#hostloadimportedmodule
        // import() in a WorkletGlobalScope completes with a TypeError.
        if (fetchExecutionContext(relatedContext)->isWorklet()) {
            this->notifyHostImportModuleDynamicallyResult(
                relatedContext, referrer, src, promise,
                LoadModuleResult(Escargot::ErrorObjectRef::Code::TypeError,
                                 StringRef::createFromASCII(
                                     "import() is not allowed in worklets")));
            return;
        }
#endif
        auto loadedModuleResult =
            loadModule(relatedContext, referrer, src, type);

        auto loaded = std::get<0>(loadedModuleResult).script;
        if (!std::get<1>(loadedModuleResult) ||
            (loaded &&
             (loaded->isExecuted() ||
              !fetchExecutionContext(relatedContext)->hasDocument()))) {
            this->notifyHostImportModuleDynamicallyResult(
                relatedContext, referrer, src, promise,
                std::get<0>(loadedModuleResult));
            return;
        }

#if defined(STARFISH_ENABLE_WORKER)
        auto executionContext = fetchExecutionContext(relatedContext);
        if (executionContext->hasWorkerGlobalScope()) {
            struct Import : public gc {
                EscargotStarfishPlatform* platform;
                ContextRef* context;
                Optional<ScriptRef*> referrer;
                StringRef* specifier;
                PromiseObjectRef* promise;
                ResourceURL* url;
                Optional<ScriptModule> blobModule;
            };

            auto* job = new Import();
            job->platform = this;
            job->context = relatedContext;
            job->referrer = referrer;
            job->specifier = src;
            job->promise = promise;
            job->url = std::get<1>(loadedModuleResult).value();
            auto* worker = executionContext->workerGlobalScope();

            // A blob URL entry must be captured before import() returns.
            if (job->url->isBlobURL()) {
                bool networkError = false;
                job->blobModule =
                    worker->workerScriptController()->fetchModuleTree(
                        job->url, networkError);
            }

            // Queue a task for a new module graph so the current task's
            // microtask checkpoint can run before the import settles.
            executionContext->webBase()->messageLoop()->addIdler(
                worker,
                [](size_t, void* data) {
                    auto* job = static_cast<Import*>(data);
                    auto* context = fetchExecutionContext(job->context);
                    MicroTaskExecutionManager scope(
                        context->scriptBindingInstance()->engineInstance());
                    auto module = job->blobModule;
                    if (!job->url->isBlobURL()) {
                        bool networkError = false;
                        module = context->workerGlobalScope()
                                     ->workerScriptController()
                                     ->fetchModuleTree(job->url, networkError);
                    }
                    job->platform->notifyHostImportModuleDynamicallyResult(
                        job->context, job->referrer.valueOrNull(),
                        job->specifier, job->promise,
                        module ? LoadModuleResult(module.value())
                               : LoadModuleResult(
                                     Escargot::ErrorObjectRef::Code::TypeError,
                                     job->platform->makeModuleLoadErrorString(
                                         job->url->urlString())));
                },
                job);
            return;
        }
#endif
#if defined(STARFISH_WEBWORKER_NOT_HOST)
        fetchScriptBindingInstance(relatedContext)
            ->dynamicImportedModuleData()
            .push_back(std::make_tuple(src, referrer, promise, this));

        HTMLScriptElement::requestDynamicImportedModule(
            fetchExecutionContext(relatedContext),
            std::get<1>(loadedModuleResult).value(),
            new Promise(
                fetchExecutionContext(relatedContext)->scriptBindingInstance(),
                promise),
            referrer
                ? static_cast<ScriptFetchOptions*>(referrer->hostDefinedData())
                : nullptr);
#else
        this->notifyHostImportModuleDynamicallyResult(
            relatedContext, referrer, src, promise,
            std::get<0>(loadedModuleResult));
#endif
    }

    virtual void markJSJobFromAnotherThreadExists(
        ContextRef* relatedContext) override
    {
    }
};

void staticallyInitScriptEngine()
{
    Escargot::Globals::initialize(new EscargotStarfishPlatform());
}

void staticallyDestroyScriptEngine()
{
    Escargot::Globals::finalize();
}

ScriptValue scriptNull()
{
    return ValueRef::createNull();
}

ScriptValue scriptUndefined()
{
    return ValueRef::createUndefined();
}

ScriptValue scriptStringToScriptValue(ScriptString s)
{
    return ValueRef::create(s);
}

bool isCallableScriptValue(ScriptValue v)
{
    return v->isCallable();
}

bool isConstructibleScriptValue(ScriptValue v)
{
    return v->isConstructible();
}

bool isObjectScriptValue(ScriptValue v)
{
    return v->isObject();
}

bool isNumberScriptValue(ScriptValue v)
{
    return v->isNumber();
}

bool isBooleanScriptValue(ScriptValue v)
{
    return v->isBoolean();
}

bool isNullOrUndefinedScriptValue(ScriptValue v)
{
    return v->isNull() || v->isUndefined();
}

bool isStringScriptValue(ScriptValue v)
{
    return v->isString();
}

bool scriptValueAsBoolean(ScriptValue v)
{
    return v->asBoolean();
}

unsigned scriptValueAsNumber(ScriptValue v)
{
    return v->asNumber();
}

Optional<int32_t> scriptValueAsInt32(ScriptValue v)
{
    if (v->isInt32()) {
        return v->asInt32();
    }
    return NullOption;
}

ScriptObject scriptValueAsObject(ScriptValue v)
{
    return v->asObject();
}

Optional<bool> scriptValueToBoolean(ScriptBindingInstance* instance,
                                    ScriptValue v, bool throwsException)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptValue v) -> ValueRef* {
            return ValueRef::create(v->toBoolean(state));
        },
        v);

    if (sbresult.error.hasValue()) {
        if (throwsException) {
            throwScriptException(instance, sbresult.error.value());
        }
        return nullptr;
    }

    return scriptValueAsBoolean(sbresult.result);
}

ScriptObject scriptError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(state, ErrorObjectRef::None,
                                                 toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptEvalError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::EvalError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptRangeError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::RangeError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptReferenceError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::ReferenceError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptSyntaxError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::SyntaxError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptTypeError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::TypeError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

ScriptObject scriptURIError(ScriptBindingInstance* instance, String* msg)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* msg) -> ValueRef* {
                   return ErrorObjectRef::create(
                       state, ErrorObjectRef::URIError, toJSString(msg));
               },
               msg)
        .result->asObject();
}

#define FOR_EACH_STARFISH_COMMONLY_USED_SCRIPT_STRINGS(value, Value)  \
    ScriptString scriptString##Value(ScriptBindingInstance* instance) \
    {                                                                 \
        return instance->string##Value();                             \
    }
STARFISH_COMMONLY_USED_SCRIPT_STRINGS(
    FOR_EACH_STARFISH_COMMONLY_USED_SCRIPT_STRINGS)
#undef FOR_EACH_STARFISH_COMMONLY_USED_SCRIPT_STRINGS

Optional<GCVector<ScriptValue>> scriptReadIterableValue(
    ScriptBindingInstance* instance, ScriptValue iterable, bool throwsException)
{
    GCVector<ScriptValue> result;
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptValue iterable,
           GCVector<ScriptValue>* resultVector,
           ScriptBindingInstance* instance) -> ValueRef* {
            ObjectRef* iterator =
                iterable->toObject(state)
                    ->get(state,
                          state->context()->vmInstance()->iteratorSymbol())
                    ->call(state, iterable, 0, nullptr)
                    ->toObject(state);

            ValueRef* nextString = instance->stringNext();
            ValueRef* doneString = instance->stringDone();
            ValueRef* valueString = instance->stringValue();

            while (true) {
                ObjectRef* result = iterator->get(state, nextString)
                                        ->call(state, iterator, 0, nullptr)
                                        ->toObject(state);
                if (result->get(state, doneString)->toBoolean(state)) {
                    break;
                }
                resultVector->push_back(result->get(state, valueString));
            }

            return ValueRef::createUndefined();
        },
        iterable, &result, instance);

    if (sbresult.error.hasValue()) {
        if (throwsException) {
            throwScriptException(instance, sbresult.error.value());
        }
        return nullptr;
    }

    return result;
}

void defineNativeAccessorPropertyButNeedToGenerateJSFunction(
    ExecutionStateRef* state, ObjectRef* obj, StringRef* propertyName,
    ScriptNativeFunctionPointer getter, ScriptNativeFunctionPointer setter,
    bool isEnumerable, bool isConfigurable)
{
    // https://webidl.spec.whatwg.org/#dfn-attribute-getter
    // https://webidl.spec.whatwg.org/#dfn-attribute-setter
    // The accessor functions are named "get <id>" and "set <id>".
    std::string name = "get " + propertyName->toStdUTF8String();
    FunctionObjectRef::NativeFunctionInfo nativeFunctionInfo(
        AtomicStringRef::create(state->context(), name.data(), name.size()),
        (FunctionObjectRef::NativeFunctionPointer)getter, 0, true, false);
    ValueRef* getterValue =
        ValueRef::create(FunctionObjectRef::create(state, nativeFunctionInfo));
    OptionalRef<ValueRef> setterValue;
    if (setter) {
        name[0] = 's';
        FunctionObjectRef::NativeFunctionInfo nativeFunctionInfo(
            AtomicStringRef::create(state->context(), name.data(), name.size()),
            (FunctionObjectRef::NativeFunctionPointer)setter, 1, true, false);
        setterValue = FunctionObjectRef::create(state, nativeFunctionInfo);
    }
    ObjectRef::PresentAttribute attr = (ObjectRef::PresentAttribute)0;
    if (isEnumerable) {
        attr = (ObjectRef::PresentAttribute)(
            attr | ObjectRef::PresentAttribute::EnumerablePresent);
    }
    if (isConfigurable) {
        attr = (ObjectRef::PresentAttribute)(
            attr | ObjectRef::PresentAttribute::ConfigurablePresent);
    }
    obj->defineAccessorProperty(
        state, propertyName,
        ObjectRef::AccessorPropertyDescriptor(getterValue, setterValue, attr));
}

void defineBindingAttribute(ExecutionStateRef* state, ObjectRef* target,
                            const char* name,
                            ScriptNativeFunctionPointer getter,
                            Optional<ScriptNativeFunctionPointer> setter,
                            bool configurable)
{
    auto* property = StringRef::createFromASCII(name, strlen(name));
    defineNativeAccessorPropertyButNeedToGenerateJSFunction(
        state, target, property, getter, setter.valueOrNull(), true,
        configurable);
}

void defineBindingOperation(ExecutionStateRef* state, ContextRef* context,
                            ObjectRef* target, const char* name,
                            ScriptNativeFunctionPointer function, size_t length,
                            bool strict, bool unforgeable)
{
    auto* property = AtomicStringRef::create(context, name, strlen(name));
    FunctionObjectRef::NativeFunctionInfo info(property, function, length,
                                               strict, false);
    target->defineDataProperty(state, property->string(),
                               FunctionObjectRef::create(state, info),
                               !unforgeable, true, !unforgeable);
}

void defineBindingConstant(ExecutionStateRef* state, ObjectRef* target,
                           Optional<ObjectRef*> constructor, const char* name,
                           ValueRef* value)
{
    auto* property = StringRef::createFromASCII(name, strlen(name));
    target->defineDataProperty(state, property, value, false, true, false);
    if (constructor) {
        constructor->defineDataProperty(state, property, value, false, true,
                                        false);
    }
}

void throwBindingTypeError(ExecutionStateRef* state, const char* message,
                           const char* file, int line)
{
    state->throwException(ValueRef::create(ErrorObjectRef::create(
        state, ErrorObjectRef::TypeError,
        toJSString(String::createASCIIString(message, strlen(message))))));
    reportReleaseAssertNotReached(file, line);
}

// `isUnhandled` is false when a listener of the error event handled the
// error, which is then logged but not reported to the developer console.
static void loggingJSErrorInfo(
    ScriptBindingInstance* instance,
    const ::Escargot::Evaluator::EvaluatorResult& sbResult, bool isUnhandled)
{
    // Worker and worklet scopes run on threads of their own and have no
    // developer console to report to.
    Optional<Console*> console;
    if (isUnhandled && instance->hasWindow()) {
        Console* candidate = fetchWebBase(instance->scriptContext())->console();
        if (candidate->hasEmbedderHandler()) {
            console = candidate;
        }
    }
    std::string error =
        sbResult.resultOrErrorToString(instance->scriptContext())
            ->toStdUTF8String();
    STARFISH_LOG_ERROR("Uncaught %s", error.data());
    // What the embedder's console gets: the error, then one line for each
    // frame of its stack.
    std::string report;
    if (console) {
        report = "Uncaught " + error;
    }
    for (size_t i = 0; i < sbResult.stackTrace.size(); i++) {
        std::string frame =
            "at " +
            toBrowserString(instance, sbResult.stackTrace[i].srcName)
                ->toUTF8NonGCString() +
            "(" + std::to_string((int)sbResult.stackTrace[i].loc.line) + ":" +
            std::to_string((int)sbResult.stackTrace[i].loc.column) + ")";
        STARFISH_LOG_ERROR("%s", frame.data());
        if (console) {
            report += "\n    " + frame;
        }

        Escargot::StringRef* src = sbResult.stackTrace[i].sourceCode;
        if (src->length()) {
            const size_t preLineMax = 40;
            const size_t afterLineMax = 40;

            size_t preLineSoFar = 0;
            size_t afterLineSoFar = 0;

            auto bad = src->stringBufferAccessData();

            size_t start = sbResult.stackTrace[i].loc.index;
            int64_t idx = (int64_t)start;
            while (start - idx < preLineMax) {
                if (idx == 0) {
                    break;
                }
                if (bad.charAt((size_t)idx) == '\r' ||
                    bad.charAt((size_t)idx) == '\n') {
                    idx++;
                    break;
                }
                idx--;
            }
            preLineSoFar = idx;

            idx = start;
            while (idx - start < afterLineMax) {
                if ((size_t)idx == bad.length - 1) {
                    break;
                }
                if (bad.charAt((size_t)idx) == '\r' ||
                    bad.charAt((size_t)idx) == '\n') {
                    break;
                }
                idx++;
            }
            afterLineSoFar = idx;

            if (preLineSoFar <= afterLineSoFar && preLineSoFar <= bad.length &&
                afterLineSoFar <= bad.length) {
                auto subSrc = src->substring(preLineSoFar, afterLineSoFar);
                STARFISH_LOG_INFO("%s", subSrc->toStdUTF8String().data());
                std::string sourceCodePosition;
                for (size_t i = preLineSoFar; i < start; i++) {
                    sourceCodePosition += " ";
                }
                sourceCodePosition += "^\n";
                STARFISH_LOG_INFO("%s", sourceCodePosition.data());
            }
        }
    }
    if (console) {
        console->reportException(
            String::fromUTF8(report.data(), report.length()));
    }
}

ExecutionContext* fetchExecutionContext(ContextRef* ctx)
{
    auto eventTarget =
        static_cast<EventTarget*>(ctx->globalObject()->extraData());
    return eventTarget->executionContext();
}

WebBase* fetchWebBase(ContextRef* ctx)
{
    return fetchExecutionContext(ctx)->webBase();
}

ScriptBindingInstance* fetchScriptBindingInstance(ContextRef* ctx)
{
    return fetchExecutionContext(ctx)->scriptBindingInstance();
}

#if defined(STARFISH_WEBWORKER_NOT_HOST)
WebView* fetchWebView(ContextRef* ctx)
{
    Window* window = (Window*)ctx->globalObject()->extraData();
    return window->webView();
}

Window* fetchWindow(ContextRef* ctx)
{
    Window* window = (Window*)ctx->globalObject()->extraData();
    return window;
}

Document* fetchDocument(ContextRef* ctx)
{
    Window* window = (Window*)ctx->globalObject()->extraData();
    return window->document();
}

Document* fetchResponsibleDocument(ExecutionStateRef* state)
{
    if (auto entry = ScriptEntryScope::contextFor(state)) {
        return fetchDocument(entry.value());
    }
    Window* window =
        (Window*)state->resolveCallerLexicalGlobalObject()->extraData();
    return window->document();
}

StaticStrings* fetchStaticStrings(ContextRef* ctx)
{
    return fetchWebView(ctx)->starfish()->staticStrings();
}
#endif // defined(STARFISH_WEBWORKER_NOT_HOST)

class EscargotStringView : public String {
public:
    EscargotStringView(StringRef* str)
        : String()
        , m_data(str)
    {
    }

    virtual size_t length() const override
    {
        return m_data->length();
    }

    virtual char32_t charAt(const size_t& idx) const override
    {
        return static_cast<char32_t>(m_data->charAt(idx));
    }

    virtual StringBufferAccessData bufferAccessData() const override
    {
        auto jsBufData = m_data->stringBufferAccessData();
        StringBufferAccessData ret;
        ret.bufferDataKind = jsBufData.has8BitContent
                                 ? StringBufferAccessData::ASCIIData
                                 : StringBufferAccessData::BMPData;
        ret.isNullTerminated = false;
        ret.buffer = jsBufData.buffer;
        ret.length = jsBufData.length;
        return ret;
    }

    bool isStringView() override
    {
        return true;
    }

    void* operator new(size_t size)
    {
        STARFISH_ASSERT(size == sizeof(EscargotStringView));
        bool& typeInited = GCDescriptorCache<EscargotStringView>::inited;
        GC_descr& descr = GCDescriptorCache<EscargotStringView>::descr;
        if (!typeInited) {
            GC_word obj_bitmap[GC_BITMAP_SIZE(EscargotStringView)] = { 0 };
            GC_set_bit(obj_bitmap, GC_WORD_OFFSET(EscargotStringView, m_data));
            descr =
                GC_make_descriptor(obj_bitmap, GC_WORD_LEN(EscargotStringView));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

protected:
    StringRef* m_data;
};

static String* toBrowserString(StringRef* v)
{
    auto bufData = v->stringBufferAccessData();
    if (bufData.has8BitContent) {
        bool hasASCIIContent = true;
        for (size_t i = 0; i < bufData.length; i++) {
            StringRef::StringBufferAccessDataRef::LChar ch =
                bufData.uncheckedCharAtFor8Bit(i);
            if (UNLIKELY(ch >= 128)) {
                hasASCIIContent = false;
                break;
            }
        }

        if (hasASCIIContent) {
            return new EscargotStringView(v);
        } else {
            auto b = v->toStdUTF8String();
            return String::fromUTF8(b.data(), b.length());
        }
    } else {
        bool hasBMPContent = true;
        for (size_t i = 0; i < bufData.length; i++) {
            auto ch = bufData.uncheckedCharAtFor16Bit(i);
            if (UNLIKELY(U16_IS_LEAD(ch))) {
                hasBMPContent = false;
                break;
            }
        }

        if (hasBMPContent) {
            return new EscargotStringView(v);
        } else {
            return String::fromUTF16((char16_t*)bufData.buffer, bufData.length);
        }
    }
}

String* toBrowserString(ExecutionStateRef* state, ValueRef* v)
{
    return toBrowserString(state, v->toString(state));
}

String* toBrowserString(ScriptBindingInstance* instance, Escargot::ValueRef* v,
                        bool* result)
{
    ContextRef* ctx = instance->scriptContext();
    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Escargot::ValueRef* v) -> ValueRef* {
            return ValueRef::create(v->toString(state));
        },
        v);
    if (sbresult.error.hasValue()) {
        if (result) {
            *result = false;
        }
        return String::emptyString;
    } else {
        if (result) {
            *result = true;
        }
        return toBrowserString(sbresult.result->asString());
    }
}

String* toBrowserString(ExecutionStateRef* state, StringRef* v)
{
    return toBrowserString(v);
}

StringRef* toJSString(String* v)
{
    return createScriptString(v);
}

ScriptObject toCalleeObject(Escargot::ExecutionStateRef* state)
{
    auto callee = state->resolveCallee();
    if (callee) {
        return callee.value()->asObject();
    }
    return nullptr;
}

ScriptValue errorOnConstructorFunction(Escargot::ExecutionStateRef* state,
                                       Escargot::ValueRef* thisValue,
                                       size_t argc, Escargot::ValueRef** argv,
                                       bool isNewExpression)
{
    StringRef* msg = StringRef::createFromASCII("Illegal constructor");
    ObjectRef* err =
        ErrorObjectRef::create(state, ErrorObjectRef::Code::TypeError, msg);
    state->throwException(ValueRef::create(err));
    return Escargot::ValueRef::createUndefined();
}

const ScriptWrappable::BindingTypes& ScriptWrappable::bindingTypes() const
{
    return bindingTypesFor<ScriptWrappable>();
}

ScriptWrappable::ScriptWrappable(void* extraPointerData)
{
    STARFISH_ASSERT(!((size_t)extraPointerData & (size_t)1));
    m_object = (ObjectRef*)((size_t)extraPointerData | (size_t)1);
}

ScriptObject ScriptWrappable::generateScriptObject()
{
    void* domObjectPointer;
    if (isGlobalScope()) {
        domObjectPointer = this;
    } else {
        domObjectPointer = (void*)((size_t)m_object - 1);
    }

    init(scriptBindingInstance(), domObjectPointer);
    STARFISH_ASSERT(!isGivenUpScriptValue());

    return m_object;
}

ScriptValue ScriptWrappable::scriptValue()
{
    return ValueRef::create(scriptObject());
}

ScriptWrappable* toScriptWrappable(ScriptValue v)
{
    return static_cast<ScriptWrappable*>(v->objectExtraData().get());
}

ScriptWrappable* toScriptWrappable(ScriptObject v)
{
    return static_cast<ScriptWrappable*>(v->extraData());
}

template <bool (ScriptWrappable::*isInterface)() const>
ScriptWrappable* requireBindingReceiver(ExecutionStateRef* state,
                                        ScriptValue value, const char* file,
                                        int line)
{
    Optional<ScriptWrappable*> receiver = toScriptWrappable(value);
    if (UNLIKELY(!receiver || !(receiver.value()->*isInterface)())) {
        throwBindingTypeError(state, ILLEGAL_INVOKE, file, line);
    }
    return receiver.value();
}

#define INSTANTIATE_BINDING_RECEIVER(name)              \
    template ScriptWrappable*                           \
    requireBindingReceiver<&ScriptWrappable::is##name>( \
        ExecutionStateRef*, ScriptValue, const char*, int);
STARFISH_ENUM_BINDING_CLASSES(INSTANTIATE_BINDING_RECEIVER)
STARFISH_BINDING_GROUPS_AUDIOWORKLET(INSTANTIATE_BINDING_RECEIVER)
#undef INSTANTIATE_BINDING_RECEIVER

StringRef* createScriptString(String* str)
{
    auto data = str->bufferAccessData();
    if (data.bufferDataKind == StringBufferAccessData::ASCIIData) {
        return StringRef::createFromASCII(data.asciiData(), data.length);
    } else if (data.bufferDataKind == StringBufferAccessData::BMPData) {
        return StringRef::createFromUTF16(data.utf16Data(), data.length);
    } else {
        UTF16StringDataNonGCStd out;
        for (size_t i = 0; i < str->length(); i++) {
            char32_t src = str->charAt(i);
            char16_t dst[2];
            int ret = utf32ToUtf16(src, dst);

            if (ret == 1) {
                out.push_back(static_cast<char16_t>(src));
            } else if (ret == 2) {
                out.push_back(dst[0]);
                out.push_back(dst[1]);
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        }

        return StringRef::createFromUTF16(out.data(), out.length());
    }
}

ScriptString createScriptString(const char* utf8Buffer, size_t len)
{
    return StringRef::createFromUTF8(utf8Buffer, len);
}

ScriptString createScriptASCIIString(const char* asciiBuffer, size_t len)
{
    return StringRef::createFromASCII(asciiBuffer, len);
}

ScriptValue createScriptValue(ScriptObject object)
{
    return object;
}

ScriptValue createScriptValue(ScriptString s)
{
    StringRef* str = s;
    return str;
}

ScriptValue createScriptValue(ScriptArrayBuffer buffer)
{
    return buffer;
}

ScriptValue createScriptValue(ScriptArrayBufferView buffer)
{
    return buffer;
}

ScriptValue createScriptValue(ScriptUint8Array array)
{
    return array;
}

ScriptValue createScriptValue(ScriptUint8ClampedArray array)
{
    return array;
}

ScriptValue createScriptValue(bool value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(int value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(unsigned int value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(long value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(unsigned long value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(long long value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(unsigned long long value)
{
    return ValueRef::create(value);
}

ScriptValue createScriptValue(String* value)
{
    return createScriptString(value);
}

ScriptValue createScriptValue(double value)
{
    return ValueRef::create(value);
}

static void dispatchErrorEventToWindow(
    ScriptBindingInstance* instance,
    Escargot::Evaluator::EvaluatorResult& result)
{
    ScriptValue errorValue = result.error.value();

    ErrorEventInit errorInfo;
    errorInfo.setMessage(toBrowserString(instance, errorValue));
    if (result.stackTrace.size() > 0) {
        size_t lastIndex = result.stackTrace.size() - 1;
        errorInfo.setFilename(
            toBrowserString(instance, result.stackTrace[lastIndex].srcName));
        errorInfo.setLineno(result.stackTrace[lastIndex].loc.line);
        errorInfo.setColno(result.stackTrace[lastIndex].loc.column);
    }
    errorInfo.setError(errorValue);
    bool isUnhandled = instance->dispatchErrorEventToGlobalScope(errorInfo);

    loggingJSErrorInfo(instance, result, isUnhandled);
}

ScriptValue createScriptFunction(ScriptBindingInstance* instance,
                                 String** argNames, size_t argc,
                                 String* functionBody, bool& error)
{
    error = false;

    ContextRef* ctx = instance->scriptContext();

    auto result = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, String** argNames, size_t argc,
           String* functionBody) -> ValueRef* {
            ValueRef** argv = ALLOCA(sizeof(ValueRef*) * (1 + argc), ValueRef*);
            for (size_t i = 0; i < argc; i++) {
                argv[i] = ValueRef::create(createScriptString(argNames[i]));
            }
            argv[argc] = ValueRef::create(createScriptString(functionBody));
            return state->context()->globalObject()->function()->call(
                state, ValueRef::createUndefined(), argc + 1, argv);
        },
        argNames, argc, functionBody);
    if (result.error.hasValue()) {
        error = true;
        dispatchErrorEventToWindow(instance, result);
        return result.error.value();
    }

    return result.result;
}

ScriptValue createScriptFunction(
    ScriptBindingInstance* instance, const std::string& name,
    Escargot::ScriptNativeFunctionPointer nativeFunction, size_t argc,
    bool isStrict, bool isConstructor)
{
    ContextRef* context = instance->scriptContext();
    auto nameString = AtomicStringRef::emptyAtomicString();
    auto nameSize = name.size();

    if (nameSize > 0) {
        nameString = AtomicStringRef::create(context, name.data(), nameSize);
    }

    auto result = Evaluator::execute(
        context,
        [](ExecutionStateRef* state, AtomicStringRef* name,
           Escargot::ScriptNativeFunctionPointer nativeFunction, size_t argc,
           bool isStrict, bool isConstructor) -> ValueRef* {
            FunctionObjectRef::NativeFunctionInfo info(
                name, nativeFunction, argc, isStrict, isConstructor);
            return FunctionObjectRef::create(state, info);
        },
        nameString, nativeFunction, argc, isStrict, isConstructor);

    if (result.error.hasValue()) {
        dispatchErrorEventToWindow(instance, result);
        return result.error.value();
    }

    return result.result;
}

bool isUndefinedScriptValue(ScriptValue v)
{
    return v->isUndefined();
}

double scriptValueAsDouble(ScriptValue v)
{
    return v->asNumber();
}

double scriptValueToNumber(ScriptExecutionState state, ScriptValue v)
{
    return v->toNumber(state);
}

bool scriptValueToBoolean(ScriptExecutionState state, ScriptValue v)
{
    return v->toBoolean(state);
}

ScriptValue getScriptValueProperty(ScriptExecutionState state, ScriptValue v,
                                   ScriptString key)
{
    return v->getV(state, key);
}

Optional<std::pair<const uint8_t*, size_t>> scriptBufferSourceBytes(
    ScriptValue value)
{
    if (value->isObject()) {
        auto* object = value->asObject();
        if (object->isArrayBufferView()) {
            auto* view = object->asArrayBufferView();
            return std::pair<const uint8_t*, size_t>{ view->rawBuffer(),
                                                      view->byteLength() };
        }
        if (object->isArrayBufferObject()) {
            auto* buffer = object->asArrayBufferObject();
            return std::pair<const uint8_t*, size_t>{ buffer->rawBuffer(),
                                                      buffer->byteLength() };
        }
    }
    return {};
}

UTF16StringDataNonGCStd scriptValueCodeUnits(ScriptExecutionState state,
                                             ScriptValue value)
{
    auto data = value->toString(state)->stringBufferAccessData();
    if (data.has8BitContent) {
        auto* units = static_cast<const uint8_t*>(data.buffer);
        return UTF16StringDataNonGCStd(units, units + data.length);
    }
    return UTF16StringDataNonGCStd(static_cast<const char16_t*>(data.buffer),
                                   data.length);
}

void throwScriptTypeError(ScriptExecutionState state, ScriptString message)
{
    state->throwException(TypeErrorObjectRef::create(state, message));
}

void throwScriptRangeError(ScriptExecutionState state, ScriptString message)
{
    state->throwException(RangeErrorObjectRef::create(state, message));
}

ScriptValue evaluateScript(ScriptBindingInstance* instance,
                           ScriptValue (*callback)(ScriptExecutionState, void*),
                           void* data, Optional<ScriptValue>& error)
{
    auto result = Evaluator::execute(instance->scriptContext(), callback, data);
    if (result.error) {
        error = result.error.value();
        return scriptUndefined();
    }
    error = nullptr;
    return result.result;
}

ScriptValue callScriptFunction(ScriptExecutionState state, ScriptValue fn,
                               ScriptValue* argv, size_t argc,
                               ScriptValue thisValue)
{
    return fn->call(state, thisValue, argc, argv);
}

// https://webidl.spec.whatwg.org/#a-promise-resolved-with
// Unlike Promise.resolve(), this wraps a value that already is a promise.
static ScriptValue promiseResolvedWith(ScriptExecutionState state,
                                       ScriptValue value)
{
    auto* executor = FunctionObjectRef::create(
        state, FunctionObjectRef::NativeFunctionInfo(
                   AtomicStringRef::emptyAtomicString(),
                   [](ScriptExecutionState state, ScriptValue, size_t,
                      ScriptValue* argv, bool) -> ScriptValue {
                       auto value = static_cast<ScriptValue>(
                           state->resolveCallee().value()->extraData());
                       return callScriptFunction(state, argv[0], &value, 1,
                                                 scriptUndefined());
                   },
                   2, true, false));
    executor->setExtraData(value);
    ScriptValue argument = executor;
    return state->context()->globalObject()->promise()->construct(state, 1,
                                                                  &argument);
}

void observeScriptPromiseResolution(ScriptBindingInstance* instance,
                                    ScriptValue value, ScriptValue fulfilled,
                                    ScriptValue rejected,
                                    Optional<ScriptValue>& error)
{
    auto result = Evaluator::execute(
        instance->scriptContext(),
        [](ScriptExecutionState state, ScriptValue value, ScriptValue fulfilled,
           ScriptValue rejected) -> ScriptValue {
            return promiseResolvedWith(state, value)
                ->asPromiseObject()
                ->then(state, fulfilled, rejected);
        },
        value, fulfilled, rejected);
    if (result.error) {
        error = result.error.value();
    } else {
        error = nullptr;
    }
}

static ScriptValue promiseOrRejection(ScriptBindingInstance* instance,
                                      Evaluator::EvaluatorResult result)
{
    if (!result.error) {
        return result.result;
    }
    auto* promise = new Promise(instance);
    promise->reject(result.error.value());
    return promise->scriptValue();
}

ScriptValue toScriptPromise(ScriptBindingInstance* instance, ScriptValue value)
{
    return promiseOrRejection(instance,
                              Evaluator::execute(instance->scriptContext(),
                                                 promiseResolvedWith, value));
}

ScriptValue callScriptPromiseFunction(ScriptBindingInstance* instance,
                                      ScriptValue fn, ScriptValue* argv,
                                      size_t argc, ScriptValue thisValue)
{
    return promiseOrRejection(
        instance,
        Evaluator::execute(
            instance->scriptContext(),
            [](ScriptExecutionState state, ScriptValue fn, ScriptValue* argv,
               size_t argc, ScriptValue thisValue) -> ScriptValue {
                return promiseResolvedWith(
                    state,
                    callScriptFunction(state, fn, argv, argc, thisValue));
            },
            fn, argv, argc, thisValue));
}

ScriptValue thenScriptPromise(ScriptBindingInstance* instance,
                              ScriptValue promise, ScriptValue fulfilled,
                              ScriptValue rejected)
{
    return promiseOrRejection(
        instance,
        Evaluator::execute(
            instance->scriptContext(),
            [](ScriptExecutionState state, ScriptValue promise,
               ScriptValue fulfilled, ScriptValue rejected) -> ScriptValue {
                return promise->asPromiseObject()->then(state, fulfilled,
                                                        rejected);
            },
            promise, fulfilled, rejected));
}

ScriptValue createScriptArray(ScriptExecutionState state, ScriptValue* elements,
                              size_t size)
{
    auto* values = ValueVectorRef::create();
    for (size_t i = 0; i < size; ++i) {
        values->pushBack(elements[i]);
    }
    return ArrayObjectRef::create(state, values);
}

ScriptValue getScriptObjectOwnProperty(ScriptExecutionState state,
                                       ScriptObject object, unsigned index)
{
    return object->getOwnProperty(state, ValueRef::create(index));
}

void setScriptFunctionExtraData(ScriptValue function, void* data)
{
    function->asFunctionObject()->setExtraData(data);
}

void* scriptCalleeExtraData(ScriptExecutionState state)
{
    return state->resolveCallee().value()->extraData();
}

ScriptWrappable* scriptCalleeWrappable(ScriptExecutionState state)
{
    return static_cast<ScriptWrappable*>(scriptCalleeExtraData(state));
}

ScriptValue ScriptWrappable::createScriptCallback(
    const std::string& name, Escargot::ScriptNativeFunctionPointer callback,
    size_t argumentCount)
{
    auto function = createScriptFunction(scriptBindingInstance(), name,
                                         callback, argumentCount, true, false);
    if (function->isFunctionObject()) {
        function->asFunctionObject()->setExtraData(this);
    }
    return function;
}

ScriptValue createAttributeStringEventFunction(EventTarget* target,
                                               String* functionBody,
                                               bool& result)
{
    String* name[] = { String::createASCIIString("event") };
    ScriptValue fn = createScriptFunction(target->scriptBindingInstance(), name,
                                          1, functionBody, result);

    if (fn->isFunctionObject()) {
        fn->asFunctionObject()->setExtraData(
            new AttributeEventFunction(target));
        fn->asFunctionObject()
            ->markFunctionNeedsSlowVirtualIdentifierOperation();
    }

    return fn;
}

ScriptValue callScriptFunction(ScriptBindingInstance* instance, ScriptValue fn,
                               ScriptValue* argv, size_t argc,
                               ScriptValue thisValue)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "call script function");
    ScriptValue result = ValueRef::createUndefined();
    if (fn->isCallable()) {
        MicroTaskExecutionManager m(instance->engineInstance());
        ContextRef* ctx = instance->scriptContext();
        auto sbresult = Evaluator::execute(
            ctx,
            [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
               size_t argc, ScriptValue thisValue) -> ValueRef* {
                ScriptEntryScope entry(state, fn);
                return fn->asObject()->call(state, thisValue, argc, argv);
            },
            fn, argv, argc, thisValue);
        if (sbresult.error.hasValue()) {
            // Dispatch error event to window
            ScriptValue errorValue = sbresult.error.value();
            ErrorEventInit errorInfo;
            errorInfo.setMessage(toBrowserString(instance, errorValue));
            if (sbresult.stackTrace.size() > 0) {
                size_t lastIndex = sbresult.stackTrace.size() - 1;
                errorInfo.setFilename(toBrowserString(
                    instance,
                    ValueRef::create(sbresult.stackTrace[lastIndex].srcName)));
                errorInfo.setLineno(sbresult.stackTrace[lastIndex].loc.line);
                errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
            }
            errorInfo.setError(errorValue);
            bool isUnhandled =
                instance->dispatchErrorEventToGlobalScope(errorInfo);
            loggingJSErrorInfo(instance, sbresult, isUnhandled);
        } else {
            result = sbresult.result;
        }
        clearStack<DEFAULT_CLEAR_STACK_SIZE>();
    }

    return result;
}

void callConstructor(ScriptBindingInstance* instance, ScriptValue fn,
                     ScriptValue* argv, size_t argc, ScriptObject thisValue)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "call constructor function");
    ScriptValue result = ValueRef::createUndefined();
    if (fn->isCallable()) {
        MicroTaskExecutionManager m(instance->engineInstance());
        ContextRef* ctx = instance->scriptContext();
        auto sbresult = Evaluator::execute(
            ctx,
            [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
               size_t argc, ScriptObject thisValue) -> ValueRef* {
                ScriptEntryScope entry(state, fn);
                fn->asObject()->callConstructor(state, thisValue, argc, argv);
                return ValueRef::createUndefined();
            },
            fn, argv, argc, thisValue);
        if (sbresult.error.hasValue()) {
            // Dispatch error event to window
            ScriptValue errorValue = sbresult.error.value();
            ErrorEventInit errorInfo;
            errorInfo.setMessage(toBrowserString(instance, errorValue));
            if (sbresult.stackTrace.size() > 0) {
                size_t lastIndex = sbresult.stackTrace.size() - 1;
                errorInfo.setFilename(toBrowserString(
                    instance,
                    ValueRef::create(sbresult.stackTrace[lastIndex].srcName)));
                errorInfo.setLineno(sbresult.stackTrace[lastIndex].loc.line);
                errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
            }
            errorInfo.setError(errorValue);
            bool isUnhandled =
                instance->dispatchErrorEventToGlobalScope(errorInfo);
            loggingJSErrorInfo(instance, sbresult, isUnhandled);
        } else {
            result = sbresult.result;
        }
        clearStack<DEFAULT_CLEAR_STACK_SIZE>();
    }
}

ScriptValue constructCustomElementConstructor(ScriptBindingInstance* instance,
                                              ScriptValue fn, ScriptValue* argv,
                                              size_t argc)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "construct custom element constructor");
    ScriptValue result = ValueRef::createUndefined();
    if (fn->isCallable()) {
        MicroTaskExecutionManager m(instance->engineInstance());
        ContextRef* ctx = instance->scriptContext();
        auto sbresult = Evaluator::execute(
            ctx,
            [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
               size_t argc) -> ValueRef* {
                ScriptEntryScope entry(state, fn);
                // Use [[Construct]] (new expression) so the constructor's
                // return value is used per ECMAScript semantics. This is
                // essential for transpiled super() calls that use
                // Reflect.construct and return the upgraded element.
                // newTarget defaults to fn (the constructor itself), which
                // allows htmlelementConstructor to find the definition via
                // find(newTarget).
                return fn->asObject()->construct(state, argc, argv);
            },
            fn, argv, argc);
        if (sbresult.error.hasValue()) {
            // Dispatch error event to window
            ScriptValue errorValue = sbresult.error.value();
            ErrorEventInit errorInfo;
            errorInfo.setMessage(toBrowserString(instance, errorValue));
            if (sbresult.stackTrace.size() > 0) {
                size_t lastIndex = sbresult.stackTrace.size() - 1;
                errorInfo.setFilename(toBrowserString(
                    instance,
                    ValueRef::create(sbresult.stackTrace[lastIndex].srcName)));
                errorInfo.setLineno(sbresult.stackTrace[lastIndex].loc.line);
                errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
            }
            errorInfo.setError(errorValue);
            bool isUnhandled =
                instance->dispatchErrorEventToGlobalScope(errorInfo);
            loggingJSErrorInfo(instance, sbresult, isUnhandled);
        } else {
            result = sbresult.result;
        }
        clearStack<DEFAULT_CLEAR_STACK_SIZE>();
    }
    return result;
}

Optional<bool> setScriptObjectProperty(ScriptBindingInstance* instance,
                                       ScriptObject object, ScriptValue key,
                                       ScriptValue value, bool throwsException)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object, ScriptValue key,
           ScriptValue value) -> ValueRef* {
            return ValueRef::create(object->set(state, key, value));
        },
        object, key, value);

    if (sbresult.error.hasValue()) {
        return nullptr;
    }

    return sbresult.result->asBoolean();
}

Optional<bool> setScriptObjectProperty(ScriptBindingInstance* instance,
                                       ScriptObject object, ScriptString key,
                                       ScriptValue value, bool throwsException)
{
    return setScriptObjectProperty(instance, object,
                                   static_cast<ScriptValue>(key), value,
                                   throwsException);
}

bool setScriptObjectPropertyThrowsException(ScriptBindingInstance* instance,
                                            ScriptObject object,
                                            ScriptValue key, ScriptValue value)
{
    return setScriptObjectProperty(instance, object, key, value, true);
}

bool setScriptObjectPropertyThrowsException(ScriptBindingInstance* instance,
                                            ScriptObject object,
                                            ScriptString key, ScriptValue value)
{
    return setScriptObjectPropertyThrowsException(
        instance, object, static_cast<ScriptValue>(key), value);
}

bool defineScriptObjectDataProperty(ScriptBindingInstance* instance,
                                    ScriptObject object, ScriptValue key,
                                    ScriptValue value)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object, ScriptValue key,
           ScriptValue value) -> ValueRef* {
            return ValueRef::create(object->defineDataProperty(
                state, key, value, true, true, true));
        },
        object, key, value);

    return !sbresult.error.hasValue() && sbresult.result->asBoolean();
}

ScriptWeakMap createScriptWeakMap(ScriptBindingInstance* instance)
{
    return static_cast<ScriptWeakMap>(
        Evaluator::execute(instance->scriptContext(),
                           [](ExecutionStateRef* state) -> ValueRef* {
                               return WeakMapObjectRef::create(state);
                           })
            .result->asObject());
}

void setScriptWeakMapValue(ScriptBindingInstance* instance, ScriptWeakMap map,
                           ScriptObject key, ScriptValue value)
{
    Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptWeakMap map, ScriptObject key,
           ScriptValue value) -> ValueRef* {
            map->set(state, key, value);
            return ValueRef::createUndefined();
        },
        map, key, value);
}

ScriptValue getScriptWeakMapValue(ScriptBindingInstance* instance,
                                  ScriptWeakMap map, ScriptObject key)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptWeakMap map,
           ScriptObject key) -> ValueRef* { return map->get(state, key); },
        map, key);
    return sbresult.isSuccessful() ? sbresult.result
                                   : ValueRef::createUndefined();
}

Optional<ScriptValue> getScriptObjectProperty(ScriptBindingInstance* instance,
                                              ScriptObject object,
                                              ScriptValue key)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object,
           ScriptValue key) -> ValueRef* { return object->get(state, key); },
        object, key);

    if (sbresult.error.hasValue()) {
        return nullptr;
    }

    return sbresult.result;
}

Optional<ScriptValue> getScriptObjectProperty(ScriptBindingInstance* instance,
                                              ScriptObject object,
                                              ScriptString key)
{
    return getScriptObjectProperty(instance, object,
                                   static_cast<ScriptValue>(key));
}

ScriptValue getScriptObjectPropertyThrowsException(
    ScriptBindingInstance* instance, ScriptObject object, ScriptValue key)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object,
           ScriptValue key) -> ValueRef* { return object->get(state, key); },
        object, key);

    if (sbresult.error.hasValue()) {
        throwScriptException(instance, sbresult.error.value());
    }

    return sbresult.result;
}

ScriptValue getScriptObjectPropertyThrowsException(
    ScriptBindingInstance* instance, ScriptObject object, ScriptString key)
{
    return getScriptObjectPropertyThrowsException(
        instance, object, static_cast<ScriptValue>(key));
}

Optional<ScriptValue> getScriptObjectProperty(ScriptBindingInstance* instance,
                                              ScriptObject object,
                                              ScriptValue key,
                                              bool throwException)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object,
           ScriptValue key) -> ValueRef* { return object->get(state, key); },
        object, key);

    if (sbresult.error.hasValue()) {
        if (throwException) {
            throwScriptException(instance, sbresult.error.value());
        } else {
            return nullptr;
        }
    }

    return sbresult.result;
}

Optional<ScriptValue> getScriptObjectOwnProperty(
    ScriptBindingInstance* instance, ScriptObject object, ScriptValue key)
{
    auto sbresult = Evaluator::execute(
        instance->scriptContext(),
        [](ExecutionStateRef* state, ScriptObject object, ScriptValue key)
            -> ValueRef* { return object->getOwnProperty(state, key); },
        object, key);

    if (sbresult.error.hasValue()) {
        return nullptr;
    }

    return sbresult.result;
}

ScriptValue callScriptFunctionWithError(ScriptBindingInstance* instance,
                                        ScriptValue fn, ScriptValue* argv,
                                        size_t argc, ScriptValue thisValue,
                                        bool& error)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "call script function with error");
    ScriptValue result = ValueRef::createUndefined();
    if (fn->isCallable()) {
        MicroTaskExecutionManager m(instance->engineInstance());
        ContextRef* ctx = instance->scriptContext();
        auto sbresult = Evaluator::execute(
            ctx,
            [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
               size_t argc, ScriptValue thisValue) -> ValueRef* {
                ScriptEntryScope entry(state, fn);
                return fn->asObject()->call(state, thisValue, argc, argv);
            },
            fn, argv, argc, thisValue);
        if (sbresult.error.hasValue()) {
            // Dispatch error event to window
            ScriptValue errorValue = sbresult.error.value();
            ErrorEventInit errorInfo;
            errorInfo.setMessage(toBrowserString(instance, errorValue));
            if (sbresult.stackTrace.size() > 0) {
                size_t lastIndex = sbresult.stackTrace.size() - 1;
                errorInfo.setFilename(toBrowserString(
                    instance, sbresult.stackTrace[lastIndex].srcName));
                errorInfo.setLineno(sbresult.stackTrace[lastIndex].loc.line);
                errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
            }
            errorInfo.setError(errorValue);
            bool isUnhandled =
                instance->dispatchErrorEventToGlobalScope(errorInfo);
            loggingJSErrorInfo(instance, sbresult, isUnhandled);
            error = true;
            ctx->throwException(errorValue);
        } else {
            result = sbresult.result;
        }
        clearStack<DEFAULT_CLEAR_STACK_SIZE>();
    }

    return result;
}

ScriptValue callHandleEventFunction(ScriptBindingInstance* instance,
                                    ScriptValue obj, ScriptValue* argv,
                                    size_t argc, ScriptValue thisValue)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "call handle event function");
    ScriptValue result = ValueRef::createUndefined();
    ContextRef* ctx = instance->scriptContext();
    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptValue obj) -> ValueRef* {
            ValueRef* v = obj->asObject()->get(
                state, StringRef::createFromASCII("handleEvent"));
            return v;
        },
        obj);

    if (sbresult.error.hasValue()) {
        loggingJSErrorInfo(instance, sbresult, true);
    } else {
        return callScriptFunction(instance, sbresult.result, argv, argc,
                                  thisValue);
    }

    return result;
}

ScriptValue callHandleNodeFilterFunction(ScriptBindingInstance* instance,
                                         ScriptValue obj, ScriptValue* argv,
                                         size_t argc, ScriptValue thisValue,
                                         bool& error)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "call handle node filter function");
    ScriptValue result = ValueRef::createUndefined();
    ContextRef* ctx = instance->scriptContext();
    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptValue obj) -> ValueRef* {
            ValueRef* v = obj->asObject()->get(
                state, StringRef::createFromASCII("acceptNode"));
            return v;
        },
        obj);

    if (sbresult.error.hasValue()) {
        loggingJSErrorInfo(instance, sbresult, true);
        error = true;
    } else {
        return callScriptFunctionWithError(instance, sbresult.result, argv,
                                           argc, thisValue, error);
    }

    return result;
}

void jsGlobalObjectDefinePropertyIfNotExists(ScriptBindingInstance* instance,
                                             String* attrName,
                                             ScriptValue targetObject)
{
    ContextRef* context = instance->scriptContext();
    Evaluator::execute(
        context,
        [](ExecutionStateRef* state, String* attrName,
           ScriptValue targetObject) -> ValueRef* {
            ContextRef* context = state->context();
            GlobalObjectRef* globalObject = context->globalObject();

            ValueRef* name = toJSString(attrName);
            if (!globalObject->hasOwnProperty(state, name)) {
                globalObject->defineDataProperty(state, name, targetObject,
                                                 false, false, true);
            }

            return ValueRef::createUndefined();
        },
        attrName, targetObject);
}

static StringRef* createCompressibleScriptString(
    Escargot::VMInstanceRef* instance, String* str)
{
    STARFISH_ASSERT(StringRef::isCompressibleStringEnabled());
    auto data = str->bufferAccessData();
    if (data.bufferDataKind == StringBufferAccessData::ASCIIData) {
        return StringRef::createFromASCIIToCompressibleString(
            instance, data.asciiData(), data.length);
    } else if (data.bufferDataKind == StringBufferAccessData::BMPData) {
        return StringRef::createFromUTF16ToCompressibleString(
            instance, data.utf16Data(), data.length);
    } else {
        size_t u16Length = 0;
        auto bad = str->bufferAccessData();
        for (size_t i = 0; i < bad.length; i++) {
            char32_t src = bad.charAt(i);
            if (src <= 0xffff) {
                u16Length += 1;
            } else if (src <= 0x10ffff) {
                u16Length += 2;
            } else {
                u16Length += 1;
            }
        }

        char16_t* buf = reinterpret_cast<char16_t*>(
            StringRef::allocateStringDataBufferForCompressibleString(u16Length *
                                                                     2));
        char16_t* bufStart = buf;
        for (size_t i = 0; i < bad.length; i++) {
            char32_t src = bad.charAt(i);

            char16_t dst[2];
            int ret = utf32ToUtf16(src, dst);

            if (ret == 1) {
                *buf = static_cast<char16_t>(src);
                buf++;
            } else if (ret == 2) {
                *buf = dst[0];
                buf++;
                *buf = dst[1];
                buf++;
            } else {
                STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
            }
        }

        STARFISH_ASSERT(buf == bufStart + u16Length);
        return StringRef::createFromAlreadyAllocatedBufferToCompressibleString(
            instance, bufStart, u16Length, false);
    }
}

static void initDebuggerIfNeeds(ScriptBindingInstance* instance)
{
#if defined(STARFISH_ENABLE_DEBUGGER)
    // currently, debugger only supports ScriptBindingWindowInstance
    if (instance->hasWindow() && instance->isScriptingEnabled() &&
        !instance->isDebuggerEnabled()) {
        static unsigned port;
        Window* window = instance->ownerWindow();
        if (window->browsingContext()->isTopLevelBrowsingContext()) {
            port = 6501;
        }
        struct DebuggerCallbackParam {
            std::string url;
            int port;
            bool* ret;
        };

        DebuggerCallbackParam* param = new DebuggerCallbackParam();
        bool shouldInit = true;
        param->port = port;
        param->url = window->document()->urlString()->toUTF8NonGCString();
        param->ret = &shouldInit;
        window->webView()->callPublicWebViewHandler(DebuggerShouldInit, param,
                                                    true);
        delete param;

        if (shouldInit) {
            while (true) {
                window->scriptBindingInstance()->startDebugger(port, 1000);
                if (window->scriptBindingInstance()->isDebuggerEnabled()) {
                    port++;
                    window->setInterval(
                        [](void* data) {
                            ScriptBindingInstance* w =
                                (ScriptBindingInstance*)data;
                            w->pumpDebuggerEvents();
                        },
                        100, instance);
                    break;
                }

                DebuggerCallbackParam* param = new DebuggerCallbackParam();
                bool shouldWait = true;
                param->port = port;
                param->url =
                    window->document()->urlString()->toUTF8NonGCString();
                param->ret = &shouldWait;
                window->webView()->callPublicWebViewHandler(
                    DebuggerShouldContinueWaiting, param, true);
                delete param;

                if (!shouldWait) {
                    break;
                }
            }
        }
    }

#endif
}

static Escargot::ScriptParserRef::InitializeScriptResult initializeScript(
    ScriptBindingInstance* instance, Escargot::ScriptSourceRef* source,
    String* fileName, bool isModule)
{
    ContextRef* ctx = instance->scriptContext();
#if defined(STARFISH_ENABLE_DEBUGGER)
    std::string fileNameForDebugger;

    if (fileName->length()) {
        const std::string filePrefix = "file://";
        fileNameForDebugger = fileName->toUTF8NonGCString();

        size_t pos = fileNameForDebugger.find(filePrefix);
        if (pos != std::string::npos) {
            fileNameForDebugger.erase(pos, filePrefix.length());
        }
    }

    return ctx->scriptParser()->initializeScript(
        source,
        toJSString(String::fromUTF8(fileNameForDebugger.data(),
                                    fileNameForDebugger.length())),
        isModule);
#else
    return ctx->scriptParser()->initializeScript(source, toJSString(fileName),
                                                 isModule);
#endif
}

Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              String* str)
{
    if (UNLIKELY(!str || str->isEmpty())) {
        return Escargot::ScriptSourceRef::createFromASCII("", 0);
    }
    auto data = str->bufferAccessData();
    if (data.bufferDataKind == StringBufferAccessData::ASCIIData) {
        return Escargot::ScriptSourceRef::createFromASCII(data.asciiData(),
                                                          data.length);
    } else if (data.bufferDataKind == StringBufferAccessData::BMPData) {
        // For large scripts (> 512KB), convert to UTF-8 so Escargot can stream
        // through bounded parser windows and compact the source afterwards
        // instead of retaining full UTF-16 in memory.
        if (str->length() > 1024 * 512) {
            std::string u8 = str->toUTF8NonGCString();
            return Escargot::ScriptSourceRef::createFromUTF8(u8.data(),
                                                             u8.length());
        }
        return Escargot::ScriptSourceRef::createFromUTF16(data.utf16Data(),
                                                          data.length);
    } else {
        std::string u8 = str->toUTF8NonGCString();
        return Escargot::ScriptSourceRef::createFromUTF8(u8.data(),
                                                         u8.length());
    }
}

Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              const char* data, size_t length,
                                              String* encoding)
{
    if (length == 0) {
        return Escargot::ScriptSourceRef::createFromASCII("", 0);
    }

    if (!encoding || encoding->isEmpty()) {
        if (length >= 3 && (uint8_t)data[0] == 0xEF &&
            (uint8_t)data[1] == 0xBB && (uint8_t)data[2] == 0xBF) {
            return Escargot::ScriptSourceRef::createFromUTF8(data + 3,
                                                             length - 3);
        }
        return Escargot::ScriptSourceRef::createFromUTF8(data, length);
    }

    auto encStr = encoding->toUTF8NonGCString();
    const char* enc = encStr.c_str();

    if (ucnv_compareNames(enc, "utf-8") == 0 ||
        ucnv_compareNames(enc, "utf8") == 0 ||
        ucnv_compareNames(enc, "unicode-1-1-utf-8") == 0) {
        if (length >= 3 && (uint8_t)data[0] == 0xEF &&
            (uint8_t)data[1] == 0xBB && (uint8_t)data[2] == 0xBF) {
            return Escargot::ScriptSourceRef::createFromUTF8(data + 3,
                                                             length - 3);
        }
        return Escargot::ScriptSourceRef::createFromUTF8(data, length);
    }

    // Windows-1252 is byte-identical to Latin-1 outside the C1 range.
    // TextConverter decodes that range (e.g. 0x80 is the euro sign).
    auto page = windowsCodePageForLabel(encoding);
    if (page && page.value() == WindowsCodePage::Windows1252 &&
        std::none_of(data, data + length, [](unsigned char byte) {
            return byte >= 0x80 && byte <= 0x9F;
        })) {
        auto* str = Escargot::StringRef::createFromLatin1(
            reinterpret_cast<const unsigned char*>(data), length);
        return Escargot::ScriptSourceRef::createFromString(str);
    }

    String* converted = TextConverter::decode(encoding, data, length);
    return createScriptSource(instance, converted);
}

Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              RawTextResource* resource)
{
    if (UNLIKELY(!resource)) {
        return Escargot::ScriptSourceRef::createFromASCII("", 0);
    }
    const std::string& raw = resource->rawData();
    size_t bomLength;
    String* encoding = resource->sourceEncoding(bomLength);
    auto* source = createScriptSource(instance, raw.data() + bomLength,
                                      raw.size() - bomLength, encoding);
    resource->clearRawData();
    return source;
}

Escargot::ScriptSourceRef* createScriptSource(ScriptBindingInstance* instance,
                                              TextResource* resource)
{
    if (UNLIKELY(!resource)) {
        return Escargot::ScriptSourceRef::createFromASCII("", 0);
    }
    if (resource->isRawTextResource()) {
        return createScriptSource(instance, resource->asRawTextResource());
    }
    return createScriptSource(instance, resource->text());
}

Optional<ScriptFetchOptions*> outerScriptFetchOptions(
    ScriptExecutionState state, String*& baseURL)
{
    auto script = state->resolveOuterScript();
    if (!script) {
        return nullptr;
    }
    Optional<ScriptFetchOptions*> options =
        static_cast<ScriptFetchOptions*>(script->hostDefinedData());
    if (options && options->baseURL) {
        baseURL = options->baseURL.value();
    } else if (script->src()->length()) {
        baseURL = moduleSourceURL(script.value());
    }
    return options;
}

void setScriptFetchOptions(ScriptModule script, ScriptFetchOptions* options)
{
    script->setHostDefinedData(options);
}

ScriptValue evaluateScript(ScriptBindingInstance* instance,
                           Escargot::ScriptSourceRef* source, String* fileName,
                           Optional<bool*> result,
                           Optional<ScriptFetchOptions*> options)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "evaluate javascript string");
    if (UNLIKELY(!instance->isScriptingEnabled())) {
        if (result) {
            *result.value() = false;
        }
        return scriptUndefined();
    }

    MicroTaskExecutionManager m(instance->engineInstance());

    initDebuggerIfNeeds(instance);

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t parseStart = longTickCount();
#endif

    auto scriptRef = initializeScript(instance, source, fileName, false);
    if (!scriptRef.isSuccessful()) {
        STARFISH_LOG_ERROR(
            "Script parse error: %s %s", fileName->toUTF8NonGCString().data(),
            toBrowserString(instance, scriptRef.parseErrorMessage)
                ->toUTF8NonGCString()
                .data());
        if (result) {
            *result.value() = false;
        }
        return scriptUndefined();
    }

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t parseEnd = longTickCount();
    float time = (float)((parseEnd - parseStart) / 1000.f);
    STARFISH_LOG_INFO("js parse %f ms", time);
#endif

    if (options) {
        setScriptFetchOptions(scriptRef.script.value(), options.value());
    }

    ContextRef* ctx = instance->scriptContext();
#if defined(STARFISH_ENABLE_DEBUGGER)
    ctx->setAsAlwaysStopState();
#endif

    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptRef* script) -> ValueRef* {
            ScriptEntryScope entry(state);
            return script->execute(state);
        },
        scriptRef.script.value());

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t executeEnd = longTickCount();
    time = (float)((executeEnd - parseEnd) / 1000.f);
    STARFISH_LOG_INFO("js execute %f ms", time);
#endif

    clearStack<DEFAULT_CLEAR_STACK_SIZE>();

    if (sbresult.error.hasValue()) {
        // Dispatch error event to window
        ScriptValue errorValue = sbresult.error.value();
        ErrorEventInit errorInfo;
        errorInfo.setMessage(toBrowserString(instance, errorValue));
        if (sbresult.stackTrace.size() > 0) {
            size_t lastIndex = sbresult.stackTrace.size() - 1;
            errorInfo.setFilename(toBrowserString(
                instance, sbresult.stackTrace[lastIndex].srcName));
            errorInfo.setLineno(sbresult.stackTrace[lastIndex].loc.line);
            errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
        }
        errorInfo.setError(errorValue);
        bool isUnhandled = instance->dispatchErrorEventToGlobalScope(errorInfo);
        loggingJSErrorInfo(instance, sbresult, isUnhandled);
        if (result) {
            *result.value() = true;
        }
        return errorValue;
    } else {
        if (result) {
            *result.value() = true;
        }
        return sbresult.result;
    }
}

ScriptValue evaluateString(ScriptBindingInstance* instance, String* string,
                           String* fileName, Optional<bool*> result,
                           Optional<ScriptFetchOptions*> options)
{
    return evaluateScript(instance, createScriptSource(instance, string),
                          fileName, result, options);
}

Optional<ScriptModule> initModule(ScriptBindingInstance* instance,
                                  Escargot::ScriptSourceRef* source,
                                  String* fileName,
                                  Optional<Optional<ScriptValue>*> parseError)
{
    INSTALL_RECORDABLE_PROFILE_TIMER(ProfileKind::kScript,
                                     "init javascript module");
    if (UNLIKELY(!instance->isScriptingEnabled())) {
        return nullptr;
    }
#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t parseStart = longTickCount();
#endif

    auto scriptRef = initializeScript(instance, source, fileName, true);
    if (!scriptRef.isSuccessful()) {
        if (parseError) {
            *parseError.value() =
                Evaluator::execute(
                    instance->scriptContext(),
                    [](ExecutionStateRef* state, ErrorObjectRef::Code code,
                       StringRef* message) -> ValueRef* {
                        return ErrorObjectRef::create(state, code, message);
                    },
                    scriptRef.parseErrorCode, scriptRef.parseErrorMessage)
                    .result;
        }
        STARFISH_LOG_ERROR(
            "Script parse error: %s %s", fileName->toUTF8NonGCString().data(),
            toBrowserString(instance, scriptRef.parseErrorMessage)
                ->toUTF8NonGCString()
                .data());
        return nullptr;
    }

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t parseEnd = longTickCount();
    float time = (float)((parseEnd - parseStart) / 1000.f);
    STARFISH_LOG_INFO("js parse %f ms", time);
#endif
    return scriptRef.script.value();
}

Optional<ScriptModule> initModule(ScriptBindingInstance* instance,
                                  String* string, String* fileName,
                                  Optional<Optional<ScriptValue>*> parseError)
{
    return initModule(instance, createScriptSource(instance, string), fileName,
                      parseError);
}

String* moduleSourceURL(ScriptModule module)
{
    return toBrowserString(module->src());
}

GCVector<String*> moduleRequests(ScriptModule module)
{
    GCVector<String*> result;
    result.reserve(module->moduleRequestsLength());
    for (size_t i = 0; i < module->moduleRequestsLength(); i++) {
        result.push_back(toBrowserString(module->moduleRequest(i)));
    }
    return result;
}

bool executeModule(ScriptBindingInstance* instance, ScriptModule module,
                   uint32_t inlineLineOffset)
{
    MicroTaskExecutionManager m(instance->engineInstance());

    ContextRef* ctx = instance->scriptContext();
#if defined(STARFISH_ENABLE_DEBUGGER)
    ctx->setAsAlwaysStopState();
#endif
#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t executeStart = longTickCount();
#endif

    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptRef* script) -> ValueRef* {
            ScriptEntryScope entry(state);
            return script->execute(state);
        },
        module);

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    size_t executeEnd = longTickCount();
    float time = (float)((executeEnd - executeStart) / 1000.f);
    STARFISH_LOG_INFO("js execute %f ms", time);
#endif

    clearStack<DEFAULT_CLEAR_STACK_SIZE>();

    if (sbresult.error.hasValue()) {
        // Dispatch error event to window
        ScriptValue errorValue = sbresult.error.value();
        ErrorEventInit errorInfo;
        errorInfo.setMessage(toBrowserString(instance, errorValue));
        if (sbresult.stackTrace.size() > 0) {
            size_t lastIndex = sbresult.stackTrace.size() - 1;
            errorInfo.setFilename(toBrowserString(
                instance, sbresult.stackTrace[lastIndex].srcName));
            auto line = sbresult.stackTrace[lastIndex].loc.line;
            if (inlineLineOffset &&
                toBrowserString(sbresult.stackTrace[lastIndex].srcName)
                    ->equals(moduleSourceURL(module))) {
                line += inlineLineOffset;
            }
            errorInfo.setLineno(line);
            errorInfo.setColno(sbresult.stackTrace[lastIndex].loc.column);
        }
        errorInfo.setError(errorValue);
        bool isUnhandled = instance->dispatchErrorEventToGlobalScope(errorInfo);
        loggingJSErrorInfo(instance, sbresult, isUnhandled);
        return false;
    }
    return true;
}

void reportModuleException(ScriptBindingInstance* instance, ScriptValue error,
                           String* url)
{
    ErrorEventInit info;
    info.setMessage(toBrowserString(instance, error));
    info.setFilename(url);
    info.setError(error);
    instance->dispatchErrorEventToGlobalScope(info);
}

Optional<ScriptValue> moduleEvaluationError(ScriptModule module)
{
    return module->wasThereErrorOnModuleEvaluation()
               ? Optional<ScriptValue>(module->moduleEvaluationError())
               : Optional<ScriptValue>();
}

bool isExecutableModule(ScriptModule module)
{
    auto ms = module->moduleStatus();
    return ms < Escargot::ScriptRef::Evaluating &&
           ms != Escargot::ScriptRef::Instantiating;
}

static void notifyDynamicLoadedModuleResult(
    ScriptBindingInstance* instance, Promise* promise,
    const Escargot::PlatformRef::LoadModuleResult& loadModuleResult)
{
    ContextRef* relatedContext = instance->scriptContext();
    auto po = promise->scriptValue()->asPromiseObject();
    auto& vec = instance->dynamicImportedModuleData();
    for (auto iter = vec.begin(); iter < vec.end(); iter++) {
        if (std::get<2>(*iter) == po) {
            Escargot::StringRef* stringRef = std::get<0>(*iter);
            auto scriptRef = std::get<1>(*iter);
            Escargot::PlatformRef* platformRef = std::get<3>(*iter);
            vec.erase(iter);
            platformRef->notifyHostImportModuleDynamicallyResult(
                relatedContext, scriptRef.valueOrNull(), stringRef, po,
                loadModuleResult);
            return;
        }
    }

    STARFISH_ASSERT_NOT_REACHED();
}

void notifyDynamicLoadedModuleResult(ScriptBindingInstance* instance,
                                     ScriptModule module, Promise* promise)
{
    Escargot::PlatformRef::LoadModuleResult loadModuleResult(module);
    notifyDynamicLoadedModuleResult(instance, promise, loadModuleResult);
}

void notifyDynamicLoadedModuleError(ScriptBindingInstance* instance,
                                    Promise* promise,
                                    Optional<ScriptValue> exception)
{
    if (exception) {
        auto* object = promise->scriptValue()->asPromiseObject();
        auto& imports = instance->dynamicImportedModuleData();
        auto entry = std::find_if(
            imports.begin(), imports.end(),
            [&](const std::tuple<StringRef*, Optional<ScriptRef*>,
                                 PromiseObjectRef*, PlatformRef*>& item) {
                return std::get<2>(item) == object;
            });
        STARFISH_ASSERT(entry != imports.end());
        imports.erase(entry);
        Evaluator::execute(
            instance->scriptContext(),
            [](ExecutionStateRef* state, PromiseObjectRef* object,
               ValueRef* error) -> ValueRef* {
                object->reject(state, error);
                return ValueRef::createUndefined();
            },
            object, exception.value());
        return;
    }

    Escargot::PlatformRef::LoadModuleResult loadModuleResult(
        ErrorObjectRef::Code::TypeError,
        StringRef::createFromASCII("failed to load Module"));
    notifyDynamicLoadedModuleResult(instance, promise, loadModuleResult);
}

ScriptArrayBuffer createScriptArrayBuffer(ScriptBindingInstance* instance,
                                          void* bufferSrc, size_t len)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, void* bufferSrc,
                  size_t len) -> ValueRef* {
                   ArrayBufferObjectRef* obj =
                       ArrayBufferObjectRef::create(state);
                   BackingStoreRef* backingStore =
                       BackingStoreRef::createNonSharedBackingStore(
                           bufferSrc, len,
                           [](void* data, size_t length, void* deleterData) {
                               // bufferSrc is not a shared buffer case
                               // free it when BackingStore is released
                               free(data);
                           },
                           nullptr);
                   obj->attachBuffer(backingStore);
                   return obj;
               },
               bufferSrc, len)
        .result->asArrayBufferObject();
}
ScriptArrayBuffer createScriptArrayBuffer(ScriptBindingInstance* instance,
                                          size_t len)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, size_t len) -> ValueRef* {
                   ArrayBufferObjectRef* obj =
                       ArrayBufferObjectRef::create(state);
                   obj->allocateBuffer(state, len);
                   return obj;
               },
               len)
        .result->asArrayBufferObject();
}

ScriptArrayBuffer createScriptArrayBufferAdoptingVector(
    ScriptBindingInstance* instance, std::vector<char>&& source)
{
    if (source.empty()) {
        return createScriptArrayBuffer(instance, (size_t)0);
    }
    std::vector<char>* holder = new std::vector<char>(std::move(source));
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state,
                  std::vector<char>* holder) -> ValueRef* {
                   ArrayBufferObjectRef* obj =
                       ArrayBufferObjectRef::create(state);
                   BackingStoreRef* backingStore =
                       BackingStoreRef::createNonSharedBackingStore(
                           holder->data(), holder->size(),
                           [](void* data, size_t length, void* deleterData) {
                               // the adopted vector owns the buffer;
                               // delete it when BackingStore is released
                               delete static_cast<std::vector<char>*>(
                                   deleterData);
                           },
                           holder);
                   obj->attachBuffer(backingStore);
                   return obj;
               },
               holder)
        .result->asArrayBufferObject();
}

// A freshly created ArrayBufferView has no backing ArrayBuffer, and Escargot
// dereferences buffer() without a null check (reading `.length`, for one), so
// every view handed back to script needs one. Callers that immediately attach
// a real buffer just overwrite this.
static void attachEmptyBuffer(ExecutionStateRef* state,
                              ArrayBufferViewRef* view)
{
    ArrayBufferObjectRef* buffer = ArrayBufferObjectRef::create(state);
    buffer->allocateBuffer(state, 0);
    view->setBuffer(buffer, 0, 0, 0);
}

ScriptInt8Array createEmptyInt8Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr = Int8ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asInt8ArrayObject();
}

ScriptUint8Array createScriptUint8Array(ScriptBindingInstance* instance,
                                        void* scriptFreeableBuffer, size_t len)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, void* scriptFreeableBuffer,
                  size_t len) -> ValueRef* {
                   auto buf = ArrayBufferObjectRef::create(state);
                   BackingStoreRef* backingStore =
                       BackingStoreRef::createNonSharedBackingStore(
                           scriptFreeableBuffer, len,
                           [](void* data, size_t length, void* deleterData) {
                               // scriptFreeableBuffer is not a shared buffer
                               // case free it when BackingStore is released
                               free(data);
                           },
                           nullptr);
                   buf->attachBuffer(backingStore);
                   auto arr = Uint8ArrayObjectRef::create(state);
                   arr->setBuffer(buf, 0, len, len);
                   return arr;
               },
               scriptFreeableBuffer, len)
        .result->asUint8ArrayObject();
}

ScriptUint8Array createScriptUint8ArrayAdoptingVector(
    ScriptBindingInstance* instance, std::vector<char>&& source)
{
    if (source.empty()) {
        return createEmptyUint8Array(instance);
    }
    std::vector<char>* holder = new std::vector<char>(std::move(source));
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state,
                  std::vector<char>* holder) -> ValueRef* {
                   auto buf = ArrayBufferObjectRef::create(state);
                   BackingStoreRef* backingStore =
                       BackingStoreRef::createNonSharedBackingStore(
                           holder->data(), holder->size(),
                           [](void* data, size_t length, void* deleterData) {
                               delete static_cast<std::vector<char>*>(
                                   deleterData);
                           },
                           holder);
                   buf->attachBuffer(backingStore);
                   auto arr = Uint8ArrayObjectRef::create(state);
                   arr->setBuffer(buf, 0, holder->size(), holder->size());
                   return arr;
               },
               holder)
        .result->asUint8ArrayObject();
}

ScriptUint8Array createEmptyUint8Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr = Uint8ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asUint8ArrayObject();
}

ScriptInt16Array createEmptyInt16Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr = Int16ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asInt16ArrayObject();
}

ScriptUint16Array createEmptyUint16Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Uint16ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asUint16ArrayObject();
}

ScriptInt32Array createEmptyInt32Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr = Int32ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asInt32ArrayObject();
}

ScriptUint32Array createEmptyUint32Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Uint32ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asUint32ArrayObject();
}

ScriptFloat16Array createEmptyFloat16Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Float16ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asFloat16ArrayObject();
}

ScriptFloat32Array createEmptyFloat32Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Float32ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asFloat32ArrayObject();
}

ScriptFloat64Array createEmptyFloat64Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Float64ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asFloat64ArrayObject();
}

ScriptBigInt64Array createEmptyBigInt64Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      BigInt64ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asBigInt64ArrayObject();
}

ScriptBigUint64Array createEmptyBigUint64Array(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      BigUint64ArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asBigUint64ArrayObject();
}

ScriptUint8ClampedArray createEmptyUint8ClampedArray(
    ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  auto arr =
                                      Uint8ClampedArrayObjectRef::create(state);
                                  attachEmptyBuffer(state, arr);
                                  return arr;
                              })
        .result->asUint8ClampedArrayObject();
}

ScriptObject createEmptyScriptObject(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    return Evaluator::execute(ctx,
                              [](ExecutionStateRef* state) -> ValueRef* {
                                  return ObjectRef::create(state);
                              })
        .result->asObject();
}

ScriptObject createScriptObject(ScriptBindingInstance* instance,
                                FunctionObjectRef* constructor,
                                const std::string& name, void* extraData)
{
    return Evaluator::execute(
               instance->scriptContext(),
               [](ExecutionStateRef* state, FunctionObjectRef* constructor,
                  StringRef* name, void* extraData) -> ValueRef* {
                   ObjectRef* object = ObjectRef::create(state);
                   if (constructor) {
                       object->defineDataProperty(
                           state,
                           state->context()->vmInstance()->toStringTagSymbol(),
                           name, false, false, true);
                       object->setPrototype(
                           state, constructor->getFunctionPrototype(state));
                   }
                   if (extraData) {
                       object->setExtraData(extraData);
                   }
                   return object;
               },
               constructor,
               StringRef::createFromASCII(name.c_str(), name.length()),
               extraData)
        .result->asObject();
}

ScriptObject createScriptObject(ScriptBindingInstance* instance,
                                ScriptObject constructor, void* extraData)
{
    return Evaluator::execute(
               instance->scriptContext(),
               [](ExecutionStateRef* state, ScriptObject constructor,
                  void* extraData) -> ValueRef* {
                   ObjectRef* object =
                       constructor->construct(state, 0, nullptr)->asObject();
                   if (extraData) {
                       object->setExtraData(extraData);
                   }
                   return object;
               },
               static_cast<Escargot::ObjectRef*>(constructor), extraData)
        .result->asObject();
}

void registerJavaScriptNativeInterface(
    ScriptBindingInstance* instance, String* exposedObjectName,
    String* jsFunctionName, void* scriptObject,
    Escargot::ScriptNativeFunctionPointer scriptNativeFunctionPointer)
{
    ContextRef* context = instance->scriptContext();

    Evaluator::execute(
        context,
        [](ExecutionStateRef* state, String* exposedObjectName,
           String* jsFunctionName, void* scriptObject,
           Escargot::ScriptNativeFunctionPointer scriptNativeFunctionPointer)
            -> ValueRef* {
            ContextRef* context = state->context();
            GlobalObjectRef* globalObject = context->globalObject();

            ObjectRef* targetObject = nullptr;
            ValueRef* key = toJSString(exposedObjectName);
            if (globalObject->hasOwnProperty(state, key)) {
                targetObject =
                    globalObject->getOwnProperty(state, key)->asObject();
            } else {
                targetObject = ObjectRef::create(state);
                globalObject->defineDataProperty(
                    state, toJSString(exposedObjectName), targetObject, false,
                    false, true);
            }

            StringRef* nativeCallbackString = toJSString(jsFunctionName);
            auto u8FunctionName = jsFunctionName->toUTF8NonGCString();
            FunctionObjectRef* nativeCallbackESFn = FunctionObjectRef::create(
                state,
                FunctionObjectRef::NativeFunctionInfo(
                    AtomicStringRef::create(context, u8FunctionName.data(),
                                            u8FunctionName.length()),
                    scriptNativeFunctionPointer, 1, true, false));

            nativeCallbackESFn->setExtraData(scriptObject);
            targetObject->defineDataProperty(
                state, Escargot::ValueRef::create(nativeCallbackString),
                Escargot::ValueRef::create(nativeCallbackESFn), false, false,
                true);

            return ValueRef::createUndefined();
        },
        exposedObjectName, jsFunctionName, scriptObject,
        scriptNativeFunctionPointer);
}
void unregisterJavaScriptNativeInterface(ScriptBindingInstance* instance,
                                         String* exposedObjectName,
                                         String* jsFunctionName)
{
    ContextRef* context = instance->scriptContext();
    Evaluator::execute(
        context,
        [](ExecutionStateRef* state, String* exposedObjectName,
           String* jsFunctionName) -> ValueRef* {
            ContextRef* context = state->context();

            GlobalObjectRef* globalObject = context->globalObject();

            ValueRef* key = toJSString(exposedObjectName);
            if (globalObject->hasOwnProperty(state, key)) {
                ObjectRef* targetObject =
                    globalObject->getOwnProperty(state, key)->asObject();
                ValueRef* nativeCallbackName = toJSString(jsFunctionName);
                if (targetObject->hasOwnProperty(state, nativeCallbackName)) {
                    targetObject->deleteOwnProperty(state, nativeCallbackName);
                }
            }
            return ValueRef::createUndefined();
        },
        exposedObjectName, jsFunctionName);
}

void unregisterJavaScriptNativeInterface(ScriptBindingInstance* instance,
                                         String* exposedObjectName)
{
    ContextRef* context = instance->scriptContext();

    Evaluator::execute(
        context,
        [](ExecutionStateRef* state, String* exposedObjectName) -> ValueRef* {
            ContextRef* context = state->context();
            GlobalObjectRef* globalObject = context->globalObject();

            ValueRef* key = toJSString(exposedObjectName);
            if (globalObject->hasOwnProperty(state, key)) {
                ObjectRef* targetObject =
                    globalObject->getOwnProperty(state, key)->asObject();
                globalObject->deleteOwnProperty(state, key);
            }
            return ValueRef::createUndefined();
        },
        exposedObjectName);
}

ScriptValue parseJSON(ScriptBindingInstance* instance, String* jsonData)
{
    ContextRef* ctx = instance->scriptContext();
    ScriptValue jsonArg[1] = { ValueRef::create(createScriptString(jsonData)) };
    FunctionObjectRef* jsonParseFn = ctx->globalObject()->jsonParse();
    return callScriptFunction(instance, ValueRef::create(jsonParseFn), jsonArg,
                              1, ValueRef::create(ctx->globalObject()->json()));
}

ScriptValue parseJSONOrError(ScriptBindingInstance* instance, String* jsonData,
                             Optional<ScriptValue>& error)
{
    MicroTaskExecutionManager m(instance->engineInstance());
    ContextRef* ctx = instance->scriptContext();
    ScriptValue jsonArg[1] = { ValueRef::create(createScriptString(jsonData)) };
    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
           size_t argc, ScriptValue thisValue) -> ValueRef* {
            return fn->asObject()->call(state, thisValue, argc, argv);
        },
        ValueRef::create(ctx->globalObject()->jsonParse()), jsonArg,
        static_cast<size_t>(1), ValueRef::create(ctx->globalObject()->json()));

    if (sbresult.error.hasValue()) {
        error = sbresult.error.value();
        return ValueRef::createUndefined();
    }
    return sbresult.result;
}

ScriptValue parseJSONStringToScriptValueOrNull(ScriptBindingInstance* instance,
                                               String* jsonData)
{
    ContextRef* ctx = instance->scriptContext();
    ScriptValue jsonArg[1] = { ValueRef::create(createScriptString(jsonData)) };
    auto sbresult = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptValue fn, ScriptValue* argv,
           size_t argc, ScriptValue thisValue) -> ValueRef* {
            return fn->asObject()->call(state, thisValue, argc, argv);
        },
        ValueRef::create(ctx->globalObject()->jsonParse()), jsonArg,
        static_cast<size_t>(1), ValueRef::create(ctx->globalObject()->json()));

    if (!sbresult.error.hasValue()) {
        return sbresult.result;
    }
    return scriptNull();
}

double parseDate(ScriptBindingInstance* instance, String* date)
{
    ContextRef* ctx = instance->scriptContext();

    return Evaluator::execute(
               ctx,
               [](ExecutionStateRef* state, String* date) -> ValueRef* {
                   DateObjectRef* obj = DateObjectRef::create(state);
                   obj->setTimeValue(
                       state, ValueRef::create(createScriptString(date)));
                   double ret = obj->primitiveValue();
                   return ValueRef::create(ret);
               },
               date)
        .result->asNumber();
}

String* timeToUTCString(ScriptBindingInstance* instance, int64_t value)
{
    ContextRef* ctx = instance->scriptContext();
    return toBrowserString(
        instance, Evaluator::execute(
                      ctx,
                      [](ExecutionStateRef* state, int64_t value) -> ValueRef* {
                          DateObjectRef* obj = DateObjectRef::create(state);
                          obj->setTimeValue(value);
                          return obj->toUTCString(state);
                      },
                      value)
                      .result);
}

#ifdef STARFISH_ENABLE_TEST
void invokeTestStartFunction(ScriptBindingInstance* instance)
{
    ContextRef* ctx = instance->scriptContext();
    ScriptValue fn =
        Evaluator::execute(ctx, [](ExecutionStateRef* state) -> ValueRef* {
            ScriptValue fn = state->context()->globalObject()->get(
                state, StringRef::createFromASCII("testStart"));
            return fn;
        }).result;
    callScriptFunction(instance, fn, nullptr, 0, scriptUndefined());
}
#endif

void throwScriptTypeError(ScriptBindingInstance* instance, String* message)
{
    throwScriptException(instance, toJSString(message));
}

void throwScriptException(ScriptBindingInstance* instance, ScriptValue e)
{
    STARFISH_ASSERT(instance->scriptContext()->canThrowException());
    instance->scriptContext()->throwException(e);
}

uint8_t* arrayBufferRawData(ScriptArrayBuffer buffer)
{
    return buffer->rawBuffer();
}

unsigned arrayBufferByteSize(ScriptArrayBuffer buffer)
{
    return buffer->byteLength();
}

uint8_t* arrayBufferViewRawData(ScriptArrayBufferView buffer)
{
    return buffer->rawBuffer();
}

unsigned arrayBufferViewByteSize(ScriptArrayBufferView buffer)
{
    return buffer->byteLength();
}

unsigned arrayBufferViewSize(ScriptArrayBufferView buffer)
{
    return buffer->arrayLength();
}

template ScriptArrayBufferView createTypedArray<Int32ArrayObjectRef>(
    ScriptBindingInstance* instance, const std::vector<int>& vector);

template ScriptArrayBufferView createTypedArray<Uint32ArrayObjectRef>(
    ScriptBindingInstance* instance, const std::vector<unsigned int>& vector);

template ScriptArrayBufferView createTypedArray<Float32ArrayObjectRef>(
    ScriptBindingInstance* instance, const std::vector<float>& vector);

template <typename T, typename U>
ScriptArrayBufferView createTypedArray(ScriptBindingInstance* instance,
                                       const std::vector<U>& vector)
{
    return Evaluator::execute(
               instance->scriptContext(),
               [](ExecutionStateRef* state,
                  const std::vector<U>* vector) -> ValueRef* {
                   const size_t arrayLength = vector->size();
                   const size_t byteLength = arrayLength * sizeof(U);

                   auto arrayBuffer = ArrayBufferObjectRef::create(state);
                   arrayBuffer->allocateBuffer(state, byteLength);

                   T* view = T::create(state);
                   view->setBuffer(arrayBuffer, 0, byteLength, arrayLength);

                   for (size_t i = 0; i < arrayLength; ++i) {
                       view->set(state, ValueRef::create(i),
                                 ValueRef::create(vector->at(i)));
                   }
                   return view;
               },
               &vector)
        .result->asArrayBufferView();
}

template ScriptArrayObject createArray(ScriptBindingInstance* instance,
                                       const std::vector<bool>& vector);

template <typename U>
ScriptArrayObject createArray(ScriptBindingInstance* instance,
                              const std::vector<U>& vector)
{
    return Evaluator::execute(
               instance->scriptContext(),
               [](ExecutionStateRef* state,
                  const std::vector<U>* vector) -> ValueRef* {
                   const size_t arrayLength = vector->size();

                   Escargot::ValueVectorRef* valueVector =
                       Escargot::ValueVectorRef::create(arrayLength);
                   for (size_t i = 0; i < arrayLength; ++i) {
                       valueVector->set(i, ValueRef::create(vector->at(i)));
                   }

                   return Escargot::ArrayObjectRef::create(state, valueVector);
               },
               &vector)
        .result->asArrayObject();
}

void detachArrayBuffer(ScriptBindingInstance* instance,
                       ScriptArrayBuffer buffer)
{
    ContextRef* ctx = instance->scriptContext();
    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ScriptArrayBuffer buffer) -> ValueRef* {
            buffer->detachArrayBuffer();
            return ValueRef::createUndefined();
        },
        buffer);
}

ValueRef* callPromiseOperation(ExecutionStateRef* state, ValueRef* thisValue,
                               size_t argc, ValueRef** argv,
                               bool isNewExpression,
                               ScriptNativeFunctionPointer steps)
{
    // Nested under |state| to keep GENERATE_WINDOW's resolution of an
    // undefined this, which needs a parent state. It resolves to the
    // caller's global, a known deviation: Web IDL uses the operation's realm.
    auto result = Evaluator::execute(
        state,
        [](ExecutionStateRef* state, ScriptNativeFunctionPointer steps,
           ValueRef* thisValue, size_t argc, ValueRef** argv,
           bool isNewExpression) -> ValueRef* {
            return steps(state, thisValue, argc, argv, isNewExpression);
        },
        steps, thisValue, argc, argv, isNewExpression);
    if (!result.error.hasValue()) {
        return result.result;
    }
    PromiseObjectRef* promise = PromiseObjectRef::create(state);
    promise->reject(state, result.error.value());
    return promise;
}

void enqueueMicrotask(ScriptBindingInstance* instance, void (*callback)(void*),
                      void* data)
{
    struct Holder : public gc {
        void (*callback)(void*);
        void* data;
        Holder(void (*callback)(void*), void* data)
            : callback(callback)
            , data(data)
        {
        }
    };

    STARFISH_ASSERT(instance->engineInstance()->macroTaskCounter());

    ContextRef* ctx = instance->scriptContext();
    ctx->vmInstance()->enqueueEvaluateJob(
        ctx,
        [](ExecutionStateRef* state, void* data) -> ValueRef* {
            Holder* holder = reinterpret_cast<Holder*>(data);
            holder->callback(holder->data);
            return ValueRef::createUndefined();
        },
        new Holder(callback, data));
}

Promise::Promise(ScriptBindingInstance* instance)
    : ScriptWrappable(this)
    , m_instance(instance)
{
    ContextRef* ctx = instance->scriptContext();
    overrideScriptObject(
        Evaluator::execute(ctx, [](ExecutionStateRef* state) -> ValueRef* {
            return ValueRef::create(PromiseObjectRef::create(state));
        }).result->asObject());
    m_object->setExtraData(this);
}

Promise::Promise(ScriptBindingInstance* instance, ScriptValue scriptValue)
    : ScriptWrappable(this)
    , m_instance(instance)
{
    overrideScriptObject(scriptValue->asObject());
    m_object->setExtraData(this);
}

void Promise::fulfill(ScriptValue v)
{
    MicroTaskExecutionManager m(m_instance->engineInstance());
    ContextRef* ctx = m_instance->scriptContext();
    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Promise* self,
           ScriptValue v) -> ValueRef* {
            self->m_object->asPromiseObject()->fulfill(state, v);
            return ValueRef::createUndefined();
        },
        this, v);
}

void Promise::reject(ScriptValue v)
{
    MicroTaskExecutionManager m(m_instance->engineInstance());
    ContextRef* ctx = m_instance->scriptContext();
    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Promise* self,
           ScriptValue v) -> ValueRef* {
            self->m_object->asPromiseObject()->reject(state, v);
            return ValueRef::createUndefined();
        },
        this, v);
}

void Promise::resolve(ScriptValue v)
{
    if (!isObjectScriptValue(v)) {
        fulfill(v);
        return;
    }
    auto fulfilled = createScriptCallback(
        "",
        [](ScriptExecutionState state, ScriptValue, size_t, ScriptValue* argv,
           bool) -> ScriptValue {
            static_cast<Promise*>(scriptCalleeWrappable(state))
                ->fulfill(argv[0]);
            return scriptUndefined();
        },
        1);
    auto rejected = createScriptCallback(
        "",
        [](ScriptExecutionState state, ScriptValue, size_t, ScriptValue* argv,
           bool) -> ScriptValue {
            static_cast<Promise*>(scriptCalleeWrappable(state))
                ->reject(argv[0]);
            return scriptUndefined();
        },
        1);
    thenScriptPromise(m_instance, toScriptPromise(m_instance, v), fulfilled,
                      rejected);
}

ScriptValue Promise::then(ScriptValue handler)
{
    MicroTaskExecutionManager m(m_instance->engineInstance());
    ContextRef* ctx = m_instance->scriptContext();
    auto result = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Promise* self,
           ScriptValue handler) -> ValueRef* {
            return self->m_object->asPromiseObject()->then(state, handler);
        },
        this, handler);

    if (result.error.hasValue()) {
        dispatchErrorEventToWindow(m_instance, result);
        return result.error.value();
    }

    return result.result;
}

void Promise::markHandled()
{
    then(scriptUndefined(),
         createScriptFunction(
             m_instance, "",
             [](ScriptExecutionState, ScriptValue, size_t, ScriptValue*,
                bool) -> ScriptValue { return scriptUndefined(); },
             1, true, false));
}

ScriptValue Promise::then(ScriptValue onFulfilled, ScriptValue onRejected)
{
    MicroTaskExecutionManager m(m_instance->engineInstance());
    ContextRef* ctx = m_instance->scriptContext();
    auto result = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Promise* self, ScriptValue onFulfilled,
           ScriptValue onRejected) -> ValueRef* {
            return self->m_object->asPromiseObject()->then(state, onFulfilled,
                                                           onRejected);
        },
        this, onFulfilled, onRejected);

    if (result.error.hasValue()) {
        dispatchErrorEventToWindow(m_instance, result);
        return result.error.value();
    }

    return result.result;
}

ScriptValue Promise::promiseResult()
{
    ContextRef* ctx = m_instance->scriptContext();
    auto result = Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, Promise* self) -> ValueRef* {
            return self->m_object->asPromiseObject()->promiseResult();
        },
        this);

    if (result.error.hasValue()) {
        dispatchErrorEventToWindow(m_instance, result);
        return result.error.value();
    }

    return result.result;
}

void freezeArray(Escargot::ExecutionStateRef* state,
                 Escargot::ArrayObjectRef* array)
{
    // Call Object.freeze() via Evaluator to access internal GlobalObject API
    auto ctx = state->context();
    Evaluator::execute(
        ctx,
        [](ExecutionStateRef* state, ArrayObjectRef* array) -> ValueRef* {
            auto globalObject = state->context()->globalObject();
            // Object.freeze is stored as a property of
            // Object.prototype.constructor
            auto objectConstructor = globalObject->object();
            auto freezeFunc = objectConstructor->get(
                state, StringRef::createFromASCII("freeze"));
            ValueRef* argv[] = { array };
            return freezeFunc->call(state, objectConstructor, 1, argv);
        },
        array);
}

Promise* toPromise(ScriptBindingInstance* instance, ScriptValue scriptValue)
{
    return new Promise(instance, scriptValue);
}

AttributeEventFunction::AttributeEventFunction(EventTarget* target)
    : ScriptWrappable(target)
{
    m_target = target;
}
} // namespace Starfish
