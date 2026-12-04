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
#include "core/dom/Event.h"
#include "core/dom/HTMLBaseElement.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/canvas/image/ImageDecoder.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/extra/MimeType.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/Traverse.h"
#include "core/dom/svg/SVGSVGElement.h"
#include "core/layout/svg/FrameSVGSVGBox.h"
#include "core/page/BrowsingContext.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/modules/canvas/image/CompressedNativeImageData.h"
#include "core/modules/canvas/image/AnimatedGIFNativeImageData.h"
#include "core/modules/canvas/image/SVGNativeImageData.h"
#include "platform/loader/ImageResource.h"
#include "platform/loader/ResourceLoader.h"
#include "platform/file/PlatformFile.h"

namespace Starfish {

Optional<ImageResource*> ImageResource::prepareForElement(Element* element,
                                                          String* src)
{
    auto* document = element->document();
    auto* url = new ResourceURL(src, document->baseURL()->baseURI());
    if (!document->contentSecurityPolicy()->allowSource(CSPDirectives::ImgSrc,
                                                        url)) {
        auto* event = new Event(element->executionContext(),
                                document->staticStrings()->m_error.localName(),
                                EventInit(false, false));
        element->dispatchEventIdleTimeByUA(event);
        return {};
    }
    return document->resourceLoader().fetchImage(url);
}

void ImageResource::requestForElement(Element* element)
{
    auto* document = element->document();
    ReferrerPolicy policy = document->referrerPolicy();
    Optional<String*> crossOrigin;
    if (element->isHTMLImageElement()) {
        auto* strings = document->staticStrings();
        auto referrer = element->getAttribute(strings->m_referrerpolicy);
        if (referrer) {
            policy = ReferrerURL::policyFromString(referrer.value());
        }
        crossOrigin = element->getAttribute(strings->m_crossorigin);
    }
    RequestData* reqData = new RequestData();
    reqData->m_url = url();
    reqData->m_referrer = new ReferrerURL(document->documentURI(), policy);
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

    if (crossOrigin.hasValue()) {
        reqData->m_mode = RequestMode::CORS;
        reqData->m_credentials =
            crossOrigin.getValue()->equalsIgnoreCase("use-credentials")
                ? RequestCredentials::Include
                : RequestCredentials::SameOrigin;
    } else {
        reqData->m_mode = RequestMode::NoCORS;
    }

    request(reqData, true);
}

class MockHTMLIFrameElement : public HTMLIFrameElement {
public:
    MockHTMLIFrameElement(Document* document, ImageResource* resource)
        : HTMLIFrameElement(
              document, document->starfish()->staticStrings()->m_iframeTagName)
        , m_resource(resource)
    {
    }

    void* operator new(size_t size)
    {
        STARFISH_ASSERT(size == sizeof(MockHTMLIFrameElement));
        bool& typeInited = GCDescriptorCache<MockHTMLIFrameElement>::inited;
        GC_descr& descr = GCDescriptorCache<MockHTMLIFrameElement>::descr;
        if (!typeInited) {
            GC_word desc[GC_BITMAP_SIZE(MockHTMLIFrameElement)] = { 0 };
            GC_set_bit(desc, GC_WORD_OFFSET(MockHTMLIFrameElement, m_resource));
            HTMLIFrameElement::fillGCDescriptor(desc);
            descr =
                GC_make_descriptor(desc, GC_WORD_LEN(MockHTMLIFrameElement));
            typeInited = true;
        }
        return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
    }
    void* operator new[](size_t size) = delete;

protected:
    virtual void childBrowsingContextLoaded()
    {
        HTMLIFrameElement::childBrowsingContextLoaded();

        Node* bodyNode =
            Traverse::findDescendant(contentDocument(), [](Node* n) -> bool {
                if (n->isHTMLBodyElement()) {
                    return true;
                }
                return false;
            });

        // Make sure the body element's margin doesn't affect the svg layout.
        // The margin come from the user agent style sheet.
        bodyNode->asElement()->setAttribute(
            starfish()->staticStrings()->m_style,
            String::createASCIIString("margin: 0px"));

        Node* svgNode =
            Traverse::findDescendant(contentDocument(), [](Node* n) -> bool {
                if (n->isSVGSVGElement()) {
                    return true;
                }
                return false;
            });

        if (svgNode) {
            m_browsingContext->layoutIfNeeded();
            SVGSVGElement* svg = svgNode->asSVGSVGElement();
            if (!svg->frame()) {
                m_resource->didLoadFailed();
                return;
            }
            FrameSVGSVGBox* svgBox = (FrameSVGSVGBox*)svg->frame();

            size_t w = svgBox->width().ceil();
            size_t h = svgBox->height().ceil();
            NativeImageData* imageData =
                SVGNativeImageData::create(w, h, svgBox);
            STARFISH_ASSERT(imageData != nullptr);
            imageData->clear();

            m_resource->m_imageData = imageData;
            m_resource->m_mockFrameForSVGDocument = nullptr;
            m_resource->m_imageData->setPreserveAspectRatioAlign(
                svg->preserveAspectRatioAlign());
            m_resource->m_imageData->setPreserveAspectRatioMeetOrSlice(
                svg->preserveAspectRatioMeetOrSlice());
            m_resource->Resource::didLoadFinished();
        } else {
            m_resource->didLoadFailed();
        }
        m_browsingContext->dispose();
    }

