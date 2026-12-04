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

#ifndef __StarfishMimeType__
#define __StarfishMimeType__

namespace Starfish {

class String;

class MimeType {
public:
    MimeType();

    static MimeType parseFromString(String* str);
    // https://mimesniff.spec.whatwg.org/#xml-mime-type
    static bool isXMLMIMEType(String* str);
    // https://mimesniff.spec.whatwg.org/#javascript-mime-type
    static bool isJavaScriptMIMEType(String* str);

    bool isValid();
    bool hasParameter();
    Optional<String*> charset();

    String* type()
    {
        return m_type;
    }
    String* subtype()
    {
        return m_subtype;
    }
    String* parameter()
    {
        return m_parameter;
    }
    void setType(String* type)
    {
        m_type = type;
    }
    void setSubtype(String* subtype)
    {
        m_subtype = subtype;
    }
    void setParameter(String* param)
    {
        m_parameter = param;
    }

    String* string();
    String* stringWithoutParameter();

    void clear();

protected:
    String* m_type;
    String* m_subtype;
    // TODO : store parameter as dictionary
    String* m_parameter;
};
} // namespace Starfish

#endif
