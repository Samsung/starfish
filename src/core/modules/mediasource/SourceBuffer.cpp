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

#ifdef STARFISH_ENABLE_MULTIMEDIA

#include "StarfishConfig.h"
#include "Starfish.h"
#include "core/dom/Event.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/HTMLMediaElement.h"
#include "core/modules/mediasource/MediaSource.h"
#include "core/modules/mediasource/SourceBuffer.h"
#include "core/modules/mediasource/SourceBufferList.h"
#include "core/extra/TimeRanges.h"
#include "platform/multimedia/DemuxerSource.h"
#include "platform/multimedia/MediaPlayer.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/profiling/Profiling.h"
#include "core/modules/threading/Locker.h"
#include "core/modules/threading/Mutex.h"
#include "core/modules/threading/ThreadPool.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"

#include <algorithm>

#define STARFISH_FRAME_EVICTION_BACKWARD_DUR 500

#ifdef STARFISH_MEDIAPLAYER_DEBUG
#define SOURCEBUFFER_TYPE(sb)                 \
    (sb->type()->charAt(0) == 'v'   ? "video" \
     : sb->type()->charAt(0) == 'a' ? "audio" \
                                    : "etc")
#define SOURCEBUFFER_LOG(sb, STR, ...) \
    STARFISH_LOG_INFO(                 \
        "[SourceBuffer|%p|%s] "        \
        "" STR,                        \
        sb, SOURCEBUFFER_TYPE(sb), ##__VA_ARGS__);
#else
#define SOURCEBUFFER_LOG(sb, ...)
#endif

namespace Starfish {

class DemuxerSourceForSourceBuffer : public DemuxerSource {
public:
    DemuxerSourceForSourceBuffer(SourceBufferData* inputBuffer,
                                 SourceBufferDataVector* bufferRemain)
        : m_inputBuffer(inputBuffer)
        , m_bufferRemain(bufferRemain)
        , m_readPos(0)
    {
    }

    virtual int64_t onSeek(int64_t position, SeekWhence whence)
    {
        if (whence == DemuxerSource::SeekWhenceLookSize) {
            return m_bufferRemain->size() + m_inputBuffer->m_data.size();
        } else if (whence == DemuxerSource::SeekWhenceSet) {
            STARFISH_ASSERT(position >= 0);
            if ((int64_t)position <= (int64_t)(m_bufferRemain->size() +
                                               m_inputBuffer->m_data.size())) {
                m_readPos = position;
                return m_readPos;
            } else {
                m_readPos =
                    m_bufferRemain->size() + m_inputBuffer->m_data.size();
                return m_readPos;
            }
        } else if (whence == DemuxerSource::SeekWhenceCurrent) {
            if (position < 0 && m_readPos < (size_t)std::llabs(position)) {
                m_readPos = 0;
            } else if (m_readPos + position >
                       m_bufferRemain->size() + m_inputBuffer->m_data.size()) {
                m_readPos =
                    m_bufferRemain->size() + m_inputBuffer->m_data.size();
            } else {
                m_readPos = m_readPos + position;
            }
            return m_readPos;
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
    }

    virtual void onRead(size_t sizeWantToRead, size_t& sizeSuccessToRead,
                        int& error, uint8_t* buffer)
    {
        sizeSuccessToRead = 0;
        error = 0;
        if (m_readPos < m_bufferRemain->size()) {
            size_t fillAmount;

            if (sizeWantToRead > m_bufferRemain->size() - m_readPos) {
                fillAmount = m_bufferRemain->size() - m_readPos;
            } else {
                fillAmount = sizeWantToRead;
            }

            memcpy(buffer, m_bufferRemain->data() + m_readPos, fillAmount);
            sizeSuccessToRead += fillAmount;
            m_readPos += fillAmount;
        }

        if (sizeSuccessToRead < sizeWantToRead) {
            size_t diff = m_readPos - m_bufferRemain->size();
            size_t fillAmount;
            if (sizeWantToRead - sizeSuccessToRead >
                m_inputBuffer->m_data.size() - diff) {
                fillAmount = m_inputBuffer->m_data.size() - diff;
            } else {
                fillAmount = sizeWantToRead - sizeSuccessToRead;
            }

            memcpy(buffer + sizeSuccessToRead,
                   m_inputBuffer->m_data.data() + diff, fillAmount);
            sizeSuccessToRead += fillAmount;
            m_readPos += fillAmount;
        }
        if (sizeWantToRead != sizeSuccessToRead) {
            error = -1;
        }
    }
    SourceBufferData* m_inputBuffer;
    SourceBufferDataVector* m_bufferRemain;
    size_t m_readPos;
};

struct StreamProcessInfo {
    int64_t m_lastFrameDuration = -1;
    int64_t m_lastDecodeTimestamp = -1;
    int64_t m_highestEndTimestamp = -1;
    bool m_needRandomAccess = false;
};

class DemuxerClientSourceBuffer : public DemuxerClient {
public:
    DemuxerClientSourceBuffer()
        : m_foundError(false)
        , m_isAborted(false)
        , m_currentGroupLastTimestamp(-1)
        , m_timestampOffset(0)
        , m_appendWindowStart(0)
        , m_appendWindowEnd(std::numeric_limits<double>::infinity())
    {
        GC_REGISTER_FINALIZER_NO_ORDER(
            this,
            [](void* obj, void* cd) {
                DemuxerClientSourceBuffer* self =
                    (DemuxerClientSourceBuffer*)obj;
                self->clearAll();
            },
            NULL, NULL, NULL);
    }

    virtual void onDetectStream(const StreamInfo& info)
    {
        m_detectedStream.push_back(info);
    }

    MediaPacketGroup* findRecentPacketGroup(size_t streamIndex)
    {
        for (int i = m_packetGroups.size() - 1; i >= 0; i--) {
            if (m_packetGroups[i]->m_streamIndex == streamIndex) {
                return m_packetGroups[i];
            }
        }
        MediaPacketGroup* newgroup =
            new MediaPacketGroup(streamIndex, SIZE_MAX, nullptr);
        m_packetGroups.push_back(newgroup);
        return newgroup;
    }

    void unsetAllStreamProcessInfo()
    {
        for (size_t i = 0; i < m_streamProcessInfo.size(); i++) {
            m_streamProcessInfo[i].m_lastFrameDuration = -1;
            m_streamProcessInfo[i].m_lastDecodeTimestamp = -1;
            m_streamProcessInfo[i].m_highestEndTimestamp = -1;
            m_streamProcessInfo[i].m_needRandomAccess = true;
        }
    }

    virtual bool onDetectPacket(size_t streamIndex, MediaPacket* packet)
    {
        if (m_streamProcessInfo.size() <= streamIndex) {
            m_streamProcessInfo.resize(streamIndex + 1);
        }
        uint64_t groupTimestampEnd = 0;
        bool ret = false;

        // Step 1 in Coded Frame Processing algorithm
        // For each coded frame in the media segment run the following steps,
        while (true) {
            // 1. Loop Top:
            // Otherwise:
            // Let presentation timestamp be a double precision floating point
            // representation
            // of the coded frame's presentation timestamp in seconds.
            // Let decode timestamp be a double precision floating point
            // representation
            // of the coded frame's decode timestamp in seconds.
            // Negative before the start of the presentation.
            int64_t presentationTimestamp = (int64_t)packet->m_pts;
            int64_t decodeTimestamp = (int64_t)packet->m_dts;

            // 2. Let frame duration be a double precision floating point
            // representation of the coded frame's duration in seconds.
            uint64_t frameDuration = packet->m_duration;

            // TODO 3. If mode equals "sequence" and group start timestamp is
            // set, then run the following steps:

            // 4. If timestampOffset is not 0, then run the following steps:
            if (m_timestampOffset != 0) {
                presentationTimestamp += m_timestampOffset;
                decodeTimestamp += m_timestampOffset;
            }

            // 5. Let track buffer equal the track buffer that the coded frame
            // will be added to.
            StreamProcessInfo& trackbufferInfo =
                m_streamProcessInfo[streamIndex];

            // 6. If last decode timestamp for track buffer is set
            //    and decode timestamp is less than last decode timestamp:
            //    OR
            //    If last decode timestamp for track buffer is set and the
            //    difference
            //    between decode timestamp and last decode timestamp is greater
            //    than 2 times last frame duration:
            if (trackbufferInfo.m_lastDecodeTimestamp != -1) {
                int64_t decodedDiff =
                    decodeTimestamp - trackbufferInfo.m_lastDecodeTimestamp;
                if (decodedDiff < 0 ||
                    decodedDiff > 2 * trackbufferInfo.m_lastFrameDuration) {
                    // If mode equals "segments": Set group end timestamp to
                    // presentation timestamp.
                    // TODO If mode equals "sequence": Set group start timestamp
                    // equal to the group end timestamp.
                    groupTimestampEnd = presentationTimestamp;

                    unsetAllStreamProcessInfo();
                    m_currentGroupLastTimestamp = -1;
                    continue;
                }
            }

            // 7. Let frame end timestamp equal the sum of presentation
            // timestamp and frame duration.
            int64_t frameEndTimestamp =
                presentationTimestamp + (int64_t)frameDuration;

            // 8. If presentation timestamp is less than appendWindowStart, then
            // set the need random access point flag to true, drop the coded
            // frame, and jump to the top of the loop to start processing the
            // next coded frame.
            // 9. If frame end timestamp is greater than appendWindowEnd, then
            // set the need random access point flag to true, drop the coded
            // frame, and jump to the top of the loop to start processing the
            // next coded frame.
            // The rounded times could put a frame on the wrong side.
            double exactStart = packet->m_exactPts + m_timestampOffset;
            double exactEnd = exactStart + packet->m_exactDuration;
            if (exactStart < m_appendWindowStart - packet->m_timeTolerance ||
                exactEnd > m_appendWindowEnd + packet->m_timeTolerance) {
                trackbufferInfo.m_needRandomAccess = true;
                return ret;
            }
            if (presentationTimestamp < 0) {
                // Within the tolerance of 0.
                presentationTimestamp = 0;
            }

            // 10. If the need random access point flag on track buffer equals
            // true, then run the following steps:
            if (trackbufferInfo.m_needRandomAccess) {
                // TODO If the coded frame is not a random access point, then
                // drop the coded frame
                //      and jump to the top of the loop to start processing the
                //      next coded frame.
                // Set the need random access point flag on track buffer to
                // false.
                trackbufferInfo.m_needRandomAccess = false;
            }

            // NOTE: this packet should put to new group
            MediaPacketGroup* group = nullptr;
            if (m_currentGroupLastTimestamp == -1) {
                MediaPacketGroup* newgroup =
                    new MediaPacketGroup(streamIndex, SIZE_MAX, nullptr,
                                         frameDuration, decodeTimestamp);
                m_packetGroups.push_back(newgroup);
                group = newgroup;
            } else {
                group = findRecentPacketGroup(streamIndex);
            }

            // Take ownership of the producer-allocated packet; duration,
            // data, size and hasIdr are already set by the producer.
            packet->m_pts = presentationTimestamp;
            packet->m_dts = decodeTimestamp;
            ret = true;

            group->pushMediaPacket(packet);

            m_currentGroupLastTimestamp = decodeTimestamp;

            // TODO(?) 11-16. Consider overlapped frames

            // 17-19. Update TrackBufferInfo
            trackbufferInfo.m_lastDecodeTimestamp = decodeTimestamp;
            trackbufferInfo.m_lastFrameDuration = frameDuration;
            if (trackbufferInfo.m_highestEndTimestamp < 0 ||
                frameEndTimestamp > trackbufferInfo.m_highestEndTimestamp) {
                trackbufferInfo.m_highestEndTimestamp = frameEndTimestamp;
            }

            // 20. If frame end timestamp is greater than group end timestamp,
            //     then set group end timestamp equal to frame end timestamp.
            if ((uint64_t)frameEndTimestamp > groupTimestampEnd) {
                groupTimestampEnd = frameEndTimestamp;
            }

            // TODO 21. If generate timestamps flag equals true, then set
            // timestampOffset equal to frame end timestamp.
            return ret;
        }
    }

    void setTimestampInfo(double timestampOffset, double appendWindowStart,
                          double appendWindowEnd)
    {
        m_timestampOffset = timestampOffset * 1000;
        m_appendWindowStart = appendWindowStart * 1000;
        m_appendWindowEnd = appendWindowEnd * 1000;
    }

    void setTimestampInfo(SourceBuffer* sourceBuffer)
    {
        m_timestampOffset = sourceBuffer->timestampOffset() * 1000;
        m_appendWindowStart = sourceBuffer->appendWindowStart() * 1000;
        m_appendWindowEnd = sourceBuffer->appendWindowEnd() * 1000;
    }

    void clearAll()
    {
        for (size_t i = 0; i < m_packetGroups.size(); i++) {
            MediaPacketGroup* grp = m_packetGroups[i];
            for (size_t j = 0; j < grp->m_packets.size(); j++) {
                MediaPacket::destroy(grp->m_packets[j]);
            }
            std::vector<MediaPacket*>().swap(grp->m_packets);
        }
        std::vector<StreamInfo>().swap(m_detectedStream);
        std::vector<MediaPacketGroup*>().swap(m_packetGroups);
        std::vector<StreamProcessInfo>().swap(m_streamProcessInfo);
        m_bufferUnprocessed.clear();
    }

    bool m_foundError;
    bool m_isAborted;
    std::vector<StreamInfo> m_detectedStream;
    std::vector<MediaPacketGroup*> m_packetGroups;
    std::vector<StreamProcessInfo> m_streamProcessInfo;
    int64_t m_currentGroupLastTimestamp;
    double m_timestampOffset;
    double m_appendWindowStart;
    double m_appendWindowEnd;
    SourceBufferDataVector m_bufferUnprocessed;
};

SourceBufferData::SourceBufferData(SourceBuffer* buf, const uint8_t* data,
                                   unsigned long length)
    : m_sourceBuffer(buf)
    , m_currentDemuxer(buf->demuxer())
    , m_data(data, data + length)
{
}

DemuxerClientSourceBuffer* SourceBufferData::currentDemuxerClient()
{
    return (DemuxerClientSourceBuffer*)m_currentDemuxer->client(0);
}

SourceBuffer::SourceBuffer(Document* document, String* type)
    : EventTarget()
    , DocumentHoldable(document)
    , m_mode(AppendMode::Segments)
    , m_isAttachedToParent(false)
    , m_updating(false)
    , m_rangeRemovalRunning(false)
    , m_initSegmentCount(0)
    , m_demuxer(nullptr)
    , m_buffered(nullptr)
    , m_timestampOffset(0)
    , m_audioTracks(nullptr)
    , m_videoTracks(nullptr)
    , m_textTracks(nullptr)
    , m_appendWindowStart(0)
    , m_appendWindowEnd(std::numeric_limits<double>::infinity())
    , m_groupStartTimestamp(std::numeric_limits<double>::quiet_NaN())
    , m_groupEndTimestamp(0)
    , m_type(type)
    , m_parentMediaSource(nullptr)
    , m_maxBufferSizeCache(0)
    , m_packetGroupsMutex(new Mutex())
{
    m_demuxer = Demuxer::createDemuxer(m_type);
    m_demuxer->addClient(new DemuxerClientSourceBuffer());

    SOURCEBUFFER_LOG(this, "SourceBuffer::SourceBuffer");
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            SourceBuffer* nr = (SourceBuffer*)obj;
            SOURCEBUFFER_LOG(nr, "SourceBuffer::~SourceBuffer");
            nr->clearAll();
        },
        NULL, NULL, NULL);
}

ExecutionContext* SourceBuffer::executionContext() const
{
    return document()->executionContext();
}

void SourceBuffer::clearAll()
{
    SOURCEBUFFER_LOG(this, "clearAll");
    {
        Locker<Mutex> locker(*m_packetGroupsMutex);
        size_t removedSize = 0;
        for (size_t i = 0; i < m_packetGroups.size(); i++) {
            removedSize += m_packetGroups[i]->m_dataSize;
            std::vector<MediaPacket*>& p = m_packetGroups[i]->m_packets;
            for (size_t j = 0; j < p.size(); j++) {
                MediaPacket::destroy(p[j]);
            }
            std::vector<MediaPacket*>().swap(p);
            delete m_packetGroups[i];
        }
        std::vector<MediaPacketGroup*>().swap(m_packetGroups);
        for (size_t i = 0; i < m_lastBufferedTimestampCachePerStream.size();
             i++) {
            m_lastBufferedTimestampCachePerStream[i] = 0;
        }
        decreaseUsedBufferSize(removedSize);
        setBufferedRangeNeedsUpdate();
    }
    clearPacketAccessCache();
    abortInternal();
}

void SourceBuffer::setUpdating(bool flag, UpdateState state)
{
    STARFISH_ASSERT(isMainThread());
    STARFISH_ASSERT(m_updating != flag);
    m_updating = flag;

    if (!m_parentMediaSource || !m_parentMediaSource->starfish()->isAlive()) {
        return;
    }
    StaticStrings* ss = m_parentMediaSource->starfish()->staticStrings();
    // NOTE Use static strings for event name
    std::vector<String*> events;
    if (m_updating && state == SourceBuffer::Success) {
        events.push_back(ss->m_updatestart.localName());
    } else if (!m_updating) {
        if (state == SourceBuffer::Success) {
            events.push_back(ss->m_update.localName());
        } else if (state == SourceBuffer::Error) {
            events.push_back(ss->m_error.localName());
        } else if (state == SourceBuffer::Abort) {
            events.push_back(ss->m_abort.localName());
        } else {
            STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
        }
        events.push_back(ss->m_updateend.localName());
    } else {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
    for (size_t i = 0; i < events.size(); i++) {
        m_parentMediaSource->attachedMediaElement()->addEventToOperationQueue(
            this, new Event(executionContext(), events[i]));
    }
    if (flag == false && state == SourceBuffer::Success) {
        // propagate update state to mediaSource now.
        m_parentMediaSource->didSourceBufferUpdated(this);

        // Set m_buffered to nullptr for re-calculation in the future
        setBufferedRangeNeedsUpdate();
    }
}

void SourceBuffer::abort()
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer has been removed from from parent "
                               "MediaSource, when executing 'abort' of "
                               "SourceBuffer");
    }

    // If the readyState attribute of the parent media source is not in the
    // "open" state then throw an InvalidStateError exception and abort these
    // steps.
    if (m_parentMediaSource->readyStateValue() != MediaSource::Open) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "readyState of parentMediaSource is not open, "
                               "when executing 'abort' of SourceBuffer");
    }

    // If the range removal algorithm is running, then throw an
    // InvalidStateError exception and abort these steps.
    if (m_rangeRemovalRunning) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is removing a range, when "
                               "executing 'abort' of SourceBuffer");
    }

    abortInternal();
}

