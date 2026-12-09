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
#include <set>
#include <string>
#include "binding/ScriptBindingInstance.h"
#include "core/dom/Document.h"
#include "core/dom/ExecutionContext.h"
#include "core/page/BrowsingContext.h"
#include "core/page/History.h"
#include "core/page/Window.h"
#include "browser/history/HistoryManager.h"
#include "core/dom/builder/html/HTMLDocumentBuilder.h"
#include "core/dom/HTMLIFrameElement.h"
#include "core/dom/parser/HTMLParser.h"
#include "core/dom/parser/PreloadScanner.h"
#include "core/dom/HTMLFormElement.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/resource_request/ResourceRequest.h"
#include "core/extra/MimeType.h"
#include "core/dom/WebOrigin.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "core/csp/SecurityPolicyViolationEvent.h"
#include "platform/loader/ResourceURL.h"
#include "platform/loader/ResourceLoader.h"
#include "core/page/WebView.h"

namespace Starfish {

#if defined(STARFISH_ENABLE_NETWORK_PROFILING) || \
    defined(STARFISH_ENABLE_SCRIPT_PROFILING)
uint64_t g_profilingBaseTime;
#endif

// HTML encoding sniffing works on bytes before a tokenizer or decoder exists.
// https://html.spec.whatwg.org/multipage/parsing.html#determining-the-character-encoding
namespace {
    struct ByteRange {
        const char* begin;
        const char* end;

        template <size_t N>
        bool equalsIgnoringCase(const char (&literal)[N]) const
        {
            return end - begin == N - 1 &&
                   std::equal(begin, end, literal, [](unsigned char a, char b) {
                       return ::Starfish::tolower(a) == b;
                   });
        }

        Optional<const char*> encoding() const
        {
            if (begin == end || !isAllASCII(begin, end - begin)) {
                return {};
            }
            return webEncodingName(
                String::createASCIIString(begin, end - begin));
        }
    };

    static bool htmlSpace(char c)
    {
        return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
    }

    static bool utf16Encoding(const char* name)
    {
        return !strcmp(name, "UTF-16LE") || !strcmp(name, "UTF-16BE");
    }

    static Optional<const char*> encodingFromMetaContent(ByteRange content)
    {
        constexpr char charset[] = "charset";
        const char* pos = content.begin;
        while (pos != content.end) {
            pos = std::search(pos, content.end, charset, charset + 7,
                              [](unsigned char a, char b) {
                                  return ::Starfish::tolower(a) == b;
                              });
            if (pos == content.end) {
                return {};
            }
            pos += 7;
            while (pos != content.end && htmlSpace(*pos)) {
                ++pos;
            }
            if (pos == content.end || *pos != '=') {
                continue;
            }
            ++pos;
            while (pos != content.end && htmlSpace(*pos)) {
                ++pos;
            }
            if (pos == content.end) {
                return {};
            }
            if (*pos == '"' || *pos == '\'') {
                char quote = *pos++;
                auto end = std::find(pos, content.end, quote);
                return end == content.end ? Optional<const char*>()
                                          : ByteRange{ pos, end }.encoding();
            }
            auto end = std::find_if(pos, content.end, [](char c) {
                return htmlSpace(c) || c == ';';
            });
            return ByteRange{ pos, end }.encoding();
        }
        return {};
    }

    static bool nextEncodingAttribute(const char*& pos, const char* end,
                                      ByteRange& name, ByteRange& value)
    {
        while (pos != end && (htmlSpace(*pos) || *pos == '/')) {
            ++pos;
        }
        if (pos == end || *pos == '>') {
            return false;
        }
        name.begin = pos++;
        while (pos != end && !htmlSpace(*pos) && *pos != '/' && *pos != '=' &&
               *pos != '>') {
            ++pos;
        }
        name.end = pos;
        while (pos != end && htmlSpace(*pos)) {
            ++pos;
        }
        value = { pos, pos };
        if (pos == end || *pos != '=') {
            return true;
        }
        ++pos;
        while (pos != end && htmlSpace(*pos)) {
            ++pos;
        }
        if (pos != end && (*pos == '"' || *pos == '\'')) {
            char quote = *pos++;
            value.begin = pos;
            pos = std::find(pos, end, quote);
            value.end = pos;
            if (pos != end) {
                ++pos;
            }
        } else {
            value.begin = pos;
            while (pos != end && !htmlSpace(*pos) && *pos != '>') {
                ++pos;
            }
            value.end = pos;
        }
        return true;
    }

