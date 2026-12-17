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
#include "core/dom/ExecutionContext.h"
#include "core/page/BrowsingContext.h"
#include "core/dom/DOMException.h"
#include "core/dom/ProgressEvent.h"
#include "core/fileapi/Blob.h"
#include "core/extra/MimeType.h"
#include "core/xml/XMLHttpRequest.h"
#include "binding/generated/BlobOrBufferSourceOrFormDataOrURLSearchParamsOrUSVStringUnion.h"
#include "core/util/TextConverter.h"
#include "core/util/URLSearchParams.h"
#include "core/xml/FormData.h"
#include <EscargotPublic.h>
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/dom/WebOrigin.h"
#include "core/modules/worker/WorkerGlobalScope.h"
#include "core/fetch/Body.h"
#include "core/fetch/FetchUtils.h"
#include "core/fetch/Headers.h"
#include "core/fetch/Response.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "platform/network/http/HTTPStatus.h"
#include "platform/loader/ResourceLoader.h"
#include "core/modules/worker/WorkerDummyClass.h"

#if defined(STARFISH_WEBWORKER_NOT_HOST)
#include "core/dom/Document.h"
#include "core/dom/DOMParser.h"
#endif

namespace Starfish {

DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, loadstart);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, progress);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, abort);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, error);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, load);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, timeout);
DEFINE_EVENT_LISTENER(XMLHttpRequestEventTarget, loadend);

ExecutionContext* XMLHttpRequestEventTarget::executionContext() const
{
    return m_executionContext;
}

class XMLHttpRequestResourceRequestClient : public ResourceRequestClient {
public:
    XMLHttpRequestResourceRequestClient(XMLHttpRequest* xhr)
        : m_xhr(xhr)
    {
    }
    void onProgressEvent(ResourceRequest* request, bool isExplicitAction)
    {
        String* eventName = String::emptyString;
        ProgressState progState = request->progressState();
        if (progState == ProgressState::Progress) {
            // If the synchronous flag is set, don't fire this progress event,
            // nor for a response that already failed.
            if (request->isSync() ||
                (request->isError() &&
                 request->readyState() != ReadyState::Done)) {
                return;
            }
            eventName =
                request->starfish()->staticStrings()->m_progress.localName();
        } else if (progState == ProgressState::InError) {
            eventName =
                request->starfish()->staticStrings()->m_error.localName();
            if (!m_xhr->m_resourceRequest->url()->isFileURL() &&
                !m_xhr->m_resourceRequest->url()->isDataURL() &&
                request->isSync()) {
                throw new DOMException(m_xhr->executionContext(),
                                       DOMException::NETWORK_ERR,
                                       "NetworkError");
            }
        } else if (progState == ProgressState::Abort) {
            if (isExplicitAction) {
                return;
            }
            eventName =
                request->starfish()->staticStrings()->m_abort.localName();
        } else if (progState == ProgressState::TimeOut) {
            eventName =
                request->starfish()->staticStrings()->m_timeout.localName();
        } else if (progState == ProgressState::Load) {
            eventName =
                request->starfish()->staticStrings()->m_load.localName();
        } else if (progState == ProgressState::LoadEnd) {
            eventName =
                request->starfish()->staticStrings()->m_loadend.localName();
        } else if (progState == ProgressState::LoadStart) {
            // If the synchronous flag is set, don't fire this progress event.
            if (request->isSync()) {
                return;
            }
            eventName =
                request->starfish()->staticStrings()->m_loadstart.localName();
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }

        ProgressEvent* pe =
            new ProgressEvent(m_xhr->executionContext(), eventName);
        pe->setLengthComputable(request->total() > 0);
        pe->setLoaded(request->loaded());
        pe->setTotal(request->total());
        m_xhr->EventTarget::dispatchEventByUA(m_xhr, pe);

        // TODO: Dispatch progress events on the XMLHttpRequestUpload object
        // according to the spec. (https://xhr.spec.whatwg.org/)
        if (m_xhr->upload()) {
            m_xhr->EventTarget::dispatchEventByUA(m_xhr->upload(), pe);
        }
    }