void SourceBuffer::abortInternal()
{
    // If the updating attribute equals true, then run the following steps:
    if (m_updating) {
        // Only removeSourceBuffer() gets here during a range removal; its
        // pending task must then leave the buffer alone.
        m_rangeRemovalRunning = false;
        // Queue a task to fire a simple event named abort at this SourceBuffer
        // object.
        // Queue a task to fire a simple event named updateend at this
        // SourceBuffer object.
        setUpdating(false, SourceBuffer::Abort);
        auto currentClient = demuxerClient();
        STARFISH_ASSERT(currentClient);
        currentClient->m_isAborted = true;
    }
    // Run the reset parser state algorithm.
    resetParserState();

    // Set appendWindowStart to the presentation start time.
    // Set appendWindowEnd to positive Infinity.
    m_appendWindowStart = 0;
    m_appendWindowEnd = std::numeric_limits<double>::infinity();

    m_initSegmentCount = 0;
}

DEFINE_EVENT_LISTENER(SourceBuffer, updatestart);
DEFINE_EVENT_LISTENER(SourceBuffer, update);
DEFINE_EVENT_LISTENER(SourceBuffer, updateend);
DEFINE_EVENT_LISTENER(SourceBuffer, error);
DEFINE_EVENT_LISTENER(SourceBuffer, abort);

