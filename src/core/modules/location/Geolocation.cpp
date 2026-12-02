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
#include "PlatformIntegrationData.h"
#include "core/modules/location/Geolocation.h"
#include "core/modules/location/PositionError.h"
#include "core/modules/location/Geoposition.h"
#include "core/modules/location/Coordinates.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/profiling/Profiling.h"
#include "core/dom/Document.h"
#include "core/page/WebView.h"
#include "core/page/BrowsingContext.h"
#include "core/page/Window.h"
#include "platform/loader/ResourceURL.h"

namespace Starfish {

// CDP Emulation.setGeolocationOverride state (process-wide; single-target).
static bool s_geoOverrideActive = false;
static double s_geoOverrideLat = 0;
static double s_geoOverrideLng = 0;
static double s_geoOverrideAccuracy = 0;

void Geolocation::setOverride(double latitude, double longitude,
                              double accuracy)
{
    s_geoOverrideActive = true;
    s_geoOverrideLat = latitude;
    s_geoOverrideLng = longitude;
    s_geoOverrideAccuracy = accuracy;
}

void Geolocation::clearOverride()
{
    s_geoOverrideActive = false;
}

bool Geolocation::hasOverride()
{
    return s_geoOverrideActive;
}

double Geolocation::overrideLatitude()
{
    return s_geoOverrideLat;
}

double Geolocation::overrideLongitude()
{
    return s_geoOverrideLng;
}

double Geolocation::overrideAccuracy()
{
    return s_geoOverrideAccuracy;
}

// Build a Geoposition from the active override and deliver it via the success
// callback on the message loop (async, matching the spec and the engine's
// existing idler-based delivery).
static void deliverOverridePosition(Document* document, GeoPositionCallback cb,
                                    void* cbData)
{
    Coordinates* coords = new Coordinates(
        document, s_geoOverrideLat, s_geoOverrideLng, Optional<double>(),
        s_geoOverrideAccuracy, Optional<double>(), Optional<double>(),
        Optional<double>());
    Geoposition* pos = new Geoposition(document, coords, 0);
    if (cb) {
        cb(document, pos, cbData);
    }
}

// https://w3c.github.io/webappsec-secure-contexts/#is-url-trustworthy
// shortcut: of 127.0.0.0/8 only 127.0.0.1 counts, and a blob: URL is not
// trusted through its origin; widen if pages need them.
static bool isPotentiallyTrustworthy(ResourceURL* url)
{
    if (url->isAboutURL() || url->isDataURL() || url->isFileURL() ||
        url->isWSSURL() ||
        url->protocolKind() == ResourceURL::Protocol::HTTPS_PROTOCOL) {
        return true;
    }
    if (!url->isHTTPFamilyURL() && !url->isWSURL()) {
        return false;
    }
    String* host = url->hostname();
    return host->equals("localhost") || host->endsWith(".localhost") ||
           host->equals("127.0.0.1") || host->equals("[::1]");
}

// HTML "secure context": the environment of a document is secure when its
// top-level creation URL, the top-level document's URL, is potentially
// trustworthy. The embedder's web-security opt-out lifts the requirement;
// web content cannot turn it off.
static bool isSecureContext(Document* document)
{
    WebView* webView = document->webView();
    return webView->getWebSecurityMode() == LWE::WebSecurityMode::Disable ||
           isPotentiallyTrustworthy(
               webView->mainBrowsingContext()->document()->documentURI());
}

template <PositionError::Error code>
static void callBackWithError(size_t, void* data, void* data2, void* data3)
{
    Document* document = (Document*)data;
    GeoPositionErrorCallback cb = (GeoPositionErrorCallback)data2;
    cb(document, new PositionError(document->executionContext(), code), data3);
}

bool Geolocation::denyIfNotAllowed(GeoPositionErrorCallback errorCb,
                                   void* errorCbData)
{
    void (*callBack)(size_t, void*, void*, void*) = nullptr;
    if (!m_document->isFullyActive()) {
        // getCurrentPosition() and watchPosition() step 1.
        callBack =
            callBackWithError<PositionError::Error::POSITION_UNAVAILABLE>;
    } else if (!m_document->allowedToUseSelfFeature(false) ||
               !isSecureContext(m_document)) {
        callBack = callBackWithError<PositionError::Error::PERMISSION_DENIED>;
    } else {
        return false;
    }
    m_document->webView()->messageLoop()->addIdler(
        window(), callBack, m_document, (void*)errorCb, errorCbData);
    return true;
}

#if !defined(STARFISH_TIZEN_CAPI_LOCATION_MANAGER_ENABLED)
Geolocation* Geolocation::create(Document* document)
{
    return new Geolocation(document);
}
#endif

Geolocation::Geolocation(Document* document)
    : ScriptWrappable(this)
    , DocumentHoldable(document)
{
}

bool Geolocation::getCurrentPositionPreprocessing(
    GeoPositionCallback cb, void* cbData, GeoPositionErrorCallback errorCb,
    void* errorCbData, bool enableHighAccuracy, int32_t timeout,
    int32_t maximumAge)
{
    if (timeout == 0) {
        m_document->webView()->messageLoop()->addIdler(
            window(),
            [](size_t, void* data, void* data2, void* data3) {
                Document* document = (Document*)data;
                GeoPositionErrorCallback cb = (GeoPositionErrorCallback)data2;
                cb(document,
                   new PositionError(document->executionContext(),
                                     PositionError::Error::TIMEOUT),
                   data3);
            },
            m_document, (void*)errorCb, errorCbData);
        return false;
    }
    return true;
}

void Geolocation::getCurrentPosition(GeoPositionCallback cb, void* cbData,
                                     GeoPositionErrorCallback errorCb,
                                     void* errorCbData, bool enableHighAccuracy,
                                     int32_t timeout, int32_t maximumAge)
{
    if (getCurrentPositionPreprocessing(cb, cbData, errorCb, errorCbData,
                                        enableHighAccuracy, timeout,
                                        maximumAge)) {
        if (s_geoOverrideActive) {
            m_document->webView()->messageLoop()->addIdler(
                window(),
                [](size_t, void* data, void* data2, void* data3) {
                    Document* document = (Document*)data;
                    GeoPositionCallback cb = (GeoPositionCallback)data2;
                    deliverOverridePosition(document, cb, data3);
                },
                m_document, (void*)cb, cbData);
            return;
        }
        m_document->webView()->messageLoop()->addIdler(
            window(),
            [](size_t, void* data, void* data2, void* data3) {
                Document* document = (Document*)data;
                GeoPositionErrorCallback cb = (GeoPositionErrorCallback)data2;
                cb(document,
                   new PositionError(
                       document->executionContext(),
                       PositionError::Error::POSITION_UNAVAILABLE),
                   data3);
            },
            m_document, (void*)errorCb, errorCbData);
    }
}

ScriptBindingInstance* Geolocation::scriptBindingInstance()
{
    return document()->scriptBindingInstance();
}

uint32_t Geolocation::watchPosition(GeoPositionCallback cb, void* cbData,
                                    GeoPositionErrorCallback errorCb,
                                    void* errorCbData, bool enableHighAccuracy,
                                    int32_t timeout, int32_t maximumAge)
{
    if (getCurrentPositionPreprocessing(cb, cbData, errorCb, errorCbData,
                                        enableHighAccuracy, timeout,
                                        maximumAge)) {
        if (s_geoOverrideActive) {
            m_document->webView()->messageLoop()->addIdler(
                window(),
                [](size_t, void* data, void* data2, void* data3) {
                    Document* document = (Document*)data;
                    GeoPositionCallback cb = (GeoPositionCallback)data2;
                    deliverOverridePosition(document, cb, data3);
                },
                m_document, (void*)cb, cbData);
            return 0;
        }
        m_document->webView()->messageLoop()->addIdler(
            window(),
            [](size_t, void* data, void* data2, void* data3) {
                STARFISH_ASSERT(data != nullptr);
                STARFISH_ASSERT(data2 != nullptr);
                Document* document = (Document*)data;
                GeoPositionErrorCallback cb = (GeoPositionErrorCallback)data2;
                cb(document,
                   new PositionError(
                       document->executionContext(),
                       PositionError::Error::POSITION_UNAVAILABLE),
                   data3);
            },
            m_document, (void*)errorCb, errorCbData);
    }
    return 0;
}

void Geolocation::clearWatch(uint32_t watchId)
{
}
} // namespace Starfish
