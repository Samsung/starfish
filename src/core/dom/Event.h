/*
 * Copyright (c) 2016-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishEvent__
#define __StarfishEvent__

#include "binding/ScriptWrappable.h"

namespace Starfish {

struct EventInit {
public:
    STARFISH_MAKE_STACK_ALLOCATED()
    EventInit();

    // Constructor for internal use
    EventInit(bool bubbles);
    EventInit(bool bubbles, bool cancelable);

    bool bubbles() const;
    void setBubbles(bool bubbles);

    bool cancelable() const;
    void setCancelable(bool cancelable);

    bool composed() const;
    void setComposed(bool composed);

private:
    bool m_bubbles;
    bool m_cancelable;
    bool m_composed;
};

// One entry of the event path built by EventTarget::dispatchEvent (WHATWG
// "event path"), one per node/window visited while walking from the target to
// the top. Lives on Event so composedPath() can read it during dispatch.
// `rootOfClosedTree`/`slotInClosedTree` are booleans per the spec's
// "append to an event path" (used only for composedPath() closed-tree
// visibility); `relatedTarget` is reserved for relatedTarget retargeting.
// https://dom.spec.whatwg.org/#event-path
struct EventPathStruct {
    EventTarget* invocationTarget; // always non-null
    Optional<EventTarget*> shadowAdjustedTarget;
    Optional<EventTarget*> relatedTarget;
    bool rootOfClosedTree;
    bool slotInClosedTree;
};

class Event : public ScriptWrappable {
protected:
public:
    enum PhaseType {
        NONE = 0,
        CAPTURING_PHASE = 1,
        AT_TARGET = 2,
        BUBBLING_PHASE = 3
    };

    Event(ExecutionContext* executionContext);
    Event(ExecutionContext* executionContext, String* eventType);
    Event(ExecutionContext* executionContext, String* eventType,
          const EventInit& init);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(Event)

    bool isTypeInitialized() const
    {
        return m_type.hasValue();
    }
    void uninitializeType()
    {
        m_type = Optional<String*>();
    }
    String* type() const
    {
        if (isTypeInitialized()) {
            return m_type.getValue();
        }
        return String::emptyString;
    }
    EventTarget* target() const
    {
        return m_target;
    }
    void setTarget(EventTarget* target)
    {
        m_target = target;
    }

    EventTarget* srcElement() const
    {
        return m_target;
    }

    EventTarget* currentTarget() const
    {
        return m_currentTarget;
    }
    void setCurrentTarget(EventTarget* currentTarget)
    {
        m_currentTarget = currentTarget;
    }

    // https://dom.spec.whatwg.org/#dom-event-composedpath
    GCVector<EventTarget*> composedPath();

    // Dispatch-time relatedTarget hooks. Base Event has no relatedTarget
    // concept, so this defaults to a no-op/NullOption pair; MouseEvent and
    // FocusEvent override these to forward to their own storage. Lets
    // EventTarget::dispatchEvent read/retarget/write relatedTarget generically
    // without type-checking the concrete Event subclass.
    virtual Optional<EventTarget*> relatedTargetForDispatch() const
    {
        return NullOption;
    }
    virtual void setRelatedTargetForDispatch(
        Optional<EventTarget*> relatedTarget)
    {
    }

    // The event path built by EventTarget::dispatchEvent, exposed so the
    // dispatcher can populate it and composedPath() can read it. Emptied at the
    // end of dispatch (spec "empty event's path") so a post-dispatch call
    // returns an empty list.
    GCVector<EventPathStruct>& eventPath()
    {
        return m_eventPath;
    }
    void clearEventPath()
    {
        m_eventPath.clear();
    }

    unsigned short eventPhase() const
    {
        return m_eventPhase;
    }
    void setEventPhase(unsigned short phase)
    {
        m_eventPhase = phase;
    }

    bool stopPropagationValue()
    {
        return m_propagationStopped || m_immediatePropagationStopped;
    }

    void stopPropagation()
    {
        m_propagationStopped = true;
    }

    bool stopImmediatePropagationValue()
    {
        return m_immediatePropagationStopped;
    }

    void stopImmediatePropagation()
    {
        m_propagationStopped = true;
        m_immediatePropagationStopped = true;
    }

    void unsetPropagation()
    {
        m_propagationStopped = false;
        m_immediatePropagationStopped = false;
    }

    bool cancelBubble() const
    {
        return m_propagationStopped;
    }

    void setCancelBubble(bool cancelBubble)
    {
        m_propagationStopped |= cancelBubble;
    }

    bool bubbles() const
    {
        return m_bubbles;
    }

    void setBubbles(bool bubbles)
    {
        m_bubbles = bubbles;
    }

    bool cancelable() const
    {
        return m_cancelable;
    }

    void setCancelable(bool cancelable)
    {
        m_cancelable = cancelable;
    }

    bool composed() const
    {
        return m_composed;
    }

    void setComposed(bool composed)
    {
        m_composed = composed;
    }

    bool returnValue() const
    {
        return !m_defaultPrevented;
    }

    void setReturnValue(bool value)
    {
        if (!value) {
            preventDefault();
        }
    }

    // https://dom.spec.whatwg.org/#set-the-canceled-flag
    void preventDefault()
    {
        if (m_cancelable && !m_inPassiveListener) {
            m_defaultPrevented = true; // canceled flag
        }
    }

    void setInPassiveListener(bool inPassiveListener)
    {
        m_inPassiveListener = inPassiveListener;
    }
    bool defaultPrevented() const
    {
        return m_defaultPrevented;
    }
    void setDefaultPrevented(bool defaultPrevented)
    {
        m_defaultPrevented = defaultPrevented;
    }

    bool isTrusted() const
    {
        return m_isTrusted;
    }

    void setIsTrusted(bool trusted)
    {
        m_isTrusted = trusted;
    }

    DOMTimeStamp timeStamp() const
    {
        return m_timeStamp;
    }

    bool isDispatched() const
    {
        return m_isDispatched;
    }
    void setIsDispatched(bool isDispatched)
    {
        m_isDispatched = isDispatched;
    }

    void initEvent(String* type, bool bubbles, bool cancelable)
    {
        // https://dom.spec.whatwg.org/#dom-event-initevent
        if (isDispatched()) {
            return;
        }
        m_type = type;
        m_bubbles = bubbles;
        m_cancelable = cancelable;
        m_isTrusted = false;
        m_target = nullptr;
        unsetPropagation();
        m_defaultPrevented = false;
    }

    virtual ExecutionContext* executionContext()
    {
        return m_executionContext;
    }

protected:
    void setType(String* type)
    {
        m_type = type;
    }
    void setTimeStamp(DOMTimeStamp timeStamp)
    {
        m_timeStamp = timeStamp;
    }

private:
    ExecutionContext* m_executionContext;
    Optional<String*> m_type;
    EventTarget* m_target;
    EventTarget* m_currentTarget;

    unsigned short m_eventPhase;

    bool m_propagationStopped;          // stop propagation flag
    bool m_immediatePropagationStopped; // stop immediate propagation flag

    bool m_bubbles;
    bool m_cancelable;
    bool m_defaultPrevented; // canceled flag
    bool m_composed;

    bool m_isTrusted;
    bool m_inPassiveListener; // in passive listener flag
    DOMTimeStamp m_timeStamp;

    bool m_isDispatched; // dispatch flag

    GCVector<EventPathStruct> m_eventPath;
};
} // namespace Starfish

#endif
