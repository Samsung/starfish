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

#ifdef STARFISH_ENABLE_MULTIMEDIA
#if defined(STARFISH_USE_FFMPEG_MEDIAPLAYER)
#ifndef __StarfishMediaPlayerFFmpeg__
#define __StarfishMediaPlayerFFmpeg__

#ifndef MAX_WAITING_SECONDS_FOR_SEEK_OPERATION
#define MAX_WAITING_SECONDS_FOR_SEEK_OPERATION 30000
#endif

#define STARFISH_RUN_MSE_THREAD

#include "platform/multimedia/MediaPlayer.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avstring.h>
#include <libavutil/frame.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace Starfish {

class Blob;
class FFmpegAudioOutput;
class CanvasSurface;
class ExecutionContext;
class MediaSource;
class MediaPlayerFFmpegMediaSourceClient;
class Mutex;
struct MediaPacket;

typedef enum {
    PLAYER_STATE_NONE,    /**< Player is not created */
    PLAYER_STATE_IDLE,    /**< Player is created, but not prepared */
    PLAYER_STATE_READY,   /**< Player is ready to play media */
    PLAYER_STATE_PLAYING, /**< Player is playing media */
    PLAYER_STATE_PAUSED,  /**< Player is paused while playing media */
} player_state_e;

class FFmpegMediaPacket {
public:
    FFmpegMediaPacket(int width, int height, int stride)
    {
        m_width = width;
        m_height = height;
        m_stride = stride;
    }

    void setBuffer(uint8_t* buffer)
    {
        m_buffer = buffer;
    }

    int width()
    {
        return m_width;
    }

    int height()
    {
        return m_height;
    }

    int stride()
    {
        return m_stride;
    }

    uint8_t* buffer()
    {
        return m_buffer;
    }

private:
    uint8_t* m_buffer;
    int m_width;
    int m_height;
    int m_stride;
};

class FfmpegWrapperPlayer : public gc {
public:
    FfmpegWrapperPlayer(MediaPlayer* owner);
    ~FfmpegWrapperPlayer();

    // API functions
    bool prepare();
    bool prepare(const std::function<void(void* data)>& preparedCallback,
                 void* data);
    bool unprepare();
    void destroy();

    // Decodes the first video frame, with a decoder of its own, and hands it
    // to the frame callback, so that a prepared video can give the frame of
    // its start position before its decoding thread runs. On the caller's
    // thread, once, and only before the first play().
    void prerollVideo();

    bool setPlayPosition(
        int milliseconds, bool accurate,
        const std::function<void(void* data)>& seekCompleteCallback,
        void* user_data);

    bool setVideoFrameDecodedCB(
        std::function<void(FFmpegMediaPacket* buffer, void* data)>
            framedecodedCallback,
        void* data);
    bool setcompleteCB(std::function<void(void* data)> completeCallback,
                       void* data);
    bool setErrorCB(
        std::function<void(int errorCode, void* data)> errorCallback,
        void* data);
    bool setBufferingCB(
        std::function<void(int percent, void* data)> bufferingCallback,
        void* data);

    bool unsetVideoFrameDecodedCB();
    bool unsetcompleteCB();
    bool unsetErrorCB();
    bool unsetBufferingCB();

    bool play();
    bool stop();
    bool pause();
    bool mute(bool mute);
    bool setVolume(float volume);
    float audioGain() const
    {
        return m_muted.load() ? 0.0f : m_volume.load();
    }
    void setUrl(ResourceURL* url);
    void setLooping(bool looping);
    void setMemoryBuffer(const uint8_t* data, uint64_t size);
    player_state_e getState();
    int getPlayPosition();
    // Stream duration in seconds, or NaN if unknown.
    double getDuration();

