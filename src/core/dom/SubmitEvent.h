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

#ifndef __StarfishSubmitEvent__
#define __StarfishSubmitEvent__

#include "core/dom/Event.h"

namespace Starfish {

struct SubmitEventInit : EventInit {
    STARFISH_MAKE_STACK_ALLOCATED()
public:
    DEFINE_GETTER_SETTER(Optional<HTMLElement*>, submitter, Submitter);

private:
    Optional<HTMLElement*> m_submitter;
};

class SubmitEvent : public Event {
public:
    SubmitEvent(ExecutionContext* context, String* type,
                const SubmitEventInit& init = SubmitEventInit())
        : Event(context, type, init)
        , m_submitter(init.submitter())
    {
    }

    void init(ScriptBindingInstance* instance, void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(SubmitEvent);

    Optional<HTMLElement*> submitter() const
    {
        return m_submitter;
    }

private:
    Optional<HTMLElement*> m_submitter;
};

} // namespace Starfish
#endif
