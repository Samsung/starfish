/*
 * Copyright (c) 2017-present Samsung Electronics Co., Ltd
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

#include "core/dom/HTMLFormElement.h"
#include "core/dom/RadioNodeList.h"

#include "core/dom/Document.h"
#include "core/dom/HTMLTextAreaElement.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/SubmitEvent.h"
#include "core/fetch/FetchUtils.h"
#include "core/dom/HTMLInputElement.h"
#include "core/dom/HTMLButtonElement.h"
#include "core/dom/HTMLSelectElement.h"
#include "core/dom/HTMLCustomElement.h"
#include "core/dom/CustomElementRegistry.h"
#include "core/dom/HTMLOptionElement.h"
#include "core/dom/builder/html/HTMLDocumentBuilder.h"
#include "core/dom/HTMLFormControlsCollection.h"
#include "core/dom/HTMLFieldSetElement.h"
#include "core/dom/HTMLLabelElement.h"
#include "core/dom/HTMLLegendElement.h"
#include "core/dom/HTMLBaseElement.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/Node.h"
#include "platform/loader/ResourceURL.h"
#include "core/dom/Traverse.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Location.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/page/History.h"
#include "browser/history/HistoryManager.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/xml/FormData.h"
#include "core/util/TextConverter.h"
#include "core/fileapi/FileList.h"
#include "core/modules/profiling/Profiling.h"

namespace Starfish {

HTMLFormElement::HTMLFormElement(Document* document, const QualifiedName& qname)
    : HTMLFormControl(document, qname, false)
    , m_plannedNavigationTaskId((size_t)-1)
    , m_isLockedForReset(false)
{
}

HTMLFormControl::HTMLFormControl(Document* document, const QualifiedName& qname,
                                 bool supportTabIndex)
    : HTMLElement(document, qname)
    , m_value(String::emptyString)
    , m_supportTabIndex(supportTabIndex)
    , m_labels(nullptr)
{
    m_tabIndexWasSetExplicitly = true;
}

String* HTMLFormControl::domName()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_name);
}

void HTMLFormControl::setDomName(String* name)
{
    setAttribute(starfish()->staticStrings()->m_name, name);
}

String* HTMLFormControl::type()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_type);
}

void HTMLFormControl::setType(String* type)
{
    setAttribute(starfish()->staticStrings()->m_type, type);
}

String* HTMLFormControl::value()
{
    return m_value;
}

void HTMLFormControl::setValue(String* value)
{
    m_value = value;
    invalidateAutoDirectionality();
    setNeedsFrameTreeBuildWithoutSelf();
}

String* HTMLFormControl::formEnctype()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_formEnctype);
}

void HTMLFormControl::setFormEnctype(String* enctype)
{
    setAttribute(starfish()->staticStrings()->m_formEnctype, enctype);
}

String* HTMLFormControl::formMethod()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_formMethod);
}

void HTMLFormControl::setFormMethod(String* method)
{
    setAttribute(starfish()->staticStrings()->m_formMethod, method);
}

String* HTMLFormControl::formTarget()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_formTarget);
}

void HTMLFormControl::setFormTarget(String* target)
{
    setAttribute(starfish()->staticStrings()->m_formTarget, target);
}

static ResourceURL parseFormAction(Document* document, String* source)
{
    return ResourceURL(source, document->baseURL()->urlString(),
                       document->characterSet());
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#dom-fs-action
static String* reflectedFormAction(Element* element, const QualifiedName& name)
{
    String* source = element->getAttributeOrEmpty(name);
    if (source->isEmpty()) {
        return element->document()->urlString();
    }
    source = scalarValueString(source);
    ResourceURL url = parseFormAction(element->document(), source);
    return url.isValid() ? url.href() : source;
}

String* HTMLFormControl::formAction()
{
    return reflectedFormAction(this, starfish()->staticStrings()->m_formAction);
}

void HTMLFormControl::setFormAction(String* formAction)
{
    setAttribute(starfish()->staticStrings()->m_formAction,
                 scalarValueString(formAction));
}

bool HTMLFormControl::required()
{
    Optional<String*> val =
        getAttribute(starfish()->staticStrings()->m_required);
    return val.hasValue();
}

void HTMLFormControl::setRequired(bool required)
{
    if (required) {
        setAttribute(starfish()->staticStrings()->m_required,
                     String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_required);
    }
}

bool HTMLFormControl::multiple()
{
    Optional<String*> val =
        getAttribute(starfish()->staticStrings()->m_multiple);
    return val.hasValue();
}

void HTMLFormControl::setMultiple(bool multiple)
{
    if (multiple) {
        setAttribute(starfish()->staticStrings()->m_multiple,
                     String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_multiple);
    }
}

bool HTMLFormControl::disabled()
{
    return hasAttribute(starfish()->staticStrings()->m_disabled) != SIZE_MAX;
}

void HTMLFormControl::setDisabled(bool disabled)
{
    if (disabled) {
        setAttribute(starfish()->staticStrings()->m_disabled,
                     String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_disabled);
    }
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#attr-fe-disabled
static bool disabledByFieldset(Element* element)
{
    // A disabled fieldset exempts descendants of its first legend child.
    // An outer disabled fieldset can still disable the same control.
    Node* child = element;
    while (Optional<Node*> parent = child->parentNode()) {
        if (parent->isHTMLFieldSetElement() &&
            parent->asHTMLFieldSetElement()->disabled()) {
            if (!child->isHTMLLegendElement()) {
                return true;
            }
            for (Optional<Element*> sibling = child->previousElementSibling();
                 sibling; sibling = sibling->previousElementSibling()) {
                if (sibling->isHTMLLegendElement()) {
                    return true;
                }
            }
        }
        child = parent.value();
    }
    return false;
}

static bool isButtonInputSelectOrTextArea(Element* element)
{
    return element->isHTMLButtonElement() || element->isHTMLInputElement() ||
           element->isHTMLSelectElement() || element->isHTMLTextAreaElement();
}

bool HTMLFormControl::isDisabled()
{
    return (isButtonInputSelectOrTextArea(this) && disabled()) ||
           disabledByFieldset(this);
}

// The select's disabled state affects selector matching on its options,
// independently of option selection and the reflected disabled property.
// https://html.spec.whatwg.org/multipage/semantics-other.html#actually-disabled
Optional<bool> HTMLFormControl::disabledStateForSelector(Element* element)
{
    if (element->isHTMLOptionElement() || element->isHTMLOptGroupElement()) {
        const bool group = element->isHTMLOptGroupElement();
        if (group ? element->asHTMLFormControl()->disabled()
                  : element->asHTMLOptionElement()->isDisabled()) {
            return true;
        }
        // WPT's option-disabled-optgroup.html counts the group itself toward
        // the one-optgroup limit, so an inner group and its options agree.
        // The spec's nearest-select steps describe counting ancestors only.
        auto select = HTMLSelectElement::ownerOfOption(
            group ? element : element->parentNode());
        return select && select->isDisabledFormControl();
    }
    if (element->isHTMLFieldSetElement()) {
        return element->asHTMLFieldSetElement()->disabled() ||
               disabledByFieldset(element);
    }
    if (isButtonInputSelectOrTextArea(element)) {
        return element->isDisabledFormControl();
    }
    if (element->isHTMLCustomElement() && element->asHTMLCustomElement()
                                              ->customElementRegistryData()
                                              ->formAssociated) {
        return element->hasAttribute(
                   element->starfish()->staticStrings()->m_disabled) !=
                   SIZE_MAX ||
               disabledByFieldset(element);
    }
    return {};
}

bool HTMLFormControl::isDisabledFormControl()
{
    return isDisabled();
}

void HTMLFormControl::fireSubmitEvent()
{
    Optional<HTMLFormElement*> owner = formOwner();
    if (owner && isConnected()) {
        owner.value()->submitFrom(this);
    }
}

void HTMLFormControl::didAttributeChanged(QualifiedName name,
                                          Optional<String*> old, String* val,
                                          bool attributeCreated,
                                          bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, val, attributeCreated,
                                     attributeRemoved);

    if (name == starfish()->staticStrings()->m_disabled) {
        document()->invalidFocusRingCacheIfNeeded();
        if (isHTMLOptGroupElement() && (attributeCreated || attributeRemoved)) {
            if (auto select = HTMLSelectElement::ownerOfOption(this)) {
                select->resetSelectedness();
            }
        }
    } else if (m_supportTabIndex &&
               name == starfish()->staticStrings()->m_tabindex) {
        m_tabIndexWasSetExplicitly = true;
    }
}

bool HTMLFormControl::isAutofocusable()
{
    return autofocus() && supportsFocus();
}

bool HTMLFormControl::autofocus()
{
    return hasAttribute(starfish()->staticStrings()->m_autofocus) != SIZE_MAX;
}

void HTMLFormControl::setAutofocus(bool autofocus)
{
    if (autofocus) {
        setAttribute(starfish()->staticStrings()->m_autofocus,
                     String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_autofocus);
    }
}

void HTMLFormControl::didNodeInsertedToDocumentTree()
{
    HTMLElement::didNodeInsertedToDocumentTree();

    // https://www.w3.org/TR/html5/editing.html#focusing-steps
    if (isAutofocusable()) {
        webView()->messageLoop()->addIdler(
            window(),
            [](size_t handle, void* data) {
                HTMLFormControl* element = (HTMLFormControl*)data;
                if (!element->document()->browsingContext()->focusedNode()) {
                    element->document()->browsingContext()->setActiveNode(
                        element);
                    element->document()->browsingContext()->setFocusedNode(
                        element, false);
                }
            },
            this);
    }
}

bool HTMLFormControl::isPlaceholderVisible()
{
    return false;
}

bool HTMLFormControl::isLabelable() const
{
    if (isHTMLInputElement()) {
        String* type = getAttributeOrEmpty(starfish()->staticStrings()->m_type);
        if (!type->equals("hidden")) {
            return true;
        }
    } else if (isHTMLButtonElement() || isHTMLSelectElement() ||
               isHTMLTextAreaElement() || isHTMLOutputElement()) {
        return true;
    }

    return false;
}

bool HTMLFormControl::isButton(HTMLFormControl* node)
{
    if (node->type()->equals("submit") || node->type()->equals("button") ||
        node->type()->equals("reset") || node->type()->equals("image")) {
        return true;
    }

    return false;
}

Optional<HTMLFormElement*> HTMLFormControl::form()
{
    return formOwner();
}

static Optional<HTMLFormElement*> resolveFormOwner(HTMLElement* element,
                                                   bool isListed)
{
    auto id = element->getAttribute(QualifiedName(
        element->starfish()->staticStrings()->m_formTagName.localNameAtomic()));
    if (id && isListed && element->isConnected()) {
        // The first matching ID wins, including when it belongs to a non-form.
        Node* root = element->getRootNode();
        Optional<Element*> match =
            root->isDocument()
                ? root->asDocument()->getElementById(id.value())
                : root->asDocumentFragment()->getElementById(id.value());
        return match && match.value()->isHTMLFormElement()
                   ? match.value()->asHTMLFormElement()
                   : nullptr;
    }
    for (Optional<Node*> p = element->parentNode(); p;
         p = p.value()->parentNode()) {
        if (p.value()->isHTMLFormElement()) {
            return p.value()->asHTMLFormElement();
        }
    }
    return nullptr;
}

Optional<HTMLFormElement*> HTMLFormControl::formOwner()
{
    return resolveFormOwner(this, isHTMLInputElement() || isListedElement());
}

bool HTMLFormControl::isListedFormAssociatedElement(Element* element)
{
    if (element->isHTMLFormControl()) {
        return element->asHTMLFormControl()->isListedElement();
    }
    return element->isHTMLObjectElement() ||
           (element->isHTMLCustomElement() && element->asHTMLCustomElement()
                                                  ->customElementRegistryData()
                                                  ->formAssociated);
}

bool HTMLFormElement::ownsListedElement(Element* element)
{
    // Image buttons are listed controls but form.elements excludes them.
    return isListedFormAssociatedElement(element) &&
           !(element->isHTMLInputElement() &&
             element->asHTMLInputElement()->type()->equals("image")) &&
           resolveFormOwner(element->asHTMLElement(), true) == this;
}

bool HTMLFormElement::ownsImage(Element* element)
{
    return element->isHTMLImageElement() &&
           resolveFormOwner(element->asHTMLElement(), false) == this;
}

bool HTMLFormControl::supportsFocus()
{
    return false;
}

int32_t HTMLFormControl::maxLength()
{
    int32_t result = 0;
    Optional<String*> maxLengthStr =
        getAttribute(starfish()->staticStrings()->m_maxlength);

    if (!maxLengthStr.hasValue()) {
        result = -1;
    } else {
        result = String::parseInt(maxLengthStr.getValue());
        if (result < 0) {
            result = -1;
        }
    }
    return result;
}

void HTMLFormControl::setMaxLength(int32_t maxlength)
{
    int32_t minlength = minLength();
    if (maxlength < 0) {
        COMPOSE_MESSAGE(reason, NOT_POSITIVE,
                        String::fromInt(maxlength)->toUTF8NonGCString().data());
        COMPOSE_MESSAGE(msg, FAILED_TO_SET_PROPERTY, "maxLength",
                        "HTMLFormControl", reason);
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               msg);
    } else if (minlength >= 0 && maxlength < minlength) {
        COMPOSE_MESSAGE(reason, EXCEED_MIN_BOUNDARY,
                        String::fromInt(maxlength)->toUTF8NonGCString().data(),
                        String::fromInt(minlength)->toUTF8NonGCString().data());
        COMPOSE_MESSAGE(msg, FAILED_TO_SET_PROPERTY, "maxLength",
                        "HTMLFormControl", reason);
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               msg);
    } else {
        setAttribute(starfish()->staticStrings()->m_maxlength,
                     String::fromInt(maxlength));
    }
}

int32_t HTMLFormControl::minLength()
{
    int32_t result = 0;
    Optional<String*> minLengthStr =
        getAttribute(starfish()->staticStrings()->m_minlength);

    if (!minLengthStr.hasValue()) {
        result = -1;
    } else {
        result = String::parseInt(minLengthStr.getValue());
        if (result < 0) {
            result = -1;
        }
    }
    return result;
}

void HTMLFormControl::setMinLength(int32_t minlength)
{
    int32_t maxlength = maxLength();
    if (minlength < 0) {
        COMPOSE_MESSAGE(reason, NOT_POSITIVE,
                        String::fromInt(minlength)->toUTF8NonGCString().data());
        COMPOSE_MESSAGE(msg, FAILED_TO_SET_PROPERTY, "minLength",
                        "HTMLFormControl", reason);
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               msg);
    } else if (maxlength >= 0 && maxlength < minlength) {
        COMPOSE_MESSAGE(reason, EXCEED_MAX_BOUNDARY,
                        String::fromInt(minlength)->toUTF8NonGCString().data(),
                        String::fromInt(maxlength)->toUTF8NonGCString().data());
        COMPOSE_MESSAGE(msg, FAILED_TO_SET_PROPERTY, "minLength",
                        "HTMLFormControl", reason);
        throw new DOMException(executionContext(), DOMException::DOM_EXCEPTION,
                               msg);
    } else {
        setAttribute(starfish()->staticStrings()->m_minlength,
                     String::fromInt(minlength));
    }
}

NodeList* HTMLFormControl::labels()
{
    if (!isLabelable()) {
        return nullptr;
    }

    if (!m_labels) {
        m_labels =
            new NodeList(document(), NodeListImpl::AssociatedLabelElementFilter,
                         this, false);
    }

    return m_labels;
}

void* HTMLFormElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLFormElement));
    bool& typeInited = GCDescriptorCache<HTMLFormElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLFormElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLFormElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLFormElement, m_elements));
        HTMLFormControl::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLFormElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

String* HTMLFormElement::enctype()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_enctype);
}

void HTMLFormElement::setEnctype(String* enctype)
{
    setAttribute(starfish()->staticStrings()->m_enctype, enctype);
}

String* HTMLFormElement::encoding()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_enctype);
}

void HTMLFormElement::setEncoding(String* encoding)
{
    setEnctype(encoding);
}

String* HTMLFormElement::method()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_method);
}

void HTMLFormElement::setMethod(String* method)
{
    setAttribute(starfish()->staticStrings()->m_method, method);
}

String* HTMLFormElement::target()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_target);
}

void HTMLFormElement::setTarget(String* target)
{
    setAttribute(starfish()->staticStrings()->m_target, target);
}

String* HTMLFormElement::action()
{
    return reflectedFormAction(this, starfish()->staticStrings()->m_action);
}

void HTMLFormElement::setAction(String* action)
{
    setAttribute(starfish()->staticStrings()->m_action,
                 scalarValueString(action));
}

// https://html.spec.whatwg.org/multipage/webappapis.html#user-interaction-task-source
void HTMLFormControl::queueEvent(QualifiedName& eventType, bool bubbles,
                                 bool cancelable)
{
    Event* e = new Event(executionContext(), eventType.localName(),
                         EventInit(bubbles, cancelable));

    auto fn = [](size_t handle, void* data, void* data1) {
        EventTarget* element = (EventTarget*)data;
        Event* e = (Event*)data1;
        element->EventTarget::dispatchEventByUA(element, e);
    };
    webView()->messageLoop()->addIdler(window(), fn, this, e);
}

void HTMLFormControl::fireEvent(QualifiedName& eventType, bool bubbles,
                                bool cancelable, bool composed)
{
    Event* e = new Event(executionContext(), eventType.localName(),
                         EventInit(bubbles, cancelable));
    e->setComposed(composed);
    EventTarget::dispatchEventByUA(this, e);
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#implicit-submission
void HTMLFormElement::submitImplicitly()
{
    // The first owned submit button in tree order wins, including hidden
    // buttons and those associated from outside the form by its ID.
    Node* root = getRootNode();
    size_t blockingFields = 0;
    for (Optional<Node*> next = root; next;
         next = Traverse::next(next.value(), root)) {
        Node* node = next.value();
        if (!node->isHTMLInputElement() && !node->isHTMLButtonElement()) {
            continue;
        }
        auto* control = node->asHTMLFormControl();
        auto owner = control->form();
        if (!owner || owner.value() != this) {
            continue;
        }
        auto* type = control->type();
        if (type->equals("submit") || type->equals("image")) {
            if (!control->isDisabledFormControl()) {
                control->dispatchEventByUA(
                    document()->createSimulatedMouseClickEvent());
            }
            return;
        }

        if (node->isHTMLInputElement() &&
            node->asHTMLInputElement()->isEditableType()) {
            ++blockingFields;
        }
    }
    if (blockingFields == 1) {
        submitFrom(NullOption);
    }
}

void HTMLFormElement::submitFrom(Optional<HTMLFormControl*> submitter)
{
    if (m_firingSubmissionEvents) {
        return;
    }
    m_firingSubmissionEvents = true;
    SubmitEventInit init;
    init.setBubbles(true);
    init.setCancelable(true);
    if (submitter) {
        init.setSubmitter(submitter.value());
    }
    auto* event = new SubmitEvent(
        executionContext(), starfish()->staticStrings()->m_submit.localName(),
        init);
    bool shouldSubmit = dispatchEventByUA(event);
    m_firingSubmissionEvents = false;
    if (shouldSubmit && isConnected()) {
        submit(submitter.valueOr(nullptr));
    }
}

void HTMLFormElement::submit()
{
    return submit(nullptr);
}

void HTMLFormElement::reset()
{
    if (m_isLockedForReset) {
        return;
    }
    m_isLockedForReset = true;

    String* eventType = starfish()->staticStrings()->m_reset.localName();
    Event* e = new Event(executionContext(), eventType, EventInit(true, true));

    if (dispatchEventByUA(this, e, true)) {
        auto elms = elements();
        for (size_t i = 0; i < elms->length(); ++i) {
            auto elm = elms->item(i);
            if (elm->isHTMLFormControl() &&
                elm->asHTMLFormControl()->isResettableElement()) {
                elm->asHTMLFormControl()->reset();
            }
        }
    }
    m_isLockedForReset = false;
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#concept-form-submit
void HTMLFormElement::submit(Optional<HTMLElement*> submitter)
{
    GCVector<FormDataSetItem*>* formDataSet = createFormDataSet(submitter);
    auto* names = starfish()->staticStrings();
    String* formAction = getAttributeOrEmpty(names->m_action);
    Optional<HTMLFormControl*> inputNode;
    if (submitter && (submitter.value()->isHTMLInputElement() ||
                      submitter.value()->isHTMLButtonElement())) {
        auto* control = submitter.value()->asHTMLFormControl();
        inputNode = control;
        String* type = control->type();
        if (type->equals("submit") || type->equals("image")) {
            auto overrideAction = control->getAttribute(names->m_formAction);
            if (overrideAction) {
                formAction = overrideAction.value();
            }
        }
    }

    ResourceURL* url = document()->documentURI();
    if (!formAction->isEmpty()) {
        url = new ResourceURL(
            parseFormAction(document(), scalarValueString(formAction)));
        if (!url->isValid()) {
            return;
        }
    }

    EncodeType formEnctype = EncodeType::MissingOrInvalidEncodeType;
    String* formMethod = String::emptyString;
    String* formTarget = String::emptyString;

    if (inputNode) {
        formEnctype =
            ResourceRequest::toEncodeType(inputNode.value()->formEnctype());
        formMethod = inputNode.value()->formMethod();
        formTarget = inputNode.value()->formTarget();
    }

    if (formEnctype == EncodeType::MissingOrInvalidEncodeType) {
        formEnctype = ResourceRequest::toEncodeType(enctype());
        if (formEnctype == EncodeType::MissingOrInvalidEncodeType) {
            formEnctype = EncodeType::ApplicationXWWWFormURLEncoded;
        }
    }
    if (formMethod == String::emptyString) {
        formMethod = method();
    }
    formMethod = FetchUtils::normalizeMethod(formMethod);

    if (formMethod == String::emptyString) {
        formMethod = String::createASCIIString("GET");
    }

    if (formTarget->equals(String::emptyString)) {
        formTarget = target();
        if (formTarget->equals(String::emptyString)) {
            Node* baseElem =
                document()->childMatchedBy(document(), [](Node* node) {
                    if (node->isHTMLBaseElement() &&
                        !node->asHTMLBaseElement()->target()->equals(
                            String::emptyString)) {
                        return true;
                    }
                    return false;
                });

            if (baseElem) {
                formTarget = baseElem->asHTMLBaseElement()->target();
            }
        }
    }

    if (!document()->contentSecurityPolicy()->allowSource(
            CSPDirectives::FormAction, url)) {
        String* eventType = starfish()->staticStrings()->m_error.localName();
        Event* e =
            new Event(executionContext(), eventType, EventInit(false, false));
        dispatchEventIdleTimeByUA(e);
        return;
    } else {
        if (url->isHTTPFamilyURL() || url->isFileURL()) {
            submitData(url, formDataSet, formEnctype, formMethod, formTarget);
        } else {
            STARFISH_UNSUPPORTED(
                "only submit to http family url or file are supported (%s)",
                __PRETTY_FUNCTION__);
        }
    }
}

void HTMLFormElement::submitData(ResourceURL* url,
                                 GCVector<FormDataSetItem*>* formDataSet,
                                 EncodeType enctype, String* method,
                                 String* target)
{
    if (method->equals("GET")) {
        mutateActionUrl(url, formDataSet, enctype, method, target);
    } else if (method->equals("POST")) {
        submitAsEntityBody(url, formDataSet, enctype, method, target);
    } else {
        STARFISH_UNSUPPORTED("only GET or POST method are supported (%s)",
                             __PRETTY_FUNCTION__);
    }
}

static HTMLElement* findHTMLIFrameElement(Node* root, String* targetName)
{
    HTMLElement* targetElement = nullptr;

    if (!targetName->equals(String::emptyString)) {
        targetElement =
            (HTMLElement*)Traverse::findDescendant(root, [&](Node* child) {
                if (child->isHTMLIFrameElement() &&
                    child->asHTMLIFrameElement()->browsingContext() &&
                    child->asHTMLIFrameElement()->nameAttr()->equals(
                        targetName)) {
                    return true;
                }
                return false;
            });
    }
    return targetElement;
}

void HTMLFormElement::mutateActionUrl(ResourceURL* url,
                                      GCVector<FormDataSetItem*>* formDataSet,
                                      EncodeType enctype, String* method,
                                      String* target)
{
    if (m_plannedNavigationTaskId != (size_t)-1) {
        webView()->messageLoop()->removeIdler(m_plannedNavigationTaskId);
    }

    String* query = FormSubmitData::encodeURLEncoded(*formDataSet);
    DocumentURL* urlToOpen = new DocumentURL(
        url->setSearch(query->isEmpty() ? String::fromUTF8("?") : query));
    auto fn = [](size_t handle, void* data1, void* data2, void* data3) {
        HTMLFormElement* formElement = (HTMLFormElement*)data1;
        DocumentURL* urlToOpen = (DocumentURL*)data2;
        HTMLIFrameElement* iframeElement = (HTMLIFrameElement*)data3;

        if (iframeElement) {
            iframeElement->navigate(
                urlToOpen, HistoryManagerAction::Add,
                new ReferrerURL(formElement->document()->documentURI(),
                                formElement->document()->referrerPolicy()));
        } else {
            formElement->document()->window()->location()->assign(
                urlToOpen,
                new ReferrerURL(formElement->document()->documentURI(),
                                formElement->document()->referrerPolicy()),
                true, Location::NavigationSource::GetFormSubmission);
        }

        formElement->clearPlannedNavigationTask();
    };

    auto targetElement = findHTMLIFrameElement(document(), target);

    m_plannedNavigationTaskId = webView()->messageLoop()->addIdler(
        window(), fn, this, urlToOpen, targetElement);
}

void HTMLFormElement::submitAsEntityBody(
    ResourceURL* url, GCVector<FormDataSetItem*>* formDataSet,
    EncodeType enctype, String* method, String* target)
{
    if (enctype == EncodeType::ApplicationXWWWFormURLEncoded ||
        enctype == EncodeType::MultiPartFormData) {
        if (m_plannedNavigationTaskId != (size_t)-1) {
            webView()->messageLoop()->removeIdler(m_plannedNavigationTaskId);
        }

        FormSubmitData* dataToSubmit =
            new FormSubmitData(formDataSet, enctype, method);

        DocumentURL* urlToOpen =
            new DocumentURL(url->urlString(), dataToSubmit);
        auto fn = [](size_t handle, void* data1, void* data2, void* data3) {
            HTMLFormElement* formElement = (HTMLFormElement*)data1;
            DocumentURL* urlToOpen = (DocumentURL*)data2;
            HTMLIFrameElement* iframeElement = (HTMLIFrameElement*)data3;

            if (iframeElement) {
                iframeElement->navigate(
                    urlToOpen, HistoryManagerAction::Add,
                    new ReferrerURL(formElement->document()->documentURI(),
                                    formElement->document()->referrerPolicy()));
            } else {
                // force open as the url does not change in method="post"
                formElement->document()->window()->location()->assign(
                    urlToOpen,
                    new ReferrerURL(formElement->document()->documentURI(),
                                    formElement->document()->referrerPolicy()),
                    true);
            }

            formElement->clearPlannedNavigationTask();
        };

        auto targetElement = findHTMLIFrameElement(document(), target);

        m_plannedNavigationTaskId = webView()->messageLoop()->addIdler(
            window(), fn, this, urlToOpen, targetElement);
    } else if (enctype == EncodeType::TextPlain) {
        STARFISH_UNSUPPORTED("TextPlain is not supported (%s)",
                             __PRETTY_FUNCTION__);
    } else {
        // Do nothing for an invalid enctype
    }
}

void HTMLFormElement::clearPlannedNavigationTask()
{
    m_plannedNavigationTaskId = (size_t)-1;
}

HTMLFormControlsCollection* HTMLFormElement::elements()
{
    if (!m_elements) {
        m_elements = new HTMLFormControlsCollection(this);
    }
    return m_elements.value();
}

uint32_t HTMLFormElement::length()
{
    return elements()->length();
}

Optional<Element*> HTMLFormElement::defaultIndexedGetter(uint32_t idx)
{
    return elements()->item(idx);
}

Optional<RadioNodeListOrElement> HTMLFormElement::defaultNamedGetter(
    String* name)
{
    auto controls = elements()->namedItem(name);
    if (controls) {
        return controls;
    }
    // The form's named getter falls back to owned images after listed controls.
    return RadioNodeList::namedItem(this, name, NodeListImpl::FormImagesFilter);
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#constructing-form-data-set
GCVector<FormDataSetItem*>* HTMLFormElement::createFormDataSet(
    Optional<HTMLElement*> submitter)
{
    GCVector<FormDataSetItem*>* formDataSet =
        new (GC) GCVector<FormDataSetItem*>();

    // HTML collects associated controls in tree order, including controls
    // outside this form that refer to it through the form attribute.
    Node* root = getRootNode();
    for (Optional<Node*> next = root; next;) {
        Node* node = next.value();
        if (node->isHTMLElement() &&
            node->localName()->equals(
                starfish()->staticStrings()->m_datalistTagName.localName())) {
            next = Traverse::nextSkippingChildren(node, root);
            continue;
        }
        next = Traverse::next(node, root);
        if (!isSubmittableElement(node)) {
            continue;
        }
        auto* field = node->asHTMLFormControl();
        auto owner = field->form();
        if (!owner || owner.value() != this) {
            continue;
        }
        // TODO: HTML object is not supported
        if (field->isDisabledFormControl()) {
            continue;
        } else if (isButton(field) &&
                   (!submitter || field != submitter.value())) {
            continue;
        } else if (field->isHTMLInputElement()) {
            if (field->type()->equals("checkbox") &&
                (!field->asHTMLInputElement()->checked())) {
                continue;
            } else if (field->type()->equals("radio") &&
                       (!field->asHTMLInputElement()->checked())) {
                continue;
            }
        }

        if (field->isHTMLInputElement() && field->type()->equals("image")) {
            auto* input = field->asHTMLInputElement();
            auto* name = field->domName();
            auto* prefix =
                name->isEmpty() ? name : name->concat(String::fromUTF8("."));
            formDataSet->push_back(new FormDataSetItem(
                prefix->concat(String::fromUTF8("x")),
                String::fromInt(input->imageX()), field->type()));
            formDataSet->push_back(new FormDataSetItem(
                prefix->concat(String::fromUTF8("y")),
                String::fromInt(input->imageY()), field->type()));
            continue;
        }

        if (field->domName()->isEmpty()) {
            continue;
        }

        // 3.4-3.10
        if (field->isHTMLSelectElement()) {
            GCVector<HTMLOptionElement*> optionElements;
            field->asHTMLSelectElement()->computeListOfOptionElements(
                field, optionElements);
            for (HTMLOptionElement* opt : optionElements) {
                if (!opt->isDisabled() && opt->selectedness()) {
                    formDataSet->push_back(new FormDataSetItem(
                        field->domName(), opt->value(), opt->type()));
                }
            }
        } else if (field->isHTMLInputElement() &&
                   field->type()->equals("file")) {
            auto* input = field->asHTMLInputElement();
            auto files = input->files();
            if (!files || !files.value()->length()) {
                auto* entry = new FormDataSetItem(
                    field->domName(), String::emptyString, field->type());
                entry->m_file = new File(
                    executionContext(),
                    Blob::BlobData(0,
                                   String::fromUTF8("application/octet-stream"),
                                   nullptr, false, false),
                    String::emptyString, timestamp());
                formDataSet->push_back(entry);
            } else {
                for (auto* file : files.value()->files()) {
                    auto* entry = new FormDataSetItem(
                        field->domName(), file->name(), field->type());
                    entry->m_file = file;
                    formDataSet->push_back(entry);
                }
            }
        } else {
            formDataSet->push_back(new FormDataSetItem(
                field->domName(), field->value(), field->type()));
            auto dirname =
                field->getAttribute(starfish()->staticStrings()->m_dirname);
            if (dirname && !dirname->isEmpty() &&
                (field->isHTMLTextAreaElement() ||
                 (field->isHTMLInputElement() &&
                  HTMLInputElement::typeSupportsDirname(field->type())))) {
                formDataSet->push_back(new FormDataSetItem(
                    dirname.value(),
                    field->hasRTLDirectionality() ? String::fromUTF8("rtl")
                                                  : String::fromUTF8("ltr"),
                    String::emptyString));
            }
        }
    }

    return formDataSet;
}

bool HTMLFormElement::isFormAssociatedElement(Node* node)
{
    if (node->isHTMLButtonElement() || node->isHTMLFieldSetElement() ||
        node->isHTMLInputElement() || node->isHTMLObjectElement() ||
        /*node->isHTMLOutputElement() ||*/ node->isHTMLSelectElement() ||
        node->isHTMLTextAreaElement() || node->isHTMLImageElement()) {
        return true;
    }

    return false;
}

bool HTMLFormElement::isSubmittableElement(Node* node)
{
    if (node->isHTMLButtonElement() || node->isHTMLInputElement() ||
        node->isHTMLSelectElement() || node->isHTMLTextAreaElement()) {
        return true;
    }
    return false;
}

} // namespace Starfish