    ResourceURL* m_url;
    // The player this wrapper feeds; it holds the origin vouch for the
    // element and outlives the decoding thread.
    MediaPlayer* m_owner;
    // Where the input's response must come from for the element's origin
    // check against the response location libavformat reports: the URL it
    // was opened with, or where a CORS probe the response passed ended
    // (crossorigin media). Released in destroy(), since the destructor never
    // runs under PointerFreeGC.
    std::string m_requestedLocation;
    // Largest frame handed to the element (the WebView's max video decode
    // size). prepare() refuses larger streams up front; this only guards a
    // mid-stream resolution change by scaling such frames to fit.
    int m_maxFrameWidth{ 0 };
    int m_maxFrameHeight{ 0 };
    // The embedder's proxy URL (SetProxyURL), empty to connect directly; a
    // product build uses it in place of the environment's. Released in
    // destroy(), like m_requestedLocation.
    std::string m_proxyURL;
    AVFormatContext* m_fmtCtx;
    AVCodecContext* m_codecCtx;
    int m_videoStreamIndex;
    AVCodecContext* m_audioCodecCtx{ nullptr };
    int m_audioStreamIndex{ -1 };
    // Set by prepare() once the demuxer is known: it reads its media data
    // from the opened input only.
    bool m_readsOneResource{ false };
    // Takes the frame's media time in seconds (NaN when unknown).
    std::function<void(AVFrame*, double)> m_audioDecodedCallback;
    // Takes the seek target in seconds.
    std::function<void(double)> m_audioFlushCallback;
    // Seconds of audio queued for the Web Audio graph, or a negative value
    // when the element's audio does not go to the graph.
    std::function<double()> m_audioQueuedCallback;

private:
    // Internal methods
    void decodingThread();
    void presentVideo(AVFrame* video, SwsContext*& scale);
    void dropPrerollPackets();
    void noteResponseLocation();
    bool openMemoryInput();
    static int readMemoryInput(void* opaque, uint8_t* buffer, int size);
    static int64_t seekMemoryInput(void* opaque, int64_t offset, int whence);

    static constexpr size_t kMemoryIOBufferSize = 32 * 1024;
    // The most packets prerollVideo() reads to get to the first video frame.
    static constexpr size_t kMaxPrerollPackets = 128;
    const uint8_t* m_memoryData{ nullptr };
    uint64_t m_memorySize{ 0 };
    uint64_t m_memoryPos{ 0 };
    bool m_hasMemoryInput{ false };
    AVIOContext* m_memoryIO{ nullptr };

    // State management
    enum class State { STOPPED, PREPARED, PLAYING, PAUSED };

    std::function<void(FFmpegMediaPacket* buffer, void* data)>
        m_framedecodedCallback;
    std::function<void(void* data)> m_completeCallback;
    std::function<void(int errorCode, void* data)> m_errorCallback;
    std::function<void(int percent, void* data)> m_bufferingCallback;

    void* m_framedecodedCallbackData;
    void* m_completeCallbackData;
    void* m_errorCallbackData;
    void* m_bufferingCallbackData;

    // Threading
    std::thread m_decodingThread;
    std::mutex m_stateMutex;
    std::condition_variable m_statecv;
    std::atomic<bool> m_stopRequested;

    // State
    std::atomic<State> m_state;

    // Audio controls
    std::atomic<bool> m_muted;
    std::atomic<float> m_volume;

    // Playhead in milliseconds, updated by the decoding thread as each video
    // frame is presented. getPlayPosition() returns this so HTMLMediaElement's
    // currentTime advances during progressive (non-MSE) playback.
    std::atomic<uint64_t> m_currentPositionMs;

    // Deferred seek. setPlayPosition() only records the request; the decoding
    // thread performs av_seek_frame so the demuxer (m_fmtCtx) is touched from a
    // single thread. The completion callback fires from the decoding thread.
    std::atomic<bool> m_seekRequested;
    std::atomic<int64_t> m_seekTargetMs;
    std::function<void(void* data)> m_seekCompleteCallback;
    void* m_seekCompleteData;

    // What prerollVideo() read from the input, in order. The decoding thread
    // takes these before it reads on, and a seek drops them. Released in
    // destroy(), like m_requestedLocation; a vector, since an empty one
    // holds no memory.
    std::vector<AVPacket*> m_prerollPackets;
    bool m_prerolled{ false };
};