    void onReadyStateChange(ResourceRequest* request, bool fromExplicit)
    {
        if (fromExplicit) {
            if (request->readyState() == ReadyState::HeadersReceived) {
                // A blocked redirect makes the response a network error, so
                // nothing of the target reaches script.
                // https://fetch.spec.whatwg.org/#main-fetch
                if (!request->redirectAllowedByConnectSrc()) {
                    request->failWithNetworkError();
                }
            } else if (request->readyState() == ReadyState::Loading ||
                       request->readyState() == ReadyState::Done) {
                if (!request->isError()) {
                    bool isDone = request->readyState() == ReadyState::Done;
                    auto mimeType =
                        MimeType::parseFromString(request->responseMimeType());
                    auto mimeString = request->responseMimeType();
                    if (m_xhr->m_overrideMimeType != nullptr) {
                        mimeType = MimeType::parseFromString(
                            m_xhr->m_overrideMimeType);
                        mimeString = m_xhr->m_overrideMimeType;
                    }
                    if (m_xhr->m_responseType ==
                            XMLHttpRequestResponseType::Document ||
                        (mimeType.subtype()->contains("xml") &&
                         m_xhr->m_responseType ==
                             XMLHttpRequestResponseType::Empty)) {
                        // responseText stays the text response whatever the
                        // MIME type. A worker has no document response.
                        // https://xhr.spec.whatwg.org/#text-response
                        if (m_xhr->m_responseType ==
                            XMLHttpRequestResponseType::Empty) {
                            m_xhr->updateResponseText(isDone);
                        }
                        if (m_xhr->executionContext()->hasWorkerGlobalScope()) {
                            m_xhr->m_responseXML = nullptr;
                        } else if (isDone) {
                            // The document is created once, from the whole
                            // body; until DONE responseXML is null.
                            // https://xhr.spec.whatwg.org/#the-responsexml-attribute
                            DOMParser* parser = new DOMParser(
                                m_xhr->executionContext()->document());
                            String* mimeTypeString =
                                mimeType.stringWithoutParameter();
                            try {
                                m_xhr->m_responseXML = parser->parseFromString(
                                    String::fromUTF8(
                                        m_xhr->m_resourceRequest->response()
                                            .data(),
                                        m_xhr->m_resourceRequest->response()
                                            .size()),
                                    mimeTypeString);
                            } catch (DOMException* e) {
                                StringBuilder b;
                                b.appendString("Unsupported type ");
                                b.appendString(mimeTypeString);
                                String* errorMessage = b.finalize();

                                STARFISH_LOG_ERROR(
                                    "failed to parse resonse on "
                                    "XMLHttpRequest(%s)",
                                    errorMessage->toUTF8NonGCString().data());

                                m_xhr->m_responseXML = parser->parseFromString(
                                    errorMessage,
                                    String::fromUTF8("text/html"));
                            }
                            if (!m_xhr->m_responseXML->isXMLDocument()) {
                                m_xhr->m_responseXML = nullptr;
                            }
                        }
                        if (isDone) {
                            m_xhr->m_resourceRequest->response().clear();
                            m_xhr->m_resourceRequest->response()
                                .shrink_to_fit();
                        }
                    } else if (m_xhr->m_responseType ==
                               XMLHttpRequestResponseType::Json) {
                        // Per XHR spec, response is null until DONE for json.
                        if (request->readyState() == ReadyState::Done) {
                            TextConverter cvt(
                                mimeString, String::fromUTF8("UTF-8"),
                                m_xhr->m_resourceRequest->response().data(),
                                m_xhr->m_resourceRequest->response().size());
                            String* text = cvt.convert(
                                m_xhr->m_resourceRequest->response().data(),
                                m_xhr->m_resourceRequest->response().size(),
                                true);

                            m_xhr->m_responseJsonObject =
                                parseJSONStringToScriptValueOrNull(
                                    m_xhr->scriptBindingInstance(), text);
                            m_xhr->m_resourceRequest->response().clear();
                            m_xhr->m_resourceRequest->response()
                                .shrink_to_fit();
                        }
                    } else if (m_xhr->m_responseType ==
                                   XMLHttpRequestResponseType::Empty ||
                               m_xhr->m_responseType ==
                                   XMLHttpRequestResponseType::Text) {
                        m_xhr->updateResponseText(isDone);
                        if (isDone) {
                            m_xhr->m_resourceRequest->response().clear();
                            m_xhr->m_resourceRequest->response()
                                .shrink_to_fit();
                        }
                    } else if (m_xhr->m_responseType ==
                               XMLHttpRequestResponseType::Blob) {
                        // Per XHR spec, response is null until DONE for blob.
                        if (request->readyState() == ReadyState::Done) {
                            void* buffer = malloc(
                                m_xhr->m_resourceRequest->response().size());
                            STARFISH_RELEASE_ASSERT(buffer != nullptr);
                            memcpy(buffer,
                                   m_xhr->m_resourceRequest->response().data(),
                                   m_xhr->m_resourceRequest->response().size());
                            m_xhr->m_responseBlob = new ::Starfish::Blob(
                                m_xhr->executionContext(),
                                m_xhr->m_resourceRequest->response().size(),
                                mimeString, buffer, false, false, true);
                            m_xhr->m_resourceRequest->response().clear();
                            m_xhr->m_resourceRequest->response()
                                .shrink_to_fit();
                        }
                    } else if (m_xhr->m_responseType ==
                               XMLHttpRequestResponseType::ArrayBuffer) {
                        // Per XHR spec, response is null until DONE for
                        // arraybuffer.
                        if (request->readyState() == ReadyState::Done) {
                            auto scriptArrayBuffer =
                                createScriptArrayBufferAdoptingVector(
                                    m_xhr->scriptBindingInstance(),
                                    std::move(
                                        m_xhr->m_resourceRequest->response()));
                            m_xhr->m_responseArrayBuffer =
                                createScriptValue(scriptArrayBuffer);
                            m_xhr->m_resourceRequest->response().clear();
                            m_xhr->m_resourceRequest->response()
                                .shrink_to_fit();
                        }
                    } else {
                        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
                    }
                } else {
                    // A network error has no body to decode.
                    m_xhr->m_responseText = String::emptyString;
                    m_xhr->m_responseTextStale = false;
                }
            }

            // A synchronous request fires readystatechange for DONE only, and
            // a failed one goes straight to DONE; a failed synchronous one
            // throws without firing it.
            // https://xhr.spec.whatwg.org/#the-send()-method
            // https://xhr.spec.whatwg.org/#request-error-steps
            if ((request->isSync() || request->isError()) &&
                (request->readyState() == ReadyState::HeadersReceived ||
                 request->readyState() == ReadyState::Loading)) {
                return;
            }
            if (request->isSync() && request->isError() &&
                request->readyState() == ReadyState::Done &&
                !request->url()->isFileURL() && !request->url()->isDataURL()) {
                return;
            }
            String* eventType = request->starfish()
                                    ->staticStrings()
                                    ->m_readystatechange.localName();
            Event* e = new Event(m_xhr->executionContext(), eventType,
                                 EventInit(true, true));
            m_xhr->EventTarget::dispatchEventByUA(m_xhr, e);
        }
    }

