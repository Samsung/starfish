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

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/HTMLImageElement.h"
#include "core/modules/canvas/image/AnimatedGIFNativeImageData.h"
#include "core/layout/FrameReplacedImage.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "platform/loader/ElementResourceClient.h"
#include "platform/loader/ResourceLoader.h"
#include "core/page/Window.h"
#include "core/page/WebView.h"
#include "core/modules/message_loop/Timer.h"
#include "core/animation/AnimationExecutor.h"

namespace Starfish {

void* HTMLImageElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLImageElement));
    bool& typeInited = GCDescriptorCache<HTMLImageElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLImageElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLImageElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLImageElement, m_imageResource));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(HTMLImageElement, m_elementResourceClient));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLImageElement, m_imageData));
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLImageElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

class ImageDownloadClient : public ResourceClient {
public:
    ImageDownloadClient(HTMLImageElement* element, Resource* res)
        : ResourceClient(res)
        , m_element(element)
    {
    }

    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        updateImage(m_element->document()->brokenImage(), false);
        m_element->settlePendingDecodes(m_element->document(), false);
    }

    virtual void didLoadFinished()
    {
        ResourceClient::didLoadFinished();
        ImageResource* resource = m_resource->asImageResource();
        updateImage(resource->imageData(), resource->isCORSSameOrigin());
        m_element->settlePendingDecodes(m_element->document(), true);
    }

    void updateImage(NativeImageData* imageData, bool isCORSSameOrigin)
    {
        m_element->m_requestErrorType = m_resource->requestErrorType();
        m_element->m_isImageCORSSameOrigin = isCORSSameOrigin;
        m_element->m_imageResource = nullptr;
        NativeImageData* imageDataBefore = m_element->imageData();
        if (!imageData) {
            // imageData can be null in mock port
            return;
        }

        LayoutSize sizeBefore(0, 0);
        LayoutSize sizeNow(imageData->width(), imageData->height());

        if (imageDataBefore) {
            sizeBefore =
                LayoutSize(imageDataBefore->width(), imageDataBefore->height());
        }

        m_element->m_imageData = imageData;
        if (m_element->frame() && (!imageDataBefore || sizeBefore != sizeNow)) {
            // A flex item's base and minimum sizes follow the natural
            // ratio even when both sides are specified.
            if (!m_element->frame()->style()->width().isDefinite(false) ||
                !m_element->frame()->style()->height().isDefinite(false) ||
                m_element->frame()->isFlexItem()) {
                m_element->setNeedsLayout();
            }
        }

        if (imageData->isAnimatedGIFNativeImageData()) {
            m_element->updateFrame(0);
        } else {
            if (m_element->frame()) {
                m_element->setNeedsPainting();
            }
        }

        // image content can affect stacking context visible rect
        m_element->markAncestorStackingContextVisibleRectDirty();
        m_element->window()
            ->webView()
            ->setNeedsComputeStackingContextProperties();
    }

protected:
    HTMLImageElement* m_element;
};

HTMLImageElement::HTMLImageElement(Document* document)
    : HTMLImageElement(document, document->staticStrings()->m_imgTagName)
{
}

HTMLImageElement::HTMLImageElement(Document* document,
                                   const QualifiedName& qname)
    : HTMLElement(document, qname)
    , m_imageResource(nullptr)
    , m_elementResourceClient(nullptr)
    , m_imageData(nullptr)
    , m_requestErrorType(RequestErrorType::NoError)
{
}

HTMLImageElement::HTMLImageElement(Document* document, uint32_t width)
    : HTMLImageElement(document)
{
    setWidth(width);
}

HTMLImageElement::HTMLImageElement(Document* document, uint32_t width,
                                   uint32_t height)
    : HTMLImageElement(document, width)
{
    setHeight(height);
}

void HTMLImageElement::setSrc(String* src)
{
    setAttribute(starfish()->staticStrings()->m_src, src);
}

String* HTMLImageElement::src()
{
    if (hasAttribute(starfish()->staticStrings()->m_src) != SIZE_MAX) {
        return origin()->urlString();
    } else {
        return String::emptyString;
    }
}

Optional<String*> HTMLImageElement::crossOrigin()
{
    return getAttribute(starfish()->staticStrings()->m_crossorigin);
}

void HTMLImageElement::setCrossOrigin(Optional<String*> crossOrigin)
{
    if (crossOrigin.hasValue()) {
        setAttribute(starfish()->staticStrings()->m_crossorigin,
                     crossOrigin.getValue());
    } else {
        removeAttribute(starfish()->staticStrings()->m_crossorigin);
    }
}