class MediaPlayerSourceStream : public gc {
public:
    enum BufferState {
        BUFFERSTATE_INITIAL,
        BUFFERSTATE_UNDER_RUN,   // < 1%
        BUFFERSTATE_NEED_PACKET, // < 30%
        BUFFERSTATE_NORMAL,
        BUFFERSTATE_EOS,
    };

    MediaPlayerSourceStream(StreamType type);
    StreamType type()
    {
        return m_type;
    }
    bool isAudio()
    {
        return m_type == StreamTypeAudio;
    }
    bool isVideo()
    {
        return m_type == StreamTypeVideo;
    }
    // media_format_h mediaFormat()
    // {
    //     return m_mediaFormat;
    // }
    bool createMediaFormat();
    void releaseMediaFormat();
    uint64_t maxBufferSize();
    void setMaxBufferSize(uint64_t value);
    uint64_t lastSubmittedDTS()
    {
        return m_lastSubmittedDTS;
    }
    void setLastSubmittedDTS(uint64_t value)
    {
        m_lastSubmittedDTS = value;
    }
    bool needPacket();
    BufferState bufferState();
    void setBufferState(BufferState value);
    bool isBufferState(BufferState value);
    bool waitingDemuxer();
    void setWaitingDemuxer(bool value);
    size_t initSegmentIndex()
    {
        return m_initSegmentIndex;
    }
    void setInitSegmentIndex(size_t value)
    {
        m_initSegmentIndex = value;
    }
    uint64_t lastBufferBytes();
    void setLastBufferBytes(size_t value);

    AVCodecContext* codecContext()
    {
        return m_codecCtx;
    }
    void setCodecContext(AVCodecContext* ctx)
    {
        m_codecCtx = ctx;
    }
    bool isAnnexB()
    {
        return m_isAnnexB;
    }
    void setIsAnnexB(bool flag)
    {
        m_isAnnexB = flag;
    }
    // After an MSE seek, the feed must land near this target (ms) before the
    // >500ms gap-skip is allowed to run again; otherwise a backward seek into
    // an evicted region skips forward onto the stale post-seek data still
    // buffered ahead. -1 means no seek is pending.
    int64_t seekHoldTargetMs()
    {
        return m_seekHoldTargetMs;
    }
    void setSeekHoldTargetMs(int64_t value)
    {
        m_seekHoldTargetMs = value;
    }

protected:
    StreamType m_type;
    volatile BufferState m_bufferState;
    Mutex* m_mediaStreamMutex;
    // media_format_h m_mediaFormat;

    void initFormatExtraForAudio();
    void initFormatExtraForVideo();
    void createMediaFormatStreamType();
    void releaseMediaFormatStreamType();

    volatile uint64_t m_maxBufferSize;
    volatile uint64_t m_lastSubmittedDTS;
    volatile size_t m_initSegmentIndex;
    volatile size_t m_lastBufferBytes;
    volatile bool m_waitingDemuxer;
    AVCodecContext* m_codecCtx;
    bool m_isAnnexB;
    volatile int64_t m_seekHoldTargetMs = -1;
};

class MediaPlayerFFmpeg : public MediaPlayer {
public:
    friend class MediaPlayerFFmpegMediaSourceClient;

    MediaPlayerFFmpeg(HTMLMediaElement* element);

    virtual void destroy();
    virtual void play();
    virtual void pause();

    void setVolume(double volume);
    void setMuted(bool muted);
    void setLoop(bool loop) override;
    bool readsOneResource() override;
#if defined(STARFISH_ENABLE_WEBAUDIO)
    MediaAudioPlaybackState* audioPlaybackState() override;
    void syncAudioPlaybackState();
    void revokeResponseURL() override;
#endif

    virtual void prepare(ResourceURL* url);
    void didProbeResponseURL(ResourceURL* url,
                             const std::string& corsLocation) override;
    virtual void setNativePlayerDefaultOptions(ResourceURL* url);
    virtual void printNativePlayerError(int errorCode);

    void handlePlayerBuffer(StreamType type, uint64_t currentBytes);
    void fillBufferWithoutGuard(MediaPlayerSourceStream* stream);
    void fillBuffer(MediaPlayerSourceStream* stream);
    void fillBufferIfNeeded(StreamType type);
    void dispose();

