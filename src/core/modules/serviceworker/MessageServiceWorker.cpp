/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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

#include "core/util/Id.h"
#include "core/util/Archiver.h"
#include "core/util/Archivable.h"

#include "core/modules/serviceworker/ServiceWorkerTypes.h"
#include "core/modules/serviceworker/MessageServiceWorker.h"
#include "core/modules/serviceworker/ServiceWorkerRegistrationData.h"
#include "core/modules/serviceworker/ServiceWorkerData.h"
#include "core/dom/DOMException.h"
#include "core/serialize/MemorySerializer.h"

#ifdef STARFISH_ENABLE_SERVICE_WORKER

namespace Starfish {

// UpdateRegistrationState

void UpdateRegistrationState::archive(Archiver& ar)
{
    ar.MemberArchivable("registration", (Archivable**)&registration);
    ar.MemberEnum("target", target);
    ar.MemberArchivable("source", (Archivable**)&source);
}

// UpdateWorkerStateData

UpdateWorkerStateData::UpdateWorkerStateData(ServiceWorkerData* worker,
                                             ServiceWorkerState state_)
    : workerId(worker->id)
    , scriptURL(worker->scriptURL)
    , state(state_)
{
}

const char* UpdateWorkerStateData::archiveId() const
{
    return "UpdateWorkerStateData";
}

void UpdateWorkerStateData::archive(Archiver& ar)
{
    ar.MemberId("workerId", workerId);
    ar.Member("scriptURL") & scriptURL;
    ar.MemberEnum("state", state);
}

// ServiceWorkerMessageData

String* ServiceWorkerMessageData::serialize(ExecutionContext* context,
                                            ScriptValue value)
{
    SerializedRawScriptValueData* raw =
        MemorySerializer::serialize(context, value)
            ->data()
            ->asSerializedRawScriptValueData();
    std::string bytes(raw->internal()->data(), raw->internal()->size());
    std::string encoded = Base64Utils::encodeBase64(bytes);
    return String::fromUTF8(encoded.data(), encoded.size());
}

Optional<ScriptValue> ServiceWorkerMessageData::deserialize(
    ExecutionContext* context, String* serialized)
{
    auto encoded = serialized->toUTF8NonGCString();
    std::string bytes =
        Base64Utils::decodeBase64(std::string(encoded.data(), encoded.size()));
    try {
        return MemorySerializer::deserialize(context, bytes.data(),
                                             bytes.size());
    } catch (DOMException*) {
        return nullptr;
    }
}

} // namespace Starfish

#endif // #ifdef STARFISH_ENABLE_SERVICE_WORKER
