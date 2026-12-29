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
#include "core/modules/threading/Locker.h"
#include "core/modules/threading/Mutex.h"
#include "platform/multimedia/Demuxer.h"
#include "platform/multimedia/DemuxerSource.h"
#include "platform/multimedia/PacketGenerator.h"

#include "mp4.h"
#include "atoms.h"
#include "MP4.BinaryStream.h"
#include "MP4.Parser.h"

#ifdef STARFISH_MEDIAPLAYER_DEBUG
#define DEMUXERMP4_LOG(STR, ...) \
    STARFISH_LOG_INFO(           \
        "[DemuxerMP4] "          \
        "" STR,                  \
        ##__VA_ARGS__);
#else
#define DEMUXERMP4_LOG(...)
#endif

class MP4BinaryStreamAdapter : public MP4::BinaryStream {
public:
    static const size_t kCacheSize = 16 * 1024;
    static const size_t kBypassLen = kCacheSize / 2;

    MP4BinaryStreamAdapter(Starfish::DemuxerSource* source,
                           std::vector<uint8_t>* cache)
        : m_source(source)
        , m_cache(cache)
        , m_windowOffset(0)
        , m_windowLen(0)
    {
    }
    virtual void ignore(std::streamsize n = 1)
    {
        m_source->onSeek(n, Starfish::DemuxerSource::SeekWhenceCurrent);
    }
    virtual void read(char* s, std::streamsize n)
    {
        if ((size_t)n >= kBypassLen) {
            readDirect(s, n);
            return;
        }
        size_t p = (size_t)m_source->onSeek(
            0, Starfish::DemuxerSource::SeekWhenceCurrent);
        if (p >= m_windowOffset &&
            p + (size_t)n <= m_windowOffset + m_windowLen) {
            memcpy(s, m_cache->data() + (p - m_windowOffset), (size_t)n);
            m_source->onSeek(n, Starfish::DemuxerSource::SeekWhenceCurrent);
            return;
        }
        // Miss: refill at p. onRead errors on any short read, so request
        // exactly what the source can provide.
        size_t total = (size_t)m_source->onSeek(
            0, Starfish::DemuxerSource::SeekWhenceLookSize);
        size_t avail = total > p ? total - p : 0;
        if (avail < (size_t)n) {
            readDirect(s, n);
            return;
        }
        size_t want = avail < kCacheSize ? avail : kCacheSize;
        if (m_cache->size() < kCacheSize) {
            m_cache->resize(kCacheSize);
        }
        size_t got = 0;
        int error = 0;
        m_source->onRead(want, got, error, m_cache->data());
        if (error || got != want) {
            m_windowLen = 0;
            m_source->onSeek(p, Starfish::DemuxerSource::SeekWhenceSet);
            readDirect(s, n);
            return;
        }
        m_windowOffset = p;
        m_windowLen = got;
        memcpy(s, m_cache->data(), (size_t)n);
        m_source->onSeek(p + n, Starfish::DemuxerSource::SeekWhenceSet);
    }

    virtual bool eof() const
    {
        return m_source->onSeek(0,
                                Starfish::DemuxerSource::SeekWhenceLookSize) !=
               m_source->onSeek(0, Starfish::DemuxerSource::SeekWhenceCurrent);
    }

    virtual size_t pos()
    {
        return m_source->onSeek(0, Starfish::DemuxerSource::SeekWhenceCurrent);
    }

private:
    void readDirect(char* s, std::streamsize n)
    {
        size_t out = 0;
        int error = 0;
        m_source->onRead(n, out, error, (uint8_t*)s);
        // Atom parsers read past a truncated box; never hand them stale bytes.
        if (out < (size_t)n) {
            memset(s + out, 0, (size_t)n - out);
        }
    }
    virtual void get(char& c)
    {
        read(&c, 1);
    }
    virtual void get(char* s, std::streamsize n)
    {
        read(s, n);
    }
    Starfish::DemuxerSource* m_source;
    std::vector<uint8_t>* m_cache;
    size_t m_windowOffset;
    size_t m_windowLen;
};

namespace Starfish {

static uint32_t readBigEndianUnsignedInteger(DemuxerSource* source, int& error)
{
    error = 0;
    uint8_t c[4];
    uint32_t n = 0;

    size_t t1;
    int err;
    source->onRead(4, t1, err, c);
    if (t1 != 4) {
        error = -1;
        source->onSeek(-t1, DemuxerSource::SeekWhenceCurrent);
    } else {
        n = (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 |
            (uint32_t)c[3];
    }

    return n;
}

// MP4Parse loops over TRUN/ELST entry counts without checking the box
// length, so reject counts the box (or the whole buffer) cannot hold.
static bool entryCountFitsBox(DemuxerSource* source, uint32_t type,
                              uint64_t dataLength, int64_t maxPos)
{
    int64_t pos = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
    uint8_t h[8];
    size_t got = 0;
    int err = 0;
    source->onRead(8, got, err, h);
    source->onSeek(pos, DemuxerSource::SeekWhenceSet);
    if (err || got != 8) {
        return false;
    }
    uint32_t flags = (uint32_t)h[1] << 16 | (uint32_t)h[2] << 8 | h[3];
    uint64_t count = (uint32_t)h[4] << 24 | (uint32_t)h[5] << 16 |
                     (uint32_t)h[6] << 8 | h[7];
    uint64_t header = 8;
    uint64_t entrySize;
    if (type == MP4_PARSER_DEFINE_TYPE_STRING("trun")) {
        header += 4 * (!!(flags & 0x1) + !!(flags & 0x4));
        entrySize = 4 * (!!(flags & 0x100) + !!(flags & 0x200) +
                         !!(flags & 0x400) + !!(flags & 0x800));
        if (!entrySize) {
            // Every sample needs at least one byte of mdat in this buffer.
            return count <= (uint64_t)(maxPos - pos);
        }
    } else {
        entrySize = h[0] == 1 ? 20 : 12;
    }
    return header + count * entrySize <= dataLength;
}

// Reads a big-endian field of `bytes` bytes at `pos` for the boxes whose
// fields MP4Parse drops, then restores the read position.
static bool readPayloadField(DemuxerSource* source, int64_t pos, size_t bytes,
                             uint64_t& out)
{
    int64_t current = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
    uint8_t b[8];
    size_t got = 0;
    int err = 0;
    source->onSeek(pos, DemuxerSource::SeekWhenceSet);
    source->onRead(bytes, got, err, b);
    source->onSeek(current, DemuxerSource::SeekWhenceSet);
    if (err || got != bytes) {
        return false;
    }
    out = 0;
    for (size_t i = 0; i < bytes; i++) {
        out = out << 8 | b[i];
    }
    return true;
}

// Before the first init segment, data that waits for more must start with a
// box a file can start with; otherwise it is not MP4 at all.
static bool startsWithTopLevelBox(DemuxerSource* source)
{
    static const char* const types[] = { "ftyp", "styp", "moov", "moof", "mdat",
                                         "sidx", "ssix", "emsg", "prft", "pdin",
                                         "free", "skip", "wide", "meta", "meco",
                                         "mfra", "uuid", "bloc" };
    int64_t pos = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
    uint64_t type;
    if (!readPayloadField(source, pos + 4, 4, type)) {
        // The type has not arrived yet.
        return true;
    }
    for (const char* t : types) {
        if (type == ((uint32_t)t[0] << 24 | (uint32_t)t[1] << 16 |
                     (uint32_t)t[2] << 8 | (uint32_t)t[3])) {
            return true;
        }
    }
    return false;
}

static bool parseMP4(DemuxerSource* source, bool findPacket,
                     std::vector<uint8_t>* readCache,
                     const std::function<bool(MP4::Atom* atom, int64_t boxPos,
                                              int64_t dataPos)>& fn)
{
    uint32_t length;
    uint64_t dataLength;
    char type[5];
    MP4BinaryStreamAdapter src(source, readCache);
    memset(type, 0, 5);

#ifdef STARFISH_MEDIAPLAYER_DEBUG
#define PRINT_STOP_REASON(...)                                               \
    DEMUXERMP4_LOG("Stop parsing at %d and rewind to %d (end:%d)",           \
                   (int)source->onSeek(0, DemuxerSource::SeekWhenceCurrent), \
                   (int)orgPos, (int)maxPos);                                \
    DEMUXERMP4_LOG("> Reason: ");                                            \
    STARFISH_LOG_INFO(__VA_ARGS__);
#else
#define PRINT_STOP_REASON(...)
#endif

    int64_t maxPos = source->onSeek(0, DemuxerSource::SeekWhenceLookSize);
    while (source->onSeek(0, DemuxerSource::SeekWhenceCurrent) < maxPos) {
        int err;
        size_t orgPos = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
        size_t orgLength = length = readBigEndianUnsignedInteger(source, err);
        if (err < 0) {
            PRINT_STOP_REASON("4byte requried to read \"DataLength\"");
            source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
            break;
        }
        dataLength = 0;

        size_t t1;
        source->onRead(4, t1, err, (uint8_t*)type);
        if (err < 0) {
            PRINT_STOP_REASON("4byte requried to read \"DataType\"");
            source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
            break;
        }

        if (length == 1) {
            // A 64-bit largesize follows the type (ISO/IEC 14496-12 4.2).
            uint64_t largeSize =
                (uint64_t)readBigEndianUnsignedInteger(source, err) << 32;
            if (err >= 0) {
                largeSize |= readBigEndianUnsignedInteger(source, err);
            }
            if (err < 0) {
                PRINT_STOP_REASON(
                    "8byte requried to read \"DataLength\" (case 2)");
                source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
                break;
            }
            orgLength = largeSize;
            dataLength = largeSize - 16;
        } else {
            dataLength = (uint64_t)length - 8;
        }

        // A size smaller than its header wraps dataLength to a huge value,
        // so compare unsigned against the bytes that are left.
        int64_t dataPos = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
        if (dataPos > maxPos || dataLength > (uint64_t)(maxPos - dataPos)) {
            PRINT_STOP_REASON("%dbyte requried to read \"Data\"",
                              (int)dataLength);
            source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
            break;
        }

        uint32_t typeInt = MP4_PARSER_DEFINE_TYPE_STRING(type);
        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("meta")) {
            source->onSeek(dataLength, DemuxerSource::SeekWhenceCurrent);
            continue;
        }

        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("moov")) {
            if (!findPacket) {
                maxPos = orgPos + orgLength;
                // DEMUXERMP4_LOG("Found movv. (endpos %d)", (int)maxPos);
            }
        }

        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("moof")) {
            if (!findPacket) {
                // PRINT_STOP_REASON("Found MOOF while parsing stream info");
                source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
                break;
            }
        }

        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("mdat")) {
            if (!findPacket) {
                // PRINT_STOP_REASON("Found MDAT while parsing stream info");
                source->onSeek(orgPos, DemuxerSource::SeekWhenceSet);
                break;
            }
        }

        if ((typeInt == MP4_PARSER_DEFINE_TYPE_STRING("trun") ||
             typeInt == MP4_PARSER_DEFINE_TYPE_STRING("elst")) &&
            !entryCountFitsBox(source, typeInt, dataLength, maxPos)) {
            PRINT_STOP_REASON("Entry count exceeds box size");
            return false;
        }

        // The ftyp parser walks the compatible-brand list four bytes at a
        // time with an unsigned counter, so a length that is not a multiple
        // of four would never reach zero.
        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("ftyp") &&
            dataLength > 8 && (dataLength - 8) % 4 != 0) {
            PRINT_STOP_REASON("ftyp brand list is not 4-byte aligned");
            return false;
        }

        MP4::Atom* atom = MP4::atomFactory(typeInt);
        ((MP4::DataAtom*)atom)->processData(&src, dataLength);
        // MP4Parse misreads an elst with several entries; handleELST() reads
        // the box itself.
        if (typeInt == MP4_PARSER_DEFINE_TYPE_STRING("elst")) {
            source->onSeek(dataPos + dataLength, DemuxerSource::SeekWhenceSet);
        }
        bool success = fn(atom, orgPos, dataPos);
        delete atom;
        if (!success) {
            return false;
        }
    }
    return true;