    static Optional<const char*> metaEncoding(ByteRange bytes)
    {
        const char* pos = bytes.begin;
        while ((pos = std::find(pos, bytes.end, '<')) != bytes.end) {
            ++pos;
            if (bytes.end - pos >= 3 && !memcmp(pos, "!--", 3)) {
                // The opening dashes can also terminate the comment.
                constexpr char close[] = "-->";
                pos = std::search(pos + 1, bytes.end, close, close + 3);
                if (pos != bytes.end) {
                    pos += 3;
                }
                continue;
            }
            if (pos != bytes.end && *pos == '/' && bytes.end - pos >= 2 &&
                ::Starfish::isalpha(static_cast<unsigned char>(pos[1]))) {
                ++pos;
            } else if (pos != bytes.end &&
                       (*pos == '!' || *pos == '?' || *pos == '/')) {
                pos = std::find(pos, bytes.end, '>');
                continue;
            }
            if (pos == bytes.end ||
                !::Starfish::isalpha(static_cast<unsigned char>(*pos))) {
                continue;
            }
            const char* start = pos;
            while (pos != bytes.end && !htmlSpace(*pos) && *pos != '/' &&
                   *pos != '>') {
                ++pos;
            }
            bool isMeta = start > bytes.begin && start[-1] == '<' &&
                          ByteRange{ start, pos }.equalsIgnoringCase("meta");
            bool sawCharset = false, sawContent = false, sawPragma = false,
                 gotPragma = false;
            Optional<const char*> encoding;
            ByteRange name, value;
            while (nextEncodingAttribute(pos, bytes.end, name, value)) {
                if (!isMeta) {
                    continue;
                }
                if (!sawCharset && name.equalsIgnoringCase("charset")) {
                    sawCharset = true;
                    encoding = value.encoding();
                } else if (!sawContent && name.equalsIgnoringCase("content")) {
                    sawContent = true;
                    if (!sawCharset) {
                        encoding = encodingFromMetaContent(value);
                    }
                } else if (!sawPragma &&
                           name.equalsIgnoringCase("http-equiv")) {
                    sawPragma = true;
                    gotPragma = value.equalsIgnoringCase("content-type");
                }
            }
            if (pos != bytes.end && encoding && (sawCharset || gotPragma)) {
                if (utf16Encoding(encoding.value())) {
                    return "UTF-8";
                }
                if (!strcmp(encoding.value(), "x-user-defined")) {
                    return "windows-1252";
                }
                return encoding;
            }
        }
        return {};
    }

    static Optional<const char*> declaredHTMLEncoding(ByteRange bytes)
    {
        size_t length = bytes.end - bytes.begin;
        if (length >= 6 && !memcmp(bytes.begin, "<\0?\0x\0", 6)) {
            return "UTF-16LE";
        }
        if (length >= 6 && !memcmp(bytes.begin, "\0<\0?\0x", 6)) {
            return "UTF-16BE";
        }
        auto meta = metaEncoding(bytes);
        if (meta || length < 5 || memcmp(bytes.begin, "<?xml", 5)) {
            return meta;
        }

        // The HTML prescan also recognizes a leading XML encoding declaration.
        // It examines only the first 'encoding' before the first '>'.
        const char* start = bytes.begin + 5;
        const char* end = std::find(start, bytes.end, '>');
        if (end == bytes.end) {
            return {};
        }
        constexpr char token[] = "encoding";
        const char* pos =
            std::search(start, end, token, token + sizeof(token) - 1);
        if (pos == end) {
            return {};
        }
        pos += sizeof(token) - 1;
        auto skipControls = [&]() {
            while (pos != end && static_cast<unsigned char>(*pos) <= 0x20) {
                ++pos;
            }
        };
        skipControls();
        if (pos == end || *pos++ != '=') {
            return {};
        }
        skipControls();
        if (pos == end || (*pos != '"' && *pos != '\'')) {
            return {};
        }
        char quote = *pos++;
        start = pos;
        while (pos != end && *pos != quote &&
               static_cast<unsigned char>(*pos) > 0x20) {
            ++pos;
        }
        if (pos == end || *pos != quote) {
            return {};
        }
        auto name = ByteRange{ start, pos }.encoding();
        return name && utf16Encoding(name.value())
                   ? Optional<const char*>("UTF-8")
                   : name;
    }

