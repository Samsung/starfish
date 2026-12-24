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
#include "core/dom/HTMLScriptElement.h"
#include "core/dom/Text.h"
#include "core/dom/HTMLLinkElement.h"
#include "core/dom/builder/html/HTMLDocumentBuilder.h"
#include "core/dom/parser/HTMLParser.h"
#include "core/fetch/RequestData.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/extra/MimeType.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/util/Cryptographic.h"
#include "core/page/BrowsingContext.h"
#include "core/dom/parser/PreloadScanner.h"
#include "platform/loader/ResourceLoader.h"
#include "platform/loader/ElementResourceClient.h"
#include "binding/ScriptWrappable.h"
#include "binding/ScriptBindingInstance.h"
#include "binding/ScriptEngineInstance.h"

#include "rapidjson/document.h"

namespace Starfish {

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
extern uint64_t g_profilingBaseTime;
#endif

static void buildScriptResourceRequest(HTMLScriptElement* element,
                                       ResourceURL* rurl, bool async,
                                       bool defer, bool module, bool fromParser,
                                       bool shouldResumeParsing,
                                       bool forceSync);

void* HTMLScriptElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLScriptElement));
    bool& typeInited = GCDescriptorCache<HTMLScriptElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLScriptElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLScriptElement)] = { 0 };
        HTMLElement::fillGCDescriptor(desc);
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLScriptElement, m_nonce));
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLScriptElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

static bool isJavaScriptType(const char* type, size_t len)
{
    if (len == 0) {
        return true;
    }
#define ALLOW_TYPE(ctype)                                   \
    else if (len >= (sizeof(ctype) - 1) &&                  \
             memcmp(ctype, type, (sizeof(ctype) - 1)) == 0) \
    {                                                       \
        return true;                                        \
    }
    ALLOW_TYPE("text/javascript")
    ALLOW_TYPE("application/javascript")
    ALLOW_TYPE("application/x-javascript")
    ALLOW_TYPE("application/octet-stream")
    ALLOW_TYPE("application/ecmascript")
    ALLOW_TYPE("text/ecmascript")
    ALLOW_TYPE("text/plain")
    ALLOW_TYPE("text/html")
    return false;
}

class ScriptProfileLogger {
public:
    ScriptProfileLogger()
#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
        : m_timer("HTMLScriptElement script execution")
#endif
    {
#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
        STARFISH_LOG_INFO("[SCRIPT_PROFILING] Start JS Execution at %dms",
                          (int)(timestamp() - g_profilingBaseTime));
#endif
    }

    ~ScriptProfileLogger()
    {
#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
        STARFISH_LOG_INFO("[SCRIPT_PROFILING] End JS Execution at %dms",
                          (int)(timestamp() - g_profilingBaseTime));
#endif
    }

#if defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    ProfilerTimer m_timer;
#endif
};

static RequestCredentials moduleCredentials(HTMLScriptElement* element)
{
    auto crossOrigin = element->crossOrigin();
    return crossOrigin &&
                   crossOrigin.value()->equalsIgnoreCase("use-credentials")
               ? RequestCredentials::Include
               : RequestCredentials::SameOrigin;
}

static ReferrerPolicy scriptReferrerPolicy(HTMLElement* element)
{
    auto attribute = element->getAttribute(
        element->starfish()->staticStrings()->m_referrerpolicy);
    auto policy = attribute ? ReferrerURL::policyFromString(attribute.value())
                            : ReferrerPolicy::Empty;
    return policy == ReferrerPolicy::Empty
               ? element->document()->referrerPolicy()
               : policy;
}

static ReferrerPolicy moduleResponseReferrerPolicy(ResourceRequest* request)
{
    auto policy = request->referrer()->policy();
    const auto& headers = request->responseHeaderMap();
    auto header = headers.find(HTTPHeaderMap::kReferrerPolicy);
    if (header != headers.end()) {
        // The last recognized policy in Referrer-Policy wins.
        for (auto& token : StringUtils::split(header->second, ',')) {
            StringUtils::trimHTTPWhitespace(token);
            auto value = ReferrerURL::policyFromString(
                String::fromUTF8(token.data(), token.size()));
            if (value != ReferrerPolicy::Empty) {
                policy = value;
            }
        }
    }
    return policy;
}

static String* moduleResponseURL(ResourceRequest* request)
{
    auto effectiveURL = request->lastEffectiveURL();
    if (effectiveURL.empty()) {
        return request->url()->urlString();
    }
    return String::fromUTF8(effectiveURL.data(), effectiveURL.size());
}

