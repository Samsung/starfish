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

#ifndef __StarfishResourceURL__
#define __StarfishResourceURL__

namespace Starfish {

class ExecutionContext;
class WebOrigin;
class FormSubmitData;
class DocumentURL;
class ReferrerURL;

class ResourceURL : public gc {
    friend WebOrigin;

public:
    enum Protocol {
        FILE_PROTOCOL,
        BLOB_PROTOCOL,
        DATA_PROTOCOL,
        ABOUT_PROTOCOL,
        // FILE, BLOB, DATA should be smaller than HTTP
        // (there's code which assumes this)
        HTTP_PROTOCOL,
        HTTPS_PROTOCOL,
        JAVASCRIPT_PROTOCOL,
        WS_PROTOCOL,
        WSS_PROTOCOL,
        UNKNOWN,
    };

    static String* createPercentEncodingString(String* src, bool forForm);
    static String* createPercentDecodingString(const std::string& src,
                                               bool fromForm);

    ResourceURL(const char* url, size_t len)
        : ResourceURL(String::fromUTF8(url, len))
    {
        STARFISH_ASSERT(strlen(url) == len);
    }
    ResourceURL(String* url);
    ResourceURL(String* url, String* baseURL);
    ResourceURL(String* url, String* baseURL,
                Optional<String*> documentEncoding);

    ResourceURL(const ResourceURL& src)
    {
        m_string = src.m_string;
        m_urlString = src.m_urlString;
        m_baseURL = src.m_baseURL;

        m_protocolEnd = src.m_protocolEnd;
        m_usernameStart = src.m_usernameStart;
        m_usernameEnd = src.m_usernameEnd;
        m_passwordEnd = src.m_passwordEnd;
        m_hostEnd = src.m_hostEnd;
        m_portEnd = src.m_portEnd;
        m_pathEnd = src.m_pathEnd;
        m_searchEnd = src.m_searchEnd;
        m_hashEnd = src.m_hashEnd;

        m_protocol = src.m_protocol;
        m_isValid = src.m_isValid;
    }
    virtual ~ResourceURL(){};

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;
    static void fillGCDescriptor(GC_word* desc);

    static ResourceURL* aboutBlankURL()
    {
        return new ResourceURL("about:blank", sizeof("about:blank") - 1);
    }

    static String* mergeDocumentURIWithURIString(
        ExecutionContext* executionContext, String* url);
    static String* mergeDocumentURIWithURIString(String* documentURI,
                                                 String* url);
    String* baseURI() const;

    static bool isValidURL(String* url);
    static Optional<ResourceURL*> parseModuleSpecifier(String* specifier,
                                                       String* base);

    bool isValid()
    {
        return m_isValid;
    }

    bool isFileURL() const
    {
        return m_protocol == FILE_PROTOCOL;
    }

    bool isDataURL() const
    {
        return m_protocol == DATA_PROTOCOL;
    }

    bool isBlobURL() const
    {
        return m_protocol == BLOB_PROTOCOL;
    }

    bool isAboutURL() const
    {
        return m_protocol == ABOUT_PROTOCOL;
    }

    bool isJavascriptURL() const
    {
        return m_protocol == JAVASCRIPT_PROTOCOL;
    }

    bool isUnknownURL() const
    {
        return m_protocol == UNKNOWN;
    }

    bool isHTTPFamilyURL() const
    {
        return m_protocol == HTTP_PROTOCOL || m_protocol == HTTPS_PROTOCOL;
    }

    bool isWSURL() const
    {
        return m_protocol == WS_PROTOCOL;
    }

    bool isWSSURL() const
    {
        return m_protocol == WSS_PROTOCOL;
    }

    String* string() const
    {
        return m_string;
    }

    String* urlString() const
    {
        return m_urlString;
    }

    Protocol protocolKind()
    {
        return m_protocol;
    }

    String* baseURL()
    {
        return m_baseURL;
    }

    // http://foo.com/asdf?asdf=1 -> http://foo.com/asdf
    String* urlStringWithoutSearchPart() const;
    String* getUrlPathString() const;
    // https://url.spec.whatwg.org/#concept-url-serializer
    String* serialize(bool excludeFragment = false);

    bool operator==(const ResourceURL& other) const
    {
        return other.urlString()->equals(m_urlString);
    }