    // The detector examines a short prefix. A long ASCII preamble cannot
    // establish that the remaining bytes form valid UTF-8.
    static bool validUTF8(const char* bytes, size_t length)
    {
        const auto* data = reinterpret_cast<const uint8_t*>(bytes);
        for (size_t i = 0; i < length;) {
            uint8_t lead = data[i++];
            if (lead < 0x80) {
                continue;
            }
            if (lead < 0xC2 || lead > 0xF4) {
                return false;
            }
            size_t count = lead < 0xE0 ? 1 : (lead < 0xF0 ? 2 : 3);
            if (count > length - i) {
                return false;
            }

            // Limit the first continuation byte to exclude overlong
            // sequences, surrogates, and values above U+10FFFF.
            uint8_t lower = lead == 0xE0 ? 0xA0 : (lead == 0xF0 ? 0x90 : 0x80);
            uint8_t upper = lead == 0xED ? 0x9F : (lead == 0xF4 ? 0x8F : 0xBF);
            if (data[i] < lower || data[i] > upper) {
                return false;
            }
            for (size_t j = 1; j < count; ++j) {
                if ((data[i + j] & 0xC0) != 0x80) {
                    return false;
                }
            }
            i += count;
        }
        return true;
    }

    static Optional<const char*> sniffBOM(const char* bytes, size_t length,
                                          size_t& skip)
    {
        if (length >= 3 && !memcmp(bytes, "\xEF\xBB\xBF", 3)) {
            skip = 3;
            return "UTF-8";
        }
        if (length >= 2 && !memcmp(bytes, "\xFF\xFE", 2)) {
            skip = 2;
            return "UTF-16LE";
        }
        if (length >= 2 && !memcmp(bytes, "\xFE\xFF", 2)) {
            skip = 2;
            return "UTF-16BE";
        }
        return {};
    }
} // namespace

class HTMLResourceClient : public ResourceClient {
public:
    HTMLResourceClient(Resource* res, HTMLDocumentBuilder& builder)
        : ResourceClient(res)
        , m_builder(builder)
        , m_htmlSource(String::emptyString)
        , m_isAllowedResponse(true)
        , m_mediaElementName(nullptr)
    {
    }

    virtual void didHeaderReceived(
        const std::unordered_map<std::string, std::string>& headers)
    {
        processHeaders(headers);
        if (!m_isAllowedResponse) {
            return;
        }

        auto mimetype = MimeType::parseFromString(
            m_resource->resourceRequest()->responseMimeType());
        m_mediaElementName = mediaElementNameForType(mimetype);
        if (!m_mediaElementName) {
            return;
        }

        // The media element fetches its source by itself, so waiting for the
        // navigation body would download the file twice and keep the first
        // copy in memory. Finish the document now and drop the body instead.
        // Canceling inside this callback would mutate the client list that
        // Resource is iterating, so it is deferred.
        size_t handle =
            m_builder.document()->window()->webView()->messageLoop()->addIdler(
                m_builder.document()->window(),
                [](size_t handle, void* data) {
                    HTMLResourceClient* self = (HTMLResourceClient*)data;
                    Resource* resource = self->m_resource;
                    resource->removeIdlerHandle(handle);
                    if (resource->state() != Resource::State::Receiving) {
                        return;
                    }
                    self->finishLoading();
                    resource->cancel();
                },
                this);
        m_resource->pushIdlerHandle(handle);
    }

