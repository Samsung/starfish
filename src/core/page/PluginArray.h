/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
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

#ifndef __StarfishPluginArray__
#define __StarfishPluginArray__

#include "binding/ScriptWrappable.h"
#include "binding/DocumentHoldable.h"

namespace Starfish {

// The engine has no PDF viewer, so per the HTML Standard the plugin and MIME
// type lists are empty and no Plugin or MimeType object is ever created; the
// interfaces exist because content tests for them.
// https://html.spec.whatwg.org/multipage/system-state.html#pdf-viewing-support

class MimeType;

class Plugin : public ScriptWrappable, public DocumentHoldable {
public:
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(Plugin)

    String* name() const
    {
        return String::emptyString;
    }
    String* description() const
    {
        return String::emptyString;
    }
    String* filename() const
    {
        return String::emptyString;
    }
    size_t length() const
    {
        return 0;
    }
    Optional<MimeType*> item(unsigned long index) const
    {
        return nullptr;
    }
    Optional<MimeType*> namedItem(String* name) const
    {
        return nullptr;
    }

private:
    Plugin(Document* document);
};

class MimeType : public ScriptWrappable, public DocumentHoldable {
public:
    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MimeType)

    String* type() const
    {
        return String::emptyString;
    }
    String* description() const
    {
        return String::emptyString;
    }
    String* suffixes() const
    {
        return String::emptyString;
    }
    Plugin* enabledPlugin() const
    {
        return m_enabledPlugin;
    }

private:
    MimeType(Document* document, Plugin* enabledPlugin);

    Plugin* m_enabledPlugin;
};

class PluginArray : public ScriptWrappable, public DocumentHoldable {
public:
    PluginArray(Document* document);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(PluginArray)

    void refresh()
    {
    }
    size_t length() const
    {
        return 0;
    }
    Optional<Plugin*> item(unsigned long index) const
    {
        return nullptr;
    }
    Optional<Plugin*> namedItem(String* name) const
    {
        return nullptr;
    }
};

class MimeTypeArray : public ScriptWrappable, public DocumentHoldable {
public:
    MimeTypeArray(Document* document);

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(MimeTypeArray)

    size_t length() const
    {
        return 0;
    }
    Optional<MimeType*> item(unsigned long index) const
    {
        return nullptr;
    }
    Optional<MimeType*> namedItem(String* name) const
    {
        return nullptr;
    }
};
} // namespace Starfish

#endif
