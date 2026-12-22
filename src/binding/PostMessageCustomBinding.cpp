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
#include "binding/ScriptBindingInstance.h"
#include "core/dom/DOMException.h"
#include "core/dom/MessagePort.h"
#if defined(STARFISH_ENABLE_WORKER)
#include "core/modules/worker/DedicatedWorkerGlobalScope.h"
#include "core/modules/worker/Worker.h"
#endif
#if defined(STARFISH_ENABLE_SERVICE_WORKER)
#include "core/modules/serviceworker/ServiceWorker.h"
#if defined(STARFISH_WEBWORKER_HOST)
#include "core/modules/serviceworker/host/Client.h"
#endif
#endif
#if !defined(STARFISH_WEBWORKER_HOST)
#include "core/page/Window.h"
#include "core/page/WindowPostMessageOptions.h"
#endif

#include <EscargotPublic.h>
using namespace Escargot;

namespace Starfish {

static void readTransferIterator(ExecutionStateRef* state, ValueRef* value,
                                 ValueRef* method,
                                 GCVector<ScriptObject>& transfer)
{
    auto* instance = fetchScriptBindingInstance(state->context());
    auto* iterator = method->call(state, value, 0, nullptr);
    if (!iterator->isObject()) {
        THROW_EXCEPTION("The transfer list iterator must be an object");
    }
    auto* next = iterator->asObject()->get(state, instance->stringNext());
    while (true) {
        auto* step = next->call(state, iterator, 0, nullptr);
        if (!step->isObject()) {
            THROW_EXCEPTION("The transfer list iterator must return an object");
        }
        if (step->asObject()
                ->get(state, instance->stringDone())
                ->toBoolean(state)) {
            return;
        }
        auto* item = step->asObject()->get(state, instance->stringValue());
        if (!item->isObject()) {
            THROW_EXCEPTION("Each transfer list entry must be an object");
        }
        transfer.push_back(item->asObject());
    }
}

static void readPostMessageTransfer(ExecutionStateRef* state, ValueRef* value,
                                    GCVector<ScriptObject>& transfer)
{
    if (value->isUndefined()) {
        return;
    }
    if (!value->isObject()) {
        THROW_EXCEPTION("The transfer list must be an iterable object");
    }
    auto* method = value->asObject()->get(
        state, state->context()->vmInstance()->iteratorSymbol());
    readTransferIterator(state, value, method, transfer);
}

template <typename Target>
static ValueRef* postMessage(ExecutionStateRef* state, Target* target,
                             size_t argc, ValueRef** argv)
{
    if (!argc) {
        THROW_EXCEPTION("postMessage requires a message argument");
    }
    GCVector<ScriptObject> transfer;
    if (argc > 1 && !argv[1]->isUndefinedOrNull()) {
        if (!argv[1]->isObject()) {
            THROW_EXCEPTION(
                "Expected a transfer list or an options dictionary");
        }
        // Web IDL overload resolution gives iterables precedence over
        // dictionaries and passes the retrieved iterator method to conversion.
        // https://webidl.spec.whatwg.org/#dfn-overload-resolution-algorithm
        auto* argument = argv[1]->asObject();
        auto* method = argument->get(
            state, state->context()->vmInstance()->iteratorSymbol());
        if (!method->isUndefinedOrNull()) {
            readTransferIterator(state, argument, method, transfer);
        } else {
            readPostMessageTransfer(
                state,
                argument->get(state, StringRef::createFromASCII("transfer")),
                transfer);
        }
    }
    try {
        target->postMessage(argv[0], transfer);
    } catch (DOMException* exception) {
        state->throwException(exception->scriptValue());
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    return ValueRef::createUndefined();
}

ValueRef* postMessageMessagePortFunction(ExecutionStateRef* state,
                                         ValueRef* thisValue, size_t argc,
                                         ValueRef** argv, bool)
{
    GENERATE_THIS_AND_CHECK_TYPE(MessagePort);
    return postMessage(state, originalObj, argc, argv);
}

#if defined(STARFISH_ENABLE_WORKER)
ValueRef* postMessageWorkerFunction(ExecutionStateRef* state,
                                    ValueRef* thisValue, size_t argc,
                                    ValueRef** argv, bool)
{
    GENERATE_THIS_AND_CHECK_TYPE(Worker);
    return postMessage(state, originalObj, argc, argv);
}

ValueRef* postMessageDedicatedWorkerGlobalScopeFunction(
    ExecutionStateRef* state, ValueRef* thisValue, size_t argc, ValueRef** argv,
    bool)
{
    GENERATE_WORKER_GLOBALSCOPE(DedicatedWorkerGlobalScope);
    return postMessage(state, originalObj, argc, argv);
}
#endif

#if defined(STARFISH_ENABLE_SERVICE_WORKER)
ValueRef* postMessageServiceWorkerFunction(ExecutionStateRef* state,
                                           ValueRef* thisValue, size_t argc,
                                           ValueRef** argv, bool)
{
    GENERATE_THIS_AND_CHECK_TYPE(ServiceWorker);
    return postMessage(state, originalObj, argc, argv);
}

#if defined(STARFISH_WEBWORKER_HOST)
ValueRef* postMessageClientFunction(ExecutionStateRef* state,
                                    ValueRef* thisValue, size_t argc,
                                    ValueRef** argv, bool)
{
    GENERATE_THIS_AND_CHECK_TYPE(Client);
    return postMessage(state, originalObj, argc, argv);
}
#endif
#endif

#if !defined(STARFISH_WEBWORKER_HOST)
ValueRef* postMessageWindowFunction(ExecutionStateRef* state,
                                    ValueRef* thisValue, size_t argc,
                                    ValueRef** argv, bool isNewExpression)
{
    GENERATE_WINDOW();
    if (!argc) {
        COMPOSE_MESSAGE(reason, ARGS_NOT_ENOUGH, "1", "0");
        COMPOSE_MESSAGE(msg, FAILED_TO_EXECUTE, "postMessage", "Window",
                        reason);
        THROW_EXCEPTION(msg);
    }

    WindowPostMessageOptions options;
    if (argc >= 3 ||
        (argc == 2 && !argv[1]->isUndefinedOrNull() && !argv[1]->isObject())) {
        options.setTargetOrigin(toBrowserString(state, argv[1]));
        if (argc >= 3) {
            readPostMessageTransfer(state, argv[2], options.m_transfer);
        }
    } else if (argc == 2 && argv[1]->isObject()) {
        // Web IDL reads inherited dictionary members before derived members.
        auto* dict = argv[1]->asObject();
        readPostMessageTransfer(
            state, dict->get(state, StringRef::createFromASCII("transfer")),
            options.m_transfer);
        auto* origin =
            dict->get(state, StringRef::createFromASCII("targetOrigin"));
        if (!origin->isUndefined()) {
            options.setTargetOrigin(toBrowserString(state, origin));
        }
    }

    Window* lexicalGlobal =
        (Window*)state->resolveCallerLexicalGlobalObject()->extraData();
    try {
        window->postMessage(lexicalGlobal, argv[0], options);
    } catch (DOMException* e) {
        state->throwException(e->scriptValue());
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    // Return ValueRef* from native value
    return ValueRef::createUndefined();
}
#endif

} // namespace Starfish