    void processHeaders(
        const std::unordered_map<std::string, std::string>& headers)
    {
        auto browsingContext =
            m_resource->loader()->document()->browsingContext();

        if (!browsingContext->window()
                 ->performance()
                 ->timing()
                 ->m_responseStart) {
            browsingContext->window()
                ->performance()
                ->timing()
                ->m_responseStart = timestamp();
        }

        auto documentCSP =
            m_resource->loader()->document()->contentSecurityPolicy();
        auto cspHeaderIt = headers.find("Content-Security-Policy");
        if (cspHeaderIt != headers.end()) {
            String* v = String::createASCIIString(cspHeaderIt->second.data(),
                                                  cspHeaderIt->second.size());
            documentCSP->didReceiveHeader(
                v, ContentSecurityPolicyHeaderType::Enforce,
                ContentSecurityPolicyHeaderSource::HTTP);
        }

        if (browsingContext->isTopLevelBrowsingContext()) {
            return;
        }

        auto origin = browsingContext->document()->webOrigin();
        auto parentOrigin =
            browsingContext->parentBrowsingContext()->document()->webOrigin();

        m_isAllowedResponse = true;
        // HTML spec: frame-ancestors overrides X-Frame-Options when present.
        if (documentCSP->hasFrameAncestorsDirective()) {
            GCVector<ResourceURL*> ancestors;
            for (auto bc = browsingContext->parentBrowsingContext();
                 bc != nullptr; bc = bc->parentBrowsingContext()) {
                auto u = bc->document()->webOrigin()->url();
                if (u.hasValue()) {
                    ancestors.push_back(u.value());
                }
            }
            m_isAllowedResponse = documentCSP->allowAncestors(ancestors);
        } else {
            auto it = headers.find(HTTPHeaderMap::kXFrameOptions);
            if (it != headers.end()) {
                // HTML "X-Frame-Options" check: get, decode, and split the
                // header value on U+002C (,), strip leading/trailing HTTP
                // whitespace (TAB/LF/CR/SPACE only) from each token, ASCII
                // lowercase it, and collect the DISTINCT values into a set.
                // Multiple X-Frame-Options headers are joined with ", " by
                // HTTPHeaderMap, so the comma split also covers them. The
                // managed directives are "deny", "sameorigin" and "allowall":
                // if the set holds more than one distinct value AND any managed
                // directive is among them, the directives conflict and framing
                // is blocked. A lone unrecognized value (or several distinct
                // unrecognized values, e.g. "INVALID" plus an empty header) is
                // not a managed directive, so framing is allowed.
                const std::string& raw = it->second;
                std::set<std::string> distinctValues;
                std::string token;
                auto flushToken = [&]() {
                    StringUtils::trimHTTPWhitespace(token);
                    distinctValues.insert(StringUtils::toLowerCase(token));
                };
                for (size_t i = 0; i < raw.size(); i++) {
                    if (raw[i] == ',') {
                        flushToken();
                        token.clear();
                    } else {
                        token.push_back(raw[i]);
                    }
                }
                flushToken();

                bool hasDeny = distinctValues.count("deny") != 0;
                bool hasSameOrigin = distinctValues.count("sameorigin") != 0;
                bool hasAllowAll = distinctValues.count("allowall") != 0;
                bool hasManaged = hasDeny || hasSameOrigin || hasAllowAll;
                if (distinctValues.size() > 1 && hasManaged) {
                    // Conflicting managed directives → blocked.
                    m_isAllowedResponse = false;
                } else if (hasDeny) {
                    m_isAllowedResponse = false;
                } else if (hasSameOrigin) {
                    if (!origin->isSameOrigin(parentOrigin)) {
                        m_isAllowedResponse = false;
                    }
                }
                // Lone "allowall", unrecognized, or empty values → allow.
            }
        }
        if (!m_isAllowedResponse) {
            browsingContext->sourceElement()->markContentDocumentDisabled();
            STARFISH_LOG_WARN(
                "Refused to display in iframe according to "
                "X-Frame-Options or CSP frame-ancestors");
        }
#if defined(STARFISH_WEBWORKER_NOT_HOST)
        auto request = m_resource->resourceRequest();
        if (request->isRedirected()) {
            auto csp = browsingContext->document()->contentSecurityPolicy();
            auto resourceURL = new ResourceURL(request->lastLocation().data(),
                                               request->lastLocation().size());
            auto f = [](SecurityPolicyViolationEvent* event,
                        ExecutionContext* executionContext) {
                STARFISH_ASSERT(event != nullptr);
                STARFISH_ASSERT(executionContext != nullptr);

                auto parentBrowsingContext = executionContext->document()
                                                 ->browsingContext()
                                                 ->parentBrowsingContext();
                if (parentBrowsingContext) {
                    parentBrowsingContext->document()->dispatchEventByUA(event);
                } else {
                    executionContext->document()->dispatchEventByUA(event);
                }
            };

            if (csp->allowSource(CSPDirectives::FrameSrc, resourceURL, f) ==
                false) {
                m_isAllowedResponse = false;
                browsingContext->sourceElement()->markContentDocumentDisabled();
            }
        }
#endif
    }