    void openPreparingMode();
    void closePreparingMode();
    void handlePrepared();

    void startPlaying();

    void handleEnded();
    void handlePlayerError();

    void seek(double time);
    virtual void seekOperation(int timeInMS);
    virtual void handleSeekTimeout();
    virtual void handleSeeked();

    virtual double currentTime();
    virtual double duration();
    virtual void didDrawVideo(Compositor* canvas, const LayoutRect& videoRect,
                              const LayoutRect& absVideoRect);
    virtual void willDrawVideo(Compositor* canvas, const LayoutRect& videoRect);
    virtual bool keepsVideoFramesInMemory() override
    {
        return true;
    }
    virtual bool copyCurrentVideoFrame(std::vector<uint8_t>& pixels,
                                       size_t& width, size_t& height) override;
    virtual void prepareMediaSource();

    void updateStreamInfo(MediaPlayerSourceStream* stream, size_t pastInitIndex,
                          size_t newInitIndex);
    void updateAudioStreamInfo(MediaPlayerSourceStream* audio,
                               size_t pastInitIndex, size_t newInitIndex);
    void updateVideoStreamInfo(MediaPlayerSourceStream* video,
                               size_t pastInitIndex, size_t newInitIndex);
    void enterUnderrunState();
    void exitUnderrunState();

    // Runs |task| on the main thread; called from decoder/MSE threads.
    void postToMainThread(void (*task)(MediaPlayerFFmpeg*));
    // Those idlers hold |this| outside the GC heap, so dispose() roots the
    // player in m_pendingIdlerRoot until the count drains to zero.
    std::atomic<size_t> m_pendingIdlerCount{ 0 };
    Optional<ExecutionContext*> m_pendingIdlerRoot;

    bool m_inPrepare : 1;
    bool m_pendingPlay : 1;
    // Headless shows no frame and plays no sound; timing and metadata stay.
    bool m_headless : 1;
    bool m_underrunMode : 1;
    size_t m_seekingTimer;
    LayoutRect m_lastAbsoluteROIArea;
    MediaPlayerFFmpegMediaSourceClient* m_mseClient;
    Mutex* m_fillBufferMutex;

    Mutex* m_decodedVideoFrameMutex;
    FFmpegMediaPacket* m_lastDecodedVideoPacket;

    ResourceURL* m_currentURL;
    // This GC-scanned player keeps the borrowed bytes alive; the native
    // wrapper is PointerFreeGC and cannot root the Blob.
    Blob* m_memoryBlob{ nullptr };

    Mutex* m_setNeedsCompositeEventIdlerHandleMutex;
    volatile size_t m_setNeedsCompositeEventIdlerHandle;

    FfmpegWrapperPlayer* m_nativePlayer;
#if defined(STARFISH_RUN_MSE_THREAD)
    Thread* m_mseThread;
#endif
    volatile bool* m_playerDeadFlag;
#if defined(STARFISH_RUN_MSE_THREAD)
    // Leaf-level wake channel for the MSE feed thread. Never hold
    // m_mseWakeMutex while taking m_fillBufferMutex or any stream mutex.
    std::mutex m_mseWakeMutex;
    std::condition_variable m_mseWakeCv;
    bool m_mseWakePending{ false };

    void wakeMseThread()
    {
        {
            std::lock_guard<std::mutex> lock(m_mseWakeMutex);
            m_mseWakePending = true;
        }
        m_mseWakeCv.notify_one();
    }
#endif
    MediaPlayerSourceStream* m_audioStream;
    MediaPlayerSourceStream* m_videoStream;

    // Helpers
    MediaPlayerSourceStream* currentStream(StreamType type)
    {
        return type == StreamTypeAudio ? m_audioStream : m_videoStream;
    }
    bool isMSEBufferEOS();

    void initVideoStreamInfo(size_t initSegmentIndex = 0);
    void initAudioStreamInfo(size_t initSegmentIndex = 0);