void SourceBuffer::appendBuffer(const uint8_t* data, unsigned long length)
{
    // Run the prepare append algorithm.
    prepareAppend(length);

    // Add data to the end of the input buffer.
    auto d = new (NoGC) SourceBufferData(this, data, length);

    // Set the updating attribute to true.
    // Queue a task to fire a simple event named updatestart at this
    // SourceBuffer object.
    STARFISH_ASSERT(m_updating == false);
    setUpdating(true, UpdateState::Success);

    // Asynchronously run the buffer append algorithm.
    bufferAppend(d);
}

void SourceBuffer::appendBuffer(ArrayBufferViewOrArrayBuffer buffer)
{
    // BufferSource is not nullable: WebIDL conversion of anything else,
    // null included, throws a TypeError.
    if (buffer.isNoneValue()) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "appendBuffer requires a BufferSource");
    }
    if (buffer.isArrayBufferViewValue()) {
        ScriptArrayBufferView unwrap = buffer.getArrayBufferViewValue();
        appendBuffer(arrayBufferViewRawData(unwrap),
                     arrayBufferViewByteSize(unwrap));
    } else {
        STARFISH_ASSERT(buffer.isArrayBufferValue());
        ScriptArrayBuffer unwrap = buffer.getArrayBufferValue();
        appendBuffer(arrayBufferRawData(unwrap), arrayBufferByteSize(unwrap));
    }
}

void SourceBuffer::prepareAppend(size_t newDataSize)
{
    // 3.5.4 Prepare Append Algorithm

    // If the SourceBuffer has been removed from the sourceBuffers attribute of
    // the parent media source then throw an InvalidStateError exception and
    // abort these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // If recent element error is true, then throw an InvalidStateError
    // exception and abort these steps. MediaSource is exposed to Window only,
    // where recent element error is whether the HTMLMediaElement's error
    // attribute is not null.
    if (m_parentMediaSource->attachedMediaElement()->error()) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "The media element has an error");
    }

    // If the readyState attribute of the parent media source is in the "ended"
    // state then run the following steps:
    if (m_parentMediaSource->readyStateValue() == MediaSource::Ended) {
        // Set the readyState attribute of the parent media source to "open"
        // Queue a task to fire a simple event named sourceopen at the parent
        // media source.
        m_parentMediaSource->setReadyState(MediaSource::Open);
    }

    // Run the coded frame eviction algorithm.
    if (!codedFrameEviction(newDataSize)) {
        SOURCEBUFFER_LOG(
            this, "Failed to make buffer space: throw QUOTA_EXCEEDED_ERR");
        throw new DOMException(executionContext(),
                               DOMException::QUOTA_EXCEEDED_ERR,
                               "SourceBuffer is full");
    }
}

// The asynchronous part of the range removal algorithm, ordered after the
// updatestart event that remove() queued.
class MediaOperationQueueDataRangeRemoval : public MediaOperationQueueData {
public:
    MediaOperationQueueDataRangeRemoval(HTMLMediaElement* p,
                                        SourceBuffer* sourceBuffer,
                                        double start, double end)
        : MediaOperationQueueData(p)
        , m_sourceBuffer(sourceBuffer)
        , m_start(start)
        , m_end(end)
    {
    }
    virtual bool isMediaSourceTask() override
    {
        return true;
    }
    virtual void processOperationQueue() override
    {
        m_mediaElement->processNextOperationQueue();
        m_sourceBuffer->finishRangeRemoval(m_start, m_end);
    }
    SourceBuffer* m_sourceBuffer;
    double m_start;
    double m_end;
};

void SourceBuffer::remove(double start, double end)
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // If duration equals NaN, then throw a TypeError exception and abort these
    // steps.
    double duration = m_parentMediaSource->duration();
    if (std::isnan(duration)) {
        throw new DOMException(
            executionContext(), DOMException::SCRIPT_TYPE_ERR,
            "If Duration is NaN, can not execute remove method");
    }

    // If start is negative or greater than duration, then throw a TypeError
    // exception and abort these steps.
    if (start < 0 || start > duration) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "when executing remove, start must be greater "
                               "than zero and smaller than duration");
    }

    // If end is less than or equal to start or end equals NaN, then throw a
    // TypeError exception and abort these steps.
    if (end <= start || std::isnan(end)) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "when executing remove, end must be greater "
                               "than start and not NaN");
    }

    // If the readyState attribute of the parent media source is in the "ended"
    // state then run the following steps:
    if (parentMediaSource()->readyStateValue() ==
        MediaSource::ReadyState::Ended) {
        // Set the readyState attribute of the parent media source to "open"
        // Queue a task to fire a simple event named sourceopen at the parent
        // media source.
        parentMediaSource()->setReadyState(MediaSource::ReadyState::Open);
    }

    SOURCEBUFFER_LOG(this, "Remove range (%dms->%dms)", (int)(start * 1000),
                     (int)(end * 1000));
    // Range removal: set updating, queue updatestart, then run the coded
    // frame removal asynchronously, so script sees updating as true.
    setUpdating(true, UpdateState::Success);
    m_rangeRemovalRunning = true;
    m_parentMediaSource->attachedMediaElement()
        ->addMediaSourceTaskToOperationQueue(
            new MediaOperationQueueDataRangeRemoval(
                m_parentMediaSource->attachedMediaElement(), this, start, end));
}

void SourceBuffer::finishRangeRemoval(double start, double end)
{
    if (!m_rangeRemovalRunning) {
        return;
    }
    m_rangeRemovalRunning = false;
    // end may be +Infinity, which has no uint64_t value.
    double endMs = end * 1000;
    rangeRemoval(start * 1000,
                 endMs < (double)std::numeric_limits<uint64_t>::max()
                     ? (uint64_t)endMs
                     : std::numeric_limits<uint64_t>::max());
    setUpdating(false, UpdateState::Success);
}

void SourceBuffer::rangeRemoval(uint64_t startTimestamp, uint64_t endTimestamp,
                                StreamType type)
{
    Locker<Mutex> lock(*m_packetGroupsMutex);
    rangeRemovalWithoutGuard(startTimestamp, endTimestamp, type);
}

