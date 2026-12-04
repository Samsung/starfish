/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#ifndef __StarfishFileList__
#define __StarfishFileList__

#include "core/fileapi/File.h"

namespace Starfish {

class FileList : public ScriptWrappable, public Serializable {
public:
    explicit FileList(ExecutionContext* context)
        : ScriptWrappable(this)
        , m_context(context)
    {
    }

    DECLARE_SCRIPT_BINDING_REQUIRED_FUNCTIONS(FileList)
    bool isSerializable() const override;
    Serializable* toSerializable() const override;
    SerializedData* serialize(SerializingMap& memory) override;
    void deserialize(SerializedData*, DeserializingMap&) const override
    {
    }

    size_t length() const
    {
        return m_files.size();
    }
    Optional<File*> item(uint32_t index) const
    {
        if (index < length()) {
            return m_files[index];
        }
        return {};
    }
    const GCVector<File*>& files() const
    {
        return m_files;
    }
    void append(File* file)
    {
        m_files.push_back(file);
    }

private:
    ExecutionContext* m_context;
    GCVector<File*> m_files;
};

} // namespace Starfish
#endif
