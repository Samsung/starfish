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

#ifndef __StarfishEventTarget__
#define __StarfishEventTarget__

#include "binding/ScriptWrappable.h"

namespace Starfish {

class AddEventListenerOptions;
class Event;
class Node;
class Window;

struct AttributeStringEventFunctionData : public gc {
public:
    AttributeStringEventFunctionData(EventTarget* target,
                                     String* scriptStringNeedToParse)
        : m_target(target)
        , m_scriptStringNeedToParse(scriptStringNeedToParse)
    {
    }
    EventTarget* m_target;
    String* m_scriptStringNeedToParse;
};

class EventListener : public gc {
public:
    static EventListener* toEventListener(ScriptValue fn,
                                          bool isAttribute = false,
                                          bool useCapture = false)
    {
        if (isAttribute) {
            return fromAttributeValue(fn, useCapture).valueOrNull();
        }
        return new EventListener(fn, false, useCapture);
    }

    static EventListener* toEventListener(String* scriptString,
                                          EventTarget* target,
                                          bool isAttribute = false,
                                          bool useCapture = false)
    {
        return new EventListener(scriptString, target, isAttribute, useCapture);
    }

    bool isAttribute() const
    {
        return m_isAttribute;
    }

    bool compare(const EventListener* other) const
    {
        return (m_isAttribute == other->m_isAttribute) &&
               (scriptValue() == other->scriptValue()) &&
               (m_capture == other->m_capture);
    }

    bool capture() const
    {
        return m_capture;
    }

    void setCapture(bool capture)
    {
        m_capture = capture;
    }

    bool once() const
    {
        return m_once;
    }

    void setOnce(bool once)
    {
        m_once = once;
    }

    bool passive() const
    {
        return m_passive;
    }

    void setPassive(bool passive)
    {
        m_passive = passive;
    }

    bool needParse()
    {
        return m_isNeedToParse;
    }

    bool isRemoved() const
    {
        return m_removed;
    }

    void markRemoved() const
    {
        m_removed = true;
    }

    void replaceAttributeCallback(const EventListener& replacement)
    {
        m_isNeedToParse = replacement.m_isNeedToParse;
        if (m_isNeedToParse) {
            m_scriptStringNeedToParse = replacement.m_scriptStringNeedToParse;
        } else {
            m_listener = replacement.m_listener;
        }
    }

    ScriptValue scriptValue() const;
    ScriptValue call(Event* event);

protected:
    bool m_isAttribute : 1;
    bool m_capture : 1;
    mutable bool m_isNeedToParse : 1;
    mutable bool m_removed : 1;
    bool m_once : 1;
    bool m_passive : 1;

    union {
        mutable AttributeStringEventFunctionData* m_scriptStringNeedToParse;
        mutable ScriptValue m_listener;
    };

private:
    static Optional<EventListener*> fromAttributeValue(ScriptValue fn,
                                                       bool useCapture);

    EventListener(ScriptValue fn, bool isAttribute = false,
                  bool useCapture = false)
        : m_isAttribute(isAttribute)
        , m_capture(useCapture)
        , m_isNeedToParse(false)
        , m_removed(false)
        , m_once(false)
        , m_passive(false)
        , m_listener(fn)
    {
    }

    EventListener(String* scriptString, EventTarget* target,
                  bool isAttribute = false, bool useCapture = false)
        : m_isAttribute(isAttribute)
        , m_capture(useCapture)
        , m_isNeedToParse(true)
        , m_removed(false)
        , m_once(false)
        , m_passive(false)
        , m_scriptStringNeedToParse(
              new AttributeStringEventFunctionData(target, scriptString))
    {
    }
};

class EventTarget : public ScriptWrappable {
protected:
    EventTarget();

public:
    virtual void init(ScriptBindingInstance* instance,
                      void* domObjectPointer) override;
    virtual ScriptBindingInstance* scriptBindingInstance() override;
    DECLARE_BINDING_TYPE(EventTarget);

    virtual ExecutionContext* executionContext() const = 0;

    // https://dom.spec.whatwg.org/#retarget
    static EventTarget* retarget(EventTarget* a, EventTarget* b);

    Optional<GCVector<EventListener*>*> getEventListeners(
        const String* eventType);

    // Cheap, allocation-free scan of the same ancestor chain that
    // dispatchEvent() builds, returning true if any node on that path has at
    // least one listener registered for eventType. Performs no vector copies
    // and invokes no listeners, so it is strictly cheaper than one dispatch.
    bool hasListenerForTypeOnPath(const String* eventType);

    bool addEventListener(const String* eventType, EventListener* listener,
                          bool useCapture = false);
    void addEventListener(const String* eventType, EventListener* listener,
                          const AddEventListenerOptions& options);
    bool removeEventListener(const String* eventType, EventListener* listener,
                             bool useCapture = false);

