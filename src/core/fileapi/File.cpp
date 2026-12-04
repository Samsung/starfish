/*
 * Copyright (c) 2021-present Samsung Electronics Co., Ltd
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
#include "core/fileapi/File.h"
#include "core/dom/ExecutionContext.h"
#include "core/modules/profiling/Profiling.h"

namespace Starfish {

File::File(ExecutionContext* executionContext,
           const GCVector<BufferSourceOrBlobOrDOMString>& fileBits,
           String* fileName, const FilePropertyBag& options)
    : Blob(executionContext)
    , m_name(fileName)
    , m_lastModified(options.hasLastModified()
                         ? options.lastModified()
                         : static_cast<int64_t>(timestamp()))
{
    initialize(fileBits, static_cast<const BlobPropertyBag&>(options));
}

File::File(ExecutionContext* executionContext, BlobData blobData,
           String* fileName, int64_t lastModified)
    : Blob(executionContext, blobData)
    , m_name(fileName)
    , m_lastModified(lastModified)
{
}

File::File(ExecutionContext* context, Blob* source, String* fileName,
           int64_t lastModified)
    : Blob(context, *source)
    , m_name(fileName)
    , m_lastModified(lastModified)
{
}

class SerializedFileData final : public SerializedBlobData {
public:
    explicit SerializedFileData(File* file)
        : SerializedBlobData(file->type()->toUTF8NonGCString(),
                             static_cast<const uint8_t*>(file->data()),
                             file->size(), file->isClosed())
        , m_name(file->name()->toUTF8NonGCString())
        , m_lastModified(file->lastModified())
    {
    }

    ScriptWrappable* createDeserializingInstance(
        ExecutionContext* context, DeserializingMap&) const override
    {
        return new File(context, restoreBlobData(),
                        String::fromUTF8(m_name.data(), m_name.size()),
                        m_lastModified);
    }

private:
    std::string m_name;
    int64_t m_lastModified;
};

SerializedData* File::serialize(SerializingMap&)
{
    return new SerializedFileData(this);
}

ScriptBindingInstance* File::scriptBindingInstance()
{
    return executionContext()->scriptBindingInstance();
}

} // namespace Starfish