uint32_t HTMLImageElement::width()
{
    uint32_t result = 0;
    String* widthStr =
        getAttributeOrEmpty(starfish()->staticStrings()->m_width);
    String* heightStr =
        getAttributeOrEmpty(starfish()->staticStrings()->m_height);

    if (widthStr->equals(String::emptyString)) {
        if (m_imageData) {
            if (heightStr->equals(String::emptyString)) {
                result = m_imageData->width();
            } else {
                result = String::parseInt(heightStr) *
                         (m_imageData->width() / m_imageData->height());
            }
        }
    } else {
        result = String::parseInt(widthStr);
    }
    return result;
}

void HTMLImageElement::setWidth(uint32_t width)
{
    setAttribute(starfish()->staticStrings()->m_width, String::fromInt(width));
}

uint32_t HTMLImageElement::height()
{
    uint32_t result = 0;
    String* widthStr =
        getAttributeOrEmpty(starfish()->staticStrings()->m_width);
    String* heightStr =
        getAttributeOrEmpty(starfish()->staticStrings()->m_height);

    if (heightStr->equals(String::emptyString)) {
        if (m_imageData) {
            if (widthStr->equals(String::emptyString)) {
                result = m_imageData->height();
            } else {
                result = String::parseInt(widthStr) *
                         (m_imageData->height() / m_imageData->width());
            }
        }
    } else {
        result = String::parseInt(heightStr);
    }
    return result;
}

void HTMLImageElement::setHeight(uint32_t height)
{
    setAttribute(starfish()->staticStrings()->m_height,
                 String::fromInt(height));
}

uint32_t HTMLImageElement::naturalWidth()
{
    if (m_imageData) {
        return m_imageData->width();
    }
    return 0;
}

uint32_t HTMLImageElement::naturalHeight()
{
    if (m_imageData) {
        return m_imageData->height();
    }
    return 0;
}

// The width and height attributes map to the dimension properties as
// presentational hints (HTML 15.4.3), so any author 'width' or 'height',
// 'auto' included, overrides them.
void HTMLImageElement::styleForPresentationAttribute(
    CSSStyleValuePairVectorHolder& cssValues, MatchedStyleRules<>& matchedRules,
    Optional<const MutablePropertyValueList*> cssCustomValues)
{
    HTMLElement::styleForPresentationAttribute(cssValues, matchedRules,
                                               cssCustomValues);

    auto strings = starfish()->staticStrings();
    auto mapDimension = [&](String* value, CSSStyleValuePair::KeyKind key) {
        // Rules for parsing dimension values: anything not starting with a
        // digit is an error, so "-5" and "abc" map to nothing.
        value = value->trim();
        if (value->isEmpty() || !String::isASCIIDigit(value->charAt(0))) {
            return;
        }
        float number = String::parseFloat(value);
        CSSStyleValuePair pair;
        pair.setKeyKind(key);
        if (value->lastIndexOf('%') == value->length() - 1) {
            pair.setPercentageValue(number / 100.f);
        } else {
            pair.setLengthValue(CSSLength(number));
        }
        cssValues.push_back(pair);
    };
    mapDimension(getAttributeOrEmpty(strings->m_width),
                 CSSStyleValuePair::KeyKind::Width);
    mapDimension(getAttributeOrEmpty(strings->m_height),
                 CSSStyleValuePair::KeyKind::Height);
}

// https://html.spec.whatwg.org/multipage/urls-and-fetching.html#cors-settings-attribute
// 0: No CORS, 1: Anonymous (also the invalid value default), 2: Use Credentials
static int corsSettingsState(Optional<String*> value)
{
    if (!value) {
        return 0;
    }
    return value->equalsIgnoreCase("use-credentials") ? 2 : 1;
}