    XMLHttpRequest* m_xhr;
};

bool XMLHttpRequestUpload::hasEventListeners() const
{
    return m_eventListeners.size() > 0 ? true : false;
}

XMLHttpRequest::XMLHttpRequest(ExecutionContext* executionContext)
    : XMLHttpRequestEventTarget(executionContext)
    , m_resourceRequest(new ResourceRequest(executionContext))
    , m_withCredentials(false)
    , m_upload(new XMLHttpRequestUpload(executionContext))
{
    /*
    GC_REGISTER_FINALIZER_NO_ORDER(this, [] (void* obj, void* cd) {
        STARFISH_LOG_INFO("XMLHttpRequest::~XMLHttpRequest");
    }, NULL, NULL, NULL);
    */
    m_overrideMimeType = nullptr;
    m_responseType = XMLHttpRequestResponseType::Empty;
    initResponseData();
    m_resourceRequest->addResourceRequestClient(
        new XMLHttpRequestResourceRequestClient(this));
}

void XMLHttpRequest::initResponseData()
{
    m_responseText = String::emptyString;
    m_responseTextStale = false;
    m_responseJsonObject = scriptNull();
    m_responseBlob = nullptr;
    m_responseArrayBuffer = scriptNull();
    m_responseXML = nullptr;
}

