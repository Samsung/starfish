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

#if defined(STARFISH_ENABLE_SERVICE_WORKER) && \
    !defined(__StarfishServiceWorkerBlobURLData__)
#define __StarfishServiceWorkerBlobURLData__

#include "core/util/Archivable.h"
#include "core/util/Archiver.h"

namespace Starfish {

// The Blob of a blob URL that a client created and a service worker fetches.
// The blob URL store is shared by both by the specification, but is in the
// process of the client here.
// https://w3c.github.io/FileAPI/#BlobURLStore
class BlobURLData : public Archivable {
public:
    DEFINE_ARCHIVE_ID_GETTER(BlobURLData);

    uint32_t requestId{ 0 };
    String* url{ String::emptyString };
    // The rest is the answer of the client.
    bool isFound{ false };
    String* mimeType{ String::emptyString };
    // base64-encoded for the JSON channel.
    std::string bytes;

    void archive(Archiver& ar) override
    {
        ar.Member("requestId") & requestId;
        ar.Member("url") & url;
        ar.Member("isFound") & isFound;
        ar.Member("mimeType") & mimeType;
        ar.Member("bytes") & bytes;
    }
};

} // namespace Starfish

#endif