    bool createDecoderForStream(MediaPlayerSourceStream* stream,
                                StreamInfo* info);
    void destroyDecoderForStream(MediaPlayerSourceStream* stream);
    void decodeAndDeliverPacket(MediaPlayerSourceStream* stream,
                                MediaPacket* packet);
    void publishDecodedFrame(AVFrame* frame);
    void publishDecodedAudioFrame(AVFrame* frame, double position, double lead);
    void promoteVideoFrameForCurrentTime();
    void prerollVideo();
    void ensureAudioSink(int channels, int sampleRate);
    void teardownAudioSink();
    void flushAudioSink();

    struct DecodedVideoFrame {
        uint64_t ptsMs;
        FFmpegMediaPacket* packet;
    };
    std::deque<DecodedVideoFrame> m_decodedVideoQueue;

    // Recycled decoded-frame packets (FFmpegMediaPacket header + RGBA buffer).
    // Guarded by m_decodedVideoFrameMutex. All entries match
    // m_framePoolWidth/Height; the producer re-tags and flushes the pool when
    // the sws context is recreated (resolution change).
    static const size_t kMaxPooledFramePackets = 4;
    std::vector<FFmpegMediaPacket*> m_framePool;
    int m_framePoolWidth;
    int m_framePoolHeight;

    // All require m_decodedVideoFrameMutex held.
    FFmpegMediaPacket* takePooledFramePacketLocked(int width, int height);
    void releaseFramePacketLocked(FFmpegMediaPacket* packet);
    void freeFramePacketLocked(FFmpegMediaPacket* packet);
    void dropDecodedVideoFramesLocked();
    void flushFramePoolLocked(int newWidth, int newHeight);

    SwsContext* m_swsCtx;
    int m_swsCtxWidth;
    int m_swsCtxHeight;

    // Wall-clock based playhead tracking for the MSE path. The FFmpeg
    // packet-feed loop has no native player to query for position, so we
    // approximate currentTime() with monotonic clock + offset.
    uint64_t m_clockStartMs;
    double m_clockOffsetSec;

    Optional<FFmpegAudioOutput*> m_audioOutput;
    int m_audioSinkChannels;
    int m_audioSinkRate;
    SwrContext* m_swrCtx;
    int m_swrChannels;
    int m_swrRate;
    int m_swrSrcFmt;
    int m_swrOutputChannels{ 0 };

    // Device backpressure must not block video decoding.
    // The writer thread owns the audio device and drains this bounded queue.
    std::deque<std::pair<uint8_t*, size_t>> m_audioWriteQueue;
    std::mutex m_audioWriteMutex;
    std::condition_variable m_audioWriteCv;
    std::thread* m_audioWriterThread;
    bool m_audioWriterStop;
    bool m_audioOutputReady{ false };
    bool m_audioOutputOpened{ false };
    bool m_audioFlushPending{ false };
    uint64_t m_audioGeneration{ 0 };
    bool m_audioPaused{ true };
    size_t m_audioWriteQueueBytes;
#if defined(STARFISH_ENABLE_WEBAUDIO)
    // Published under m_audioWriteMutex; released after both native threads
    // have stopped. PCM storage is allocated only for a Web Audio source.
    Optional<MediaAudioPlaybackState*> m_audioPlaybackState;
#endif

    static void seekedCallback(void* data)
    {
        PLAYER_LOGI("player_set_play_position_cb");
        MediaPlayerFFmpeg* self = (MediaPlayerFFmpeg*)data;
        self->handleSeeked();
    }

protected:
    int playerSetPlayPosition(int& timeInMS);
    void disposePlayer();
    void initCanvasSurface();
    void setNativePlayerDisplayMode();
    void setNativePlayerDisplayModeWithGL();
    void setPlayerDisplayVideoAtPausedState(int& ret);

private:
    void failPreparingURL();
    void startNativePrepare();
};

} // namespace Starfish

#endif // __StarfishMediaPlayerFFmpeg__
#endif // STARFISH_USE_FFMPEG_MEDIAPLAYER
#endif // STARFISH_ENABLE_MULTIMEDIA