String* XMLHttpRequest::decodeResponseText() const
{
    String* mimeString = m_overrideMimeType
                             ? m_overrideMimeType
                             : m_resourceRequest->responseMimeType();
    const ResponseBody& body = m_resourceRequest->response();
    TextConverter textConverter(mimeString, String::fromUTF8("UTF-8"),
                                body.data(), body.size());
    return textConverter.convert(body.data(), body.size(), true);
}

// Decoding the whole body again for every chunk takes time quadratic in its
// size, so while LOADING the text is decoded only when responseText is read.
// https://xhr.spec.whatwg.org/#the-responsetext-attribute
void XMLHttpRequest::updateResponseText(bool isDone)
{
    if (isDone) {
        m_responseText = decodeResponseText();
    }
    m_responseTextStale = !isDone;
}

void XMLHttpRequest::send(const XMLHttpRequestBodyInit& body)
{
    // If state is not opened, then throw an "InvalidStateError" DOMException.
    // If the send() flag is set, then throw an "InvalidStateError"
    // DOMException.
    if (m_resourceRequest->readyState() != ReadyState::Opened ||
        m_resourceRequest->m_didSend) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }

    if (!executionContext()->contentSecurityPolicy()->allowSource(
            CSPDirectives::ConnectSrc, m_resourceRequest->url())) {
        ProgressEvent* pe =
            new ProgressEvent(executionContext(), executionContext()
                                                      ->starfish()
                                                      ->staticStrings()
                                                      ->m_error.localName());
        dispatchEventIdleTimeByUA(pe);
        return;
    }

    String* text = String::emptyString;
    String* contentType = String::emptyString;
    if (!m_resourceRequest->method()->equals("GET") &&
        !m_resourceRequest->method()->equals("HEAD")) {
        // XHR uses Fetch's BodyInit extraction to select both the bytes and
        // their default media type. BufferSource has no inferred media type.
        if (body.isUSVStringValue()) {
            text = scalarValueString(body.getUSVStringValue());
            contentType = String::fromUTF8("text/plain;charset=UTF-8");
        } else if (body.isURLSearchParamsValue()) {
            text = body.getURLSearchParamsValue()->toString();
            contentType = String::fromUTF8(
                "application/x-www-form-urlencoded;charset=UTF-8");
        } else if (body.isFormDataValue()) {
            contentType = FormSubmitData::encodeMultipart(
                body.getFormDataValue()->entries(),
                m_resourceRequest->m_binaryBody);
            m_resourceRequest->m_hasBinaryBody = true;
        } else if (body.isBlobValue()) {
            auto* blob = body.getBlobValue();
            m_resourceRequest->setBinaryRequestBody(
                static_cast<const char*>(blob->data()), blob->size());
            contentType = blob->type();
        } else if (body.isArrayBufferViewOrArrayBufferValue()) {
            auto source = body.getArrayBufferViewOrArrayBufferValue();
            if (source.isArrayBufferValue()) {
                auto* buffer = source.getArrayBufferValue();
                m_resourceRequest->setBinaryRequestBody(
                    reinterpret_cast<const char*>(buffer->rawBuffer()),
                    buffer->byteLength());
            } else {
                auto* view = source.getArrayBufferViewValue();
                m_resourceRequest->setBinaryRequestBody(
                    reinterpret_cast<const char*>(view->rawBuffer()),
                    view->byteLength());
            }
        }
    }
    if (!contentType->isEmpty() &&
        !m_resourceRequest->m_requestHeaders->httpHeaderMap()
             ->containsIgnoringCase(HTTPHeaderMap::kContentType)) {
        m_resourceRequest->setRequestHeader(String::fromUTF8("Content-Type"),
                                            contentType);
    }
