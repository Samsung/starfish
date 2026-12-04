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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/page/Permissions.h"
#include "core/dom/Document.h"

namespace Starfish {

PermissionStatus::PermissionStatus(Document* document, String* name)
    : EventTarget()
    , DocumentHoldable(document)
    , m_name(name)
{
}

ExecutionContext* PermissionStatus::executionContext() const
{
    return document()->executionContext();
}

// Geolocation is denied outright where it may not be used: outside a secure
// context or when the document's policy disallows it. Otherwise the embedder
// is asked on each use and its answer is not stored, so it is "prompt".
// https://w3c.github.io/permissions/#dfn-permission-state
String* PermissionStatus::state() const
{
    Document* document = this->document();
    if (!document->isSecureContext() ||
        !document->allowedToUseSelfFeature(false)) {
        return String::createASCIIString("denied");
    }
    return String::createASCIIString("prompt");
}

DEFINE_EVENT_LISTENER(PermissionStatus, change);

Permissions::Permissions(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

ScriptBindingInstance* Permissions::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

// https://w3c.github.io/permissions/#query-method
Promise* Permissions::query(const PermissionDescriptor& permissionDesc)
{
    Promise* promise = new Promise(scriptBindingInstance());
    String* name = permissionDesc.name();
    // Geolocation is the only powerful feature this engine exposes to
    // window contexts; any other name is not a supported permission.
    if (!name->equals("geolocation")) {
        promise->reject(createScriptValue(
            scriptTypeError(scriptBindingInstance(),
                            String::createASCIIString(
                                "The permission name is not supported"))));
        return promise;
    }
    promise->fulfill((new PermissionStatus(document(), name))->scriptValue());
    return promise;
}
} // namespace Starfish