void HTMLImageElement::didAttributeChanged(QualifiedName name,
                                           Optional<String*> old, String* value,
                                           bool attributeCreated,
                                           bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    if (name == starfish()->staticStrings()->m_src &&
        !inHTMLConstructionSite()) {
        // A src change replaces the current request (HTML relevant mutations);
        // the same URL keeps its image, so its decode() still succeeds.
        if (!old || !old->equals(value)) {
            settlePendingDecodes(document(), false);
        }
        if (value->length() && document()->doesParticipateInRendering()) {
            loadImage(value);
        } else {
            unloadImage();
        }
    } else if (name == starfish()->staticStrings()->m_alt && isConnected() &&
               (!old || !old->equals(value))) {
        // Native options draw a synthesized label, so rebuilding the image's
        // own frame would leave the old alternative text on screen.
        for (Optional<Node*> ancestor = parentNode(); ancestor;
             ancestor = ancestor->parentNode()) {
            if (ancestor->isHTMLOptionElement() && ancestor->frame()) {
                ancestor->setNeedsFrameTreeBuild();
                break;
            }
        }
    } else if (name == starfish()->staticStrings()->m_width ||
               name == starfish()->staticStrings()->m_height) {
        setNeedsStyleRecalc();
    } else if (name == starfish()->staticStrings()->m_crossorigin) {
        if (attributeRemoved) {
            removeAttribute(value);
        } else if (attributeCreated || !old->equalsIgnoreCase(value)) {
            if (value->equalsIgnoreCase("use-credentials")) {
                setAttribute(starfish()->staticStrings()->m_crossorigin, value);
            } else {
                setAttribute(starfish()->staticStrings()->m_crossorigin,
                             String::fromUTF8("anonymous"));
            }
        }
        // https://html.spec.whatwg.org/multipage/images.html#relevant-mutations
        // A changed CORS setting refetches the image in the new mode.
        String* srcValue =
            getAttributeOrEmpty(starfish()->staticStrings()->m_src);
        if (corsSettingsState(old) !=
                corsSettingsState(attributeRemoved ? nullptr : value) &&
            srcValue->length() && !inHTMLConstructionSite() &&
            document()->doesParticipateInRendering()) {
            settlePendingDecodes(document(), false);
            loadImage(srcValue);
        }
    }
}

void HTMLImageElement::didNodeAdopted(Document* oldDocument)
{
    HTMLElement::didNodeAdopted(oldDocument);
    // Adoption updates the image data (HTML img adopting steps).
    settlePendingDecodes(oldDocument, false);
    if (document()->doesParticipateInRendering()) {
        Optional<String*> srcStr =
            getAttribute(starfish()->staticStrings()->m_src);
        if (srcStr.hasValue() && srcStr.getValue()->length() > 0) {
            loadImage(srcStr.getValue());
        }
    } else {
        unloadImage();
    }
}

void HTMLImageElement::didNodeInsertedToDocumentTree()
{
    HTMLElement::didNodeInsertedToDocumentTree();
    // Inserting a standalone img is not a relevant mutation in HTML. Start
    // the initial request here only if the parser deferred it.
    auto value = src();
    if (!value->length() || !document()->doesParticipateInRendering()) {
        unloadImage();
    } else if (!m_hasStartedImageRequest) {
        loadImage(value);
    } else if (m_imageData && m_imageData->isAnimatedGIFNativeImageData()) {
        updateFrame(m_imageData->asAnimatedGIFNativeImageData()
                        ->delayUntilNextFrameInMs());
    }
}

void HTMLImageElement::didNodeRemovedFromDocumentTree()
{
    HTMLElement::didNodeRemovedFromDocumentTree();
    // Pause animation while the image is detached.
    stopFrameTimer();
}

void HTMLImageElement::unloadImage()
{
    if (m_imageResource) {
        m_imageResource->cancel();
        m_imageResource = nullptr;
    }
    if (m_elementResourceClient) {
        m_elementResourceClient->cancelDispatchedEventIfExists();
        m_elementResourceClient = nullptr;
    }
    m_imageData = nullptr;
    m_isImageCORSSameOrigin = false;
    stopFrameTimer();
    m_requestErrorType = RequestErrorType::NoError;
    m_hasStartedImageRequest = false;
    if (frame()) {
        setNeedsLayout();
        setNeedsPainting();
    }
}