#if defined(STARFISH_ENABLE_CDP)
    ResourceURL* url = m_resourceRequest->url();
    m_resourceRequest->m_observeDocumentXHR =
        executionContext()->hasDocument() && !m_resourceRequest->isSync() &&
        (m_resourceRequest->method()->equals("POST") ||
         m_resourceRequest->method()->equals("GET")) &&
        url->isHTTPFamilyURL() && m_resourceRequest->isSameOriginRequest() &&
        url->username()->isEmpty() && url->password()->isEmpty();
#endif
    m_resourceRequest->send(text, false);
}

DEFINE_EVENT_LISTENER(XMLHttpRequest, readystatechange);

// https://webidl.spec.whatwg.org/#es-ByteString
// The bindings convert a ByteString like a DOMString, so the code unit check
// is made here, ahead of any step of the called method.
static void throwIfNotByteString(ExecutionContext* context, String* string)
{
    for (size_t i = 0; i < string->length(); i++) {
        if (string->charAt(i) > 0xFF) {
            throw new DOMException(context, DOMException::SCRIPT_TYPE_ERR,
                                   "The string has a character above U+00FF.");
        }
    }
}

void XMLHttpRequest::open(String* method, String* url)
{
    open(method, url, true, nullptr, nullptr);
}

void XMLHttpRequest::open(String* method, String* url, bool async,
                          Optional<String*> userName,
                          Optional<String*> password)
{
    throwIfNotByteString(executionContext(), method);

    // FIXME : https://xhr.spec.whatwg.org/#the-open()-method
    if (!HeadersData::isValidHTTPToken(method)) {
        throw new DOMException(executionContext(), DOMException::SYNTAX_ERR,
                               "SYNTAX_ERR");
    }

    if (FetchUtils::isForbiddenMethod(method)) {
        throw new DOMException(executionContext(), DOMException::SECURITY_ERR,
                               "SECURITY_ERR");
    }

    if (!async && m_resourceRequest->timeout() != 0) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_ACCESS_ERR,
                               "InvalidAccessError");
    }

    String* nomalizedMethod = FetchUtils::normalizeMethod(method);

    // FIXME : According to the specification, a new request must be initialized
    // in the send method.
    RequestData* reqData = new RequestData();
    reqData->m_method = nomalizedMethod;
    reqData->m_url =
        new ResourceURL(url, executionContext()->baseURL()->baseURI());
    reqData->m_unsafeRequestFlag = true;
    auto policy = ReferrerPolicy::Empty;
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    if (executionContext()->hasDocument()) {
        policy = executionContext()->document()->referrerPolicy();
    }
#endif
    reqData->m_referrer =
        new ReferrerURL(executionContext()->documentURI(), policy);

    reqData->m_destination = RequestDestination::Empty;
    reqData->m_mode = RequestMode::CORS;
    reqData->m_useCorsPreflightFlag = m_upload->hasEventListeners();
    if (async) {
        reqData->m_syncLevel = RequestSyncLevel::NeverSync;
    } else {
        reqData->m_syncLevel = RequestSyncLevel::AlwaysSync;
    }

    // https://xhr.spec.whatwg.org/#the-open()-method step 9: a non-null
    // argument, even an empty one, replaces that part of the URL.
    if (userName) {
        reqData->m_url = reqData->m_url->setUsername(userName.value());
    }
    if (password) {
        reqData->m_url = reqData->m_url->setPassword(password.value());
    }
    if (m_withCredentials) {
        reqData->m_credentials = RequestCredentials::Include;
    } else {
        reqData->m_credentials = RequestCredentials::SameOrigin;
    }

    m_resourceRequest->open(reqData, new HeadersData());

    initResponseData();
}