#undef PRINT_STOP_REASON
}

class StreamInfoMP4 : public StreamInfo {
public:
    StreamInfoMP4()
        : StreamInfo()
        , m_mediaTime(0)
        , m_emptyEditDuration(0)
        , m_trexSampleSize(0)
        , m_trexSampleDuration(0)
    {
    }
    uint64_t mediaTime()
    {
        return m_mediaTime;
    }
    void setMediaTime(uint64_t value)
    {
        m_mediaTime = value;
    }
    // In the movie timescale.
    double emptyEditDuration()
    {
        return m_emptyEditDuration;
    }
    void setEmptyEditDuration(double value)
    {
        m_emptyEditDuration = value;
    }
    void setTrexData(MP4::TREX* trex)
    {
        m_trexSampleSize = trex->sample_size;
        m_trexSampleDuration = trex->sample_duration;
    }
    size_t trexSampleSize()
    {
        return m_trexSampleSize;
    }
    size_t trexSampleDuration()
    {
        return m_trexSampleDuration;
    }

protected:
    uint64_t m_mediaTime;
    double m_emptyEditDuration;
    size_t m_trexSampleSize;
    size_t m_trexSampleDuration;
};

struct SegmentParsingInfo;
struct TrackRun;

class DemuxerMP4 : public Demuxer {
public:
    DemuxerMP4()
        : Demuxer()
        , m_demuxingMutex(new Mutex())
        , m_packetGenerator(new MP4PacketGenerator())
        , m_hasDemuxedFragment(false)
    {
        GC_REGISTER_FINALIZER_NO_ORDER(
            this,
            [](void* obj, void* cd) {
                DEMUXERMP4_LOG("DemuxerMP4::~DemuxerMP4");
                DemuxerMP4* self = (DemuxerMP4*)obj;
                self->m_streamInfo.clear();
                std::vector<uint8_t>().swap(self->m_readCache);
            },
            NULL, NULL, NULL);
    }