static bool matchesModuleIntegrity(const std::string& bytes, String* metadata)
{
    // https://www.w3.org/TR/SRI/#does-response-match-metadatalist
    struct IntegrityAlgorithm {
        const char* prefix;
        CryptoAlgorithmType type;
    };
    static constexpr IntegrityAlgorithm algorithms[] = {
        { "sha256-", CryptoAlgorithmType::Sha256 },
        { "sha384-", CryptoAlgorithmType::Sha384 },
        { "sha512-", CryptoAlgorithmType::Sha512 },
    };
    if (metadata->isEmpty()) {
        return true;
    }

    auto tokens = metadata->toUTF8NonGCString();
    constexpr const char* whitespace = " \t\n\r\f";
    auto strongest = CryptoAlgorithmType::None;
    std::string expected;
    bool matched = false;
    for (size_t start = tokens.find_first_not_of(whitespace);
         start != std::string::npos;) {
        auto end = tokens.find_first_of(whitespace, start);
        auto token = tokens.substr(start, end - start);
        start = tokens.find_first_not_of(whitespace, end);
        for (const auto& algorithm : algorithms) {
            auto prefixLength = strlen(algorithm.prefix);
            if (algorithm.type < strongest ||
                token.compare(0, prefixLength, algorithm.prefix) != 0) {
                continue;
            }
            auto encoded =
                token.substr(prefixLength, token.find('?') - prefixLength);
            auto data = encoded.substr(0, encoded.find('='));
            constexpr const char* alphabet =
                "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
                "+/-_";
            if (data.empty() ||
                data.find_first_not_of(alphabet) != std::string::npos ||
                encoded.size() - data.size() > 2 ||
                encoded.substr(data.size()).find_first_not_of('=') !=
                    std::string::npos) {
                continue;
            }
            if (algorithm.type > strongest) {
                strongest = algorithm.type;
                expected = Cryptographic(strongest, bytes).digest();
                matched = false;
            }
            std::replace(data.begin(), data.end(), '-', '+');
            std::replace(data.begin(), data.end(), '_', '/');
            matched = matched || Base64Utils::decodeBase64(data) == expected;
        }
    }
    return strongest == CryptoAlgorithmType::None || matched;
}

class DeferredScriptDownloadClient : public ResourceClient {
public:
    static void requestDynamicImportedScriptOrItsSubScript(
        ExecutionContext* executionContext, ResourceURL* targetURL,
        Optional<Promise*> promise, RequestCredentials credentials,
        ReferrerURL* referrer, String* nonce,
        Optional<String*> integrity = nullptr,
        Optional<HTMLLinkElement*> link = nullptr, bool delayLoad = true)
    {
        auto& moduleScripts = executionContext->document()->moduleScripts();
        auto* data = new Document::ScriptModuleData(nullptr, targetURL);
        moduleScripts.push_back(data);
        if (promise) {
            data->promiseForDynamicLoadedModule.push_back(promise.value());
        }
        if (link) {
            data->preloadingLinks.push_back(link.value());
        }

        Document* document = executionContext->document();
        if (!document->contentSecurityPolicy()->allowNonceOrSource(
                CSPDirectives::ScriptSrc, nonce, targetURL)) {
            data->hasLoadingError = true;
            data->hasFetchError = true;
            document->scheduleModuleScripts();
            return;
        }

        RawTextResource* res =
            document->resourceLoader().fetchModuleScript(targetURL);
        if (promise || !delayLoad) {
            res->markThisResourceIsDoesNotAffectWindowOnLoad();
        }
        auto* metadata = integrity ? integrity.value()
                                   : document->moduleIntegrity(targetURL);
        res->addResourceClient(
            new DeferredScriptDownloadClient(res, document, nonce, metadata));

        RequestData* reqData = new RequestData();
        reqData->m_url = targetURL;
        reqData->m_referrer = referrer;
        reqData->m_destination = RequestDestination::Script;
        reqData->m_syncLevel = RequestSyncLevel::NeverSync;
        reqData->m_mode = RequestMode::CORS;
        reqData->m_credentials = credentials;
        reqData->m_integrity = metadata;
        res->request(reqData, true);
    }

    DeferredScriptDownloadClient(HTMLScriptElement* script, Resource* res,
                                 bool fromParser, bool module,
                                 String* integrity)
        : ResourceClient(res)
        , m_isModule(module)
        , m_isLoaded(false)
        , m_successToLoad(false)
        , m_responseMIMEType(String::emptyString)
        , m_responseURL(res->url()->urlString())
        , m_credentials(RequestCredentials::SameOrigin)
        , m_referrerPolicy(ReferrerPolicy::Empty)
        , m_document(script->document())
        , m_element(script)
        , m_nonce(script->nonce())
        , m_integrity(integrity)
    {
        if (!module) {
            auto& queue = fromParser ? m_document->m_parserModuleScripts
                                     : m_document->m_dynamicModuleScripts;
            queue.push_back({ script, nullptr, this, false });
        }
    }