void XMLHttpRequest::abort()
{
    m_resourceRequest->abort();
    initResponseData();
}

void XMLHttpRequest::setResponseType(XMLHttpRequestResponseType type)
{
    // Outside a Window there is no document to parse a response into.
    // https://xhr.spec.whatwg.org/#the-responsetype-attribute
    if (type == XMLHttpRequestResponseType::Document &&
        executionContext()->hasWorkerGlobalScope()) {
        return;
    }
    // If the state is LOADING or DONE, throw an "InvalidStateError" exception.
    if (m_resourceRequest->readyState() == ReadyState::Loading ||
        m_resourceRequest->readyState() == ReadyState::Done) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "The response type cannot be set if the object's state is LOADING "
            "or DONE.");
    }
    // If the JavaScript global environment is a document environment and the
    // synchronous flag is set, throw an "InvalidAccessError" exception.
    if (executionContext()->hasDocument() &&
        m_resourceRequest->readyState() != ReadyState::Unset &&
        m_resourceRequest->isSync()) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_ACCESS_ERR,
            "Failed to set the 'responseType' property on 'XMLHttpRequest': "
            "The response type cannot be changed for synchronous requests made "
            "from a document.");
    }
    // Set the responseType attribute's value to the given value.
    m_responseType = type;
}

void XMLHttpRequest::setResponseType(String* typeStr)
{
    XMLHttpRequestResponseType type = XMLHttpRequestResponseType::Empty;

    if (typeStr->equals("arraybuffer")) {
        type = XMLHttpRequestResponseType::ArrayBuffer;
    } else if (typeStr->equals("blob")) {
        type = XMLHttpRequestResponseType::Blob;
    } else if (typeStr->equals("document")) {
        type = XMLHttpRequestResponseType::Document;
    } else if (typeStr->equals("json")) {
        type = XMLHttpRequestResponseType::Json;
    } else if (typeStr->equals("text")) {
        type = XMLHttpRequestResponseType::Text;
    } else if (!typeStr->isEmpty()) {
        // Web IDL ignores an assignment of a value outside the enumeration.
        // https://webidl.spec.whatwg.org/#js-enumeration
        return;
    }

    setResponseType(type);
}

XMLHttpRequestResponseType XMLHttpRequest::responseTypeValue() const
{
    return m_responseType;
}

