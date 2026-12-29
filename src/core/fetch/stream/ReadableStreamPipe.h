/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishReadableStreamPipe__
#define __StarfishReadableStreamPipe__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class AbortSignal;
class ReadableStream;
class WritableStream;

// https://streams.spec.whatwg.org/#dictdef-streampipeoptions
struct StreamPipeOptions {
    // Converts |options| within a script evaluation, reading the members in
    // lexicographical order, and throws what a getter throws.
    void read(ScriptExecutionState state, ScriptValue options);

    Optional<AbortSignal*> signal;
    bool preventAbort = false;
    bool preventCancel = false;
    bool preventClose = false;
};

// https://streams.spec.whatwg.org/#readable-stream-pipe-to
// Both streams must be unlocked. The pipe reads and writes through the
// streams' internal operations only, so page script cannot observe or
// intercept it other than through its underlying source and sink.
Promise* readableStreamPipeTo(ReadableStream* source, WritableStream* dest,
                              const StreamPipeOptions& options);

} // namespace Starfish

#endif