    DeferredScriptDownloadClient(Resource* res, Document* document,
                                 String* nonce, String* integrity)
        : ResourceClient(res)
        , m_isModule(true)
        , m_isLoaded(false)
        , m_successToLoad(false)
        , m_responseMIMEType(String::emptyString)
        , m_responseURL(res->url()->urlString())
        , m_credentials(RequestCredentials::SameOrigin)
        , m_referrerPolicy(ReferrerPolicy::Empty)
        , m_document(document)
        , m_element(nullptr)
        , m_nonce(nonce)
        , m_integrity(integrity)
    {
    }

    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        m_isLoaded = true;
        didScriptLoaded();
    }

    virtual void didLoadFinished()
    {
        auto* request = m_resource->resourceRequest().value();
        auto mimeType = MimeType::parseFromString(request->responseMimeType());
        m_responseMIMEType = mimeType.stringWithoutParameter();
        // A queued script can execute after Resource clears its request.
        m_responseURL = moduleResponseURL(request);
        if (!m_isModule && !request->isCORSSameOrigin()) {
            m_classicBaseURL = String::createASCIIString("about:blank");
        }
        if (m_isModule) {
            m_credentials = request->requestCredentials();
            m_referrerPolicy = moduleResponseReferrerPolicy(request);
            auto status = request->status();
            if ((status && (status < 200 || status >= 300)) ||
                !MimeType::isJavaScriptMIMEType(m_responseMIMEType) ||
                !matchesModuleIntegrity(
                    static_cast<RawTextResource*>(m_resource)->rawData(),
                    m_integrity)) {
                didLoadFailed();
                return;
            }
        }

        ResourceClient::didLoadFinished();
        m_successToLoad = true;
        m_isLoaded = true;
        didScriptLoaded();
    }

    void didScriptLoaded()
    {
        if (m_element) {
            m_element->m_didScriptExecuted = true;
        }
        if (m_isModule && m_successToLoad) {
            prepareModule();
        } else if (!m_successToLoad && m_isModule) {
            auto& moduleScripts = m_document->moduleScripts();
            for (auto* ms : moduleScripts) {
                if (ms->url && *ms->url.value() == *resource()->url()) {
                    ms->hasLoadingError = true;
                    ms->hasFetchError = true;

                    break;
                }
            }
        }

        m_document->scheduleModuleScripts();
    }

    void prepareModule();

    bool m_isModule;
    bool m_isLoaded;
    bool m_successToLoad;
    String* m_responseMIMEType;
    String* m_responseURL;
    Optional<String*> m_classicBaseURL;
    RequestCredentials m_credentials;
    ReferrerPolicy m_referrerPolicy;
    Document* m_document;
    Optional<HTMLScriptElement*> m_element;
    String* m_nonce;
    String* m_integrity;
};

bool Document::isDeferredClassicScriptReady(
    DeferredScriptDownloadClient* client)
{
    return client->m_isLoaded;
}

void Document::executeDeferredClassicScript(
    DeferredScriptDownloadClient* client)
{
    auto type = client->m_responseMIMEType->toASCIILower()->toUTF8NonGCString();
    auto* element = client->m_element.value();
    if (client->m_successToLoad && isJavaScriptType(type.data(), type.size())) {
        auto* instance = element->window()->scriptBindingInstance();
        CurrentScriptManager manager(element->document(), element);
        IgnoreDestructiveWritesScope ignoreWrites(element->document());
        ScriptProfileLogger logger;
        evaluateScript(
            instance,
            createScriptSource(instance, client->resource()->asTextResource()),
            client->m_responseURL, nullptr,
            new ScriptFetchOptions(moduleCredentials(element),
                                   scriptReferrerPolicy(element),
                                   client->m_responseURL, element->nonce(),
                                   client->m_classicBaseURL));
        instance->engineInstance()->performMicrotaskCheckpointAfterScript();
    }
    auto* strings = element->starfish()->staticStrings();
    auto* typeName = client->m_successToLoad ? strings->m_load.localName()
                                             : strings->m_error.localName();
    element->dispatchEventByUA(new Event(element->executionContext(), typeName,
                                         EventInit(false, false)));
    element->document()
        ->resourceLoader()
        .decreasePendingResourceCountWhileDocumentOpening();
}

void DeferredScriptDownloadClient::prepareModule()
{
    auto& entries = m_document->moduleScripts();
    auto found = std::find_if(
        entries.begin(), entries.end(), [&](Document::ScriptModuleData* entry) {
            return entry->url && *entry->url.value() == *resource()->url();
        });
    STARFISH_ASSERT(found != entries.end());
    auto* entry = *found;
    STARFISH_ASSERT(!entry->module);
    auto* instance = m_document->window()->scriptBindingInstance();
    Optional<ScriptValue> parseError;
    auto module = initModule(
        instance, createScriptSource(instance, resource()->asTextResource()),
        m_responseURL, &parseError);
    if (!module) {
        entry->hasLoadingError = true;
        entry->parseError = parseError;
        return;
    }

    entry->module = module;
    setScriptFetchOptions(
        module.value(), new ScriptFetchOptions(m_credentials, m_referrerPolicy,
                                               m_responseURL, m_nonce));
    for (auto* specifier : moduleRequests(module.value())) {
        auto url = m_document->resolveModuleSpecifier(specifier, m_responseURL);
        if (!url) {
            if (!entry->parseError) {
                entry->parseError = scriptTypeError(instance, specifier);
            }
            entry->hasLoadingError = true;
            continue;
        }
        auto existing =
            std::find_if(entries.begin(), entries.end(),
                         [&](Document::ScriptModuleData* candidate) {
                             return candidate->url &&
                                    *candidate->url.value() == *url.value();
                         });
        if (existing == entries.end()) {
            requestDynamicImportedScriptOrItsSubScript(
                m_document->executionContext(), url.value(), nullptr,
                m_credentials, new ReferrerURL(m_responseURL, m_referrerPolicy),
                m_nonce, nullptr, nullptr,
                resource()->isThisResourceDoesAffectWindowOnLoad());
        }
    }
}