    virtual bool findStreamInfo(DemuxerSource* source, String* formatHint);
    virtual bool findStreamPacket(DemuxerSource* source);
    bool demuxRun(DemuxerSource* source, StreamInfoMP4& stream,
                  const SegmentParsingInfo& parsingInfo, const TrackRun& run,
                  uint64_t& currentDTS);

    std::unordered_map<size_t, StreamInfoMP4> m_streamInfo;
    Mutex* m_demuxingMutex;
    MP4PacketGenerator* m_packetGenerator;
    // Whether a movie fragment was demuxed: an mdat after it holds no samples.
    bool m_hasDemuxedFragment;
    // Read-through window storage for MP4BinaryStreamAdapter: absorbs the
    // 4-byte TRUN/box-header reads in parseMP4. Grow-once to 16KB, reused
    // across calls; window state lives in the stack-local adapter. Released
    // by the GC finalizer (DemuxerWebM::m_readCache pattern).
    std::vector<uint8_t> m_readCache;
};

static StreamInfoMP4* handleTKHD(MP4::TKHD* tkhd,
                                 std::unordered_map<size_t, StreamInfoMP4>& map,
                                 size_t streamIndex)
{
    if (tkhd->track_id < 1) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> TRAK(TKHD): Found wrong track number");
        return nullptr;
    }
#ifdef STARFISH_MEDIAPLAYER_DEBUG
    auto exist = map.find(tkhd->track_id);
    if (exist != map.end()) {
        DEMUXERMP4_LOG("TRAK(TKHD): Replace previous stream of track %d",
                       (int)tkhd->track_id);
    }
