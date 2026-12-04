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

#ifndef __StarfishPermissions__
#define __StarfishPermissions__

#include "binding/ScriptWrappable.h"
#include "binding/DocumentHoldable.h"
#include "core/dom/EventTarget.h"

namespace Starfish {

struct PermissionDescriptor {
public:
    void setName(String* name)
    {
        m_name = name;
    }
    String* name() const
    {
        return m_name;
    }

private:
    String* m_name{ String::emptyString };
};

class PermissionStatus : public EventTarget, public DocumentHoldable {
public:
    PermissionStatus(Document* document, String* name);

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual bool isPermissionStatus() const override;

    virtual ExecutionContext* executionContext() const override;

    String* state() const;
    String* name() const
    {
        return m_name;
    }

#define VIRTUAL
#define OVERRIDE
    DECLARE_EVENT_LISTENER(change);
#undef VIRTUAL
#undef OVERRIDE

private:
    String* m_name;
};

class Permissions : public ScriptWrappable, public DocumentHoldable {
public:
    Permissions(Document* document);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(Permissions)

    Promise* query(const PermissionDescriptor& permissionDesc);
};
} // namespace Starfish

#endif
