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

#ifndef __StarfishPageTransitionEvent__
#define __StarfishPageTransitionEvent__

#include "core/dom/Event.h"

namespace Starfish {

struct PageTransitionEventInit : EventInit {
    PageTransitionEventInit(bool bubbles = false, bool cancelable = false)
        : EventInit(bubbles, cancelable)
    {
    }

    DEFINE_GETTER_SETTER(bool, persisted, Persisted);

private:
    bool m_persisted = false;
};

// https://html.spec.whatwg.org/multipage/nav-history-apis.html#the-pagetransitionevent-interface
class PageTransitionEvent : public Event {
public:
    PageTransitionEvent(ExecutionContext* executionContext)
        : Event(executionContext)
    {
    }
    PageTransitionEvent(ExecutionContext* executionContext, String* type,
                        const PageTransitionEventInit& init = {})
        : Event(executionContext, type, init)
        , m_persisted(init.persisted())
    {
    }

    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    DECLARE_BINDING_TYPE(PageTransitionEvent);

    bool persisted() const
    {
        return m_persisted;
    }

private:
    bool m_persisted = false;
};

} // namespace Starfish

#endif