void HTMLImageElement::loadImage(String* src)
{
    auto resourceURL = new ResourceURL(src, document()->baseURL()->baseURI());
    unloadImage();
    m_hasStartedImageRequest = true;
    if (!document()->contentSecurityPolicy()->allowSource(CSPDirectives::ImgSrc,
                                                          resourceURL)) {
        String* eventType = starfish()->staticStrings()->m_error.localName();
        Event* e =
            new Event(executionContext(), eventType, EventInit(false, false));
        dispatchEventIdleTimeByUA(e);
        return;
    }

    m_imageResource = document()->resourceLoader().fetchImage(resourceURL);
    m_elementResourceClient = new ElementResourceClient(this, m_imageResource);
    m_imageResource->addResourceClient(m_elementResourceClient);
    // Notified after the load or error event is queued, so the decode()
    // promises it settles follow that event, as HTML orders them.
    m_imageResource->addResourceClient(
        new ImageDownloadClient(this, m_imageResource));

    GET_EFFECTIVE_REFERRERPOLICY();
    RequestData* reqData = new RequestData();
    reqData->m_url = m_imageResource->url();
    reqData->m_referrer = new ReferrerURL(document()->documentURI(), policy);
    reqData->m_destination = RequestDestination::Image;

    if (reqData->m_url->isFileURL()) {
        reqData->m_syncLevel = RequestSyncLevel::AlwaysSync;
    } else {
        reqData->m_syncLevel = RequestSyncLevel::NeverSync;
// for pass test cases
#ifdef STARFISH_ENABLE_TEST
        reqData->m_syncLevel = RequestSyncLevel::SyncIfAlreadyLoaded;
#endif
    }

    auto crossOrigin = getAttribute(starfish()->staticStrings()->m_crossorigin);
    if (crossOrigin.hasValue()) {
        reqData->m_mode = RequestMode::CORS;
        reqData->m_credentials =
            crossOrigin.getValue()->equalsIgnoreCase("use-credentials")
                ? RequestCredentials::Include
                : RequestCredentials::SameOrigin;
    } else {
        reqData->m_mode = RequestMode::NoCORS;
    }

    m_imageResource->request(reqData, true);
}

String* HTMLImageElement::referrerPolicy()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_referrerpolicy);
}

void HTMLImageElement::setReferrerPolicy(String* policy)
{
    if (ReferrerURL::isValidPolicy(policy)) {
        setAttribute(starfish()->staticStrings()->m_referrerpolicy, policy);
    }
}

String* HTMLImageElement::nameAttr()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_name);
}

void HTMLImageElement::setNameAttr(String* name)
{
    setAttribute(starfish()->staticStrings()->m_name, name);
}

String* HTMLImageElement::usemap()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_usemap);
}

void HTMLImageElement::setUsemap(String* usemap)
{
    setAttribute(starfish()->staticStrings()->m_usemap, usemap);
}

static ScriptValue encodingError(ExecutionContext* executionContext)
{
    // EncodingError has no legacy code, so it is made by name.
    return (new DOMException(executionContext,
                             String::createASCIIString(
                                 "The source image cannot be decoded."),
                             String::createASCIIString("EncodingError")))
        ->scriptValue();
}

// Settles a decode() promise from a task queued with the delay the load or
// error event's task uses, so it runs after an event queued before it.
static void queueDecodeSettle(HTMLImageElement* element, Promise* promise,
                              bool fulfilled)
{
    struct DecodeSettle : public gc {
        DecodeSettle(Promise* promise, ScriptValue error)
            : promise(promise)
            , error(error)
        {
        }
        Promise* promise;
        ScriptValue error;
    };
    ExecutionContext* executionContext = element->executionContext();
    executionContext->webBase()->timer()->addTimer(
        element->document()
            ->animationExecutor()
            ->transformOpacityAnimationRemainTime(),
        executionContext->globalScope(),
        [](void* data) {
            DecodeSettle* settle = static_cast<DecodeSettle*>(data);
            if (settle->error) {
                settle->promise->reject(settle->error);
            } else {
                settle->promise->fulfill(scriptUndefined());
            }
        },
        new DecodeSettle(promise,
                         fulfilled ? nullptr : encodingError(executionContext)),
        false);
}

// https://html.spec.whatwg.org/multipage/embedded-content.html#dom-img-decode
Promise* HTMLImageElement::decode()
{
    Promise* promise = new Promise(scriptBindingInstance());
    // The src setter starts its fetch at once, so a decode() after it waits on
    // that request now and a later src change rejects it; any other state is
    // read in a microtask, as HTML does, so an adoption right after is seen.
    if (m_imageResource && document()->isFullyActive()) {
        checkDecode(promise);
        return promise;
    }
    struct DecodeCheck : public gc {
        DecodeCheck(HTMLImageElement* element, Promise* promise)
            : element(element)
            , promise(promise)
            , replacedRequestCount(element->m_replacedRequestCount)
        {
        }
        HTMLImageElement* element;
        Promise* promise;
        uint32_t replacedRequestCount;
    };
    enqueueMicrotask(
        scriptBindingInstance(),
        [](void* data) {
            DecodeCheck* check = static_cast<DecodeCheck*>(data);
            HTMLImageElement* element = check->element;
            // The request decode() saw was replaced before this microtask.
            if (check->replacedRequestCount !=
                element->m_replacedRequestCount) {
                check->promise->reject(
                    encodingError(element->executionContext()));
            } else {
                element->checkDecode(check->promise);
            }
        },
        new DecodeCheck(this, promise));
    return promise;
}