    virtual void didLoadFailed()
    {
        ResourceClient::didLoadFailed();
        if (m_builder.m_document->window()->webView()->showLoadFailMsg()) {
            m_htmlSource = String::createASCIIString(
                "<div style='text-align:center;margin-top:50px;'>Cannot open "
                "page ");
            m_htmlSource = m_htmlSource->concat(m_resource->url()->urlString());
            m_htmlSource =
                m_htmlSource->concat(String::createASCIIString("</div>"));
        }
#ifdef STARFISH_ENABLE_TEST
        if (getenv("REF_TEST_STATE") && atoi(getenv("REF_TEST_STATE")) > 0) {
            m_htmlSource = m_htmlSource->concat(String::createASCIIString(
                "<sfrtfailed>Reference test load fail</sfrtfailed>"));
        }
#endif
        // A network error has no response, so no type to present it as.
        load(MimeType());
    }

    virtual void didDataReceived(const char* buffer, size_t length)
    {
        if (m_mediaElementName) {
            return;
        }
        m_buffer.insert(m_buffer.end(), &buffer[0], &buffer[length]);
    }

    virtual void didLoadFinished()
    {
        ResourceClient::didLoadFinished();
        finishLoading();
    }

    void finishLoading()
    {
        m_builder.m_document->window()->performance()->timing()->m_responseEnd =
            timestamp();

        auto mimetype = MimeType::parseFromString(
            m_resource->resourceRequest()->responseMimeType());
        if (!m_isAllowedResponse) {
            load(mimetype);
            return;
        }

        auto& headers = m_resource->resourceRequest()->responseHeaderMap();
        auto it = headers.find(HTTPHeaderMap::kReferrerPolicy);

        if (it != headers.end()) {
            m_builder.document()->m_referrerPolicy =
                ReferrerURL::policyFromString(
                    String::fromUTF8(it->second.data(), it->second.size()));
        }

        String* contentLanguage =
            m_resource->resourceRequest()->contentLanguage();
        if (!contentLanguage->isEmpty()) {
            m_builder.document()->setContentLanguage(contentLanguage);
        }

        if (!(m_resource->resourceRequest()->lastLocation() == "")) {
            // Change documentURI and last history when request was redirected.
            ResourceURL* newURL = nullptr;
            auto newURLString = String::createASCIIString(
                m_resource->resourceRequest()->lastLocation().data(),
                m_resource->resourceRequest()->lastLocation().size());

            if (ResourceURL::isValidURL(newURLString) == false) {
                auto baseURLString = String::createASCIIString(
                    m_resource->resourceRequest()->lastEffectiveURL().data(),
                    m_resource->resourceRequest()->lastEffectiveURL().size());
                newURL = new ResourceURL(newURLString, baseURLString);
            } else {
                newURL = new ResourceURL(newURLString);
            }

            m_builder.document()->setDocumentURI(newURL);
            m_builder.document()->setBaseURL(newURL);
            m_builder.document()->setWebOrigin(
                WebOrigin::createDocumentOrigin(newURL));
            m_builder.document()
                ->window()
                ->history()
                ->historyManager()
                ->replace(newURL);
        }
        String* mimeEssence = mimetype.stringWithoutParameter();
        if (!mimeEssence->startsWith("image/", false)) {
            decodeDocument(mimetype, mimeEssence);
        }
        if (m_resource->resourceRequest()->referrer()) {
            m_builder.document()->setReferrer(
                m_resource->resourceRequest()->referrer());
        }
        // The document's content type is the response MIME type's essence
        // (https://dom.spec.whatwg.org/#concept-document-content-type);
        // An XML MIME type response is loaded as a document whose type
        // is "xml", even though the HTML parser still parses it here
        // (https://html.spec.whatwg.org/multipage/document-lifecycle.html#read-xml).
        if (!mimeEssence->isEmpty()) {
            m_builder.document()->setContentType(mimeEssence);
            m_builder.document()->setTypeIsXML(
                MimeType::isXMLMIMEType(mimeEssence));
        }
        m_builder.document()->resourceLoader().updateDocumentOpenTime();
        load(mimetype);
    }

