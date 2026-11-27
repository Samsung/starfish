/*
 * Copyright (c) 2018-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishFetchUtils__
#define __StarfishFetchUtils__

namespace Starfish {

class HTTPHeaderMap;
class ExecutionContext;
class ResourceURL;

class FetchUtils {
public:
    static bool isForbiddenMethod(const String* method);
    static String* normalizeMethod(String* method);
    static bool isCorsSafelistedMethod(const String* method);
    static bool isCorsSafelistedRequestHeader(const String* name,
                                              const String* value);
    static bool isCorsSafelistedRequestHeader(const std::string name,
                                              const std::string value);
    static bool isCorsUnsafeRequestHeaderValue(const std::string& value);
    static bool isCorsUnsafeRequestHeaderByte(unsigned char c);
    static bool isValidLanguageValue(const std::string& value);
    static std::vector<std::string> corsUnsafeRequestHeaderNames(
        HTTPHeaderMap& httpHeaderMap);
    static bool isCORSsafelistedResponseHeaderName(
        const std::string& name, const GCVector<String*>* exposedNames);
    static bool isForbiddenResponseHeaderName(const std::string& name);
    static bool isForbiddenHeaderName(String* name);
    static bool isForbiddenRequestHeader(String* name, String* value);
    // https://w3c.github.io/webappsec-mixed-content/#categorize-settings-object
    // shortcut: only the context's own https origin counts; contexts that
    // inherit a secure ancestor (data:, srcdoc) and http://localhost
    // documents are not restricted. Follow the settings object's secure
    // context state once it is tracked.
    static bool prohibitsMixedSecurityContexts(ExecutionContext* context);
    // https://w3c.github.io/webappsec-secure-contexts/#is-url-trustworthy
    // for http(s) and ws(s) URLs.
    static bool isPotentiallyTrustworthyURL(ResourceURL* url);
};
} // namespace Starfish

#endif