    bool operator!=(const ResourceURL& other) const
    {
        return !operator==(other);
    }

    String* origin();
    String* href();
    ResourceURL* setHref(String* newHref);
    String* protocol();
    ResourceURL* setProtocol(String* newProtocol);
    String* username();
    ResourceURL* setUsername(String* newUsername);
    String* password();
    ResourceURL* setPassword(String* newPassword);
    String* host();
    ResourceURL* setHost(String* newHost);
    String* hostname();
    ResourceURL* setHostname(String* newHostname);
    String* port();
    ResourceURL* setPort(String* newPort);
    String* pathname();
    ResourceURL* setPathname(String* newPathname, bool needRemovingDots = true);
    String* search();
    ResourceURL* setSearch(String* newSearch);
    String* hash();
    ResourceURL* setHash(String* newHash);
    String* getFragmentIdValue();
    StringView lookupFragmentId();

    virtual bool isDocumentURL()
    {
        return false;
    }

    DocumentURL* asDocumentURL()
    {
        STARFISH_ASSERT(isDocumentURL());
        return (DocumentURL*)this;
    }

    virtual bool isReferrerURL()
    {
        return false;
    }

    ReferrerURL* asReferrerURL()
    {
        STARFISH_ASSERT(isReferrerURL());
        return (ReferrerURL*)this;
    }

    static bool isDefaultPortForProtocol(String* port, String* protocol);

protected:
    void resolvePositions();
    void parseURLString(String* baseURL, String* url);
    bool isValidPort();
    ResourceURL* withCredentials(String* newUsername, String* newPassword);

    String* m_string;
    String* m_urlString;
    String* m_baseURL;

    unsigned int m_protocolEnd;
    unsigned int m_usernameStart;
    unsigned int m_usernameEnd;
    unsigned int m_passwordEnd;
    unsigned int m_hostEnd;
    unsigned int m_portEnd;
    unsigned int m_pathEnd;
    unsigned int m_searchEnd;
    unsigned int m_hashEnd;

    enum Protocol m_protocol;

    bool m_isValid;
};

class DocumentURL : public ResourceURL {
public:
    DocumentURL(String* url);
    DocumentURL(String* url, NULLABLE FormSubmitData* formSubmitData);
    DocumentURL(ResourceURL* url);
    DocumentURL(ResourceURL* url, NULLABLE FormSubmitData* formSubmitData);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual bool isDocumentURL() override
    {
        return true;
    }

    NULLABLE FormSubmitData* formSubmitData()
    {
        return m_formSubmitData;
    }

private:
    NULLABLE FormSubmitData* m_formSubmitData;
};

enum class ReferrerPolicy {
    NoReferrer,
    NoReferrerWhenDowngrade,
    Origin,
    OriginWhenCrossOrigin,
    SameOrigin,
    StrictOrigin,
    StrictOriginWhenCrossOrigin,
    UnsafeUrl,
    Empty, // default
};

class ReferrerURL : public ResourceURL {
public:
    ReferrerURL(String* referrer);
    ReferrerURL(String* referrer, String* policy);
    ReferrerURL(String* referrer, ReferrerPolicy policy);
    ReferrerURL(ResourceURL* referrer);
    ReferrerURL(ResourceURL* referrer, String* policy);
    ReferrerURL(ResourceURL* referrer, ReferrerPolicy policy);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    virtual bool isReferrerURL() override
    {
        return true;
    }

    String* referrerString(ResourceURL* url);
    String* referrerPolicyString();
    ReferrerPolicy policy();
    void SetPolicy(ReferrerPolicy policy);
    static bool isValidPolicy(NULLABLE String* policy);
    static ReferrerPolicy policyFromString(String* policy);

private:
    String* originForReferrer();

    ReferrerPolicy m_policy;
};

#define GET_EFFECTIVE_REFERRERPOLICY()                               \
    ReferrerPolicy policy;                                           \
    auto nullable =                                                  \
        getAttribute(starfish()->staticStrings()->m_referrerpolicy); \
    if (nullable.hasValue()) {                                       \
        policy = ReferrerURL::policyFromString(nullable.getValue()); \
    } else {                                                         \
        policy = document()->referrerPolicy();                       \
    }
} // namespace Starfish

#endif