class ScriptDownloadClient : public ResourceClient {
public:
    ScriptDownloadClient(HTMLScriptElement* script, Resource* res,
                         bool shouldResumeParsing)
        : ResourceClient(res)
        , m_element(script)
        , m_shouldResumeParsing(shouldResumeParsing)
    {
    }

    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        didScriptLoaded();
    }

    virtual void didLoadFinished()
    {
        ResourceClient::didLoadFinished();
        auto mimeType =
            MimeType::parseFromString(m_resource->responseMimeType());
        auto s = mimeType.stringWithoutParameter()
                     ->toASCIILower()
                     ->toUTF8NonGCString();
        if (isJavaScriptType(s.data(), s.length())) {
            InsertionPointRecord insertionPoint(
                HTMLParser::inputForBlockingScript(m_element->document(),
                                                   m_shouldResumeParsing));
            Document::CurrentScriptManager currentScriptManager(
                m_element->document(), m_element);
            Document::IgnoreDestructiveWritesScope ignoreWrites(
                m_element->document());
            ScriptProfileLogger logger;
            auto* scriptResource = m_resource->asRawTextResource();
            auto* sourceURL = scriptResource->responseURL();
            // HTML keeps a CORS-cross-origin classic script's base opaque.
            // https://html.spec.whatwg.org/#fetch-a-classic-script
            Optional<String*> baseURL;
            if (scriptResource->responseIsCrossOrigin()) {
                baseURL = String::createASCIIString("about:blank");
            }
            evaluateScript(
                m_element->window()->scriptBindingInstance(),
                createScriptSource(m_element->window()->scriptBindingInstance(),
                                   m_resource->asTextResource()),
                sourceURL, nullptr,
                new ScriptFetchOptions(moduleCredentials(m_element),
                                       scriptReferrerPolicy(m_element),
                                       sourceURL, m_element->nonce(), baseURL));
            m_element->scriptBindingInstance()
                ->engineInstance()
                ->performMicrotaskCheckpointAfterScript();
        }
        didScriptLoaded();
    }

    void didScriptLoaded()
    {
        m_element->m_didScriptExecuted = true;
        if (m_shouldResumeParsing) {
            m_element->document()->resumeDocumentParsing();
        }
    }

protected:
    HTMLScriptElement* m_element;
    bool m_shouldResumeParsing;
};

static bool checkSrcSecurity(HTMLScriptElement* element, ResourceURL* rurl)
{
    if (!element->document()->contentSecurityPolicy()->allowNonceOrSource(
            CSPDirectives::ScriptSrc, element->nonce(), rurl)) {
        String* eventType =
            element->starfish()->staticStrings()->m_error.localName();
        Event* e = new Event(element->executionContext(), eventType,
                             EventInit(false, false));
        element->dispatchEventIdleTimeByUA(e);
        return false;
    }

    return true;
}

static void buildScriptResourceRequest(HTMLScriptElement* element,
                                       ResourceURL* rurl, bool async,
                                       bool defer, bool module, bool fromParser,
                                       bool shouldResumeParsing, bool forceSync)
{
    ResourceURL* targetURL = rurl;
    if (module) {
        // https://html.spec.whatwg.org/#fetch-a-single-module-script
        auto& moduleScripts = element->document()->moduleScripts();
        for (auto* ms : moduleScripts) {
            if (ms->url && *ms->url.value() == *targetURL) {
                element->document()->enqueueModuleScript(element, ms,
                                                         fromParser);
                return;
            }
        }

        auto* data = new Document::ScriptModuleData(nullptr, targetURL);
        moduleScripts.push_back(data);
        element->document()->enqueueModuleScript(element, data, fromParser);
    }

    auto& loader = element->document()->resourceLoader();
    RawTextResource* res =
        module ? loader.fetchModuleScript(targetURL)
               : loader.fetchClassicScript(targetURL, element->charset());
    const bool queuedClassic = !module && !async && (defer || !fromParser);
    auto integrity = element->getAttribute(
        element->starfish()->staticStrings()->m_integrity);
    if (module && !integrity) {
        // An explicitly empty attribute also overrides the import map.
        integrity = element->document()->moduleIntegrity(targetURL);
    }
    if (module || queuedClassic) {
        res->addResourceClient(new DeferredScriptDownloadClient(
            element, res, fromParser, module,
            integrity.valueOr(String::emptyString)));
    } else {
        res->addResourceClient(
            new ScriptDownloadClient(element, res, shouldResumeParsing));
    }

    if (queuedClassic) {
        loader.increasePendingResourceCountWhileDocumentOpening();
    }
    // Queued scripts dispatch their events when execution reaches them.
    if (!module && !queuedClassic) {
        res->addResourceClient(new ElementResourceClient(element, res, true));
    }

    auto policy = scriptReferrerPolicy(element);
    RequestData* reqData = new RequestData();
    reqData->m_url = targetURL;
    reqData->m_referrer =
        new ReferrerURL(element->document()->documentURI(), policy);
    reqData->m_destination = RequestDestination::Script;
    reqData->m_syncLevel =
        forceSync ? RequestSyncLevel::AlwaysSync : RequestSyncLevel::NeverSync;

    // https://html.spec.whatwg.org/multipage/urls-and-fetching.html#cors-settings-attributes
    if (module || element->crossOrigin()) {
        reqData->m_mode = RequestMode::CORS;
        reqData->m_credentials = moduleCredentials(element);
    }
    reqData->m_integrity = integrity.valueOr(String::emptyString);

    res->request(reqData, true);
}