void SourceBuffer::rangeRemovalWithoutGuard(uint64_t startTimestamp,
                                            uint64_t endTimestamp,
                                            StreamType type)
{
    // 3.5.6 Range Removal
    // Fast path for the dominant append-at-end case: the per-group
    // disjointness test below is `startTimestamp >= grp->m_groupTimestampEnd
    // || ...`, so if startTimestamp >= max(m_groupTimestampEnd) over ALL
    // groups, no group can match and the loop is a guaranteed no-op.
    // m_lastBufferedTimestampCachePerStream holds the per-stream max end
    // (UINT64_MAX sentinel = unknown); every group's m_streamIndex has a
    // cache slot because postBufferAppend grows the cache before inserting
    // groups. Only usable when no slot is the sentinel.
    if (m_lastBufferedTimestampCachePerStream.size()) {
        uint64_t maxBufferedEnd = 0;
        bool cacheUsable = true;
        for (size_t i = 0; i < m_lastBufferedTimestampCachePerStream.size();
             i++) {
            uint64_t end = m_lastBufferedTimestampCachePerStream[i];
            if (end == std::numeric_limits<uint64_t>::max()) {
                cacheUsable = false;
                break;
            }
            if (end > maxBufferedEnd) {
                maxBufferedEnd = end;
            }
        }
        if (cacheUsable && startTimestamp >= maxBufferedEnd) {
            // Identical to a zero-match run of the loop below
            // (removedSize == 0, mutated == false),
            // so m_buffered, if cached, is still valid.
            decreaseUsedBufferSize(0);
            return;
        }
    }
    size_t groupIndex = 0;
    size_t removedSize = 0;
    bool mutated = false;
    size_t removedGroupCount = 0;
    while (groupIndex < m_packetGroups.size()) {
        MediaPacketGroup* grp = m_packetGroups[groupIndex];
        if (!grp) {
            groupIndex++;
            continue;
        }
        // Note : Remove Packets
        //        packet.start < endTimestamp && patcket.end > startTimestamp
        if ((grp->m_streamInfo->type() & type) &&
            !(startTimestamp >= grp->m_groupTimestampEnd ||
              endTimestamp <= grp->m_groupTimestampStart)) {
            if (startTimestamp <= grp->m_groupTimestampStart &&
                grp->m_groupTimestampEnd <= endTimestamp) {
                for (size_t i = 0; i < grp->m_packets.size(); i++) {
                    removedSize += grp->m_packets[i]->m_dataSize;
                    MediaPacket::destroy(grp->m_packets[i]);
                }

                std::vector<MediaPacket*>().swap(grp->m_packets);
                delete grp;
                m_packetGroups[groupIndex] = nullptr;
                removedGroupCount++;
                mutated = true;
                groupIndex++;
                continue;
            } else if (grp->m_groupTimestampStart < startTimestamp &&
                       endTimestamp < grp->m_groupTimestampEnd) {
                // remove center
                size_t holeStart = 0;
                size_t holeEnd = grp->m_packets.size();

                for (size_t i = 0; i < grp->m_packets.size(); i++) {
                    MediaPacket* pkt = grp->m_packets[i];
                    // NOTE pts packets in group are not sorted
                    //      Instead of pts, use dts here
                    if (pkt->m_dts < startTimestamp) {
                        holeStart = i;
                    } else {
                        break;
                    }
                }

                for (size_t i = grp->m_packets.size(); i > 0; i--) {
                    MediaPacket* pkt = grp->m_packets[i - 1];
                    // NOTE pts packets in group are not sorted
                    //      Instead of pts, use dts here
                    if ((pkt->m_dts + pkt->m_duration) > endTimestamp) {
                        holeEnd = i;
                    } else {
                        break;
                    }
                }

                MediaPacketGroup* newGroup = new MediaPacketGroup(
                    grp->m_streamIndex, grp->m_initSegmentIndex,
                    grp->m_streamInfo);
                for (size_t i = holeEnd; i < grp->m_packets.size(); i++) {
                    newGroup->pushMediaPacket(grp->m_packets[i]);
                }

                if (newGroup->m_packets.size()) {
                    grp->m_packets.erase(grp->m_packets.begin() + holeEnd,
                                         grp->m_packets.end());
                    m_packetGroups.insert(m_packetGroups.begin() + groupIndex,
                                          newGroup);
                    groupIndex++;
                } else {
                    delete newGroup;
                }
                for (size_t i = holeStart; i < holeEnd; i++) {
                    removedSize += grp->m_packets[i]->m_dataSize;
                    MediaPacket::destroy(grp->m_packets[i]);
                }
                grp->m_packets.erase(grp->m_packets.begin() + holeStart,
                                     grp->m_packets.begin() + holeEnd);

                if (grp->m_packets.size()) {
                    grp->refresh();
                    groupIndex++;
                } else {
                    delete grp;
                    STARFISH_ASSERT(m_packetGroups[groupIndex] == grp);
                    m_packetGroups[groupIndex] = nullptr;
                    removedGroupCount++;
                    groupIndex++;
                }
                mutated = true;
                continue;
            } else {
                // Remove head or tail
                size_t eraseStart = 0, eraseEnd = grp->m_packets.size();
                if (startTimestamp <= grp->m_groupTimestampStart &&
                    endTimestamp < grp->m_groupTimestampEnd) {
                    // Remove head
                    for (eraseEnd = 0; eraseEnd < grp->m_packets.size();
                         eraseEnd++) {
                        MediaPacket* pkt = grp->m_packets[eraseEnd];
                        // NOTE pts packets in group are not sorted
                        //      Instead of pts, use dts here
                        if (pkt->m_dts >= endTimestamp) {
                            break;
                        }
                    }
                } else {
                    // Remove tail
                    for (eraseStart = grp->m_packets.size(); eraseStart > 0;
                         eraseStart--) {
                        MediaPacket* pkt = grp->m_packets[eraseStart - 1];
                        // NOTE pts packets in group are not sorted
                        //      Instead of pts, use dts here
                        if (pkt->m_dts + pkt->m_duration <= startTimestamp) {
                            break;
                        }
                    }
                }

                if (eraseStart < eraseEnd) {
                    for (size_t i = eraseStart; i < eraseEnd; i++) {
                        removedSize += grp->m_packets[i]->m_dataSize;
                        MediaPacket::destroy(grp->m_packets[i]);
                    }
                    grp->m_packets.erase(grp->m_packets.begin() + eraseStart,
                                         grp->m_packets.begin() + eraseEnd);
                    if (grp->m_packets.size()) {
                        grp->refresh();
                        groupIndex++;
                    } else {
                        delete grp;
                        m_packetGroups[groupIndex] = nullptr;
                        removedGroupCount++;
                        groupIndex++;
                    }
                    mutated = true;
                    continue;
                }
            }
        }
        groupIndex++;
    }

    if (removedGroupCount) {
        m_packetGroups.erase(
            std::remove(m_packetGroups.begin(), m_packetGroups.end(),
                        static_cast<MediaPacketGroup*>(nullptr)),
            m_packetGroups.end());
    }

    if (mutated) {
        auto iter2 = m_packetAccessCachePerStream.begin();
        while (iter2 != m_packetAccessCachePerStream.end()) {
            *iter2 = std::make_pair<size_t, size_t>(SIZE_MAX, SIZE_MAX);
            iter2++;
        }
        for (size_t i = 0; i < m_lastBufferedTimestampCachePerStream.size();
             i++) {
            m_lastBufferedTimestampCachePerStream[i] =
                std::numeric_limits<uint64_t>::max();
        }
    }
    decreaseUsedBufferSize(removedSize);
    if (mutated) {
        // Callers that mutate m_packetGroups themselves must invalidate
        // on their own (see postBufferAppend).
        setBufferedRangeNeedsUpdate();
    }
}

bool SourceBuffer::codedFrameEviction(size_t newDataSize)
{
    // 3.5.14 Coded Frame Eviction Algorithm
    STARFISH_ASSERT(m_isAttachedToParent && m_parentMediaSource);
    // NOTE
    // Data size can be increased by adding extra data
    size_t maxAssume =
        (newDataSize + demuxerClient()->m_bufferUnprocessed.size()) * 1.1;
    SOURCEBUFFER_LOG(
        this, "Run Code Frame Eviction algorithm (new: %d, available: %d)",
        (int)maxAssume, (int)m_parentMediaSource->availableBufferSize());

    // 1. Let new data equal the data that is about to be appended to this
    // SourceBuffer.
    // 2. If the buffer full flag equals false, then abort these steps.
    // NOTE Ignore step2 to try eviction when `bufferFull` caused by assumtion
    // failure of data size

    if (!m_maxBufferSizeCache) {
        size_t maxBufferSize = STARFISH_MAX_MEDIASOURCE_BUFFERSPACE;

        for (size_t i = 0; i < m_streamInfo.size(); i++) {
            for (size_t j = 0; j < m_streamInfo[i].size(); j++) {
                if (m_streamInfo[i][j]->isVideo()) {
                    if (m_streamInfo[i][j]->videoWidth() == 1920 ||
                        m_streamInfo[i][j]->videoHeight() == 1080) {
                        maxBufferSize = std::max(
                            maxBufferSize,
                            (size_t)STARFISH_MAX_MEDIASOURCE_BUFFERSPACE_1080P);
                    } else if (m_streamInfo[i][j]->videoHeight() > 1080 &&
                               m_streamInfo[i][j]->videoWidth() > 1920) {
                        maxBufferSize = std::max(
                            maxBufferSize,
                            (size_t)STARFISH_MAX_MEDIASOURCE_BUFFERSPACE_4K);
                    }
                }
            }
        }

        SOURCEBUFFER_LOG(this,
                         "Run Code Frame Eviction algorithm update max Buffer "
                         "size(new: %fMB)",
                         maxBufferSize / 1024.f / 1024.f);
        m_maxBufferSizeCache = maxBufferSize;
    }
    size_t maxBufferSize = m_maxBufferSizeCache;
    m_parentMediaSource->setMaxBufferSize(maxBufferSize);

    if (maxAssume >= maxBufferSize) {
        return false;
    }

    if (maxAssume >= m_parentMediaSource->availableBufferSize() / 4) {
        HTMLMediaElement* element = m_parentMediaSource->attachedMediaElement();
        double playbackPos = element ? element->currentTime() : 0;
        // Try to remove backward packets
        uint64_t targetPos = (uint64_t)(playbackPos * 1000);
        if (targetPos > STARFISH_FRAME_EVICTION_BACKWARD_DUR) {
            m_parentMediaSource->evict(
                0, targetPos - STARFISH_FRAME_EVICTION_BACKWARD_DUR);
        }
        SOURCEBUFFER_LOG(this, "Remove backward data (available: %d)",
                         (int)m_parentMediaSource->availableBufferSize());
        // TODO Try to remove fragmented forward packets
        if (maxAssume >= m_parentMediaSource->availableBufferSize()) {
            return false;
        }
    }
    return true;
}