#endif
    auto& info = map[tkhd->track_id];
    if (tkhd->track_width && tkhd->track_height) {
        DEMUXERMP4_LOG("TRAK(TKHD): Found new VIDEO stream");
        info.setType(StreamTypeVideo);
        info.setVideoWidth(tkhd->track_width);
        info.setVideoHeight(tkhd->track_height);
        info.setVideoHasFramerate(false);
    } else {
        DEMUXERMP4_LOG("TRAK(TKHD): Found new AUDIO stream");
        info.setType(StreamTypeAudio);
    }
    info.setRawDuration(tkhd->duration);
    // The track may have come with an edit list in a previous init segment.
    info.setMediaTime(0);
    info.setEmptyEditDuration(0);
    // track_ID is any non-zero 32-bit value, so index streams densely in
    // trak order instead; SourceBuffer sizes per-stream tables by index.
    info.setStreamIndex(streamIndex);
    return &info;
}

static bool handleMDHD(MP4::MDHD* mdhd, StreamInfoMP4* stream)
{
    if (!stream) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> MDHD: Need TRAK before MDHD");
        return false;
    }
    stream->setTimescale(mdhd->_timeScale);
    return true;
}

// The presentation starts with the first edit that is not empty; empty edits
// (a media_time of -1) before it delay it (ISO/IEC 14496-12 8.6.6).
// shortcut: later edits are ignored, so a track cut into several pieces plays
// as one; map each sample through the whole list when such content matters.
static bool handleELST(DemuxerSource* source, int64_t dataPos,
                       StreamInfoMP4* stream)
{
    if (!stream) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> ELST: Need TRAK before ELST");
        return false;
    }
    uint64_t version;
    uint64_t count;
    if (!readPayloadField(source, dataPos, 1, version) ||
        !readPayloadField(source, dataPos + 4, 4, count)) {
        return false;
    }
    size_t fieldSize = version == 1 ? 8 : 4;
    int64_t pos = dataPos + 8;
    double emptyDuration = 0;
    for (uint64_t i = 0; i < count; i++) {
        uint64_t duration;
        uint64_t mediaTime;
        if (!readPayloadField(source, pos, fieldSize, duration) ||
            !readPayloadField(source, pos + fieldSize, fieldSize, mediaTime)) {
            return false;
        }
        bool isEmpty =
            version == 1 ? (int64_t)mediaTime < 0 : (int32_t)mediaTime < 0;
        if (!isEmpty) {
            stream->setMediaTime(mediaTime);
            break;
        }
        emptyDuration += duration;
        // media_rate takes the last four bytes of an entry.
        pos += 2 * fieldSize + 4;
    }
    stream->setEmptyEditDuration(emptyDuration);
    return true;
}

static bool handleMetAVC(StreamInfoMP4* stream, MP4PacketGenerator* generator)
{
    if (!stream || !stream->isVideo()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AVC1/AVC3");
        return false;
    }
    if (!generator->isCodec(MediaCodecUnknown) &&
        !generator->isCodec(MediaCodecVideoH264)) {
        STARFISH_UNSUPPORTED("Media: unsupported codec");
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AVC1/AVC3: OTHER -> MP4H264");
        return false;
    }
    generator->setCodec(MediaCodecVideoH264);
    stream->setCodec(MediaCodecVideoH264);
    return true;
}

static bool handleMetHVC(StreamInfoMP4* stream, MP4PacketGenerator* generator)
{
    if (!stream || !stream->isVideo()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> HVC1/HEV1");
        return false;
    }
    if (generator->isCodec(MediaCodecUnknown)) {
        generator->setCodec(MediaCodecVideoHEVC);
    } else if (!generator->isCodec(MediaCodecVideoHEVC)) {
        STARFISH_UNSUPPORTED("Media: unsupported codec");
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> HVC1/HEV1: OTHER -> MP4HEVC");
        return false;
    }
    stream->setCodec(MediaCodecVideoHEVC);
    return true;
}

static bool handleMetAV1(StreamInfoMP4* stream, MP4PacketGenerator* generator)
{
    if (!stream || !stream->isVideo()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AV01");
        return false;
    }
    if (generator->isCodec(MediaCodecUnknown)) {
        generator->setCodec(MediaCodecVideoAV1);
    } else if (!generator->isCodec(MediaCodecVideoAV1)) {
        STARFISH_UNSUPPORTED("Media: unsupported codec");
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AV01: OTHER -> AV1");
        return false;
    }
    stream->setCodec(MediaCodecVideoAV1);
    return true;
}

static bool handleAVCC(MP4::AVCC* avcc, StreamInfoMP4* stream,
                       MP4PacketGenerator* generator)
{
    if (!stream || !stream->isVideo()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AVCC");
        return false;
    }
    if (!generator->isCodec(MediaCodecVideoH264)) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> AVCC: Invalid parent");
        return false;
    }

    // NOTE MediaPlayer does not need extradata for MP4 Video,
    //      because it'd be appended to every keyframes (annexB)
    STARFISH_ASSERT(stream->m_extraData.size() == 0);

    generator->setAVCNALSizeLength(avcc->nal_length);
    generator->setAVCExtraData(avcc->spsVector, avcc->ppsVector);
    return true;
}

static bool handleMP4A(MP4::MP4A* mp4a, StreamInfoMP4* stream)
{
    if (!stream || !stream->isAudio()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> MP4A");
        return false;
    }
    stream->setAudioSampleRate(mp4a->sample_rate);
    stream->setAudioChannels(mp4a->channels);
    return true;
}