void HTMLImageElement::checkDecode(Promise* promise)
{
    Document* doc = document();
    if (doc->isFullyActive() && m_imageResource) {
        doc->pendingImageDecodes().push_back(std::make_pair(this, promise));
    } else if (doc->isFullyActive() && m_imageData && !hasRequestError() &&
               !doc->isBrokenImage(m_imageData)) {
        // Nothing is decoded ahead of time: a decoded bitmap held before the
        // image is painted costs memory, so a loaded image counts as decoded.
        queueDecodeSettle(this, promise, true);
    } else {
        promise->reject(encodingError(executionContext()));
    }
}

// A document that is no longer fully active runs no tasks, so its promises
// are dropped.
void HTMLImageElement::settlePendingDecodes(Document* document, bool fulfilled)
{
    if (!fulfilled) {
        m_replacedRequestCount++;
    }
    auto& pending = document->pendingImageDecodes();
    for (size_t i = 0; i < pending.size();) {
        if (pending[i].first != this) {
            i++;
            continue;
        }
        Promise* promise = pending[i].second;
        pending.erase(i);
        if (document->isFullyActive()) {
            queueDecodeSettle(this, promise, fulfilled);
        }
    }
}

ResourceURL* HTMLImageElement::origin()
{
    if (hasAttribute(starfish()->staticStrings()->m_src) != SIZE_MAX) {
        return new ResourceURL(
            getAttributeOrEmpty(starfish()->staticStrings()->m_src),
            document()->baseURI());
    } else {
        return new ResourceURL(String::emptyString);
    }
}

bool HTMLImageElement::hasRequestError()
{
    return m_requestErrorType != RequestErrorType::NoError;
}

void HTMLImageElement::stopFrameTimer()
{
    if (m_updateFrameTimer) {
        document()->webView()->timer()->removeTimer(m_updateFrameTimer);
        m_updateFrameTimer = 0;
    }
    if (m_updateFrameAnimationFrame) {
        document()->window()->cancelAnimationFrame(m_updateFrameAnimationFrame);
        m_updateFrameAnimationFrame = 0;
    }
}

void HTMLImageElement::updateFrame(uint64_t delayInMs)
{
    stopFrameTimer();
    if (!isConnected()) {
        return;
    }
    m_updateFrameTimer = document()->webView()->timer()->addTimer(
        (unsigned)delayInMs, document()->window(), tickAnimatedGIFFrame, this,
        false);
}

void HTMLImageElement::tickAnimatedGIFFrame(void* data)
{
    HTMLImageElement* imageElement = (HTMLImageElement*)data;
    imageElement->m_updateFrameTimer = 0;
    if (!imageElement->m_imageData || !imageElement->isConnected()) {
        return;
    }

    // Swap the frame from inside "update the rendering" instead of from the
    // timer callback, so the frame that is decoded is the one the rendering
    // pass immediately following it paints. Decoding here would leave the new
    // frame waiting for a rendering pass to be scheduled, which adds a
    // variable delay on top of every frame.
    //
    // The timer stays the wakeup source: keeping a rAF callback registered for
    // the whole animation would make the engine render every vsync even for a
    // GIF that only asks for a frame every 100ms.
    imageElement->m_updateFrameAnimationFrame =
        imageElement->document()->window()->requestAnimationFrame(
            advanceAnimatedGIFFrame, imageElement);
}

void HTMLImageElement::advanceAnimatedGIFFrame(void* data)
{
    HTMLImageElement* imageElement = (HTMLImageElement*)data;
    imageElement->m_updateFrameAnimationFrame = 0;
    if (!imageElement->m_imageData || !imageElement->isConnected()) {
        return;
    }

    AnimatedGIFNativeImageData* gifData =
        imageElement->m_imageData->asAnimatedGIFNativeImageData();

    // The data owns the animation clock and catches up on its own when this
    // tick is late, so all that is left here is to paint what it produced and
    // to wake up again when the frame after it falls due.
    auto result = gifData->prepareNextFrame();
    if (result == AnimatedGIFNativeImageData::FrameUpdateResult::Finished) {
        return;
    }

    if (result == AnimatedGIFNativeImageData::FrameUpdateResult::Updated &&
        imageElement->frame()) {
        imageElement->setNeedsPainting();
    }

    imageElement->updateFrame(gifData->delayUntilNextFrameInMs());
}
} // namespace Starfish