DemuxerClientSourceBuffer* SourceBuffer::demuxerClient()
{
    if (m_demuxer && m_demuxer->clientSize() > 0) {
        return (DemuxerClientSourceBuffer*)m_demuxer->client(0);
    }
    return nullptr;
}

// https://www.w3.org/TR/media-source/#sourcebuffer-reset-parser-state
void SourceBuffer::resetParserState()
{
    STARFISH_ASSERT(isMainThread());
    m_demuxer = Demuxer::createDemuxer(m_type);
    m_demuxer->addClient(new DemuxerClientSourceBuffer());
}

// https://www.w3.org/TR/media-source/#sourcebuffer-append-error
void SourceBuffer::appendError()
{
    STARFISH_ASSERT(isMainThread());
    // Run the reset parser state algorithm.
    resetParserState();
    // Set the updating attribute to false.
    // Queue a task to fire a simple event named error at this SourceBuffer
    // object.
    // Queue a task to fire a simple event named updateend at this SourceBuffer
    // object.
    setUpdating(false, UpdateState::Error);
    // Run the end of stream algorithm with the error parameter set to "decode".
    if (m_parentMediaSource) {
        m_parentMediaSource->endOfStreamInternal(MediaSource::Decode);
    }
}

// Return processed size
static size_t tryDemuxing(SourceBufferData* inputBuffer)
{
    // TODO Need to fix (m_demuxer can be replaced by abort())
    STARFISH_ASSERT(!isMainThread());
    // NOTE Do not get demuxer and demuxerClient from sourceBuffer.
    //      They may have been replaced to new one by 'abort()'.
    auto demuxer = inputBuffer->m_currentDemuxer;
    auto client = inputBuffer->currentDemuxerClient();
    DemuxerSourceForSourceBuffer src(inputBuffer, &client->m_bufferUnprocessed);

    SOURCEBUFFER_LOG(inputBuffer->m_sourceBuffer, "findStreamInfo");
    STARFISH_ASSERT(client->m_detectedStream.size() == 0);
    size_t maxPos =
        client->m_bufferUnprocessed.size() + inputBuffer->m_data.size();
    // An empty input buffer needs more data, whatever the byte stream.
    if (!maxPos) {
        return 0;
    }
    if (!demuxer->findStreamInfo(&src, inputBuffer->m_sourceBuffer->type())) {
        STARFISH_LOG_INFO(
            "[MSE] tryDemuxing findStreamInfo failed (len=%d unprocessed=%d)",
            (int)inputBuffer->m_data.size(),
            (int)client->m_bufferUnprocessed.size());
        client->m_foundError = true;
        return maxPos;
    }
    client->setTimestampInfo(inputBuffer->m_sourceBuffer);
    SOURCEBUFFER_LOG(inputBuffer->m_sourceBuffer, "findStreamPacket");
    if (!demuxer->findStreamPacket(&src)) {
        STARFISH_LOG_INFO(
            "[MSE] tryDemuxing findStreamPacket failed (len=%d unprocessed=%d "
            "readPos=%d)",
            (int)inputBuffer->m_data.size(),
            (int)client->m_bufferUnprocessed.size(), (int)src.m_readPos);
        client->m_foundError = true;
        return maxPos;
    }
    return src.m_readPos;
}

static void updateBufferUnprocessed(SourceBufferData* inputBuffer,
                                    size_t processedSize)
{
    STARFISH_ASSERT(isMainThread());
    // NOTE Do not get demuxer and demuxerClient from sourceBuffer.
    //      They may have been replaced to new one by 'abort()'.
    auto client = inputBuffer->currentDemuxerClient();
    SourceBufferDataVector& unp = client->m_bufferUnprocessed;
    size_t lastSize = unp.size();
    size_t amount = processedSize > lastSize ? lastSize : processedSize;
    if (amount >= lastSize) {
        unp.clear();
    } else if (amount > 0) {
        // Drop the consumed head without Vector's per-element eraseImpl
        memmove(unp.data(), unp.data() + amount, lastSize - amount);
        unp.resize(lastSize - amount);
    }
    if (processedSize == inputBuffer->m_data.size() + lastSize) {
        return;
    }
    size_t copyStart = 0;
    size_t copyEnd = inputBuffer->m_data.size();
    if (processedSize > lastSize) {
        copyStart = processedSize - lastSize;
    }
    if (copyEnd > copyStart) {
        size_t oldSize = unp.size();
        unp.resize(oldSize + (copyEnd - copyStart));
        memcpy(unp.data() + oldSize, inputBuffer->m_data.data() + copyStart,
               copyEnd - copyStart);
    }
    SOURCEBUFFER_LOG(inputBuffer->m_sourceBuffer, "Got unprocessed (size %d)",
                     (int)(copyEnd - copyStart));
}

void SourceBuffer::postBufferAppend(SourceBufferData* inputBuffer)
{
    STARFISH_ASSERT(isMainThread());
    // NOTE Do not get demuxer and demuxerClient from sourceBuffer.
    //      They may have been replaced to new one by 'abort()'.
    auto client = inputBuffer->currentDemuxerClient();
    // Check abort flag
    if (client->m_isAborted) {
        STARFISH_ASSERT(inputBuffer->m_sourceBuffer->demuxerClient() != client);
        SOURCEBUFFER_LOG(inputBuffer->m_sourceBuffer,
                         "Aborted. clear demuxed data.");
        // NOTE Delete data before GC does
        client->clearAll();
        return;
    }
    // Handle error
    if (client->m_foundError) {
        inputBuffer->m_sourceBuffer->appendError();
        return;
    }
    // Copy demuxing result to SourceBuffer
    {
        Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
        // Move detected StreamInfo
        if (client->m_detectedStream.size() > 0) {
            GCVector<StreamInfo*> streamInfo;
            if (m_initSegmentCount == 0) {
                initializePacketAccessCache(client->m_detectedStream.size());
            }
            for (size_t i = 0; i < client->m_detectedStream.size(); i++) {
                StreamInfo* info = new (PointerFreeGC)
                    StreamInfo(std::move(client->m_detectedStream[i]));
                GC_REGISTER_FINALIZER_NO_ORDER(
                    info,
                    [](void* obj, void* cd) {
                        StreamInfo* self = (StreamInfo*)obj;
                        self->~StreamInfo();
                    },
                    NULL, NULL, NULL);
                streamInfo.push_back(info);
            }

            m_streamInfo.push_back(std::move(streamInfo));
            setMaxBufferSizeNeedsUpdate();
            m_initSegmentCount++;
            SOURCEBUFFER_LOG(this, "Got init segments: %d",
                             (int)client->m_detectedStream.size());
        }
        // A media segment before the first init segment is an error; a
        // partial or empty append only needs more data.
        if (!m_initSegmentCount && client->m_packetGroups.size()) {
            inputBuffer->m_sourceBuffer->appendError();
            return;
        }
        size_t addedSize = 0;
        // Validate and fill information for detected packetGroup
        for (size_t i = 0; i < client->m_packetGroups.size(); i++) {
            MediaPacketGroup* group = client->m_packetGroups[i];
            group->m_initSegmentIndex = m_initSegmentCount - 1;
            StreamInfo* stream =
                streamInfo(group->m_initSegmentIndex, group->m_streamIndex);
            group->m_streamInfo = stream;
            if (stream->isVideo() && !stream->videoHasFramerate()) {
                // Calculate average framerate for video
                int sampleCount = group->m_packets.size();
                uint64_t totalDuration =
                    group->m_groupTimestampEnd - group->m_groupTimestampStart;
                Framerate framerate = Framerate::createFromLL(
                    (int64_t)sampleCount * 1000, (int64_t)totalDuration);
                if (framerate.isValid()) {
                    stream->setVideoFramerate(framerate);
                    stream->setVideoHasFramerate(true);
                }
            }
            rangeRemovalWithoutGuard(group->m_groupTimestampStart,
                                     group->m_groupTimestampEnd,
                                     stream->type());
            while (group->m_streamIndex >=
                   m_lastBufferedTimestampCachePerStream.size()) {
                m_lastBufferedTimestampCachePerStream.push_back(
                    std::numeric_limits<uint64_t>::max());
            }
            uint64_t& cachedEnd =
                m_lastBufferedTimestampCachePerStream[group->m_streamIndex];
            if (cachedEnd != std::numeric_limits<uint64_t>::max() &&
                cachedEnd < group->m_groupTimestampEnd) {
                cachedEnd = group->m_groupTimestampEnd;
            }
            SOURCEBUFFER_LOG(
                this,
                "Got packetGroup (initIdx%d, streamIdx:%d, count:%d, "
                "dur:%dms->%dms)",
                (int)group->m_initSegmentIndex, (int)group->m_streamIndex,
                (int)group->m_packets.size(), (int)group->m_groupTimestampStart,
                (int)group->m_groupTimestampEnd);
            addedSize += group->m_dataSize;
        }
        // Move detected packetGroups
        m_packetGroups.insert(m_packetGroups.end(),
                              client->m_packetGroups.begin(),
                              client->m_packetGroups.end());
        if (client->m_packetGroups.size()) {
            // Inserting groups changes buffered ranges. Do not rely on the
            // per-group rangeRemovalWithoutGuard calls above (no-op removals
            // no longer invalidate) nor on setUpdating(false, Success)
            // (it early-returns when the parent MediaSource is gone).
            setBufferedRangeNeedsUpdate();
        }
        increaseUsedBufferSize(addedSize);
        std::vector<StreamInfo>().swap(client->m_detectedStream);
        std::vector<MediaPacketGroup*>().swap(client->m_packetGroups);
        std::vector<StreamProcessInfo>().swap(client->m_streamProcessInfo);
    }
    setUpdating(false, UpdateState::Success);
}