bool HTMLScriptElement::executeScript(bool forceSync, bool inParser,
                                      uint32_t inlineLineOffset)
{
    bool result = executeScriptImpl(forceSync, inParser, inlineLineOffset);
    return result;
}

template <typename Encoding>
struct JSONStringReadonlyStream {
    typedef typename Encoding::Ch Ch;

    JSONStringReadonlyStream(const Ch* src, size_t length)
        : src_(src)
        , head_(src)
        , tail_(src + length)
    {
    }

    Ch Peek() const
    {
        if (UNLIKELY(tail_ <= src_)) {
            return 0;
        }
        return *src_;
    }
    Ch Take()
    {
        if (UNLIKELY(tail_ <= src_)) {
            return 0;
        }
        return *src_++;
    }
    size_t Tell() const
    {
        return static_cast<size_t>(src_ - head_);
    }
    Ch* PutBegin()
    {
        RAPIDJSON_ASSERT(false);
        return 0;
    }
    void Put(Ch)
    {
        RAPIDJSON_ASSERT(false);
    }
    void Flush()
    {
        RAPIDJSON_ASSERT(false);
    }
    size_t PutEnd(Ch*)
    {
        RAPIDJSON_ASSERT(false);
        return 0;
    }

    const Ch* src_;  //!< Current read position.
    const Ch* head_; //!< Original head of the string.
    const Ch* tail_;
};

static Optional<ScriptValue> processImportMap(Document* document, String* txt)
{
    auto* instance = document->window()->scriptBindingInstance();
    rapidjson::Document jsonDocument;
    txt->peekUTF8Buffer(
        [](const char* ptr, size_t len, void* data) -> size_t {
            rapidjson::Document* document =
                reinterpret_cast<rapidjson::Document*>(data);
            JSONStringReadonlyStream<rapidjson::UTF8<char>> stringStream(ptr,
                                                                         len);
            document->ParseStream(stringStream);
            return 0;
        },
        &jsonDocument);

    if (jsonDocument.HasParseError()) {
        return scriptSyntaxError(
            instance, String::createASCIIString("Invalid import map JSON"));
    }
    if (!jsonDocument.IsObject()) {
        return scriptTypeError(
            instance,
            String::createASCIIString("An import map must be a JSON object"));
    }

    auto imports = jsonDocument.FindMember("imports");
    auto scopes = jsonDocument.FindMember("scopes");
    auto integrity = jsonDocument.FindMember("integrity");
    if ((imports != jsonDocument.MemberEnd() && !imports->value.IsObject()) ||
        (scopes != jsonDocument.MemberEnd() && !scopes->value.IsObject()) ||
        (integrity != jsonDocument.MemberEnd() &&
         !integrity->value.IsObject())) {
        return scriptTypeError(
            instance,
            String::createASCIIString(
                "Import map imports, scopes and integrity must be objects"));
    }

    auto* base = document->baseURL()->urlString();
    auto fromJSON = [](const rapidjson::Value& value) {
        return String::fromUTF8(value.GetString(), value.GetStringLength());
    };
    auto addSpecifiers = [&](const rapidjson::Value& entries, String* scope) {
        GCVector<std::pair<String*, Optional<ResourceURL*>>> normalized;
        for (auto entry = entries.MemberBegin(); entry != entries.MemberEnd();
             ++entry) {
            auto* key = fromJSON(entry->name);
            if (key->isEmpty()) {
                continue;
            }
            auto normalizedKey = ResourceURL::parseModuleSpecifier(key, base);
            if (normalizedKey) {
                key = normalizedKey.value()->urlString();
            }
            Optional<ResourceURL*> url;
            if (entry->value.IsString()) {
                url = ResourceURL::parseModuleSpecifier(fromJSON(entry->value),
                                                        base);
                if (url && key->endsWith("/") &&
                    !url.value()->urlString()->endsWith("/")) {
                    url = nullptr;
                }
            }
            auto existing = std::find_if(
                normalized.begin(), normalized.end(),
                [&](const std::pair<String*, Optional<ResourceURL*>>& item) {
                    return item.first->equals(key);
                });
            if (existing == normalized.end()) {
                normalized.emplace_back(key, url);
            } else {
                existing->second = url;
            }
        }
        for (const auto& item : normalized) {
            document->addModuleMapping(scope, item.first, item.second);
        }
    };

    if (scopes != jsonDocument.MemberEnd()) {
        for (auto scope = scopes->value.MemberBegin();
             scope != scopes->value.MemberEnd(); ++scope) {
            if (!scope->value.IsObject()) {
                return scriptTypeError(
                    instance, String::createASCIIString(
                                  "An import map scope must be an object"));
            }
        }
        for (auto scope = scopes->value.MemberBegin();
             scope != scopes->value.MemberEnd(); ++scope) {
            auto* url = new ResourceURL(fromJSON(scope->name), base);
            if (url->isValid()) {
                addSpecifiers(scope->value, url->urlString());
            }
        }
    }
    if (imports != jsonDocument.MemberEnd()) {
        addSpecifiers(imports->value, String::emptyString);
    }
    if (integrity != jsonDocument.MemberEnd()) {
        for (auto entry = integrity->value.MemberBegin();
             entry != integrity->value.MemberEnd(); ++entry) {
            auto url =
                ResourceURL::parseModuleSpecifier(fromJSON(entry->name), base);
            if (url && entry->value.IsString()) {
                document->addModuleIntegrity(url.value(),
                                             fromJSON(entry->value));
            }
        }
    }

    return nullptr;
}