static bool handleESDS(MP4::ESDS* esds, StreamInfoMP4* stream)
{
    if (!stream || !stream->isAudio()) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> ESDS");
        return false;
    }
    if (stream->m_extraData.size() > 0) {
        std::vector<uint8_t>().swap(stream->m_extraData);
    }
    if (esds->decoder_config_size) {
        stream->m_extraData = std::move(esds->decoder_config);
    }
    // TODO Determine codec elaborately
    stream->setCodec(MediaCodecAudioAAC);
    return true;
}

bool DemuxerMP4::findStreamInfo(DemuxerSource* source, String* formatHint)
{
    Locker<Mutex> lock(*m_demuxingMutex);

    int64_t before = source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
    std::unordered_set<size_t> detectedTrackIDs;
    StreamInfoMP4* currentStream = nullptr;
    // The movie extends box holds one trex per track, keyed by track_ID
    // (ISO/IEC 14496-12 8.8.3), and may come before or after the traks.
    std::unordered_map<size_t, MP4::TREX> trexByTrackID;
    // Durations in the movie timescale. A fragmented movie gives its whole
    // duration in mehd, as mvhd covers only the samples in moov.
    uint32_t movieTimescale = 0;
    uint64_t movieDuration = 0;
    uint64_t fragmentDuration = 0;

    bool result = parseMP4(
        source, false, &m_readCache,
        [&](MP4::Atom* atom, int64_t, int64_t dataPos) -> bool {
            uint32_t type = atom->getType();
            switch (type) {
            case MP4_PARSER_DEFINE_TYPE_STRING("tkhd"): {
                // Found new stream
                if (detectedTrackIDs.count(((MP4::TKHD*)atom)->track_id)) {
                    DEMUXERMP4_LOG("Unexpected structure of MP4");
                    DEMUXERMP4_LOG("> TRAK(TKHD): Duplicate track number");
                    return false;
                }
                currentStream = handleTKHD((MP4::TKHD*)atom, m_streamInfo,
                                           detectedTrackIDs.size());
                if (!currentStream) {
                    return false;
                }
                detectedTrackIDs.insert(((MP4::TKHD*)atom)->track_id);
                return true;
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("mdhd"): {
                return handleMDHD((MP4::MDHD*)atom, currentStream);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("mvhd"): {
                movieTimescale = ((MP4::MVHD*)atom)->_timeScale;
                movieDuration = ((MP4::MVHD*)atom)->_duration;
                // All ones means the duration is unknown.
                if (movieDuration == UINT32_MAX ||
                    movieDuration == UINT64_MAX) {
                    movieDuration = 0;
                }
                return true;
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("mehd"): {
                // MP4Parse skips mehd: fragment_duration follows version and
                // flags, 64 bits wide in version 1.
                uint64_t version;
                return readPayloadField(source, dataPos, 1, version) &&
                       readPayloadField(source, dataPos + 4,
                                        version == 1 ? 8 : 4, fragmentDuration);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("elst"): {
                return handleELST(source, dataPos, currentStream);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("avc1"):
            case MP4_PARSER_DEFINE_TYPE_STRING("avc3"): {
                return handleMetAVC(currentStream, m_packetGenerator);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("hev1"):
            case MP4_PARSER_DEFINE_TYPE_STRING("hvc1"): {
                return handleMetHVC(currentStream, m_packetGenerator);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("av01"): {
                return handleMetAV1(currentStream, m_packetGenerator);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("mp4a"): {
                return handleMP4A((MP4::MP4A*)atom, currentStream);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("esds"): {
                return handleESDS((MP4::ESDS*)atom, currentStream);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("avcC"): {
                return handleAVCC((MP4::AVCC*)atom, currentStream,
                                  m_packetGenerator);
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("trex"): {
                // MP4Parse drops track_ID, which follows version and flags.
                uint64_t trackID;
                if (!readPayloadField(source, dataPos + 4, 4, trackID) ||
                    trexByTrackID.count(trackID)) {
                    DEMUXERMP4_LOG("Unexpected structure of MP4");
                    DEMUXERMP4_LOG("> TREX");
                    return false;
                }
                trexByTrackID.emplace(trackID, *((MP4::TREX*)atom));
                return true;
            }
            default:
                break;
            }
            return true;
        });
    if (result && m_streamInfo.empty() && !startsWithTopLevelBox(source)) {
        DEMUXERMP4_LOG("Not an MP4 byte stream");
        result = false;
    }
    if (result) {
        uint64_t duration = fragmentDuration ? fragmentDuration : movieDuration;
        for (const size_t i : detectedTrackIDs) {
            StreamInfoMP4& item = m_streamInfo[i];
            // tkhd durations are in the movie timescale as well.
            uint64_t d = duration ? duration : item.rawDuration();
            item.setRawDuration(
                movieTimescale
                    ? (uint64_t)((double)d * item.timescale() / movieTimescale)
                    : d);
            if (movieTimescale) {
                double delay = item.emptyEditDuration() * item.timescale() /
                               movieTimescale;
                if (delay >= (double)(INT64_MAX / 2)) {
                    return false;
                }
                // Wraps below zero, as resolvePacketCTSOffset() expects.
                item.setMediaTime(item.mediaTime() - (uint64_t)delay);
            }
        }
        for (auto& trex : trexByTrackID) {
            if (detectedTrackIDs.count(trex.first)) {
                m_streamInfo[trex.first].setTrexData(&trex.second);
            }
        }
        // Drop tracks of a previous init segment so a later TFHD cannot
        // reach a stream index this init segment did not declare.
        if (!detectedTrackIDs.empty()) {
            for (auto it = m_streamInfo.begin(); it != m_streamInfo.end();) {
                if (detectedTrackIDs.count(it->first)) {
                    ++it;
                } else {
                    it = m_streamInfo.erase(it);
                }
            }
        }
        for (const size_t i : detectedTrackIDs) {
            StreamInfoMP4& item = m_streamInfo[i];
            for (size_t j = 0; j < m_demuxerClients.size(); j++) {
                m_demuxerClients[j]->onDetectStream(item);
            }
        }
    } else {
        source->onSeek(before, DemuxerSource::SeekWhenceSet);
    }
    return result;
}

// A run of samples that lie next to each other in the mdat.
struct TrackRun {
    bool m_hasSampleSize;
    bool m_hasSampleDuration;
    bool m_hasSampleCTSOffset;
    // data_offset, from the start of the moof.
    bool m_hasDataOffset;
    int32_t m_dataOffset;
    // Where the samples start in the source, set by locateRuns().
    int64_t m_start;
    std::vector<MP4::TRUN::Sample> m_samples;
};

struct SegmentParsingInfo {
    uint64_t m_DTS{ 0 };
    size_t m_trackID{ 0 };
    size_t m_defaultSampleSize{ 0 };
    size_t m_defaultSampleDuration{ 0 };
    bool m_hasDefaultSampleSize : 1;
    bool m_hasDefaultSampleDuration : 1;
    bool m_seenTFHD : 1;
    bool m_seenTFDT : 1;
    // Whether data_offset counts from the start of the moof.
    bool m_isMoofRelative : 1;
    std::vector<TrackRun> m_runs;
    SegmentParsingInfo()
        : m_hasDefaultSampleSize(false)
        , m_hasDefaultSampleDuration(false)
        , m_seenTFHD(false)
        , m_seenTFDT(false)
        , m_isMoofRelative(false)
    {
    }
};

static bool handleTFHD(MP4::TFHD* tfhd, SegmentParsingInfo& parsingInfo)
{
    if (parsingInfo.m_seenTFHD) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> Duplicate TFHD");
        return false;
    }
    if (tfhd->track_id < 1) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> Wrong track number found in TFHD");
        return false;
    }
    parsingInfo.m_seenTFHD = true;
    parsingInfo.m_trackID = tfhd->track_id;
    parsingInfo.m_hasDefaultSampleSize = tfhd->has_default_sample_size;
    parsingInfo.m_hasDefaultSampleDuration = tfhd->has_default_sample_duration;
    parsingInfo.m_defaultSampleSize = tfhd->default_sample_size;
    parsingInfo.m_defaultSampleDuration = tfhd->default_sample_duration;
    return true;
}

static bool handleTFDT(MP4::TFDT* tfdt, SegmentParsingInfo& parsingInfo)
{
    if (parsingInfo.m_seenTFDT) {
        DEMUXERMP4_LOG("Unexpected structure of MP4");
        DEMUXERMP4_LOG("> Duplicate TFDT");
        return false;
    }
    parsingInfo.m_seenTFDT = true;
    parsingInfo.m_DTS = tfdt->decodeTime;
    return true;
}

#ifdef STARFISH_MEDIAPLAYER_DEBUG
static bool handleMFHD(MP4::MFHD* mfhd)
{
    DEMUXERMP4_LOG("Sequence %d data will follow", (int)mfhd->sequence_no);
    return true;
}
#endif

static size_t resolvePacketSize(StreamInfoMP4& stream,
                                const SegmentParsingInfo& parsingInfo,
                                const TrackRun& run, size_t sampleID)
{
    size_t packetSize = 0;
    if (run.m_hasSampleSize) {
        packetSize = run.m_samples[sampleID].size;
    } else if (parsingInfo.m_hasDefaultSampleSize) {
        packetSize = parsingInfo.m_defaultSampleSize;
    } else {
        packetSize = stream.trexSampleSize();
    }
    return packetSize;
}

static int64_t resolvePacketCTSOffset(StreamInfoMP4& stream,
                                      const TrackRun& run, size_t sampleID)
{
    int64_t ctsOffset = 0;
    if (run.m_hasSampleCTSOffset) {
        // Signed in version 1 trun boxes (ISO/IEC 14496-12 8.8.8), and a
        // version 0 offset never reaches 2^31 ticks in practice. MP4Parse
        // drops the version, so read every offset as signed.
        ctsOffset = (int32_t)run.m_samples[sampleID].composition_time_offset;
    }
    return ctsOffset - stream.mediaTime();
}

static size_t resolvePacketDuration(StreamInfoMP4& stream,
                                    const SegmentParsingInfo& parsingInfo,
                                    const TrackRun& run, size_t sampleID)
{
    size_t duration = 0;
    if (run.m_hasSampleDuration) {
        duration = run.m_samples[sampleID].duration;
    } else if (parsingInfo.m_hasDefaultSampleDuration &&
               parsingInfo.m_defaultSampleDuration > 0) {
        duration = parsingInfo.m_defaultSampleDuration;
    } else {
        duration = stream.trexSampleDuration();
    }
    return duration;
}

enum class RunLocation { Found, NeedMoreData, Invalid };

// Finds the mdat that holds each run of a movie fragment, which may have
// several. mdats holds the payload ranges read so far, in order.
static RunLocation
locateRuns(std::vector<SegmentParsingInfo>& trafs,
           std::unordered_map<size_t, StreamInfoMP4>& streams, int64_t moofPos,
           const std::vector<std::pair<int64_t, int64_t>>& mdats)
{
    // A run without data_offset follows the previous one.
    int64_t next = mdats.front().first;
    for (SegmentParsingInfo& parsingInfo : trafs) {
        if (!parsingInfo.m_seenTFHD || !parsingInfo.m_seenTFDT ||
            parsingInfo.m_runs.empty()) {
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> MDAT");
            return RunLocation::Invalid;
        }
        auto found = streams.find(parsingInfo.m_trackID);
        if (found == streams.end()) {
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> TFHD: track not in init segment");
            return RunLocation::Invalid;
        }
        for (TrackRun& run : parsingInfo.m_runs) {
            // Sizes have 32 bits and the buffer bounds the sample count, so
            // the sum cannot wrap.
            int64_t size = 0;
            for (size_t i = 0; i < run.m_samples.size(); i++) {
                size += (int64_t)resolvePacketSize(found->second, parsingInfo,
                                                   run, i);
            }
            run.m_start =
                run.m_hasDataOffset ? moofPos + run.m_dataOffset : next;
            next = run.m_start + size;

            bool isInMdat = false;
            for (const auto& mdat : mdats) {
                if (run.m_start >= mdat.first && next <= mdat.second) {
                    isInMdat = true;
                    break;
                }
            }
            if (isInMdat) {
                continue;
            }
            if (run.m_start >= mdats.back().second) {
                return RunLocation::NeedMoreData;
            }
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> TRUN: data outside MDAT");
            return RunLocation::Invalid;
        }
    }
    return RunLocation::Found;
}

// Demuxes the samples of a run that locateRuns() found; currentDTS ends up
// after its last sample.
bool DemuxerMP4::demuxRun(DemuxerSource* source, StreamInfoMP4& stream,
                          const SegmentParsingInfo& parsingInfo,
                          const TrackRun& run, uint64_t& currentDTS)
{
    source->onSeek(run.m_start, DemuxerSource::SeekWhenceSet);

    for (size_t i = 0; i < run.m_samples.size(); i++) {
        size_t sampleSize = resolvePacketSize(stream, parsingInfo, run, i);
        if (sampleSize <= 0) {
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> MDAT: Wrong sample size");
            return false;
        }

        // pts / dts
        // A frame before the start of the edit, such as the priming of an
        // encoder, has a negative pts. It is kept as such for the client to
        // drop.
        int64_t codedPTS = (int64_t)(currentDTS +
                                     resolvePacketCTSOffset(stream, run, i));
        uint64_t pts =
            codedPTS < 0
                ? 0 - stream.codedTimeToMilliseconds(0 - (uint64_t)codedPTS)
                : stream.codedTimeToMilliseconds(codedPTS);
        uint64_t dts = stream.codedTimeToMilliseconds(currentDTS);

        // duration
        size_t duration = resolvePacketDuration(stream, parsingInfo, run, i);
        if (duration <= 0) {
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> MDAT: Wrong sample duration");
            return false;
        }
        currentDTS += duration;
        STARFISH_ASSERT(stream.codedTimeToMilliseconds(duration) < SIZE_MAX);
        size_t durationMs = (size_t)stream.codedTimeToMilliseconds(duration);

        // The generator converts the video track's codec;
        // the samples of other tracks pass through as is.
        MediaPacket* packet = nullptr;
        if (!(stream.isVideo()
                  ? m_packetGenerator->generate(source, sampleSize, packet)
                  : m_packetGenerator->generateDefault(source, sampleSize,
                                                       packet))) {
            STARFISH_UNSUPPORTED("Media: unsupported codec");
            DEMUXERMP4_LOG("Unexpected structure of MP4");
            DEMUXERMP4_LOG("> MDAT");
            return false;
        }
        packet->m_pts = pts;
        packet->m_dts = dts;
        packet->m_duration = durationMs;
        double ticksPerMs = (stream.timescale() ? stream.timescale() : 1) / 1e3;
        packet->m_exactPts = codedPTS / ticksPerMs;
        packet->m_exactDuration = duration / ticksPerMs;
        // Only the error of the floating-point operations.
        packet->m_timeTolerance = 0.001;
        // A client refuses a frame outside the append
        // window, which the coded frame processing drops.
        for (size_t j = 0; j < m_demuxerClients.size(); j++) {
            if (m_demuxerClients[j]->onDetectPacket(stream.streamIndex(),
                                                    packet)) {
                // Ownership transferred to the client.
                packet = nullptr;
                break;
            }
        }
        if (packet) {
            MediaPacket::destroy(packet);
        }
    }
    return true;
}

bool DemuxerMP4::findStreamPacket(DemuxerSource* source)
{
    Locker<Mutex> lock(*m_demuxingMutex);
    // A movie fragment holds one traf per track, each with one or more runs
    // whose samples it locates in the mdats that follow (ISO/IEC 14496-12
    // 8.8.4, 8.8.8). trafs is emptied once the fragment is demuxed.
    std::vector<SegmentParsingInfo> trafs;
    std::vector<std::pair<int64_t, int64_t>> mdats;
    int64_t moofPos = 0;

    bool result = parseMP4(
        source, true, &m_readCache,
        [&](MP4::Atom* atom, int64_t boxPos, int64_t dataPos) -> bool {
            uint32_t type = atom->getType();
            if ((type == MP4_PARSER_DEFINE_TYPE_STRING("tfhd") ||
                 type == MP4_PARSER_DEFINE_TYPE_STRING("tfdt") ||
                 type == MP4_PARSER_DEFINE_TYPE_STRING("trun")) &&
                trafs.empty()) {
                DEMUXERMP4_LOG("Unexpected structure of MP4");
                DEMUXERMP4_LOG("> Need TRAF before TFHD/TFDT/TRUN");
                return false;
            }
            switch (type) {
            case MP4_PARSER_DEFINE_TYPE_STRING("moof"): {
                // A media segment before any init segment is an error
                // (ISO BMFF byte stream format).
                if (m_streamInfo.empty()) {
                    DEMUXERMP4_LOG("Unexpected structure of MP4");
                    DEMUXERMP4_LOG("> MOOF before MOOV");
                    return false;
                }
                if (!trafs.empty()) {
                    DEMUXERMP4_LOG("Unexpected structure of MP4");
                    DEMUXERMP4_LOG("> MOOF: samples of the last one missing");
                    return false;
                }
                moofPos = boxPos;
                mdats.clear();
                return true;
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("traf"): {
                trafs.emplace_back();
                return true;
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("tfhd"): {
                // MP4Parse drops tf_flags. An explicit base-data-offset
                // (0x000001) is an absolute file position, which an append
                // has no notion of, so keep reading such runs in order.
                uint64_t flags;
                if (!readPayloadField(source, dataPos + 1, 3, flags)) {
                    return false;
                }
                trafs.back().m_isMoofRelative = !(flags & 0x000001);
                return handleTFHD((MP4::TFHD*)atom, trafs.back());
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("tfdt"): {
                return handleTFDT((MP4::TFDT*)atom, trafs.back());
            }
            case MP4_PARSER_DEFINE_TYPE_STRING("trun"): {
                // MP4Parse drops data_offset (tr_flags 0x000001), which
                // follows the sample count.
                SegmentParsingInfo& parsingInfo = trafs.back();
                uint64_t flags;
                uint64_t offset = 0;
                if (!readPayloadField(source, dataPos + 1, 3, flags) ||
                    ((flags & 0x000001) &&
                     !readPayloadField(source, dataPos + 8, 4, offset))) {
                    return false;
                }
                MP4::TRUN* trun = (MP4::TRUN*)atom;
                parsingInfo.m_runs.push_back(
                    { trun->has_sample_size, trun->has_sample_duration,
                      trun->has_sample_composition_time_offset,
                      parsingInfo.m_isMoofRelative && (flags & 0x000001),
                      (int32_t)offset, 0, std::move(trun->samples) });
                return true;
            }
#ifdef STARFISH_MEDIAPLAYER_DEBUG
            case MP4_PARSER_DEFINE_TYPE_STRING("mfhd"): {
                return handleMFHD((MP4::MFHD*)atom);
            }
#endif
            case MP4_PARSER_DEFINE_TYPE_STRING("mdat"): {
                if (trafs.empty()) {
                    if (m_hasDemuxedFragment) {
                        return true;
                    }
                    DEMUXERMP4_LOG("Unexpected structure of MP4");
                    DEMUXERMP4_LOG("> MDAT");
                    return false;
                }
                MP4::MDAT* mdat = (MP4::MDAT*)atom;
                mdats.emplace_back((int64_t)mdat->dataPos,
                                   (int64_t)(mdat->dataPos + mdat->size));
                // Demux the fragment as a whole: it is parsed again from its
                // moof when it needs more data.
                RunLocation location =
                    locateRuns(trafs, m_streamInfo, moofPos, mdats);
                if (location != RunLocation::Found) {
                    return location == RunLocation::NeedMoreData;
                }
                int64_t before =
                    source->onSeek(0, DemuxerSource::SeekWhenceCurrent);
                for (const SegmentParsingInfo& parsingInfo : trafs) {
                    StreamInfoMP4& stream =
                        m_streamInfo.find(parsingInfo.m_trackID)->second;
                    uint64_t currentDTS = parsingInfo.m_DTS;
                    for (const TrackRun& run : parsingInfo.m_runs) {
                        if (!demuxRun(source, stream, parsingInfo, run,
                                      currentDTS)) {
                            return false;
                        }
                    }
                }
                source->onSeek(before, DemuxerSource::SeekWhenceSet);
                trafs.clear();
                m_hasDemuxedFragment = true;
                break;
            }
            default:
                break;
            }
            return true;
        });
    if (result && !trafs.empty()) {
        DEMUXERMP4_LOG("Rewind to MOOF position %d", (int)moofPos);
        source->onSeek(moofPos, DemuxerSource::SeekWhenceSet);
    }
    return result;
}

Demuxer* Demuxer::createMP4Demuxer()
{
    return new DemuxerMP4();
}
} // namespace Starfish

#undef DEMUXERMP4_LOG
#endif /* STARFISH_ENABLE_MULTIMEDIA */