// The main-thread end of the buffer append algorithm.
void SourceBuffer::finishBufferAppend(SourceBufferData* inputBuffer,
                                      size_t processedSize)
{
    SOURCEBUFFER_LOG(inputBuffer->m_sourceBuffer, "postBufferAppend");
    // Save unprocessed data
    updateBufferUnprocessed(inputBuffer, processedSize);
    // Move results to sourceBuffer from demuxerClient
    inputBuffer->m_sourceBuffer->postBufferAppend(inputBuffer);
    // Delete SourceBufferData manually (NOGC)
    delete inputBuffer;
}

// The append ends in a task of its own: it is queued behind the updatestart
// event of appendBuffer(), so a page always sees updating as true there and
// can abort the append, however early the other thread is done.
class MediaOperationQueueDataFinishBufferAppend
    : public MediaOperationQueueData {
public:
    MediaOperationQueueDataFinishBufferAppend(HTMLMediaElement* p,
                                              SourceBufferData* inputBuffer,
                                              size_t processedSize)
        : MediaOperationQueueData(p)
        , m_inputBuffer(inputBuffer)
        , m_processedSize(processedSize)
    {
    }
    virtual bool isMediaSourceTask() override
    {
        return true;
    }
    virtual void processOperationQueue() override
    {
        m_mediaElement->processNextOperationQueue();
        SourceBufferData* inputBuffer = m_inputBuffer;
        m_inputBuffer = nullptr;
        SourceBuffer::finishBufferAppend(inputBuffer, m_processedSize);
    }
    // The element drops its queue when its browsing context goes. No task
    // will end the append then, and the data, which the GC does not manage,
    // would keep the SourceBuffer and its document alive.
    virtual void cancelOperation() override
    {
        delete m_inputBuffer;
        m_inputBuffer = nullptr;
    }
    SourceBufferData* m_inputBuffer;
    size_t m_processedSize;
};

// https://www.w3.org/TR/media-source/#sourcebuffer-buffer-append
void SourceBuffer::bufferAppend(SourceBufferData* inputBuffer)
{
    webView()->threadPool()->addWork(
        document()->executionContext(),
        [](void* data) -> void* {
            SourceBufferData* inputBuffer = (SourceBufferData*)data;
            SOURCEBUFFER_LOG(
                inputBuffer->m_sourceBuffer,
                "Run thread: bufferAppend (size %d + unprocessed %d)",
                (int)inputBuffer->m_data.size(),
                (int)inputBuffer->currentDemuxerClient()
                    ->m_bufferUnprocessed.size());
            // Segment Parser Loop
            size_t processedSize = tryDemuxing(inputBuffer);
            // Add post task to main
            inputBuffer->m_sourceBuffer->webView()
                ->messageLoop()
                ->addIdlerWithNoGCRootingInOtherThread(
                    nullptr,
                    [](size_t, void* data, void* data1) {
                        SourceBufferData* inputBuffer = (SourceBufferData*)data;
                        size_t processedSize = (size_t)data1;
                        MediaSource* parent =
                            inputBuffer->m_sourceBuffer->parentMediaSource();
                        HTMLMediaElement* element =
                            parent ? parent->attachedMediaElement() : nullptr;
                        if (element == nullptr) {
                            // No queue is left to order the end with.
                            finishBufferAppend(inputBuffer, processedSize);
                            return;
                        }
                        element->addMediaSourceTaskToOperationQueue(
                            new MediaOperationQueueDataFinishBufferAppend(
                                element, inputBuffer, processedSize));
                    },
                    inputBuffer, (void*)processedSize);
            return nullptr;
        },
        inputBuffer, true);
}

void SourceBuffer::clearPacketAccessCache()
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    auto iter = m_packetAccessCachePerStream.begin();
    while (iter != m_packetAccessCachePerStream.end()) {
        *iter = std::make_pair<size_t, size_t>(SIZE_MAX, SIZE_MAX);
        iter++;
    }
}

bool SourceBuffer::findNearestIdrDTSBefore(size_t streamIdx, uint64_t dts,
                                           uint64_t& outDTS)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    bool found = false;
    uint64_t best = 0;
    for (size_t i = 0; i < m_packetGroups.size(); i++) {
        MediaPacketGroup* grp = m_packetGroups[i];
        if (grp->m_streamIndex != streamIdx ||
            grp->m_groupDtsTimestampStart > dts) {
            continue;
        }
        const std::vector<MediaPacket*>& v = grp->m_packets;
        for (size_t j = 0; j < v.size(); j++) {
            if (v[j]->m_dts > dts) {
                break;
            }
            if (v[j]->m_hasIdr && (!found || v[j]->m_dts > best)) {
                found = true;
                best = v[j]->m_dts;
            }
        }
    }
    if (found) {
        outDTS = best;
    }
    return found;
}

void SourceBuffer::initializePacketAccessCache(size_t streamCount)
{
    for (size_t i = 0; i < streamCount; i++) {
        m_packetAccessCachePerStream.push_back(
            std::make_pair<size_t, size_t>(SIZE_MAX, SIZE_MAX));
        m_lastBufferedTimestampCachePerStream.push_back(
            std::numeric_limits<uint64_t>::max());
    }
}

std::pair<MediaPacket*, size_t> SourceBuffer::findProperMediaPacket(
    size_t streamIdx, uint64_t startPositionInDTSWantToFind)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    return findProperMediaPacketLocked(streamIdx, startPositionInDTSWantToFind);
}

SourceBuffer::MediaPacketView SourceBuffer::copyProperMediaPacket(
    size_t streamIdx, uint64_t startPositionInDTSWantToFind,
    std::vector<uint8_t>& outData)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    MediaPacketView view;
    std::pair<MediaPacket*, size_t> found =
        findProperMediaPacketLocked(streamIdx, startPositionInDTSWantToFind);
    MediaPacket* pkt = found.first;
    if (pkt == nullptr) {
        return view;
    }
    view.m_found = true;
    view.m_dts = pkt->m_dts;
    view.m_pts = pkt->m_pts;
    view.m_duration = pkt->m_duration;
    view.m_dataSize = pkt->m_dataSize;
    view.m_initSegmentIndex = found.second;
    view.m_hasIdr = pkt->m_hasIdr;
    // Copy the encoded bytes while still under the lock so the snapshot
    // outlives any concurrent remove()/eviction that frees `pkt`.
    outData.resize(pkt->m_dataSize);
    if (pkt->m_dataSize > 0) {
        memcpy(outData.data(), pkt->m_data, pkt->m_dataSize);
    }
    return view;
}

SourceBuffer::MediaPacketView SourceBuffer::peekProperMediaPacket(
    size_t streamIdx, uint64_t startPositionInDTSWantToFind)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    MediaPacketView view;
    // findProperMediaPacketLocked records the returned packet in
    // m_packetAccessCachePerStream as if it were consumed, which would make
    // the next lookup for the same DTS return the packet AFTER the peeked
    // one (e.g. the post-seek forward IDR align would then feed from the
    // packet following the keyframe instead of the keyframe itself). A peek
    // must not consume, so restore the cache entry afterwards.
    auto savedCache = m_packetAccessCachePerStream[streamIdx];
    std::pair<MediaPacket*, size_t> found =
        findProperMediaPacketLocked(streamIdx, startPositionInDTSWantToFind);
    m_packetAccessCachePerStream[streamIdx] = savedCache;
    MediaPacket* pkt = found.first;
    if (pkt == nullptr) {
        return view;
    }
    view.m_found = true;
    view.m_dts = pkt->m_dts;
    view.m_pts = pkt->m_pts;
    view.m_duration = pkt->m_duration;
    view.m_dataSize = pkt->m_dataSize;
    view.m_initSegmentIndex = found.second;
    view.m_hasIdr = pkt->m_hasIdr;
    return view;
}