bool HTMLScriptElement::executeScriptImpl(bool forceSync, bool inParser,
                                          uint32_t inlineLineOffset)
{
    if (m_isParserInserted) {
        return false;
    }

    {
        MicroTaskExecutionManager m(scriptBindingInstance()->engineInstance());
        m.forceInvokeDrainMicroTaskQueue();
    }

    if (!m_isAlreadyStarted &&
        isInDocumentScopeAndDocumentParticipateInRendering()) {
        if (!isValidScriptType()) {
            return false;
        }

        if (!isEventForSupported()) {
            return false;
        }

        if (blockForNoModule()) {
            return false;
        }

        Optional<String*> srcStr =
            getAttribute(starfish()->staticStrings()->m_src);
        if (!srcStr.hasValue()) {
            if (!firstChild()) {
                return false;
            }
            String* script = text();

            if (script->length() > 0 &&
                !document()->contentSecurityPolicy()->allowInline(
                    CSPDirectives::ScriptSrc, script, nonce())) {
                String* eventType =
                    starfish()->staticStrings()->m_error.localName();
                Event* e = new Event(executionContext(), eventType,
                                     EventInit(false, false));
                dispatchEventIdleTimeByUA(e);
                return false;
            }

            m_isAlreadyStarted = true;
            if (isModule()) {
                auto* base = document()->baseURL()->urlString();
                Optional<ScriptValue> parseError;
                Optional<ScriptModule> module =
                    initModule(window()->scriptBindingInstance(), script, base,
                               &parseError);
                auto* data = new Document::ScriptModuleData(module, nullptr);
                data->inlineLineOffset = inlineLineOffset;
                data->hasLoadingError = !module;
                data->parseError = parseError;
                document()->moduleScripts().push_back(data);
                document()->enqueueModuleScript(this, data, inParser);
                if (module) {
                    auto* options = new ScriptFetchOptions(
                        moduleCredentials(this), scriptReferrerPolicy(this),
                        document()->documentURI()->urlString(), nonce());
                    setScriptFetchOptions(module.value(), options);
                    auto requests = moduleRequests(module.value());
                    for (size_t i = 0; i < requests.size(); i++) {
                        String* src = requests[i];
                        auto url =
                            document()->resolveModuleSpecifier(src, base);
                        if (!url && !data->parseError) {
                            data->parseError = scriptTypeError(
                                window()->scriptBindingInstance(), src);
                            data->hasLoadingError = true;
                        }
                        if (url) {
                            auto& modules = document()->moduleScripts();
                            auto found = std::find_if(
                                modules.begin(), modules.end(),
                                [&](Document::ScriptModuleData* entry) {
                                    return entry->url &&
                                           *entry->url.value() == *url.value();
                                });
                            if (found == modules.end()) {
                                DeferredScriptDownloadClient::
                                    requestDynamicImportedScriptOrItsSubScript(
                                        executionContext(), url.value(),
                                        nullptr, options->credentials,
                                        new ReferrerURL(
                                            document()->documentURI(),
                                            options->referrerPolicy),
                                        nonce());
                            }
                        }
                    }
                }
            } else if (isImportMap()) {
                // Registering a parsed import map reports its stored
                // exception to Window.
                // https://html.spec.whatwg.org/#register-an-import-map
                if (auto error = processImportMap(document(), script)) {
                    reportModuleException(
                        window()->scriptBindingInstance(), error.value(),
                        document()->documentURI()->urlString());
                }
            } else {
                Document::CurrentScriptManager currentScriptManager(document(),
                                                                    this);
                ScriptProfileLogger logger;
                evaluateString(
                    window()->scriptBindingInstance(), script,
                    document()->baseURL()->urlString(), nullptr,
                    new ScriptFetchOptions(
                        moduleCredentials(this), scriptReferrerPolicy(this),
                        document()->documentURI()->urlString(), nonce()));
                {
                    MicroTaskExecutionManager m(
                        scriptBindingInstance()->engineInstance());
                    m.forceInvokeDrainMicroTaskQueue();
                }
                m_didScriptExecuted = true;
            }
            return false;
        } else {
            String* url = srcStr.getValue();
            m_isAlreadyStarted = true;

            if (isImportMap()) {
                // https://html.spec.whatwg.org/#prepare-the-script-element
                auto* error = starfish()->staticStrings()->m_error.localName();
                dispatchEventIdleTimeByUA(new Event(executionContext(), error,
                                                    EventInit(false, false)));
                return false;
            }

            if (!url->length()) {
                return false;
            }

            ResourceURL* rurl =
                new ResourceURL(url, document()->baseURL()->baseURI());
            if (!checkSrcSecurity(this, rurl)) {
                return false;
            }

            if (document()->preloadScanner() && !async() && !defer() &&
                !isModule() && !crossOrigin() && inParser && !forceSync) {
                auto preloaded =
                    document()->preloadScanner()->takePreloadedScript(
                        rurl, charset());
                if (preloaded) {
                    auto* res = preloaded.value();
                    setShouldResumeParsing(!forceSync);
                    if (res->isReceiving()) {
                        res->addResourceClient(new ScriptDownloadClient(
                            this, res, shouldResumeParsing()));
                        res->addResourceClient(
                            new ElementResourceClient(this, res, true));
                        return true;
                    } else if (res->isFinished()) {
                        webView()->messageLoop()->addIdler(
                            window(),
                            [](size_t id, void* res, void* self) {
                                HTMLScriptElement* scriptElement =
                                    (HTMLScriptElement*)self;
                                ScriptDownloadClient download(
                                    scriptElement, (Resource*)res,
                                    scriptElement->shouldResumeParsing());
                                download.didLoadFinished();
                                ElementResourceClient onload(
                                    (HTMLScriptElement*)self, (Resource*)res,
                                    true);
                                onload.didLoadFinished();
                            },
                            res, this);
                        return true;
                    }
                }
            }

            bool treatAsDefer = defer() || isModule();
            if (async() || !treatAsDefer) {
                setShouldResumeParsing(inParser && !forceSync && !async());
            }
            buildScriptResourceRequest(this, rurl, async(), defer(), isModule(),
                                       inParser, shouldResumeParsing(),
                                       forceSync);

            // A synchronously fetched script has already run. The active
            // parser can continue without waiting for a resume task.
            return shouldResumeParsing();
        }
    }
    return false;
}