    bool dispatchEvent(Event* event);
    bool dispatchEventByUA(Event* event);
    bool dispatchEventByUA(EventTarget* origin, Event* event,
                           bool onlyTarget = false);
    void dispatchEventIdleTimeByUA(Event* event);
    void dispatchEventIdleTimeByUA(EventTarget* origin, Event* event,
                                   bool onlyTarget = false);

    virtual bool handleDefaultEvent(Event* event)
    {
        return false;
    }

    // https://dom.spec.whatwg.org/#eventtarget-activation-behavior
    virtual void activationBehavior()
    {
    }

    virtual bool hasActivationBehavior()
    {
        return false;
    }

    virtual void legacyPreActivationBehavior()
    {
    }

    virtual void legacyCanceledActivationBehavior()
    {
    }

    void setAttributeEventListener(const QualifiedName& eventTypeName,
                                   EventListener* l)
    {
        String* eventType = eventTypeName.localName();
        setAttributeEventListener(eventType, l);
    }
    void setAttributeEventListener(const QualifiedName& eventTypeName,
                                   String* str, EventTarget* target);
    bool setAttributeEventListener(const String* eventType,
                                   EventListener* listener);
    EventListener* getAttributeEventListener(const QualifiedName& eventType)
    {
        return getAttributeEventListener(eventType.localName());
    }
    EventListener* getAttributeEventListener(const String* eventType);

    void clearAttributeEventListener(const QualifiedName& name)
    {
        clearAttributeEventListener(name.localName());
    }
    bool clearAttributeEventListener(const String* eventType);

    EventListener* attributeEventListener(const QualifiedName& name)
    {
        String* eventType = name.localName();
        return getAttributeEventListener(eventType);
    }

    void clearEventListeners()
    {
        // Marked like removeEventListener() does, so a pending dispatch and
        // an AbortSignal's removal record skip them.
        for (auto& entry : m_eventListeners) {
            for (EventListener* listener : *entry.second) {
                listener->markRemoved();
            }
        }
        m_eventListeners.clear();
        didChangeEventListeners();
    }

#if defined(STARFISH_ENABLE_CDP)
    // CDP DOMDebugger.getEventListeners: read-only view of the registered
    // (type -> listener list) pairs. Main-thread only.
    const GCVector<std::pair<String*, GCVector<EventListener*>*>>&
    cdpEventListeners() const
    {
        return m_eventListeners;
    }
#endif

    StaticStrings* staticStrings();

    enum GlobalPointingEventKind {
        GlobalPointingEventKindDown,
        GlobalPointingEventKindUp,
        GlobalPointingEventKindMove
    };
    virtual void onGlobalPointingEvent(float x, float y, DOMTimeStamp timeStamp,
                                       GlobalPointingEventKind kind)
    {
    }

protected:
    virtual void didChangeEventListeners()
    {
    }

    GCVector<std::pair<String*, GCVector<EventListener*>*>> m_eventListeners;

private:
    bool dispatchEvent(EventTarget* origin, Event* event);
    bool dispatchEventForTarget(EventTarget* origin, Event* event);
};

#define DECLARE_EVENT_LISTENER(EVENT)            \
    VIRTUAL EventListener* on##EVENT() OVERRIDE; \
    VIRTUAL void setOn##EVENT(EventListener* on##EVENT) OVERRIDE;

#define GENERATE_ATTR(EVENT)         \
    Window* window = this->window(); \
    QualifiedName attr = staticStrings()->m_##EVENT;

#define DEFINE_GLOBAL_EVENT_LISTENER(EVENT_TARGET, EVENT)       \
    EventListener* EVENT_TARGET::on##EVENT()                    \
    {                                                           \
        GENERATE_ATTR(EVENT);                                   \
                                                                \
        return window->attributeEventListener(attr);            \
    }                                                           \
                                                                \
    void EVENT_TARGET::setOn##EVENT(EventListener* on##EVENT)   \
    {                                                           \
        GENERATE_ATTR(EVENT);                                   \
                                                                \
        if (on##EVENT) {                                        \
            window->setAttributeEventListener(attr, on##EVENT); \
        } else {                                                \
            window->clearAttributeEventListener(attr);          \
        }                                                       \
    }

#define DEFINE_EVENT_LISTENER(EVENT_TARGET, EVENT)            \
    EventListener* EVENT_TARGET::on##EVENT()                  \
    {                                                         \
        QualifiedName attr = staticStrings()->m_##EVENT;      \
                                                              \
        return attributeEventListener(attr);                  \
    }                                                         \
                                                              \
    void EVENT_TARGET::setOn##EVENT(EventListener* on##EVENT) \
    {                                                         \
        QualifiedName attr = staticStrings()->m_##EVENT;      \
                                                              \
        if (on##EVENT) {                                      \
            setAttributeEventListener(attr, on##EVENT);       \
        } else {                                              \
            clearAttributeEventListener(attr);                \
        }                                                     \
    }
} // namespace Starfish

#endif