std::pair<MediaPacket*, size_t> SourceBuffer::findProperMediaPacketLocked(
    size_t streamIdx, uint64_t startPositionInDTSWantToFind)
{
    // caller holds m_packetGroupsMutex
    // test cache first
    {
        auto cache = m_packetAccessCachePerStream[streamIdx];
        if (cache.first < m_packetGroups.size()) {
            MediaPacketGroup* grp = m_packetGroups[cache.first];
            if (grp->m_groupTimestampStart <= startPositionInDTSWantToFind &&
                startPositionInDTSWantToFind <= grp->m_groupTimestampEnd) {
                size_t idx = cache.second + 1;
                if (idx < grp->m_packets.size()) {
                    m_packetAccessCachePerStream[streamIdx] =
                        std::make_pair(cache.first, idx);
                    return std::make_pair(grp->m_packets[idx],
                                          grp->m_initSegmentIndex);
                }
            }
        }
    }

    // Resume scan: DTS advances monotonically during normal playback, so the
    // next containing group is at or shortly after the cached group. Cache
    // indices are always coherent with m_packetGroups because every structural
    // mutation resets the cache under m_packetGroupsMutex.
    {
        auto cache = m_packetAccessCachePerStream[streamIdx];
        if (cache.first < m_packetGroups.size()) {
            for (size_t i = cache.first; i < m_packetGroups.size(); i++) {
                MediaPacketGroup* grp = m_packetGroups[i];
                if (grp->m_streamIndex != streamIdx) {
                    continue;
                }
                if (grp->m_groupDtsTimestampStart <=
                        startPositionInDTSWantToFind &&
                    startPositionInDTSWantToFind <=
                        grp->m_groupDtsTimestampEnd) {
                    const std::vector<MediaPacket*>& v = grp->m_packets;
                    for (size_t j = 0; j < v.size(); j++) {
                        if (v[j]->m_dts >= startPositionInDTSWantToFind) {
                            m_packetAccessCachePerStream[streamIdx] =
                                std::make_pair(i, j);
                            return std::make_pair(v[j],
                                                  grp->m_initSegmentIndex);
                        }
                    }
                }
            }
        }
    }

    std::pair<size_t, uint64_t> nearestPacketGroupInfo =
        std::make_pair(SIZE_MAX, std::numeric_limits<uint64_t>::max());

    for (size_t i = 0; i < m_packetGroups.size(); i++) {
        MediaPacketGroup* grp = m_packetGroups[i];
        if (grp->m_streamIndex == streamIdx) {
            if (grp->m_groupDtsTimestampStart <= startPositionInDTSWantToFind &&
                startPositionInDTSWantToFind <= grp->m_groupDtsTimestampEnd) {
                const std::vector<MediaPacket*>& v = grp->m_packets;
                for (size_t j = 0; j < v.size(); j++) {
                    if (v[j]->m_dts >= startPositionInDTSWantToFind) {
                        m_packetAccessCachePerStream[streamIdx] =
                            std::make_pair(i, j);
                        return std::make_pair(v[j], grp->m_initSegmentIndex);
                    }
                }
            } else if (grp->m_groupDtsTimestampStart >
                       startPositionInDTSWantToFind) {
                if (grp->m_groupDtsTimestampStart <
                    nearestPacketGroupInfo.second) {
                    nearestPacketGroupInfo =
                        std::make_pair(i, grp->m_groupDtsTimestampStart);
                }
            }
        }
    }

    if (nearestPacketGroupInfo.first != SIZE_MAX) {
        m_packetAccessCachePerStream[streamIdx] =
            std::make_pair(nearestPacketGroupInfo.first, 0);

        return std::make_pair(
            m_packetGroups[nearestPacketGroupInfo.first]->m_packets[0],
            m_packetGroups[nearestPacketGroupInfo.first]->m_initSegmentIndex);
    }

    return std::make_pair(nullptr, SIZE_MAX);
}

void SourceBuffer::revertLastCacheIfPossible(size_t streamIdx)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    auto cache = m_packetAccessCachePerStream[streamIdx];
    if (cache.second > 0) {
        m_packetAccessCachePerStream[streamIdx] =
            std::make_pair(cache.first, cache.second - 1);
    } else {
        m_packetAccessCachePerStream[streamIdx] =
            std::make_pair<size_t, size_t>(SIZE_MAX, SIZE_MAX);
    }
    return;
}

uint64_t SourceBuffer::lastBufferedTimestamp(size_t streamIdx)
{
    Locker<Mutex> packetGroupLocker(*m_packetGroupsMutex);
    if (streamIdx < m_lastBufferedTimestampCachePerStream.size()) {
        uint64_t cached = m_lastBufferedTimestampCachePerStream[streamIdx];
        if (cached != std::numeric_limits<uint64_t>::max()) {
            return cached;
        }
    }
    uint64_t timestamp = 0;
    for (size_t i = 0; i < m_packetGroups.size(); i++) {
        MediaPacketGroup* grp = m_packetGroups[i];
        if (grp->m_streamIndex == streamIdx) {
            if (timestamp < grp->m_groupTimestampEnd) {
                timestamp = grp->m_groupTimestampEnd;
            }
        }
    }
    if (streamIdx < m_lastBufferedTimestampCachePerStream.size()) {
        m_lastBufferedTimestampCachePerStream[streamIdx] = timestamp;
    }
    return timestamp;
}

void SourceBuffer::setMode(AppendMode mode)
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source, then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // TODO If generate timestamps flag equals true and new mode equals
    // "segments", then throw a TypeError exception and abort these steps.

    // If the readyState attribute of the parent media source is in the "ended"
    // state then run the following steps:
    if (m_parentMediaSource->readyStateValue() == MediaSource::Ended) {
        // Set the readyState attribute of the parent media source to "open"
        // Queue a task to fire a simple event named sourceopen at the parent
        // media source.
        m_parentMediaSource->setReadyState(MediaSource::Open);
    }

    // TODO If the append state equals PARSING_MEDIA_SEGMENT, then throw an
    // InvalidStateError and abort these steps.
    // if (m_state == ParsingMediaSegment)
    //     throw new DOMException(m_starfish->window()->scriptBindingInstance(),
    //     DOMException::INVALID_STATE_ERR, "SourceBuffer is currently parsing a
    //     media segment");

    // If the new mode equals "sequence", then set the group start timestamp to
    // the group end timestamp.
    if (mode == Sequence) {
        m_groupStartTimestamp = m_groupEndTimestamp;
    }

    // Update the attribute to new mode.
    m_mode = mode;
}

void SourceBuffer::setMode(String* modeStr)
{
    if (modeStr->equals("segments")) {
        setMode(Segments);
    } else if (modeStr->equals("sequence")) {
        setMode(Sequence);
    } else {
        // TODO: Should generate warning messages, says the input string should
        // be segments or sequence.
        setMode(Segments);
    }
}

void SourceBuffer::setTimestampOffset(double timeoffset)
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source, then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // If the readyState attribute of the parent media source is in the "ended"
    // state then run the following steps:
    if (m_parentMediaSource->readyStateValue() == MediaSource::Ended) {
        // Set the readyState attribute of the parent media source to "open"
        // Queue a task to fire a simple event named sourceopen at the parent
        // media source.
        m_parentMediaSource->setReadyState(MediaSource::Open);
    }

    // TODO If the append state equals PARSING_MEDIA_SEGMENT, then throw an
    // InvalidStateError and abort these steps.
    // if (m_state == ParsingMediaSegment)
    //     throw new DOMException(m_starfish->window()->scriptBindingInstance(),
    //     DOMException::INVALID_STATE_ERR, "SourceBuffer is currently parsing a
    //     media segment");

    // If the mode attribute equals "sequence", then set the group start
    // timestamp to new timestamp offset.
    if (m_mode == Sequence) {
        m_groupStartTimestamp = timeoffset;
    }

    // Update the attribute to new timestamp offset.
    m_timestampOffset = timeoffset;
}

void SourceBuffer::setAppendWindowStart(double timeStamp)
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source, then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // If the new value is less than 0 or greater than or equal to
    // appendWindowEnd then throw a TypeError exception and abort these steps.
    if (timeStamp < 0 || timeStamp >= m_appendWindowEnd) {
        throw new DOMException(
            executionContext(), DOMException::SCRIPT_TYPE_ERR,
            "appendWindowStart should be between 0 and appendWindowEnd");
    }

    // Update the attribute to the new value.
    m_appendWindowStart = timeStamp;
}