    void decodeDocument(MimeType& mime, String* essence)
    {
        Document* document = m_builder.document();
        size_t length = m_buffer.size();
        const char* bytes = length ? m_buffer.data() : "";
        size_t skip = 0;
        auto encoding = sniffBOM(bytes, length, skip);
        if (!encoding) {
            auto charset = mime.charset();
            if (charset) {
                encoding = webEncodingName(charset.value());
            }
        }
        if (!encoding && (essence->isEmpty() || essence->equals("text/html"))) {
            encoding = declaredHTMLEncoding({ bytes, bytes + length });
            Optional<Document*> parent = document->parentDocument();
            if (!encoding && parent &&
                document->webOrigin()->isSameOrigin(parent->webOrigin())) {
                auto inherited = webEncodingName(parent->characterSet());
                if (inherited && !utf16Encoding(inherited.value())) {
                    encoding = inherited;
                }
            }
        }
        if (encoding) {
            auto* name =
                String::fromUTF8(encoding.value(), strlen(encoding.value()));
            document->setCharacterSet(name);
            m_htmlSource =
                TextConverter::decode(name, bytes + skip, length - skip);
        } else if (length) {
            // Keep detection for unlabelled content with no eligible container.
            TextConverter converter(String::emptyString,
                                    String::createASCIIString("UTF-8"), bytes,
                                    length);
            String* detected = converter.encoding();
            if ((essence->isEmpty() || essence->equals("text/html")) &&
                detected->equalsIgnoreCase("utf-8") &&
                !validUTF8(bytes, length)) {
                String* fallback = String::createASCIIString("windows-1252");
                document->setCharacterSet(fallback);
                m_htmlSource = TextConverter::decode(fallback, bytes, length);
            } else {
                m_htmlSource = converter.convert(bytes, length, true);
                document->setCharacterSet(detected);
            }
        }
    }