String* XMLHttpRequest::responseType() const
{
    switch (m_responseType) {
    case XMLHttpRequestResponseType::Empty:
        return String::emptyString;
    case XMLHttpRequestResponseType::ArrayBuffer:
        return String::createASCIIString("arraybuffer");
    case XMLHttpRequestResponseType::Blob:
        return String::createASCIIString("blob");
    case XMLHttpRequestResponseType::Document:
        return String::createASCIIString("document");
    case XMLHttpRequestResponseType::Json:
        return String::createASCIIString("json");
    case XMLHttpRequestResponseType::Text:
        return String::createASCIIString("text");
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

uint8_t XMLHttpRequest::readyState() const
{
    return static_cast<uint8_t>(m_resourceRequest->readyState());
}

uint16_t XMLHttpRequest::status() const
{
    // A network error's status is 0.
    if (m_resourceRequest->readyState() == ReadyState::Unset ||
        m_resourceRequest->readyState() == ReadyState::Opened ||
        m_resourceRequest->isError()) {
        return 0;
    }
    return m_resourceRequest->status();
}

String* XMLHttpRequest::statusText() const
{
    if (m_resourceRequest->readyState() == ReadyState::Unset ||
        m_resourceRequest->readyState() == ReadyState::Opened ||
        m_resourceRequest->isError()) {
        return String::emptyString;
    }
    return httpStatusCodeToText(m_resourceRequest->status());
}

ScriptValue XMLHttpRequest::response() const
{
    ScriptValue result;

    if (m_responseType == XMLHttpRequestResponseType::Empty ||
        m_responseType == XMLHttpRequestResponseType::Text) {
        result = scriptStringToScriptValue(createScriptString(responseText()));
    } else if (m_responseType == XMLHttpRequestResponseType::Json) {
        result = m_responseJsonObject;
    } else if (m_responseType == XMLHttpRequestResponseType::Blob) {
        if (m_responseBlob) {
            result = m_responseBlob->scriptValue();
        } else {
            result = scriptNull();
        }
    } else if (m_responseType == XMLHttpRequestResponseType::ArrayBuffer) {
        result = m_responseArrayBuffer;
    } else if (m_responseXML) {
        result = m_responseXML->scriptValue();
    } else {
        // A document response is null until DONE, and when it failed.
        // https://xhr.spec.whatwg.org/#the-response-attribute
        result = scriptNull();
    }
#ifdef STARFISH_TC_COVERAGE
    STARFISH_LOG_INFO("&&&response");
#endif

    return result;
}

String* XMLHttpRequest::responseText() const
{
    if (!(m_responseType == XMLHttpRequestResponseType::Empty ||
          m_responseType == XMLHttpRequestResponseType::Text)) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Failed to read the 'responseText' property from 'XMLHttpRequest': "
            "The value is only accessible if the object's 'responseType' is '' "
            "or 'text'");
    }

#ifdef STARFISH_TC_COVERAGE
    STARFISH_LOG_INFO("&&&responseText");
#endif
    if (m_responseTextStale) {
        m_responseText = decodeResponseText();
        m_responseTextStale = false;
    }
    return m_responseText;
}

Document* XMLHttpRequest::responseXML() const
{
    if (!(m_responseType == XMLHttpRequestResponseType::Empty ||
          m_responseType == XMLHttpRequestResponseType::Document)) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "Failed to read the 'responseXML' property from 'XMLHttpRequest': "
            "The value is only accessible if the object's 'responseType' is '' "
            "or 'document'");
    }

#ifdef STARFISH_TC_COVERAGE
    STARFISH_LOG_INFO("&&&responseXML");
#endif
    return m_responseXML;
}

uint32_t XMLHttpRequest::timeout() const
{
    return m_resourceRequest->timeout();
}

void XMLHttpRequest::setTimeout(uint32_t timeout)
{
    if (m_resourceRequest->readyState() != ReadyState::Unset &&
        m_resourceRequest->isSync() == true) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_ACCESS_ERR,
                               "InvalidAccessError");
    }
    m_resourceRequest->setTimeout(timeout);
}

bool XMLHttpRequest::withCredentials() const
{
    return m_withCredentials;
}

void XMLHttpRequest::setWithCredentials(bool value)
{
    auto state = m_resourceRequest->readyState();

    if (!(state == ReadyState::Unset || state == ReadyState::Opened)) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }
    m_withCredentials = value;
    if (state == ReadyState::Opened) {
        if (m_withCredentials) {
            m_resourceRequest->setRequestCredentials(
                RequestCredentials::Include);
        } else {
            m_resourceRequest->setRequestCredentials(
                RequestCredentials::SameOrigin);
        }
    }
}

XMLHttpRequestUpload* XMLHttpRequest::upload() const
{
    return m_upload;
}

