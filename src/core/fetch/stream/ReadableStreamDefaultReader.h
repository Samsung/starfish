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

#ifndef __StarfishReadableStreamDefaultReader__
#define __StarfishReadableStreamDefaultReader__

#include "binding/ScriptWrappable.h"
#include "core/fetch/stream/ReadRequest.h"

namespace Starfish {

class DefaultReadRequest : public ReadRequest {
public:
    DefaultReadRequest(Promise* promise);

    void chunkSteps(ScriptBindingInstance* instance,
                    ScriptValue chunk) override;
    void closeSteps(ScriptBindingInstance* instance,
                    ScriptValue chunk) override;
    void errorSteps(ScriptBindingInstance* instance,
                    ScriptValue error) override;

private:
    Promise* m_promise;
};

// https://streams.spec.whatwg.org/#default-reader-class
// The reader locks the stream from its construction until releaseLock(), and
// has no stream afterwards.
class ReadableStreamDefaultReader : public ScriptWrappable {
public:
    ReadableStreamDefaultReader(ExecutionContext* executionContext,
                                ReadableStream* stream);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(ReadableStreamDefaultReader)

    ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

    Promise* read();

    void readDefaultReadRequest(ReadRequest* request);

    void addDefaultReadRequest(ReadRequest* request);

    void fulfillReadRequest(ScriptValue chunk, bool done);

    Promise* cancel(ScriptValue reason = scriptUndefined());

    void releaseLock();

    Promise* closed()
    {
        return m_closedPromise;
    }

    bool hasReadRequests() const
    {
        return !m_readRequests.empty();
    }
    void runCloseStepsReadRequests();
    void errorReadRequests(ScriptValue reason);
    void resolveClosedPromise();
    void rejectClosedPromise(ScriptValue error);

private:
    Promise* rejectedAsReleased();

    ExecutionContext* m_executionContext;
    Optional<ReadableStream*> m_stream;
    Promise* m_closedPromise;
    GCVector<ReadRequest*> m_readRequests;
};
} // namespace Starfish

#endif
