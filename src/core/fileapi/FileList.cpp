/*
 * Copyright (c) 2026-present Samsung Electronics Co., Ltd
 *
 * This library is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 */

#include "StarfishConfig.h"
#include "core/fileapi/FileList.h"
#include "core/dom/ExecutionContext.h"
#include <EscargotPublic.h>

namespace Starfish {

ScriptBindingInstance* FileList::scriptBindingInstance()
{
    return m_context->scriptBindingInstance();
}

class SerializedFileListData final : public SerializedPlatformObjectData {
public:
    GCVector<SerializedTypedData*> files;
    size_t nestedRecordCount() const override
    {
        return files.size();
    }
    Optional<SerializedTypedData*> nestedRecord(size_t index) const override
    {
        return files[index];
    }

    ScriptWrappable* createDeserializingInstance(
        ExecutionContext* context, DeserializingMap& memory) const override
    {
        auto* list = new FileList(context);
        for (auto* record : files) {
            auto* file =
                Serializer::deserialize(context, record, memory)->asObject();
            list->append(static_cast<File*>(file->extraData()));
        }
        return list;
    }
};

SerializedData* FileList::serialize(SerializingMap& memory)
{
    auto* data = new SerializedFileListData();
    for (auto* file : m_files) {
        data->files.push_back(
            Serializer::serialize(m_context, file->scriptValue(), memory));
    }
    return data;
}

} // namespace Starfish