void XMLHttpRequest::setRequestHeader(String* header, String* value)
{
    throwIfNotByteString(executionContext(), header);
    throwIfNotByteString(executionContext(), value);

    header = header->trim();
    value = value->trim();
    if (m_resourceRequest->readyState() != ReadyState::Opened) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "InvalidStateError");
    }
    if (header->length() == 0) {
        throw new DOMException(executionContext(), DOMException::SYNTAX_ERR,
                               "InvalidStateError");
    }
    // https://xhr.spec.whatwg.org/#dom-xmlhttprequest-setrequestheader
    if (!HeadersData::isValidHTTPToken(header) ||
        !HeadersData::isValidHTTPHeaderValue(value)) {
        throw new DOMException(executionContext(), DOMException::SYNTAX_ERR,
                               "SyntaxError");
    }

    if (FetchUtils::isForbiddenRequestHeader(header, value)) {
        STARFISH_LOG_WARN("Refused to set unsafe header \"%s\"",
                          header->toUTF8NonGCString().data());
        return;
    }

    m_resourceRequest->setRequestHeader(header, value);
}

void XMLHttpRequest::overrideMimeType(String* mime)
{
    // If the state is LOADING or DONE, throw an "InvalidStateError" exception.
    if (m_resourceRequest->readyState() == ReadyState::Loading ||
        m_resourceRequest->readyState() == ReadyState::Done) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "The override MIME type cannot be set if the object's state is "
            "LOADING or DONE.");
    } else {
        mime = mime->trim();
        auto mimeType = MimeType::parseFromString(mime);
        if (mimeType.isValid()) {
            m_overrideMimeType = mime;
        } else {
            m_overrideMimeType =
                String::createASCIIString("application/octet-stream");
        }
    }
}

String* XMLHttpRequest::getAllResponseHeaders()
{
    if (readyState() < static_cast<uint8_t>(ReadyState::HeadersReceived) ||
        m_resourceRequest->isError()) {
        return String::emptyString;
    }

    StringBuilder sb;
    const HeaderMap& map = m_resourceRequest->responseHeaderMap();

    for (const auto& it : map) {
        const auto& key = it.first;
        const auto& value = it.second;

        if ((key.compare(HTTPHeaderMap::kSetCookie) == 0) ||
            (key.compare(HTTPHeaderMap::kSetCookie2) == 0)) {
            continue;
        }

        if (m_resourceRequest->responseType() == ResponseType::Cors) {
            if (!m_resourceRequest->isCORSsafelistedResponseHeaderName(key)) {
                continue;
            }
        }

        sb.appendString(key.data(), key.size());
        sb.appendChar(':');
        sb.appendChar(' ');
        sb.appendString(value.data(), value.size());
        sb.appendChar('\r');
        sb.appendChar('\n');
    }

    return sb.finalize();
}

Optional<String*> XMLHttpRequest::getResponseHeader(String* name)
{
    if (readyState() < static_cast<uint8_t>(ReadyState::HeadersReceived) ||
        m_resourceRequest->isError()) {
        return nullptr;
    }
    if (name->length() == 0 || name->containsOnlyASCIIChars() == false ||
        name->equalsIgnoreCase(HTTPHeaderMap::kSetCookie,
                               strlen(HTTPHeaderMap::kSetCookie)) == true ||
        name->equalsIgnoreCase(HTTPHeaderMap::kSetCookie2,
                               strlen(HTTPHeaderMap::kSetCookie2)) == true) {
        return nullptr;
    }
    auto n = name->toUTF8NonGCString();
    if (m_resourceRequest->responseType() == ResponseType::Cors) {
        if (!m_resourceRequest->isCORSsafelistedResponseHeaderName(n)) {
            return nullptr;
        }
    }

    const HeaderMap& map = m_resourceRequest->responseHeaderMap();
    for (const auto& pair : map) {
        const auto& key = pair.first;
        const auto& value = pair.second;
        if (name->equalsIgnoreCase(key.data(), key.size()) == true) {
            return String::createASCIIString(value.data(), value.size());
        }
    }

    return nullptr;
}
} // namespace Starfish
