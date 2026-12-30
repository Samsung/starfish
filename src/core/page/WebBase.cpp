/*
 * Copyright (c) 2019-present Samsung Electronics Co., Ltd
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
#include "PlatformIntegrationData.h"
#include "core/page/UserAgent.h"
#include "core/page/WebBase.h"
#include "core/dom/WebOrigin.h"
#include "core/fileapi/Blob.h"
#include "core/modules/message_loop/Timer.h"
#include "core/modules/message_loop/MessageLoop.h"
#include <mutex>
#include "core/modules/threading/Thread.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/extra/Console.h"
#include "core/util/RandomEngine.h"

#if defined(STARFISH_ANDROID)
#include <sys/system_properties.h>
#endif

namespace Starfish {

#if defined(STARFISH_ENABLE_WORKER)
// Worker threads have independent GC heaps. The shared registry retains
// only native snapshots and never stores or dereferences a GC allocation.
class BlobURLRegistry {
public:
    void add(WebBase* owner, const BlobURLStore& url)
    {
        if (url.m_environmentOrigin->isOpaque()) {
            return;
        }
        auto key = keyFor(url);
        auto* blob = static_cast<Blob*>(url.m_blob);
        auto payload = std::make_shared<WebBase::BlobURLSnapshot>();
        payload->mimeType = blob->type()->toUTF8NonGCString();
        if (blob->size()) {
            payload->bytes.assign(static_cast<const char*>(blob->data()),
                                  blob->size());
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.emplace(
            std::move(key),
            Entry{ reinterpret_cast<uintptr_t>(owner), std::move(payload) });
    }

    std::shared_ptr<const WebBase::BlobURLSnapshot> get(const BlobURLStore& url)
    {
        auto key = keyFor(url);
        std::lock_guard<std::mutex> lock(m_mutex);
        auto iter = m_entries.find(key);
        return iter != m_entries.end() ? iter->second.payload : nullptr;
    }

    void remove(const BlobURLStore& url)
    {
        auto key = keyFor(url);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_entries.erase(key);
    }

    void removeOwnedBy(WebBase* owner)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (auto iter = m_entries.begin(); iter != m_entries.end();) {
            if (iter->second.owner == reinterpret_cast<uintptr_t>(owner)) {
                iter = m_entries.erase(iter);
            } else {
                ++iter;
            }
        }
    }

private:
    static std::string keyFor(const BlobURLStore& url)
    {
        return WebBase::blobURLStoreToString(url, url.m_origin)
            ->toUTF8NonGCString();
    }

    struct Entry {
        uintptr_t owner;
        std::shared_ptr<const WebBase::BlobURLSnapshot> payload;
    };
    std::mutex m_mutex;
    std::unordered_map<std::string, Entry> m_entries;
};
#endif

WebBase::WebBase(Starfish* starfish, MessageLoop* messageLoop, Timer* timer,
                 const char* locale, const char* timezoneID,
                 String* customUserAgentString)
    : StarfishHoldable(starfish)
    , m_timezoneID(String::fromUTF8(timezoneID, strlen(timezoneID)))
    , m_customUserAgentString(customUserAgentString)
    , m_messageLoop(messageLoop)
    , m_timer(timer)
    , m_console(new Console(this))
    , m_webSecurityMode(LWE::WebSecurityMode::Enable)
    , m_useHttp2(false)
    , m_videoOverlayEnabled(false)
{
    STARFISH_ASSERT(starfish != nullptr && locale != nullptr &&
                    timezoneID != nullptr && customUserAgentString != nullptr);
    UErrorCode err = U_ZERO_ERROR;
    char buf[512];
    auto len = uloc_getName(locale, buf, sizeof(buf), &err);
    // A name that fills buf is left unterminated (only a warning), so it is
    // treated like a failure.
    if (U_FAILURE(err) || len <= 0 || len >= (int32_t)sizeof(buf)) {
        // uloc_getName() reports success for an empty locale, so an embedder
        // without a system language (e.g. dali-extension web-engine-lwe when
        // vconf is unreachable) would surface an empty navigator.language.
        // HTML NavigatorLanguage must expose a well-formed language tag, so
        // fall back to the ICU default locale.
        STARFISH_LOG_ERROR(
            "there is an error while parsing locale %s. use default instead",
            locale);
        const char* defaultLocale = uloc_getDefault();
        if (defaultLocale != nullptr) {
            err = U_ZERO_ERROR;
            len = uloc_getName(defaultLocale, buf, sizeof(buf), &err);
        } else {
            len = 0;
        }
        if (U_FAILURE(err) || len <= 0 || len >= (int32_t)sizeof(buf)) {
            // The default locale itself can be empty; still keep a
            // well-formed language tag.
            buf[0] = 'e';
            buf[1] = 'n';
            len = 2;
        }
    }
    // ICU maps the C/POSIX locale to "en_US_POSIX", whose tag would be
    // "en-US-u-va-posix"; a user language is plain "en-US".
    static const char posixSuffix[] = "_POSIX";
    const size_t posixLength = sizeof(posixSuffix) - 1;
    if (len > (int32_t)posixLength &&
        !memcmp(buf + len - posixLength, posixSuffix, posixLength)) {
        len -= posixLength;
    }
    buf[len] = 0;
    // HTML navigator.language is a BCP 47 language tag, while ICU locale IDs
    // use "_" separators (ko_KR).
    // https://html.spec.whatwg.org/multipage/system-state.html#dom-navigator-language
    char tag[sizeof(buf)];
    err = U_ZERO_ERROR;
    int32_t tagLength = uloc_toLanguageTag(buf, tag, sizeof(tag), true, &err);
    m_locale = U_SUCCESS(err) && tagLength > 0 ? std::string(tag, tagLength)
                                               : std::string("en");

#ifndef STARFISH_THREAD_POOL_SIZE
#define STARFISH_THREAD_POOL_SIZE 6
#endif
    m_threadPool = new ThreadPool(STARFISH_THREAD_POOL_SIZE, m_messageLoop);
}

WebBase::~WebBase()
{
    clearBlobURLStore();
}

bool WebBase::stringToBlobURLString(String* url, BlobURLStore& store)
{
    if (!url->startsWith("blob:", false)) {
        return false;
    }
    auto fragment = url->find("#");
    if (fragment != SIZE_MAX) {
        url = url->substring(0, fragment);
    }
    size_t idx = url->lastIndexOf('/');
    if (idx == SIZE_MAX || idx < 5) {
        return false;
    }
    store.m_origin = url->substring(5, idx - 5);

    idx++;
    if (idx >= url->length()) {
        return false;
    }
    String* uuid = url->substring(idx, url->length() - idx);

    auto utf8Data = uuid->toUTF8NonGCString();
    const char* str = utf8Data.data();
    // Exactly 8-4-4-4-12 hex digits; sscanf alone would also take signs,
    // spaces and short groups.
    if (strlen(str) != 36) {
        return false;
    }
    for (size_t i = 0; i < 36; i++) {
        bool isDash = i == 8 || i == 13 || i == 18 || i == 23;
        if (isDash ? str[i] != '-' : !isxdigit((unsigned char)str[i])) {
            return false;
        }
    }

    unsigned int a, b0, b1, c0, c1, d;
    if (sscanf(str, "%8X-%4X-%4X-%4X-%4X%8X", &a, &b0, &b1, &c0, &c1, &d) !=
        6) {
        return false;
    }
    store.m_blob = nullptr;
    store.m_a = a;
    store.m_b = (b0 << 16) | b1;
    store.m_c = (c0 << 16) | c1;
    store.m_d = d;
    return true;
}

String* WebBase::blobURLStoreToString(BlobURLStore store, String* origin)
{
    UTF8StringDataNonGCStd url = "blob:";
    url += origin->toUTF8NonGCString();
    url += "/";

    char buf[40];
    snprintf(buf, sizeof(buf), "%08x-%04x-%04x-%04x-%04x%08x",
             (unsigned)store.m_a, (unsigned)(store.m_b >> 16),
             (unsigned)(store.m_b & 0xFFFF), (unsigned)(store.m_c >> 16),
             (unsigned)(store.m_c & 0xFFFF), (unsigned)store.m_d);
    url += buf;
    return String::createASCIIString(url.data(), url.size());
}

BlobURLStore WebBase::createBlobURLStore(void* ptr)
{
    BlobURLStore a;
    a.m_blob = ptr;
    std::uniform_int_distribution<uint32_t> distribution;
    a.m_a = distribution(randomEngine());
    // A version 4 UUID (RFC 4122 4.4): fixed version and variant bits.
    a.m_b = (distribution(randomEngine()) & 0xFFFF0FFF) | 0x00004000;
    a.m_c = (distribution(randomEngine()) & 0x3FFFFFFF) | 0x80000000;
    a.m_d = distribution(randomEngine());
    return a;
}

GCUnorderedSet<BlobURLStore>::iterator WebBase::findBlobURLStoreByPointer(
    GCUnorderedSet<BlobURLStore>& set, void* ptr)
{
    // shortcut: linear scan, entries are keyed by the random UUID; add a
    // pointer index if pages start holding many blob URLs at once.
    auto iter = set.begin();
    while (iter != set.end() && iter->m_blob != ptr) {
        ++iter;
    }
    return iter;
}

BlobURLStore WebBase::addBlobInBlobURLStore(Blob* ptr, WebOrigin* origin)
{
    BlobURLStore a = createBlobURLStore(ptr);
    a.m_origin = origin->blobURLOrigin();
    a.m_environmentOrigin = origin;
    m_urlBlobStore.insert(a);
#if defined(STARFISH_ENABLE_WORKER)
    if (m_workerBlobURLRegistry) {
        m_workerBlobURLRegistry->add(this, a);
    }
#endif
    return a;
}

void WebBase::removeBlobFromBlobURLStore(Blob* ptr)
{
    for (auto iter = m_urlBlobStore.begin(); iter != m_urlBlobStore.end();) {
        if (iter->m_blob == ptr) {
#if defined(STARFISH_ENABLE_WORKER)
            if (m_workerBlobURLRegistry) {
                m_workerBlobURLRegistry->remove(*iter);
            }
#endif
            iter = m_urlBlobStore.erase(iter);
        } else {
            ++iter;
        }
    }
}

// https://w3c.github.io/FileAPI/#blob-url-resolve
bool WebBase::isValidBlobURL(BlobURLStore& store)
{
    auto iter = m_urlBlobStore.find(store);
    if (iter == m_urlBlobStore.end() || !store.m_origin ||
        !iter->m_origin->equals(store.m_origin)) {
        return false;
    }
#if defined(STARFISH_ENABLE_WORKER)
    if (m_workerBlobURLRegistry && !iter->m_environmentOrigin->isOpaque() &&
        !m_workerBlobURLRegistry->get(store)) {
        // Another realm in the same partition revoked this URL.
        m_urlBlobStore.erase(iter);
        return false;
    }
#endif
    store.m_blob = iter->m_blob;
    store.m_environmentOrigin = iter->m_environmentOrigin;
    return true;
}

bool WebBase::isValidBlobURL(Blob* ptr)
{
    return findBlobURLStoreByPointer(m_urlBlobStore, ptr) !=
           m_urlBlobStore.end();
}

void WebBase::removeBlobFromBlobURLStore(const BlobURLStore& store)
{
    m_urlBlobStore.erase(store);
#if defined(STARFISH_ENABLE_WORKER)
    if (m_workerBlobURLRegistry) {
        m_workerBlobURLRegistry->remove(store);
    }
#endif
}

void WebBase::clearBlobURLStore()
{
#if defined(STARFISH_ENABLE_WORKER)
    if (m_workerBlobURLRegistry) {
        m_workerBlobURLRegistry->removeOwnedBy(this);
    }
#endif
    m_urlBlobStore.clear();
    GCUnorderedSet<BlobURLStore>().swap(m_urlBlobStore);
}

#if defined(STARFISH_ENABLE_WORKER)
std::shared_ptr<BlobURLRegistry> WebBase::workerBlobURLRegistry()
{
    if (!m_workerBlobURLRegistry) {
        m_workerBlobURLRegistry = std::make_shared<BlobURLRegistry>();
        for (const auto& entry : m_urlBlobStore) {
            m_workerBlobURLRegistry->add(this, entry);
        }
    }
    return m_workerBlobURLRegistry;
}

std::shared_ptr<const WebBase::BlobURLSnapshot> WebBase::workerBlobURLSnapshot(
    const BlobURLStore& url, WebOrigin* requester)
{
    if (!m_workerBlobURLRegistry || requester->isOpaque() ||
        !url.m_origin->equals(requester->blobURLOrigin())) {
        return nullptr;
    }
    return m_workerBlobURLRegistry->get(url);
}

void WebBase::revokeWorkerBlobURL(const BlobURLStore& url, WebOrigin* requester)
{
    if (m_workerBlobURLRegistry && !requester->isOpaque() &&
        url.m_origin->equals(requester->blobURLOrigin())) {
        m_workerBlobURLRegistry->remove(url);
    }
}
#endif

#if defined(STARFISH_ANDROID)
static std::string androidUserAgent(const char* formFactor)
{
    char release[PROP_VALUE_MAX] = {};
    __system_property_get("ro.build.version.release", release);
    std::string platform = "Android";
    if (release[0] >= '0' && release[0] <= '9') {
        platform += ' ';
        platform.append(release, strspn(release, "0123456789."));
    }
    return "Mozilla/5.0 (" + platform + "; " + formFactor +
           "; rv:" STARFISH_FIREFOX_COMPAT_VERSION
           ") Gecko/" STARFISH_FIREFOX_COMPAT_VERSION
           " Firefox/" STARFISH_FIREFOX_COMPAT_VERSION " " STARFISH_NAME
           "/" VERSION;
}

const char* defaultUserAgent(bool tablet)
{
    if (tablet) {
        static const std::string ua = androidUserAgent("Tablet");
        return ua.c_str();
    }
    static const std::string ua = androidUserAgent("Mobile");
    return ua.c_str();
}
#endif

String* WebBase::userAgent()
{
    String* custom = customUserAgentString();
    if (custom->length()) {
        return custom;
    }
    const char* ua = defaultUserAgent();
    return String::createASCIIString(ua, strlen(ua));
}

void WebBase::registerPublicWebViewHandler(
    StarfishPubicWebViewHandlerKind handlerKind,
    std::function<void(void*)> handler)
{
    auto it = m_publicWebViewHandlers.find(handlerKind);
    if (it == m_publicWebViewHandlers.end()) {
        m_publicWebViewHandlers.insert(std::make_pair(handlerKind, handler));
    } else {
        it->second = handler;
    }
}

bool WebBase::containsPublicWebViewHandler(
    StarfishPubicWebViewHandlerKind handlerKind)
{
    auto it = m_publicWebViewHandlers.find(handlerKind);
    if (it != m_publicWebViewHandlers.end()) {
        return true;
    }

    return false;
}

void WebBase::callPublicWebViewHandler(
    StarfishPubicWebViewHandlerKind handlerKind, void* param, bool sync)
{
    auto it = m_publicWebViewHandlers.find(handlerKind);
    if (it == m_publicWebViewHandlers.end()) {
        return;
    }

    if (sync) {
        (it->second)(param);
    } else {
        struct Env : public gc {
            WebBase* webBase;
            StarfishPubicWebViewHandlerKind handlerKind;
            void* param;
        };
        Env* env = new Env();
        env->webBase = this;
        env->handlerKind = handlerKind;
        env->param = param;

        messageLoop()->addIdler(
            nullptr,
            [](size_t, void* env) {
                Env* e = (Env*)env;
                auto it =
                    e->webBase->m_publicWebViewHandlers.find(e->handlerKind);
                if (it != e->webBase->m_publicWebViewHandlers.end()) {
                    (it->second)(e->param);
                }
            },
            env);
    }
}

std::random_device& WebBase::randomEngine()
{
    return RandomEngine::instance().device();
}

LWE::WebSecurityMode WebBase::getWebSecurityMode() const
{
    return m_webSecurityMode;
}

void WebBase::setWebSecurityMode(LWE::WebSecurityMode value)
{
    m_webSecurityMode = value;
}
} // namespace Starfish