void HTMLScriptElement::didAttributeChanged(QualifiedName name,
                                            Optional<String*> old,
                                            String* value,
                                            bool attributeCreated,
                                            bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    if (name == starfish()->staticStrings()->m_src) {
        executeScript();
    } else if (name == starfish()->staticStrings()->m_async &&
               !attributeRemoved) {
        m_forceAsync = false;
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
    } else if (name == starfish()->staticStrings()->m_nonce) {
        if (attributeRemoved) {
            removeAttribute(value);
            m_nonce = nullptr;
        } else if (attributeCreated || !old->equals(value)) {
            m_nonce = value;
        }
    }
}

void HTMLScriptElement::didNodeInsertedToDocumentTree()
{
    HTMLElement::didNodeInsertedToDocumentTree();
    executeScript();
}

void HTMLScriptElement::didCharacterDataModified(String* before, String* after)
{
    HTMLElement::didCharacterDataModified(before, after);
    executeScript();
}

void HTMLScriptElement::didNodeInserted(Node* parent, Node* newChild)
{
    HTMLElement::didNodeInserted(parent, newChild);
    executeScript();
}

String* HTMLScriptElement::src()
{
    String* url = getAttributeOrEmpty(starfish()->staticStrings()->m_src);
    if (url->equals(String::emptyString)) {
        return String::emptyString;
    }

    return ResourceURL::mergeDocumentURIWithURIString(
        document()->baseURL()->baseURI(), url);
}

void HTMLScriptElement::setSrc(String* src)
{
    setAttribute(starfish()->staticStrings()->m_src, src);
}

String* HTMLScriptElement::nonce() const
{
    if (m_nonce) {
        return m_nonce.value();
    }
    return getAttributeOrEmpty(starfish()->staticStrings()->m_nonce);
}

void HTMLScriptElement::setNonce(String* str)
{
    // In order to mitigate nonce exfiltration via content attributes,
    // we hide the nonce from the element’s content attribute and move it into
    // an internal slot.
    // https://w3c.github.io/webappsec-csp/#nonce-exfiltration-content-attributes
    m_nonce = str;
}

bool HTMLScriptElement::supports(String* type)
{
    // https://html.spec.whatwg.org/#dom-script-supports
    return type->equals("classic") || type->equals("module") ||
           type->equals("importmap");
}

String* HTMLScriptElement::type()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_type);
}

void HTMLScriptElement::setType(String* type)
{
    setAttribute(starfish()->staticStrings()->m_type, type);
}

String* HTMLScriptElement::charset()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_charset);
}

void HTMLScriptElement::setCharset(String* charset)
{
    setAttribute(starfish()->staticStrings()->m_charset, charset);
}

Optional<String*> HTMLScriptElement::crossOrigin()
{
    return getAttribute(starfish()->staticStrings()->m_crossorigin);
}

void HTMLScriptElement::setCrossOrigin(Optional<String*> crossOrigin)
{
    if (crossOrigin.hasValue()) {
        setAttribute(starfish()->staticStrings()->m_crossorigin,
                     crossOrigin.getValue());
    } else {
        removeAttribute(starfish()->staticStrings()->m_crossorigin);
    }
}

String* HTMLScriptElement::text()
{
    String* str = String::emptyString;
    for (Node* child = firstChild(); child != nullptr;
         child = child->nextSibling()) {
        if (child->isText()) {
            STARFISH_ASSERT(child->textContent().hasValue());
            str = str->concat(child->textContent().getValue());
        }
    }
    return str;
}