    void load(MimeType mimetype)
    {
        Document* document = m_builder.document();
        if (!m_isAllowedResponse) {
            m_htmlSource = String::emptyString;
        } else if (m_htmlSource->isEmpty()) {
            if (m_mediaElementName) {
                m_htmlSource = createMediaHTMLSource();
            } else if (mimetype.stringWithoutParameter()->startsWith("image/",
                                                                     false)) {
                String* urlString = resource()->url()->urlString();
                StringBuilder sb;
                // Media documents are in no-quirks mode.
                sb.appendString(
                    "<!DOCTYPE html><html><head></head><body><img src=\"");
                sb.appendString(urlString);
                sb.appendString("\" alt=\"");
                sb.appendString(urlString);
                sb.appendString("\"></img></body></html>");
                m_htmlSource = sb.finalize();

            } else if (resource() && resource()->url() &&
                       resource()->url()->urlString() &&
                       resource()->url()->urlString()->length() > 11 &&
                       resource()->url()->urlString()->startsWith(
                           "javascript:")) {
                String* urlString = resource()->url()->urlString();
                String* script =
                    urlString->substring(11, urlString->length() - 11);
                String* ret = toBrowserString(
                    document->window()->scriptBindingInstance(),
                    evaluateString(document->window()->scriptBindingInstance(),
                                   script));

                StringBuilder sb;
                sb.appendString("<html><head></head><body><text>");
                sb.appendString(ret);
                sb.appendString("</text></body></html>");
                m_htmlSource = sb.finalize();
            }
        } else if (mimetype.type()->equals("text") &&
                   mimetype.subtype()->equals("plain")) {
            StringBuilder sb;
            sb.appendString(
                "<html><head></head><body><pre style=\"word-wrap: break-word; "
                "white-space: pre-wrap;\">");
            sb.appendString(m_htmlSource);
            sb.appendString("</pre></body></html>");
            m_htmlSource = sb.finalize();
        }

        document->m_preloadScanner = new PreloadScanner(document, m_htmlSource);

        m_builder.parseSource(m_htmlSource);
    }

protected:
    GCAtomicVector<char> m_buffer;
    HTMLDocumentBuilder& m_builder;
    String* m_htmlSource;
    bool m_isAllowedResponse;
    // Tag of the element hosting a navigated video/audio response, or nullptr
    // when the response is not a media document.
    const char* m_mediaElementName;

private:
    // HTML "Page load processing model for media": the body holds only the
    // media element, whose src is the response URL. A user agent may style
    // the document, so the element is centered and fit to the viewport.
    String* createMediaHTMLSource()
    {
        StringBuilder sb;
        sb.appendString(
            "<!DOCTYPE html><html><head><style>"
            "html,body{height:100%}"
            "body{margin:0;background:#262626;display:flex;"
            "align-items:center;justify-content:center}"
            "video{max-width:100%;max-height:100%}"
            "</style></head><body><");
        sb.appendString(m_mediaElementName, strlen(m_mediaElementName));
        sb.appendString(" controls autoplay src=\"");
        String* url = resource()->url()->urlString();
        for (size_t i = 0; i < url->length(); i++) {
            char32_t ch = url->charAt(i);
            if (ch == '&') {
                sb.appendString("&amp;");
            } else if (ch == '"') {
                sb.appendString("&quot;");
            } else {
                sb.appendChar(ch);
            }
        }
        sb.appendString("\"></");
        sb.appendString(m_mediaElementName, strlen(m_mediaElementName));
        sb.appendString("></body></html>");
        return sb.finalize();
    }

    static const char* mediaElementNameForType(MimeType& mimetype)
    {
#if defined(STARFISH_ENABLE_MULTIMEDIA)
        // Whether the type is actually playable is left to the media element;
        // its error state stands in for the spec's "not supported" fallback,
        // as there is no download path to fall back to.
        if (mimetype.type()->equals("video")) {
            return "video";
        }
        if (mimetype.type()->equals("audio")) {
            return "audio";
        }
#endif
        return nullptr;
    }
};

void HTMLDocumentBuilder::build(ResourceURL* url, ReferrerURL* referrerURL)
{
#if defined(STARFISH_ENABLE_NETWORK_PROFILING) || \
    defined(STARFISH_ENABLE_SCRIPT_PROFILING)
    if (m_document->browsingContext()->isTopLevelBrowsingContext()) {
        g_profilingBaseTime = timestamp();
    }
#endif

    m_resource = m_document->resourceLoader().fetch(url);
    m_resource->addResourceClient(new HTMLResourceClient(m_resource, *this));
    RequestData* reqData = new RequestData();
    reqData->m_url = url;
    reqData->m_referrer = referrerURL;
    reqData->m_mode = RequestMode::Navigate;
    reqData->m_destination = RequestDestination::Document;

    if (url->urlString()->isEmpty() ||
        url->urlString()->equals("about:blank")) {
        reqData->m_syncLevel = RequestSyncLevel::AlwaysSync;
    } else {
        reqData->m_syncLevel = RequestSyncLevel::NeverSync;
    }
    m_resource->request(reqData, true);
}

void HTMLDocumentBuilder::parseSource(String* source)
{
    m_parser = new HTMLParser(starfish(), m_document, source);
    m_parser->startParse();
    m_parser->parseStep();
}

void HTMLDocumentBuilder::build(String* str)
{
    m_document->resourceLoader().markDocumentOpenState();
    HTMLParser parser(starfish(), m_document, str);
    parser.startParse();
    parser.parseStep();
}

void HTMLDocumentBuilder::openFunctionExplicitCalled()
{
    m_parser = new HTMLParser(starfish(), m_document, String::emptyString);
    m_parser->startParse();
}

void HTMLDocumentBuilder::resume()
{
    m_parser->parseStep();
}
} // namespace Starfish
