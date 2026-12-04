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

#ifndef __StarfishFormData__
#define __StarfishFormData__

#include "binding/ScriptWrappable.h"
#include "binding/Iterable.h"
#include "binding/generated/FileOrUSVStringUnion.h"

namespace Starfish {

class Blob;
class File;
class HTMLElement;
class HTMLFormElement;
enum class EncodeType;

class FormDataSetItem : public gc {
public:
    FormDataSetItem(String* name, String* value, String* type);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    FileOrUSVString entryValue() const;

    Optional<File*> m_file;
    String* m_name;
    String* m_value;
    String* m_type;
};

class FormSubmitData : public gc {
public:
    FormSubmitData(GCVector<FormDataSetItem*>* formDataSet, EncodeType enctype,
                   String* method);

    void* operator new(size_t size);
    void* operator new[](size_t size) = delete;

    static String* encodeURLEncoded(const GCVector<FormDataSetItem*>& entries);
    static String* encodeMultipart(const GCVector<FormDataSetItem*>& entries,
                                   std::string& body);

    GCVector<FormDataSetItem*>* m_formDataSet;
    EncodeType m_enctype;
    String* m_method;
};

class FormData : public ScriptWrappable,
                 public Iterable<String*, FileOrUSVString> {
public:
    FormData(ExecutionContext* executionContext,
             Optional<HTMLFormElement*> form = {},
             Optional<HTMLElement*> submitter = {});

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(FormData)

    const GCVector<FormDataSetItem*>& entries() const
    {
        return *m_list;
    }

    void set(String* name, String* value);
    void append(String* name, String* value);
    void append(String* name, Blob* blob, Optional<String*> filename = {});
    void set(String* name, Blob* blob, Optional<String*> filename = {});
    bool has(String* name);
    void remove(String* name);
    Optional<FileOrUSVString> get(String* name);
    GCVector<FileOrUSVString> getAll(String* name) const;
    IterationSource<Optional<String*>, Optional<FileOrUSVString>>*
    startIteration(ScriptExecutionState state) override;

private:
    FormDataSetItem* createFileEntry(String* name, Blob* blob,
                                     Optional<String*> filename);
    void setEntry(FormDataSetItem* entry);
    ExecutionContext* m_executionContext;
    GCVector<FormDataSetItem*>* m_list;
    GCVector<FormDataSetItem*>::iterator findByName(String* name);
};
} // namespace Starfish

#endif