void HTMLScriptElement::setText(String* s)
{
    if (firstChild() && firstChild()->isText()) {
        firstChild()->asText()->setData(s);
    } else {
        setTextContent(s);
    }
}

bool HTMLScriptElement::async()
{
    return m_forceAsync ||
           hasAttribute(starfish()->staticStrings()->m_async) != SIZE_MAX;
}

void HTMLScriptElement::setAsync(bool b)
{
    m_forceAsync = false;
    if (b) {
        setAttribute(starfish()->staticStrings()->m_async, String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_async);
    }
}

bool HTMLScriptElement::defer()
{
    return hasAttribute(starfish()->staticStrings()->m_defer) != SIZE_MAX;
}

void HTMLScriptElement::setDefer(bool b)
{
    if (b) {
        setAttribute(starfish()->staticStrings()->m_defer, String::emptyString);
    } else {
        removeAttribute(starfish()->staticStrings()->m_defer);
    }
}

bool HTMLScriptElement::isModule()
{
    return type()->equalsIgnoreCase("module");
}

bool HTMLScriptElement::isImportMap()
{
    return type()->equalsIgnoreCase("importmap");
}

Node* HTMLScriptElement::clone()
{
    HTMLScriptElement* n = HTMLElement::clone()->asHTMLScriptElement();
    n->m_isAlreadyStarted = m_isAlreadyStarted;
    n->m_didScriptExecuted = m_didScriptExecuted;
    return n;
}

bool HTMLScriptElement::isValidScriptType()
{
    if (isValidClassicScriptType()) {
        return true;
    }

    if (isModule()) {
        return true;
    }

    if (isImportMap()) {
        return true;
    }

    return false;
}

bool HTMLScriptElement::isValidClassicScriptType()
{
    Optional<String*> typeStr =
        getAttribute(starfish()->staticStrings()->m_type);
    if (typeStr.hasValue()) {
        auto utf8Data = typeStr.getValue()->toASCIILower()->toUTF8NonGCString();

        auto mime = MimeType::parseFromString(typeStr.getValue());
        if (!mime.isValid() || mime.hasParameter()) {
            return false;
        }

        if (!isJavaScriptType(utf8Data.data(), utf8Data.length())) {
            return false;
        }
    }
    return true;
}

bool HTMLScriptElement::isEventForSupported()
{
    String* event = getAttributeOrEmpty(starfish()->staticStrings()->m_event);
    String* htmlFor = getAttributeOrEmpty(starfish()->staticStrings()->m_for);

    if (!isValidClassicScriptType() || event->isEmpty() || htmlFor->isEmpty()) {
        return true;
    }

    event = event->trim();
    if (!event->equalsIgnoreCase("onload") &&
        !event->equalsIgnoreCase("onload()")) {
        return false;
    }

    htmlFor = htmlFor->trim();
    if (!htmlFor->equalsIgnoreCase("window")) {
        return false;
    }
    return true;
}

bool HTMLScriptElement::blockForNoModule()
{
    return isValidClassicScriptType() &&
           hasAttribute(starfish()->staticStrings()->m_nomodule) != SIZE_MAX;
}

void HTMLScriptElement::preloadModule(HTMLLinkElement* link, ResourceURL* url)
{
    auto* document = link->document();
    auto nonce =
        link->getAttributeOrEmpty(link->starfish()->staticStrings()->m_nonce);
    for (auto* module : document->moduleScripts()) {
        if (module->url && *module->url.value() == *url) {
            module->preloadingLinks.push_back(link);
            document->scheduleModuleScripts();
            return;
        }
    }

    auto crossOrigin = link->crossOrigin();
    auto credentials =
        crossOrigin && crossOrigin.value()->equalsIgnoreCase("use-credentials")
            ? RequestCredentials::Include
            : RequestCredentials::SameOrigin;
    auto integrity =
        link->getAttribute(link->starfish()->staticStrings()->m_integrity);
    DeferredScriptDownloadClient::requestDynamicImportedScriptOrItsSubScript(
        link->executionContext(), url, nullptr, credentials,
        new ReferrerURL(document->documentURI(), scriptReferrerPolicy(link)),
        nonce, integrity, link);
}

void HTMLScriptElement::requestDynamicImportedModule(
    ExecutionContext* executionContext, ResourceURL* targetURL,
    Promise* promise, Optional<ScriptFetchOptions*> options)
{
    auto* document = executionContext->document();
    auto& moduleScripts = document->moduleScripts();
    for (auto* ms : moduleScripts) {
        if (ms->url && *ms->url.value() == *targetURL) {
            ms->promiseForDynamicLoadedModule.push_back(promise);
            document->scheduleModuleScripts();
            return;
        }
    }

    auto credentials =
        options ? options.value()->credentials : RequestCredentials::SameOrigin;
    auto policy =
        options ? options.value()->referrerPolicy : document->referrerPolicy();
    auto* referrer = options
                         ? new ReferrerURL(options.value()->referrerURL, policy)
                         : new ReferrerURL(document->documentURI(), policy);
    DeferredScriptDownloadClient::requestDynamicImportedScriptOrItsSubScript(
        executionContext, targetURL, promise, credentials, referrer,
        options ? options.value()->nonce : String::emptyString);
}
} // namespace Starfish