void SourceBuffer::setAppendWindowEnd(double timeStamp)
{
    // If this object has been removed from the sourceBuffers attribute of the
    // parent media source, then throw an InvalidStateError exception and abort
    // these steps.
    if (!m_isAttachedToParent) {
        throw new DOMException(
            executionContext(), DOMException::INVALID_STATE_ERR,
            "SourceBuffer has been removed from from parernt MediaSource");
    }

    // If the updating attribute equals true, then throw an InvalidStateError
    // exception and abort these steps.
    if (m_updating) {
        throw new DOMException(executionContext(),
                               DOMException::INVALID_STATE_ERR,
                               "SourceBuffer is now updating");
    }

    // If the new value equals NaN, then throw a TypeError and abort these
    // steps.
    if (std::isnan(timeStamp)) {
        throw new DOMException(executionContext(),
                               DOMException::SCRIPT_TYPE_ERR,
                               "appendWindowEnd should not be NaN");
    }

    // If the new value is less than or equal to appendWindowStart then throw a
    // TypeError exception and abort these steps.
    if (timeStamp <= m_appendWindowStart) {
        throw new DOMException(
            executionContext(), DOMException::SCRIPT_TYPE_ERR,
            "appendWindowEnd should be greater than appendWindowStart");
    }

    // Update the attribute to the new value.
    m_appendWindowEnd = timeStamp;
}

TimeRanges* SourceBuffer::buffered()
{
    // https://www.w3.org/TR/media-source/#widl-SourceBuffer-buffered
    // 1. If this object has been removed from the sourceBuffers attribute of
    // the parent media source
    //    then throw an InvalidStateError exception and abort these steps.
    // --> Binding layer would catch that
    if (!parentMediaSource()) {
        throw new DOMException(executionContext(),
                               DOMException::Code::INVALID_STATE_ERR);
    }

    // If there was no sourceBuffer update, reuse previous m_buffered
    if (m_buffered) {
        return m_buffered;
    }

    // If sourceBuffer does not have packetGroups yet, return empty timeRanges;
    // it is kept like any other result, so script sees one object until the
    // ranges change.
    if (m_streamInfo.size() == 0 || m_packetGroups.size() == 0) {
        m_buffered = new TimeRanges(executionContext());
        return m_buffered;
    }

    // 2. Let highest end time be the largest track buffer ranges end time
    // across all the track buffers managed by this SourceBuffer object.
    // +  Collect tracks (Since current version of Starfish does not support
    // videoTracks/audioTracks/textTracks)
    struct BufferedSortEntry {
        size_t streamIndex;
        uint64_t start;
        size_t originalIndex;
        MediaPacketGroup* group;
    };
    std::vector<BufferedSortEntry> sortedGroups;
    sortedGroups.reserve(m_packetGroups.size());
    uint64_t highestEndTime = 0;
    for (size_t i = 0; i < m_packetGroups.size(); i++) {
        MediaPacketGroup* packetGroup = m_packetGroups[i];
        sortedGroups.push_back({ packetGroup->m_streamIndex,
                                 packetGroup->m_groupTimestampStart, i,
                                 packetGroup });
        if (packetGroup->m_groupTimestampEnd > highestEndTime) {
            highestEndTime = packetGroup->m_groupTimestampEnd;
        }
    }
    std::sort(sortedGroups.begin(), sortedGroups.end(),
              [](const BufferedSortEntry& a, const BufferedSortEntry& b) {
                  if (a.streamIndex != b.streamIndex)
                      return a.streamIndex < b.streamIndex;
                  if (a.start != b.start)
                      return a.start < b.start;
                  return a.originalIndex < b.originalIndex;
              });

    // Merge adjacent ranges
    std::vector<std::vector<std::pair<uint64_t, uint64_t>>> tracks;
    size_t runBegin = 0;
    while (runBegin < sortedGroups.size()) {
        size_t runEnd = runBegin + 1;
        while (runEnd < sortedGroups.size() &&
               sortedGroups[runEnd].streamIndex ==
                   sortedGroups[runBegin].streamIndex) {
            runEnd++;
        }
        tracks.push_back(std::vector<std::pair<uint64_t, uint64_t>>());
        std::vector<std::pair<uint64_t, uint64_t>>& newTrack = tracks.back();

        uint64_t maxDiff =
            (uint64_t)sortedGroups[runBegin].group->m_maxFrameDuration * 2;
        std::pair<uint64_t, uint64_t> item =
            std::make_pair(sortedGroups[runBegin].start,
                           sortedGroups[runBegin].group->m_groupTimestampEnd);
        uint64_t lastInsertedStart = sortedGroups[runBegin].start;
        for (size_t k = runBegin + 1; k < runEnd; k++) {
            STARFISH_ASSERT(sortedGroups[k].start != lastInsertedStart);
            if (sortedGroups[k].start == lastInsertedStart) {
                // Mirror std::map::insert duplicate-key semantics: the
                // first-inserted group wins; later duplicates are dropped.
                continue;
            }
            lastInsertedStart = sortedGroups[k].start;
            if (sortedGroups[k].start < item.second + maxDiff) {
                item.second = sortedGroups[k].group->m_groupTimestampEnd;
            } else {
                newTrack.push_back(item);
                item =
                    std::make_pair(sortedGroups[k].start,
                                   sortedGroups[k].group->m_groupTimestampEnd);
            }
            maxDiff = (uint64_t)sortedGroups[k].group->m_maxFrameDuration * 2;
        }
        newTrack.push_back(item);
        runBegin = runEnd;
    }

    // 3. Let intersection ranges equal a TimeRange object containing a single
    // range from 0 to highest end time.
    std::vector<std::pair<uint64_t, uint64_t>> intersection;
    intersection.push_back(std::make_pair(0, highestEndTime));

    // 4. For each track buffer managed by this SourceBuffer, run the following
    // steps:
    for (unsigned i = 0; i < tracks.size(); i++) {
        // 4-1. Let track ranges equal the track buffer ranges for the current
        // track buffer.
        std::vector<std::pair<uint64_t, uint64_t>>& track = tracks[i];
        STARFISH_ASSERT(track.size() != 0);

        // 4-2. If readyState is "ended", then set the end time on the last
        // range in track ranges to highest end time.
        STARFISH_ASSERT(parentMediaSource());
        if (parentMediaSource()->readyStateValue() == MediaSource::Ended) {
            (--track.end())->second = highestEndTime;
        }
        // 4-3. Let new intersection ranges equal the intersection between the
        // intersection ranges and the track ranges.
        std::vector<std::pair<uint64_t, uint64_t>> newIntersection;
        auto t = track.begin();
        auto j = intersection.begin();
        while (t != track.end() && j != intersection.end()) {
            if (t->second < j->first) {
                t++;
            } else if (t->first > j->second) {
                j++;
            } else {
                newIntersection.push_back(
                    std::make_pair(std::max(t->first, j->first),
                                   std::min(t->second, j->second)));
                if (t->first >= j->first && t->second <= j->second) {
                    t++;
                } else if (t->first <= j->first && t->second >= j->second) {
                    j++;
                } else if (t->first < j->first) {
                    t++;
                } else {
                    j++;
                }
            }
        }
        // 4-4. Replace the ranges in intersection ranges with the new
        // intersection ranges.
        intersection.clear();
        intersection = newIntersection;
    }

    // 5. If intersection ranges does not contain the exact same range
    // information as the current value of this attribute,
    //    then update the current value of this attribute to intersection
    //    ranges.
    m_buffered = new TimeRanges(document()->executionContext());
    for (auto i = intersection.begin(); i != intersection.end(); i++) {
        m_buffered->emplace_back((double)(i->first) / 1000.0,
                                 (double)(i->second) / 1000.0);
    }

    return m_buffered;
}

StreamInfo* SourceBuffer::streamInfo(size_t initSegmentIndex,
                                     size_t streamIndex)
{
    const GCVector<StreamInfo*>& streamInfo = m_streamInfo[initSegmentIndex];
    for (size_t i = 0; i < streamInfo.size(); i++) {
        if (streamInfo[i]->streamIndex() == streamIndex) {
            return streamInfo[i];
        }
    }
    STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
}

void SourceBuffer::increaseUsedBufferSize(size_t amount)
{
    if (m_parentMediaSource) {
        m_parentMediaSource->m_usedBufferSize += amount;
        SOURCEBUFFER_LOG(this, "Increased packet data: %d (capacity: %d)",
                         (int)amount,
                         (int)m_parentMediaSource->availableBufferSize());
    }
}

void SourceBuffer::decreaseUsedBufferSize(size_t amount)
{
    if (m_parentMediaSource) {
        STARFISH_ASSERT(m_parentMediaSource->m_usedBufferSize >= amount);
        m_parentMediaSource->m_usedBufferSize -= amount;
        SOURCEBUFFER_LOG(this, "Removed packet data: %d (capacity: %d)",
                         (int)amount,
                         (int)m_parentMediaSource->availableBufferSize());
    }
}

void SourceBuffer::changeType(String* type)
{
    STARFISH_UNIMPLEMENTED();
}
} // namespace Starfish

#undef STARFISH_FRAME_EVICTION_BACKWARD_DUR
#undef SOURCEBUFFER_LOG

#endif