    ImageResource* m_resource;
};

UTF8String ImageResource::cacheKey()
{
    std::string key = url()->urlString()->toUTF8NonGCString();
    // A URL never starts with a control character.
    if (m_isCORSRequest) {
        key.insert(0, 1, m_isCredentialedCORSRequest ? '\x02' : '\x01');
    }
    return UTF8String(key.data(), key.length());
}

void ImageResource::didLoadFinished()
{
    if (!m_resourceRequest) {
        Resource::didLoadFailed();
        return;
    }
    // Decided from the final response, after redirects, so later changes to
    // the element's src or base URL cannot change it.
    m_isCORSSameOrigin = m_resourceRequest->isCORSSameOrigin();

    bool isSVG = false;
    auto m = MimeType::parseFromString(m_resourceRequest->responseMimeType());
    isSVG = m.subtype()->contains("svg", false);
    uint32_t needsDownScaleImageResourceLargerThan =
        m_resourceRequest->executionContext()
            ->document()
            ->webView()
            ->needsDownScaleImageResourceLargerThan();
    float devicePixelRatio = m_resourceRequest->executionContext()
                                 ->document()
                                 ->webView()
                                 ->screenInfo()
                                 .devicePixelRatio;
    if (!isSVG) {
        isSVG = url()->urlString()->endsWith(".svg", false);
    }

    if (isSVG) {
        TextConverter* converter = new TextConverter(
            m_resourceRequest->responseMimeType(),
            m_resourceRequest->executionContext()->characterSet(),
            m_resourceRequest->response().data(),
            m_resourceRequest->response().size());
        String* resposeText =
            converter->convert(m_resourceRequest->response().data(),
                               m_resourceRequest->response().size(), true);

        // TODO enhance this heuristic algorithm
        String* testText = resposeText->substring(
            0, resposeText->length() > 128 ? 128 : resposeText->length());
        if (testText->contains("<svg") || testText->startsWith("<?xml")) {
            auto resposeTextUTF8 = resposeText->toUTF8NonGCString();
            auto dataURI =
                Base64Utils::encodeBase64HTMLDataURI(resposeTextUTF8, "svg");
            m_mockFrameForSVGDocument =
                new MockHTMLIFrameElement(loader()->document(), this);
            m_mockFrameForSVGDocument->navigate(
                new ResourceURL(
                    String::fromUTF8(dataURI.data(), dataURI.length())),
                HistoryManagerAction::Add,
                new ReferrerURL(loader()->document()->documentURI()),
                CustomHTMLIFrameElementType::SVG);
            m_imageData = nullptr;
            return;
        }
    }

#if defined(STARFISH_ENABLE_MULTI_THREAD_IMAGE_DECODING)
    // Background decoding produces pixels ahead of painting, which headless
    // never does; it decodes only the header below.
    if (!m_resourceRequest->executionContext()->starfish()->isHeadless() &&
        !m_resourceRequest->isSync() &&
        m_resourceRequest->executionContext()->hasDocument()) {
        bool insertedToActiveSet = false;
        if (!m_resourceRequest->executionContext()
                 ->document()
                 ->webView()
                 ->areThereMoreThanThreeImageURLsInRenderingSet()) {
            m_resourceRequest->executionContext()
                ->document()
                ->webView()
                ->putURLIntoActiveImageURLsInRenderingSet(
                    url()->urlString()->toUTF8NonGCString());
            insertedToActiveSet = true;
        }

        if (insertedToActiveSet ||
            m_resourceRequest->executionContext()
                ->document()
                ->webView()
                ->isThereURLInActiveImageURLsInRenderingSet(
                    url()->urlString()->toUTF8NonGCString())) {
            struct ImageDecodeData : public gc {
                ResponseBody responseData;
                ImageResource* imageResource;
                ImageDecoder::DecodeResult decodeResult;
                MessageLoop* messageLoop;
                GlobalScope* globalScope;
                uint32_t needsDownScaleImageResourceLargerThan;
                float devicePixelRatio;
            };

            ImageDecodeData* d = new ImageDecodeData();
            d->imageResource = this;
            d->responseData = std::move(m_resourceRequest->response());
            d->messageLoop = m_resourceRequest->webBase()->messageLoop();
            d->globalScope =
                m_resourceRequest->executionContext()->globalScope();
            d->needsDownScaleImageResourceLargerThan =
                needsDownScaleImageResourceLargerThan;
            d->devicePixelRatio = devicePixelRatio;
            m_pendingDecodeData = d;

            m_resourceRequest->executionContext()
                ->document()
                ->webView()
                ->imageDecodeThreadPool()
                ->addWork(
                    m_resourceRequest->executionContext(),
                    [](void* data) -> void* {
                        STARFISH_ASSERT(data != nullptr);
                        ImageDecodeData* d = (ImageDecodeData*)data;

                        ImageDecoder id(
                            d->responseData,
                            d->needsDownScaleImageResourceLargerThan,
                            d->devicePixelRatio);
                        d->decodeResult = id.decode();
                        if (d->decodeResult.m_isAnimatedGIF) {
                            free(d->decodeResult.m_buffer);
                        }
                        d->messageLoop->addIdlerWithNoGCRootingInOtherThread(
                            d->globalScope,
                            [](size_t handle, void* data) {
                                STARFISH_ASSERT(data != nullptr);
                                ImageDecodeData* d = (ImageDecodeData*)data;
                                ResponseBody buffer =
                                    std::move(d->responseData);

                                if (d->decodeResult.m_isSuccessful) {
                                    if (d->decodeResult.m_isAnimatedGIF) {
                                        d->imageResource->m_imageData =
                                            AnimatedGIFNativeImageData::create(
                                                buffer,
                                                d->imageResource->url()
                                                    ->urlString()
                                                    ->toUTF8NonGCString(),
                                                d->needsDownScaleImageResourceLargerThan,
                                                d->devicePixelRatio,
                                                d->decodeResult.m_width,
                                                d->decodeResult.m_height,
                                                d->decodeResult.m_stride);
                                    } else {
                                        d->imageResource->m_imageData =
                                            CompressedNativeImageData::create(
                                                buffer,
                                                d->imageResource->url()
                                                    ->urlString()
                                                    ->toUTF8NonGCString(),
                                                d->needsDownScaleImageResourceLargerThan,
                                                d->devicePixelRatio,
                                                d->decodeResult.m_buffer,
                                                d->decodeResult.m_width,
                                                d->decodeResult.m_height,
                                                d->decodeResult.m_stride);
                                    }
                                    d->imageResource
                                        ->Resource::didLoadFinished();
                                } else if (buffer.size()) {
                                    d->imageResource->m_imageData =
                                        CompressedNativeImageData::create(
                                            buffer,
                                            d->imageResource->url()
                                                ->urlString()
                                                ->toUTF8NonGCString(),
                                            d->needsDownScaleImageResourceLargerThan,
                                            d->devicePixelRatio);
                                    if (!d->imageResource->m_imageData) {
                                        d->imageResource->m_pendingDecodeData =
                                            nullptr;
                                        d->imageResource
                                            ->Resource::didLoadFailed();
                                        d->~ImageDecodeData();
                                        GC_FREE(d);
                                        return;
                                    }
                                    d->imageResource
                                        ->Resource::didLoadFinished();
                                } else {
                                    d->imageResource->Resource::didLoadFailed();
                                }
                                d->imageResource->m_pendingDecodeData = nullptr;
                                d->~ImageDecodeData();
                                GC_FREE(d);
                            },
                            d);

                        return nullptr;
                    },
                    d);

            return;
        }
    }
#endif

    if (m_resourceRequest->response().size() != 0) {
        // Without painting no frame is ever shown, and detecting animation
        // decodes the first frame and walks the rest; headless keeps the GIF
        // as a size-only image.
        bool isAnimatedGIF =
            !m_resourceRequest->executionContext()->starfish()->isHeadless() &&
            ImageDecoder::isAnimatedGIF(m_resourceRequest->response());
        if (isAnimatedGIF) {
            // use devicePixelRatio 1 for AnimatedGIF
            // since It may have a lots of frame what we have to decode
            ImageDecoder id(m_resourceRequest->response(),
                            needsDownScaleImageResourceLargerThan,
                            devicePixelRatio);
            auto result = id.decodeJustImageSize();
            m_imageData = AnimatedGIFNativeImageData::create(
                m_resourceRequest->response(),
                url()->urlString()->toUTF8NonGCString(),
                needsDownScaleImageResourceLargerThan, devicePixelRatio,
                result.m_width, result.m_height, result.m_stride);
        } else {
            m_imageData = CompressedNativeImageData::create(
                m_resourceRequest->response(),
                url()->urlString()->toUTF8NonGCString(),
                needsDownScaleImageResourceLargerThan, devicePixelRatio);
        }
    }

    if (!m_imageData) {
        Resource::didLoadFailed();
        return;
    }
    Resource::didLoadFinished();
}
} // namespace Starfish
