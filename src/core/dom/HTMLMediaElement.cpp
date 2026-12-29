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
#include "PlatformIntegrationData.h"
#include "core/dom/Document.h"
#include "core/dom/DOMException.h"
#include "core/dom/Event.h"
#include "core/dom/HTMLMediaElement.h"
#include "core/dom/HTMLSourceElement.h"
#include "core/dom/HTMLTrackElement.h"
#include "core/dom/TextTrack.h"
#include "core/dom/TextTrackList.h"
#include "core/dom/DOMTokenList.h"
#include "core/dom/MediaError.h"
#include "core/dom/WebOrigin.h"
#include "core/extra/MimeType.h"
#include "core/extra/TimeRanges.h"
#include "core/modules/mediasource/MediaSource.h"
#include "core/modules/mediasource/SourceBuffer.h"
#include "core/modules/mediasource/SourceBufferList.h"
#include "core/modules/message_loop/MessageLoop.h"
#include "core/modules/profiling/Profiling.h"
#include "core/page/BrowsingContext.h"
#include "core/page/WebView.h"
#include "core/page/Window.h"
#include "core/util/URL.h"
#include "core/csp/ContentSecurityPolicy.h"
#include "platform/multimedia/MediaPlayer.h"
#include "platform/multimedia/MediaPlayerAudio.h"
#if defined(STARFISH_ENABLE_WEBAUDIO)
#include "core/modules/webaudio/MediaElementAudioSourceNode.h"
#endif
#include "platform/multimedia/MediaPlayerWebRtc.h"
#include "core/modules/mediastream/MediaStream.h"

#ifdef STARFISH_MEDIAPLAYER_DEBUG
#define MEDIA_ELEMENT_LOG(element, STR, ...) \
    STARFISH_LOG_INFO(                       \
        "[MediaElement|%p] "                 \
        "" STR,                              \
        element, ##__VA_ARGS__);
#else
#define MEDIA_ELEMENT_LOG(element, ...)
#endif

namespace Starfish {

HTMLMediaElement::HTMLMediaElement(Document* document,
                                   const QualifiedName& qname)
    : HTMLElement(document, qname)
    , m_autoplayingFlag(true)
    , m_playbackRate(1.0)
    , m_isPaused(true)
    , m_isSeeking(false)
    , m_isEnded(false)
    , m_delayingTheLoadEvent(false)
    , m_officialPlaybackPosition(0)
    , m_defaultPlaybackStartPosition(0)
    , m_muted(false)
    , m_volume(1.0)
    , m_pendingSeek(std::numeric_limits<double>::quiet_NaN())
    , m_mediaPlayer(nullptr)
    , m_currentSrc(String::emptyString)
    , m_textTracks(new TextTrackList(document))
    , m_readyState(HTMLMediaElement::HAVE_NOTHING)
    , m_networkState(NetworkState::NETWORK_EMPTY)
    , m_currentOperation(nullptr)
    , m_currentPendingOperationCount(0)
    , m_currentPendingOperationHandle(MessageLoopInvalidID)
    , m_resourceSelectionContext(nullptr)
    , m_error(nullptr)
    , m_currentPlayStart(std::numeric_limits<double>::quiet_NaN())
    , m_controlsList(nullptr)
{
    document->browsingContext()->registerMediaElement(this);
    GC_REGISTER_FINALIZER_NO_ORDER(
        this,
        [](void* obj, void* cd) {
            HTMLMediaElement* element = (HTMLMediaElement*)obj;
            MEDIA_ELEMENT_LOG(element,
                              "HTMLMediaElement::~HTMLMediaElement (%s|%p)",
                              element->isHTMLVideoElement()   ? "VIDEO"
                              : element->isHTMLAudioElement() ? "AUDIO"
                                                              : "ETC",
                              element);
            // An unreachable AudioContext can finalize before its media
            // element, leaving its native audio graph already destroyed.
            element->destroyMediaPlayer();
        },
        NULL, NULL, NULL);
}

void* HTMLMediaElement::operator new(size_t size)
{
    STARFISH_ASSERT(size == sizeof(HTMLMediaElement));
    bool& typeInited = GCDescriptorCache<HTMLMediaElement>::inited;
    GC_descr& descr = GCDescriptorCache<HTMLMediaElement>::descr;
    if (!typeInited) {
        GC_word desc[GC_BITMAP_SIZE(HTMLMediaElement)] = { 0 };
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_mediaPlayer));
#if defined(STARFISH_ENABLE_WEBAUDIO)
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_audioSourceNode));
#endif
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_currentSrc));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_mediaProvider));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_textTracks));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_currentOperation));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_operationQueue));
        GC_set_bit(desc,
                   GC_WORD_OFFSET(HTMLMediaElement, m_playOperationQueue));
        GC_set_bit(
            desc, GC_WORD_OFFSET(HTMLMediaElement, m_resourceSelectionContext));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_error));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_pastPlayed));
        GC_set_bit(desc, GC_WORD_OFFSET(HTMLMediaElement, m_controlsList));
        HTMLElement::fillGCDescriptor(desc);
        descr = GC_make_descriptor(desc, GC_WORD_LEN(HTMLMediaElement));
        typeInited = true;
    }
    return GC_MALLOC_EXPLICITLY_TYPED(size, descr);
}

MediaPlayer* HTMLMediaElement::activeMediaPlayer()
{
    return (m_mediaPlayer && m_mediaPlayer->alive()) ? m_mediaPlayer : nullptr;
}

DOMTokenList* HTMLMediaElement::controlsList()
{
    if (!m_controlsList) {
        m_controlsList =
            new DOMTokenList(this, starfish()->staticStrings()->m_controlsList);
    }
    return m_controlsList;
}

void HTMLMediaElement::onDOMContentLoaded()
{
    if (!document()->inParsing() && networkState() == NETWORK_EMPTY &&
        (autoplay() || preloadValue() != HTMLMediaElement::PRELOAD_NONE)) {
        MEDIA_ELEMENT_LOG(
            this,
            "HTMLMediaElement::onDOMContentLoaded() causes content load "
            "(autoplay:%s, preload:%s)",
            autoplay() ? "true" : "false",
            preload()->toUTF8NonGCString().data());
        MEDIA_ELEMENT_LOG(this, "src: %s", src()->toUTF8NonGCString().data());
        load();
    }
}

void HTMLMediaElement::deferLoad()
{
    if (!m_isLoadDeferred) {
        m_isLoadDeferred = true;
        document()->deferMediaElementLoad(this);
    }
}

void HTMLMediaElement::didAttributeChanged(QualifiedName name,
                                           Optional<String*> old, String* value,
                                           bool attributeCreated,
                                           bool attributeRemoved)
{
    HTMLElement::didAttributeChanged(name, old, value, attributeCreated,
                                     attributeRemoved);
    StaticStrings* ss = starfish()->staticStrings();
    if (name == ss->m_src) {
        if (document()->inParsing()) {
            deferLoad();
        } else if (autoplay() ||
                   preloadValue() != HTMLMediaElement::PRELOAD_NONE) {
            MEDIA_ELEMENT_LOG(
                this,
                "HTMLMediaElement::Changing src attribute causes content load "
                "(autoplay:%s, preload:%s)",
                autoplay() ? "true" : "false",
                preload()->toUTF8NonGCString().data());
            load();
        }
    } else if (name == ss->m_loop) {
        MediaPlayer* player = activeMediaPlayer();
        if (player) {
            player->setLoop(!attributeRemoved);
        }
    } else if (name == ss->m_muted && !m_mutedSetByScript) {
        m_muted = !attributeRemoved;
        MediaPlayer* player = activeMediaPlayer();
        if (player) {
            player->setMuted(m_muted);
        }
    } else if (name == ss->m_onloadeddata) {
        setAttributeEventListener(ss->m_loadeddata, value, this);
    } else if (name == starfish()->staticStrings()->m_crossorigin) {
        if (attributeRemoved) {
            removeAttribute(value);
        } else if (attributeCreated || !old->equalsIgnoreCase(value)) {
            if (value->equalsIgnoreCase("use-credentials")) {
                setAttribute(starfish()->staticStrings()->m_crossorigin, value);
            } else {
                setAttribute(starfish()->staticStrings()->m_crossorigin,
                             String::fromUTF8("anonymous"));
            }
        }
    }
}

void HTMLMediaElement::didNodeInsertedToDocumentTree()
{
    HTMLElement::didNodeInsertedToDocumentTree();
}

void HTMLMediaElement::didNodeRemovedFromDocumentTree()
{
    HTMLElement::didNodeRemovedFromDocumentTree();
    pause();
}

// https://html.spec.whatwg.org/multipage/media.html#media-element-load-algorithm
void HTMLMediaElement::load()
{
    // Logged unconditionally (not under MEDIA_ELEMENT_LOG) because load() is
    // the spec-mandated entry for any src reset / video.load() / new resource
    // selection, and is the JS-side path that ends in closeMediaPlayer() →
    // MediaPlayerTizen::dispose() → MediaSource::detach(). Without this
    // breadcrumb, JS-triggered teardowns look identical to player errors.
    STARFISH_LOG_INFO("HTMLMediaElement::load() networkState=%d",
                      networkState());
    MEDIA_ELEMENT_LOG(this, "HTMLMediaElement::load()");
    // While the delaying-the-load-event flag is true, the element must delay
    // the load event of its document.

    // 1. Abort any already-running instance of the resource selection algorithm
    // for this element.
    // 2. Let pending tasks be a list of all tasks from the media element's
    // media element event task source in one of the task queues.
    // 3. For each task in pending tasks that would resolve pending play
    // promises or reject pending play promises, immediately resolve or reject
    // those promises in the order the corresponding tasks were queued.
    // 4. Remove each task in pending tasks from its task queue
    // Pending play promises still in the list get the AbortError of step
    // 6.6.2 here as well.
    abortEveryPendingOperation(new DOMException(
        executionContext(), DOMException::ABORT_ERR,
        "The play() request was interrupted by a new load request."));

    // 5. If the media element's networkState is set to NETWORK_LOADING or
    // NETWORK_IDLE, queue a task to fire a simple event named abort at the
    // media element.
    if (networkState() == NETWORK_LOADING || networkState() == NETWORK_IDLE) {
        dispatchAbortEvent();
    }

    // 6. If the media element's networkState is not set to NETWORK_EMPTY, then
    // run these substeps:
    if (networkState() != NETWORK_EMPTY) {
        // 6.1. Queue a task to fire a simple event named emptied at the media
        // element.
        dispatchEmptiedEvent();

        // 6.2. If a fetching process is in progress for the media element, the
        // user agent should stop it. 6.3. If the media element's assigned media
        // provider object is a MediaSource object, then detach it. NOTE:
        // MediaSource object be detached in closeMediaPlayer()
        closeMediaPlayer();

        // TODO: 6.4. Forget the media element's media-resource-specific tracks.

        // 6.5. If readyState is not set to HAVE_NOTHING, then set it to that
        // state.
        m_readyState = HAVE_NOTHING;

        // 6.6. If the paused attribute is false, then run these substeps:
        if (m_isPaused == false) {
            // 6.6.1. Set the paused attribute to true.
            m_isPaused = true;

            // 6.6.2. Take pending play promises and reject pending play
            // promises with the result and an "AbortError" DOMException.
            for (auto* request : takePendingPlayPromises()) {
                DOMException* exception = new DOMException(
                    executionContext(), DOMException::ABORT_ERR,
                    "play request is aborted by load operation");
                ((MediaOperationQueueDataRequestPlay*)request)
                    ->m_promise->reject(exception->scriptValue());
            }
        }

        // 6.7. If seeking is true, set it to false.
        m_isSeeking = false;
        m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
        m_isEnded = false;
        m_pastPlayed.clear();

        // TODO: 6.8. Set the current playback position to 0.
        // Set the official playback position to 0.
        if (m_officialPlaybackPosition != 0) {
            setOfficialPlaybackPosition(0);
        }

        // TODO: 6.9. Set the timeline offset to Not-a-Number (NaN).
        // TODO: 6.10. Update the duration attribute to Not-a-Number (NaN).
        // NOTE The user agent will not fire a durationchange event for this
        // particular change of the duration.
    }

    // TODO: 7. Set the playbackRate attribute to the value of the
    // defaultPlaybackRate attribute.

    // 8. Set the error attribute to null and the autoplaying flag to true.
    m_error = nullptr;
    m_autoplayingFlag = true;

    // 9. Invoke the media element's resource selection algorithm.
    resourceSelection();
}

void HTMLMediaElement::closeMediaPlayer()
{
#if defined(STARFISH_ENABLE_WEBAUDIO)
    if (m_mediaPlayer && m_audioSourceNode) {
        m_audioSourceNode->setPlaybackState(nullptr);
    }
#endif
    destroyMediaPlayer();
}

void HTMLMediaElement::destroyMediaPlayer()
{
    if (m_mediaPlayer) {
        // Player teardown also detaches any attached MediaSource.
        STARFISH_LOG_INFO(
            "HTMLMediaElement::destroyMediaPlayer() destroying player");
        m_mediaPlayer->destroy();
        m_mediaPlayer = nullptr;
    }
}

void HTMLMediaElement::initMediaPlayer(ResourceURL* url)
{
    closeMediaPlayer();

    if (m_resourceSelectionContext->m_mode ==
        ResourceSelectionContext::MODE_OBJECT) {
#if defined(STARFISH_ENABLE_WEBRTC)
        m_mediaPlayer = MediaPlayerWebRtc::create(this);
#endif
    } else if (m_resourceSelectionContext->m_mode ==
                   ResourceSelectionContext::MODE_ATTRIBUTE &&
               isHTMLAudioElement()) {
        // FFmpeg and Tizen builds keep <audio> on their full media player,
        // which plays every format the platform supports; the Web Audio
        // player decodes only what decodeAudioData does.
#if defined(STARFISH_ENABLE_WEBAUDIO) && \
    !defined(STARFISH_USE_FFMPEG_MEDIAPLAYER) && !defined(STARFISH_TIZEN)
        m_mediaPlayer = MediaPlayerAudio::create(this);
#endif
    }

    if (m_mediaPlayer == nullptr) {
        m_mediaPlayer = MediaPlayer::create(this, url);
    }

    m_mediaPlayer->setLoop(loop());
    m_mediaPlayer->setVolume(m_volume);
    m_mediaPlayer->setMuted(m_muted);
    m_mediaPlayer->setPlaybackRate(m_playbackRate);
    m_isSeeking = false;
    m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
}

// https://html.spec.whatwg.org/multipage/media.html#concept-media-load-algorithm
void HTMLMediaElement::resourceSelection()
{
    MEDIA_ELEMENT_LOG(this, "HTMLMediaElement::resourceSelection()");
    // 1. Set the element's networkState attribute to the NETWORK_NO_SOURCE
    // value.
    closeMediaPlayer();
    m_networkState = NETWORK_NO_SOURCE;

    // 2. Set the element's show poster flag to true.
    // 3. Set the media element's delaying-the-load-event flag to true (this
    // delays the load event).
    m_delayingTheLoadEvent = true;

    m_resourceSelectionContext = new ResourceSelectionContext(this);
    appendToOperationQueue(
        new MediaOperationQueueDataRequestResourceSelection(this));
}

void HTMLMediaElement::dedicatedMediaSourceFailure()
{
    // Set the error attribute to a new MediaError object whose code
    // attribute is set to MEDIA_ERR_SRC_NOT_SUPPORTED (= 4).
    m_error = new MediaError(executionContext(), 4);
    // TODO Forget the media element's media-resource-specific tracks.
    // Set the element's networkState attribute to the NETWORK_NO_SOURCE value.
    m_networkState = NETWORK_NO_SOURCE;

    // TODO Set the element's show poster flag to true.
    // Reject pending play promises with promises and a "NotSupportedError"
    // DOMException. Done before firing error (HTML runs these steps as a
    // queued task, so nothing of ours is pending after it): a handler that
    // starts a new load must not have that load aborted here.
    abortEveryPendingOperation(new DOMException(executionContext(),
                                                DOMException::NOT_SUPPORTED_ERR,
                                                "cannot play media"));

    // Set the element's delaying-the-load-event flag to false. This stops
    // delaying the load event.
    m_delayingTheLoadEvent = false;

    // Fire a simple event named error at the media element.
    dispatchErrorEventNow();
}

void HTMLMediaElement::giveupFetchingResource(unsigned short errorCode)
{
    // Set the error attribute to a new MediaError object whose code is
    // MEDIA_ERR_NETWORK, or MEDIA_ERR_DECODE for the "media data is
    // corrupted" steps; mid-stream failures only.
    m_error = new MediaError(executionContext(), errorCode);

    // Set the element's networkState attribute to the NETWORK_IDLE value.
    m_networkState = NETWORK_IDLE;

    // Set the element's delaying-the-load-event flag to false. This stops
    // delaying the load event.
    m_delayingTheLoadEvent = false;

    // Abort the overall resource selection algorithm, before firing error so
    // that a load the handler starts is not aborted with it.
    m_resourceSelectionContext = nullptr;
    abortEveryPendingOperation(new DOMException(executionContext(),
                                                DOMException::NOT_SUPPORTED_ERR,
                                                "cannot play media"));

    // Fire a simple event named error at the media element.
    dispatchErrorEventNow();
}

Promise* HTMLMediaElement::play()
{
    STARFISH_LOG_INFO("HTMLMediaElement::play");
    // TODO If the media element is not allowed to play, return a promise
    // rejected with a "NotAllowedError" DOMException and abort these steps.
    // TODO If the media element's error attribute is not null and its code
    // attribute has the value MEDIA_ERR_SRC_NOT_SUPPORTED, return a promise
    // rejected with a "NotSupportedError" DOMException and abort these steps.

    // Let promise be a new promise and append promise to the list of pending
    // play promises.
    auto playRequest = new MediaOperationQueueDataRequestPlay(this);
    appendToPlayOperationQueue(playRequest);

    // If the media element's networkState attribute has the value
    // NETWORK_EMPTY, invoke the media element's resource selection algorithm.
    if (m_networkState == NETWORK_EMPTY) {
        resourceSelection();
    }

    // TODO If the playback has ended and the direction of playback is forwards,
    // seek to the earliest possible position of the media resource.
    if (m_isEnded) {
        setCurrentTime(0);
    }

    // If the media element's paused attribute is true, run the following
    // substeps:
    if (m_isPaused == true) {
        // Change the value of paused to false.
        m_isPaused = false;
        // TODO If the show poster flag is true, set the element's show poster
        // flag to false and run the time marches on steps.

        // Queue a task to fire a simple event named play at the element.
        dispatchPlayEvent();

        // If the media element's readyState attribute has the value
        // HAVE_NOTHING, HAVE_METADATA, or HAVE_CURRENT_DATA, queue a task to
        // fire a simple event named waiting at the element.
        if (m_readyState == HAVE_NOTHING || m_readyState == HAVE_METADATA ||
            m_readyState == HAVE_CURRENT_DATA) {
            dispatchWaitingEvent();
        } else if (m_readyState == HAVE_FUTURE_DATA ||
                   m_readyState == HAVE_ENOUGH_DATA) {
            // Otherwise, the media element's readyState attribute has the value
            // HAVE_FUTURE_DATA or HAVE_ENOUGH_DATA: notify about playing for
            // the element.
            notifyAboutPlaying();
        }
    } else if (m_readyState == HAVE_FUTURE_DATA ||
               m_readyState == HAVE_ENOUGH_DATA) {
        // Otherwise, if the media element's readyState attribute has the value
        // HAVE_FUTURE_DATA or HAVE_ENOUGH_DATA,
        // take pending play promises and queue a task to resolve pending play
        // promises with the result.
        for (auto* request : takePendingPlayPromises()) {
            ((MediaOperationQueueDataRequestPlay*)request)
                ->processOperationQueue();
        }
    }

    // Set the media element's autoplaying flag to false.
    m_autoplayingFlag = false;

    // Return promise.
    return playRequest->m_promise;
}

void HTMLMediaElement::pause()
{
    // If the media element's networkState attribute has the value
    // NETWORK_EMPTY, invoke the media element's resource selection algorithm.
    if (networkState() == NETWORK_EMPTY) {
        resourceSelection();
    }
    // Set the media element's autoplaying flag to false.
    m_autoplayingFlag = false;

    // If the media element's paused attribute is false, run the following
    // steps:
    if (m_isPaused == false) {
        // Change the value of paused to true.
        m_isPaused = true;
        // Queue a task to run the following substeps:
        appendToOperationQueue(new MediaOperationQueueDataRequestPause(this));
    }
}

void HTMLMediaElement::addTextTrack(TextTrack* track)
{
    if (track) {
        m_textTracks->push_back(track);
    }
}

void HTMLMediaElement::removeTextTrack(TextTrack* track)
{
    if (track) {
        auto iter =
            std::find(m_textTracks->begin(), m_textTracks->end(), track);
        m_textTracks->erase(iter);
    }
}

void HTMLMediaElement::setSrc(String* src)
{
    setAttribute(starfish()->staticStrings()->m_src, src);
}

String* HTMLMediaElement::src()
{
    return getAttributeOrEmpty(starfish()->staticStrings()->m_src);
}

#if defined(STARFISH_ENABLE_WEBRTC)
// https://w3c.github.io/mediacapture-main/#mediastreams-in-media-elements
void HTMLMediaElement::setSrcObject(Optional<MediaProvider*> provider)
{
    // On setting, it must set the element's assigned media provider object to
    // the new value,
    m_mediaProvider = provider.valueOrNull();

    // and then invoke the element's media element load algorithm.
    load();
}
#endif

MediaProvider* HTMLMediaElement::srcObject()
{
    return m_mediaProvider;
}

TextTrack* HTMLMediaElement::addTextTrack(String* kind, String* label,
                                          String* language)
{
    TextTrack::Kind kindEnum = TextTrack::stringToKind(kind);
    // TODO (escargot2) change Typeof kind to TextTrack::Kind
    // TODO (escargot2) move this exception to binding layer
    /*
    if (kindEnum == TextTrack::Kind::InvalidKind) {
        COMPOSE_MESSAGE(reason, ARG_TYPE_MISMATCH_WITH_ENUM, "TextTrackKind");
        COMPOSE_MESSAGE(msg, FAILED_TO_EXECUTE, "addTextTrack",
                        "HTMLMediaElement", reason);
        THROW_EXCEPTION(msg);
    }*/
    TextTrack* textTrack = new TextTrack(m_document, kindEnum, label, language);
    m_textTracks->push_back(textTrack);
    return textTrack;
}

void HTMLMediaElement::didNodeInserted(Node* parent, Node* newChild)
{
    HTMLElement::didNodeInserted(parent, newChild);
    if (parent == this && newChild->isHTMLTrackElement()) {
        HTMLTrackElement* trackElement = newChild->asHTMLTrackElement();
        STARFISH_ASSERT(trackElement->track());
        addTextTrack(trackElement->track());
    }
    if (m_resourceSelectionContext &&
        m_resourceSelectionContext->waitingChildren()) {
        // TODO Release waiting?
    }
}

void HTMLMediaElement::didNodeRemoved(Node* parent, Node* oldChild)
{
    HTMLElement::didNodeRemoved(parent, oldChild);
    if (parent == this && oldChild->isHTMLTrackElement()) {
        HTMLTrackElement* trackElement = oldChild->asHTMLTrackElement();
        STARFISH_ASSERT(trackElement->track());
        removeTextTrack(trackElement->track());
    }
    if (m_resourceSelectionContext &&
        m_resourceSelectionContext->hasPointer()) {
        if (oldChild == m_resourceSelectionContext->nodeBeforePointer()) {
            m_resourceSelectionContext->updatePointer(previousSibling());
        }
    }
}

HTMLMediaElement::PreloadState HTMLMediaElement::preloadValue()
{
    QualifiedName preload = starfish()->staticStrings()->m_preload;
    size_t siz = hasAttribute(preload);
    if (siz != SIZE_MAX) {
        String* value = getAttributeOrEmpty(preload);
        if (value->length() == 0 ||
            (value->length() == 4 &&
             value->equalsIgnoreCase(
                 AtomicString::createAtomicString(starfish(), "auto")
                     .string()))) {
            // The empty string is also a valid keyword, and maps to the
            // Automatic state
            return HTMLMediaElement::PRELOAD_AUTOMATIC;
        } else if (value->length() == 8 &&
                   value->equalsIgnoreCase(
                       AtomicString::createAtomicString(starfish(), "metadata")
                           .string())) {
            return HTMLMediaElement::PRELOAD_METADATA;
        } else if (value->length() == 4 &&
                   value->equalsIgnoreCase(
                       AtomicString::createAtomicString(starfish(), "none")
                           .string())) {
            return HTMLMediaElement::PRELOAD_NONE;
        }
    }
    // Default : Automatic
    return HTMLMediaElement::PRELOAD_AUTOMATIC;
}

String* HTMLMediaElement::preload()
{
    return HTMLMediaElement::preloadToString(starfish(), preloadValue());
}

TimeRanges* HTMLMediaElement::buffered()
{
    // buffered() reports what is actually downloaded (the SourceBuffer
    // intersection); seekable() reports the whole media as seekable so the
    // MSE page can seek ahead of the buffer. Keep them decoupled.
    return seekableIntersection();
}

TimeRanges* HTMLMediaElement::seekableIntersection()
{
    MediaPlayer* player = activeMediaPlayer();
    if (!player) {
        return new TimeRanges(executionContext());
    }
    if (player->activeMediaSource()) {
        // Intersection of the active source buffers' buffered ranges: the
        // media is only playable where every stream has data.
        SourceBufferList* bufferList =
            player->activeMediaSource()->activeSourceBuffers();
        STARFISH_ASSERT(bufferList);
        unsigned nbuffer = bufferList->length();

        if (nbuffer == 0) {
            return new TimeRanges(executionContext());
        }

        TimeRanges* result = (*bufferList)[0]->buffered();
        for (unsigned i = 1; i < nbuffer; i++) {
            TimeRanges* buffered = (*bufferList)[i]->buffered();
            unsigned bufferedSize = buffered->size();
            unsigned resultSize = result->size();
            TimeRanges* newResult = new TimeRanges(executionContext());

            unsigned t = 0, j = 0;
            while (t != bufferedSize && j != resultSize) {
                if (buffered->end(t) < result->start(j)) {
                    t++;
                } else if (buffered->start(t) > result->end(j)) {
                    j++;
                } else {
                    newResult->emplace_back(
                        std::max(buffered->start(t), result->start(j)),
                        std::min(buffered->end(t), result->end(j)));
                    if (buffered->start(t) >= result->start(j) &&
                        buffered->end(t) <= result->end(j)) {
                        t++;
                    } else if (buffered->start(t) <= result->start(j) &&
                               buffered->end(t) >= result->end(j)) {
                        j++;
                    } else if (buffered->start(t) < result->start(j)) {
                        t++;
                    } else {
                        j++;
                    }
                }
            }
            result = newResult;
        }
        return result;
    }
    TimeRanges* r = new TimeRanges(executionContext());
    r->emplace_back(0, player->duration());
    return r;
}

String* HTMLMediaElement::canPlayType(String* type)
{
    STARFISH_LOG_INFO("HTMLMediaElement::canPlayType %s",
                      type->toUTF8NonGCString().data());
    // TODO We need get informaton from media-player
    MimeType mt = MimeType::parseFromString(type);
    if (mt.type()->equals("video")) {
        if (mt.subtype()->equals("mp4")) {
            return String::createASCIIString("probably");
        } else if (mt.subtype()->equals("webm")) {
            return String::createASCIIString("probably");
        } else {
            return String::createASCIIString("maybe");
        }
    } else if (mt.type()->equals("audio")) {
        if (mt.subtype()->equals("webm")) {
            return String::createASCIIString("probably");
        } else {
            return String::createASCIIString("maybe");
        }
    }

    return String::emptyString;
}

bool HTMLMediaElement::seeking()
{
    return activeMediaPlayer() ? m_isSeeking : false;
}

double HTMLMediaElement::currentTime()
{
    // Note :
    // https://www.w3.org/TR/html51/semantics-embedded-content.html
    //         #dom-htmlmediaelement-currenttime
    return activeMediaPlayer() ? m_officialPlaybackPosition : 0;
}

double HTMLMediaElement::duration()
{
    return activeMediaPlayer() ? m_mediaPlayer->duration()
                               : std::numeric_limits<double>::quiet_NaN();
}

bool HTMLMediaElement::paused()
{
    return m_isPaused || m_isSeeking;
}

double HTMLMediaElement::defaultPlaybackRate()
{
    STARFISH_UNSUPPORTED_METHOD();
    return 1;
}

double HTMLMediaElement::playbackRate()
{
    return m_playbackRate;
}

TimeRanges* HTMLMediaElement::played()
{
    // This attribute must return a new static normalized TimeRanges object
    TimeRanges* result = new TimeRanges(executionContext(), m_pastPlayed);
    if (!paused()) {
        double current = currentTime();
        if (!std::isnan(m_currentPlayStart) && m_currentPlayStart < current) {
            TimeRange::appendToNormalizedVector((*result), m_currentPlayStart,
                                                current);
        }
    }
    return result;
}

TimeRanges* HTMLMediaElement::seekable()
{
    // Report the whole media [0, duration] as seekable so an MSE page
    // (YouTube) issues a seek to a position ahead of the downloaded buffer
    // instead of clamping to the buffered range. The forward-seek then
    // reaches setCurrentTime -> the native esplusplayer_seek, and the page
    // appends the target segment. (An earlier attempt at this appeared to
    // "append the wrong segment" only because seek fed audio from a frame
    // after the target; that is fixed in the esplusplayer fill path.)
    MediaPlayer* player = activeMediaPlayer();
    if (!player) {
        return new TimeRanges(executionContext());
    }
    double dur = duration();
    if (std::isnan(dur) || dur <= 0) {
        return seekableIntersection();
    }
    TimeRanges* result = new TimeRanges(executionContext());
    result->emplace_back(0, dur);
    return result;
}

bool HTMLMediaElement::ended()
{
    return m_isEnded;
}

bool HTMLMediaElement::autoplay()
{
    size_t siz = hasAttribute(starfish()->staticStrings()->m_autoplay);
    if (siz == SIZE_MAX) {
        return false;
    }
    return true;
}

bool HTMLMediaElement::loop()
{
    size_t siz = hasAttribute(starfish()->staticStrings()->m_loop);
    if (siz == SIZE_MAX) {
        return false;
    }
    return true;
}

bool HTMLMediaElement::controls()
{
    size_t siz = hasAttribute(starfish()->staticStrings()->m_controls);
    if (siz == SIZE_MAX) {
        return false;
    }
    return true;
}

double HTMLMediaElement::volume()
{
    return m_volume;
}

bool HTMLMediaElement::muted()
{
    return m_muted;
}

String* HTMLMediaElement::currentSrc()
{
    return m_currentSrc;
}

Optional<String*> HTMLMediaElement::crossOrigin()
{
    return getAttribute(starfish()->staticStrings()->m_crossorigin);
}

void HTMLMediaElement::setCrossOrigin(Optional<String*> crossOrigin)
{
    if (crossOrigin.hasValue()) {
        setAttribute(starfish()->staticStrings()->m_crossorigin,
                     crossOrigin.getValue());
    } else {
        removeAttribute(starfish()->staticStrings()->m_crossorigin);
    }
}

// https://html.spec.whatwg.org/multipage/media.html#media-data-is-cors-same-origin
// The players fetch through their own network stacks, without CORS. A
// response is CORS-same-origin when it comes from the document's own origin
// or, for `crossorigin` media with the FFmpeg player, when a CORS request of
// the engine's own passed the check and ended where the player's request
// did; other cross-origin responses stay opaque. Fetch judges same-origin
// hop by hop along the redirects; the players can't report the hops, so
// without that check they vouch for a response only when they saw no
// redirect at all (a same-origin redirect taints too, the conservative side
// of that deviation). data: and blob: media (script-supplied bytes, e.g.
// MSE) carry no cross-origin data. All of these hold only while the player
// reads that one resource: data a container makes it fetch from elsewhere
// comes from responses nobody judged.
bool HTMLMediaElement::mediaDataIsCORSSameOrigin()
{
    MediaPlayer* player = activeMediaPlayer();
    if (!player || !player->readsOneResource()) {
        return false;
    }
    if (m_currentSrc->startsWith("data:", false) ||
        m_currentSrc->startsWith("blob:", false)) {
        return true;
    }
    return player->responseIsCORSSameOrigin(document()->webOrigin());
}

void HTMLMediaElement::setPreload(String* preload)
{
    setAttribute(starfish()->staticStrings()->m_preload, preload);
}

double HTMLMediaElement::defaultPlaybackStartPosition()
{
    return m_defaultPlaybackStartPosition;
}

void HTMLMediaElement::setDefaultPlaybackStartPosition(double position)
{
    m_defaultPlaybackStartPosition = position;
}

void HTMLMediaElement::setCurrentTime(double time)
{
    // On setting, if the media element’s readyState is HAVE_NOTHING,
    // then it must set the media element’s default playback start position
    // to the new value; otherwise, it must set the official playback position
    // to the new value and then seek to the new value.
    MEDIA_ELEMENT_LOG(this, "HTMLMediaElement::setCurrentTime() %lf ", time);
    MediaPlayer* player = activeMediaPlayer();
    if (!player) {
        return;
    }
    if (m_readyState == HAVE_NOTHING) {
        m_defaultPlaybackStartPosition = time;
        MEDIA_ELEMENT_LOG(this,
                          "HTMLMediaElement::setCurrentTime() readyState is "
                          "HAVE_NOTHING..");
    } else {
        m_isEnded = false;
        if (m_isSeeking) {
            // https://www.w3.org/TR/html51/semantics-embedded-content.html#seek
            // If the element's seeking IDL attribute is true, (...) algorithm
            // is already running.
            // Abort that other instance of the algorithm without waiting for
            // the step that it is running to complete.
            // Note : But there is no way of aborting player_set_position_async,
            // we have to wait.
            STARFISH_LOG_INFO(
                "HTMLMediaElement::setCurrentTime(%lf) while seeking -> "
                "pending (old pending %lf)",
                time, m_pendingSeek);
            m_pendingSeek = time;
            // Let the backend retarget the in-flight native seek if it can
            // (see MediaPlayer::supersedeSeek). Keeping the new target only
            // in m_pendingSeek deadlocks a push-model MSE backend: it waits
            // for data at the old target that the page -- already fetching
            // for the new target -- will never append. m_pendingSeek stays
            // set either way; on completion the element compares it against
            // the reported target and re-seeks only on mismatch.
            player->supersedeSeek(time);
        } else {
            if (!m_isPaused) {
                setPlayEndPos(currentTime());
            }
            if (player->activeMediaSource()) {
                if (!m_isPaused) {
                    dispatchPauseEvent();
                }
            }
            // Note: Set seeking flag to true here to prevent MediaPlayer's
            // timer updating officialPlaybackPosition
            //       while "seek" is in the operation queue.
            m_isSeeking = true;
            // Note: Update officialPlaybackPosition here but not dispatch
            // timeupdate event.
            // Event sequence : seeking -> (SEEK) -> timeupdate -> seeked ->
            // timeupdate
            m_officialPlaybackPosition = time;
            m_readyState = HAVE_CURRENT_DATA;
            appendToOperationQueue(
                new MediaOperationQueueDataRequestSeek(this, time));
        }
    }
}

void HTMLMediaElement::setOfficialPlaybackPosition(double time)
{
    // Note: officialPlaybackPosition should be updated manually when seeking
    if (!m_isSeeking && m_officialPlaybackPosition != time) {
        m_officialPlaybackPosition = time;
        dispatchTimeupdateEvent();
    }
}

void HTMLMediaElement::setDefaultPlaybackRate(double defaultPlaybackRate)
{
    STARFISH_UNSUPPORTED_METHOD();
}

void HTMLMediaElement::setPlaybackRate(double playbackRate)
{
    if (playbackRate == m_playbackRate) {
        return;
    }
    m_playbackRate = playbackRate;
    MediaPlayer* player = activeMediaPlayer();
    if (player) {
        player->setPlaybackRate(playbackRate);
    }
    dispatchRatechangeEvent();
}

void HTMLMediaElement::setAutoplay(bool autoplay)
{
    QualifiedName name = starfish()->staticStrings()->m_autoplay;
    if (autoplay) {
        size_t siz = hasAttribute(name);
        if (siz == SIZE_MAX) {
            setAttribute(name, String::emptyString);
        }
    } else {
        removeAttribute(name);
    }
}

void HTMLMediaElement::setLoop(bool loop)
{
    QualifiedName name = starfish()->staticStrings()->m_loop;
    if (loop) {
        size_t siz = hasAttribute(name);
        if (siz == SIZE_MAX) {
            setAttribute(name, String::emptyString);
        }
    } else {
        removeAttribute(name);
    }
}

void HTMLMediaElement::setControls(bool controls)
{
    QualifiedName name = starfish()->staticStrings()->m_controls;
    if (controls) {
        size_t siz = hasAttribute(name);
        if (siz == SIZE_MAX) {
            setAttribute(name, String::emptyString);
        }
    } else {
        removeAttribute(name);
    }
}

void HTMLMediaElement::setVolume(double volume)
{
    if (volume < 0.0f || volume > 1.0f) {
        throw new DOMException(executionContext(), DOMException::INDEX_SIZE_ERR,
                               "volume should be in the range 0.0 to 1.0");
    }

    if (m_volume != volume) {
        m_volume = volume;
        if (activeMediaPlayer()) {
            m_mediaPlayer->setVolume(volume);
        }
        dispatchVolumechangeEvent();
    }
}

void HTMLMediaElement::setMuted(bool muted)
{
    m_mutedSetByScript = true;
    if (m_muted != muted) {
        m_muted = muted;
        if (activeMediaPlayer()) {
            m_mediaPlayer->setMuted(muted);
        }
        dispatchVolumechangeEvent();
    }
}

HTMLMediaElement::ReadyState HTMLMediaElement::readyState()
{
    return m_readyState;
}

void HTMLMediaElement::notifyAboutPlaying()
{
    // https://html.spec.whatwg.org/multipage/embedded-content.html#notify-about-playing
    // The promises are settled by a queued task after playing fires. A player
    // callback gets here, and a continuation run inside it could reload the
    // element and destroy that player under its own call.
    setPlayStartPos(currentTime());
    dispatchPlayingEvent();
    GCVector<MediaOperationQueueData*> promises = takePendingPlayPromises();
    if (promises.empty()) {
        return;
    }
    MediaPlayer* player = activeMediaPlayer();
    if (player) {
        player->play();
    }
    appendToOperationQueue(new MediaOperationQueueDataSettlePlayPromises(
        this, std::move(promises), player));
}

void HTMLMediaElement::mediaPlayerNotifyUpdateReadyStateItsContainer(
    HTMLMediaElement::ReadyState state)
{
    if (state == m_readyState) {
        return;
    }
    if (!starfish()->isAlive()) {
        return;
    }
    MEDIA_ELEMENT_LOG(
        this,
        "HTMLMediaElement::mediaPlayerNotifyUpdateReadyStateItsContainer(%d)",
        (int)state);
    HTMLMediaElement::ReadyState prevState = m_readyState;
    m_readyState = state;

    if (networkState() != HTMLMediaElement::NETWORK_EMPTY) {
        // If the previous ready state was HAVE_NOTHING, and the new ready state
        // is HAVE_METADATA
        if (prevState == HTMLMediaElement::HAVE_NOTHING &&
            state == HTMLMediaElement::HAVE_METADATA) {
            // NOTE : Before this task is run, as part of the event loop
            // mechanism,
            //        the rendering will have been updated to resize the video
            //        element if appropriate.
            if (isHTMLVideoElement() && frame()) {
                setNeedsLayout();
            }
            // Queue a task to fire an event named loadedmetadata at the
            // element.
            dispatchLoadedmetadataEvent();
        }

        // If the previous ready state was HAVE_METADATA and the new ready state
        // is HAVE_CURRENT_DATA or greater
        if (prevState == HTMLMediaElement::HAVE_METADATA &&
            state >= HTMLMediaElement::HAVE_CURRENT_DATA) {
            dispatchLoadeddataEvent();
        }
        // If the previous ready state was HAVE_FUTURE_DATA or more, and the new
        // ready state is HAVE_CURRENT_DATA or less
        if (prevState >= HTMLMediaElement::HAVE_FUTURE_DATA &&
            state <= HTMLMediaElement::HAVE_CURRENT_DATA) {
            if (activeMediaPlayer() && !m_isPaused && !m_isEnded) {
                dispatchTimeupdateEvent();
                dispatchWaitingEvent();
            }
        }
        // If the previous ready state was HAVE_CURRENT_DATA or less, and the
        // new ready state is HAVE_FUTURE_DATA,
        if (prevState <= HTMLMediaElement::HAVE_CURRENT_DATA &&
            state == HTMLMediaElement::HAVE_FUTURE_DATA) {
            // The user agent must queue a task to fire an event named canplay
            // at the element.
            dispatchCanplayEvent();

            // If the element's paused attribute is false, the user agent must
            // notify about playing for the element.
            if (!m_isPaused) {
                notifyAboutPlaying();
            }
        }
        // If the new ready state is HAVE_ENOUGH_DATA,
        if (state == HTMLMediaElement::HAVE_ENOUGH_DATA) {
            // If the previous ready state was HAVE_CURRENT_DATA or less,
            // the user agent must queue a task to fire an event named canplay
            // at the element, and,
            // if the element's paused attribute is false, notify about playing
            // for the element.
            if (prevState <= HTMLMediaElement::HAVE_CURRENT_DATA) {
                dispatchCanplayEvent();
                if (!m_isPaused) {
                    notifyAboutPlaying();
                }
            }

            // The user agent must queue a task to fire an event named
            // canplaythrough at the element. The spec queues it before the
            // autoplay substeps, so play and playing follow it.
            dispatchCanplaythroughEvent();

            // If the element is eligible for autoplay, the user agent may run
            // the following substeps. The autoplay attribute is evaluated at
            // this transition, not when the load started, so an attribute set
            // after src takes effect.
            if (eligibleForAutoplay()) {
                // 1. Set the paused attribute to false.
                m_isPaused = false;
                // 2. If the element's show poster flag is true, set it to false
                // and run the time marches on steps.
                // TODO
                // 3. Queue a task to fire an event named play at the element.
                dispatchPlayEvent();
                // Autoplay never goes through play(), so playback is started
                // here rather than from a pending play request.
                if (MediaPlayer* player = activeMediaPlayer()) {
                    player->play();
                }
                // 4. Notify about playing for the element.
                notifyAboutPlaying();
                // 5. Set the autoplaying flag to false.
                m_autoplayingFlag = false;
            }
        }
    } else {
    }
}

void HTMLMediaElement::mediaPlayerNotifySeekedItsContainer(double currentTime)
{
    MEDIA_ELEMENT_LOG(
        this, "HTMLMediaElement::mediaPlayerNotifySeekedItsContainer (%lf)",
        currentTime);
    // Note : Set officialPlaybackPosition manually instead of calling
    // setOfficialPlaybackPosition()
    //        Because m_isSeeking effects setOfficialPlaybackPosition()
    STARFISH_LOG_INFO("HTMLMediaElement::seeked notify t=%lf pending=%lf",
                      currentTime, m_pendingSeek);
    m_officialPlaybackPosition = currentTime;

    if (!std::isnan(m_pendingSeek) && m_pendingSeek != currentTime) {
        MEDIA_ELEMENT_LOG(
            this,
            "HTMLMediaElement::mediaPlayerNotifySeekedItsContainer found "
            "pending seek operation (%lf)",
            m_pendingSeek);
        double pendingSeek = m_pendingSeek;
        m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
        appendToOperationQueue(
            new MediaOperationQueueDataRequestSeek(this, pendingSeek));
    } else {
        // Finish "seek". The pending target must be consumed here too: when
        // the backend retargeted the in-flight seek (supersedeSeek) the
        // completion already reports the pending target, so the branch above
        // is skipped -- leaving m_pendingSeek set would bounce the NEXT
        // seek's completion back to this stale target (observed: seek A,
        // burst-seek B, then a later seek C snapped back to B on completion).
        m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
        m_isSeeking = false;
        mediaPlayerNotifyUpdateReadyStateItsContainer(HAVE_ENOUGH_DATA);
        // Spec order for seek completion: one timeupdate, then seeked
        // (https://html.spec.whatwg.org/multipage/media.html#seeking).
        dispatchTimeupdateEvent();
        dispatchSeekedEvent();
        if (!m_isPaused) {
            setPlayStartPos(m_officialPlaybackPosition);
        }
    }
}

void HTMLMediaElement::mediaPlayerNotifySeekFailureItsContainer()
{
    MEDIA_ELEMENT_LOG(
        this, "HTMLMediaElement::mediaPlayerNotifySeekFailureItsContainer");
    m_isSeeking = false;
    m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
    // TODO
    dedicatedMediaSourceFailure();
    closeMediaPlayer();
}

// The user agent gave up fetching after media data had arrived (the
// connection was interrupted): MEDIA_ERR_NETWORK with the element idle.
// The error event goes through the operation queue, so that a page which
// restarts the load from its handler is not undone by these steps. Only the
// element's current player reports this: one it has dropped (a new src
// during a pending seek leaves that player running) must not set the error
// of the resource that replaced it.
// https://html.spec.whatwg.org/multipage/media.html#media-data-processing-steps-list
void HTMLMediaElement::mediaPlayerNotifyNetworkErrorItsContainer(
    MediaPlayer* player)
{
    if (player != m_mediaPlayer) {
        return;
    }
    m_error = new MediaError(executionContext(), MediaError::MEDIA_ERR_NETWORK);
    m_networkState = NETWORK_IDLE;
    m_delayingTheLoadEvent = false;
    dispatchErrorEvent();
}

void HTMLMediaElement::mediaPlayerNotifyEndedItsContainer()
{
    m_isPaused = true;
    dispatchPauseEventNow();

    m_isEnded = true;
    m_officialPlaybackPosition = duration();
    setPlayEndPos(m_officialPlaybackPosition);
    dispatchTimeupdateEvent();
    dispatchEndedEvent();
}

void HTMLMediaElement::mediaPlayerRequestRestartItsContainer()
{
    m_isPaused = true;
    m_isEnded = true;
    m_officialPlaybackPosition = duration();
    play();
}

HTMLMediaElement::NetworkState HTMLMediaElement::networkState()
{
    return m_networkState;
}

void HTMLMediaElement::addEventToOperationQueue(EventTarget* t, Event* e)
{
    appendToOperationQueue(
        new MediaOperationQueueDataRequestDispatchEvent(this, t, e));
}

// Mirrors the event-path construction in EventTarget::dispatchEvent
// (element -> ancestors -> document -> window): capture-phase listeners
// on ancestors fire even for non-bubbling events, so the whole chain
// must be consulted. NOTE: removeEventListener leaves an empty vector
// behind, so size() must be checked, not just entry presence.
static bool hasEventListenerInDispatchPath(EventTarget* origin,
                                           String* eventType)
{
#if defined(STARFISH_WEBWORKER_NOT_HOST)
    EventTarget* target = origin;
    while (target) {
        auto listeners = target->getEventListeners(eventType);
        if (listeners && listeners->size()) {
            return true;
        }
        if (target->isNode()) {
            Node* node = target->asNode();
            if (node->isDocument()) {
                target = node->asDocument()->window();
            } else {
                target = node->parentNode();
            }
        } else {
            break;
        }
    }
    return false;
#else
    auto listeners = origin->getEventListeners(eventType);
    return listeners && listeners->size();
#endif /* defined(STARFISH_WEBWORKER_NOT_HOST) */
}

#define ADD_DISPATCH_EVENT_DEF(name, Name)                                     \
    void HTMLMediaElement::dispatch##Name##EventNow()                          \
    {                                                                          \
        String* eventType = starfish()->staticStrings()->m_##name.localName(); \
        Event* e =                                                             \
            new Event(executionContext(), eventType, EventInit(false, false)); \
        dispatchEventByUA(e);                                                  \
    }                                                                          \
    void HTMLMediaElement::dispatch##Name##Event()                             \
    {                                                                          \
        String* eventType = starfish()->staticStrings()->m_##name.localName(); \
        Event* e =                                                             \
            new Event(executionContext(), eventType, EventInit(false, false)); \
        addEventToOperationQueue(this, e);                                     \
    }

// Variant for high-frequency repeating events ONLY (timeupdate, progress).
// Skips Event allocation + operation-queue traffic when nothing can observe
// the event. The check runs on every call, so a listener added mid-playback
// takes effect on the next tick. NEVER use this for one-shot events
// (seeked, ended, canplay, ...): a listener registered between queueing and
// dispatch would miss them permanently.
#define ADD_DISPATCH_EVENT_DEF_IF_LISTENED(name, Name)                         \
    void HTMLMediaElement::dispatch##Name##EventNow()                          \
    {                                                                          \
        String* eventType = starfish()->staticStrings()->m_##name.localName(); \
        if (!hasEventListenerInDispatchPath(this, eventType)) {                \
            return;                                                            \
        }                                                                      \
        Event* e =                                                             \
            new Event(executionContext(), eventType, EventInit(false, false)); \
        dispatchEventByUA(e);                                                  \
    }                                                                          \
    void HTMLMediaElement::dispatch##Name##Event()                             \
    {                                                                          \
        String* eventType = starfish()->staticStrings()->m_##name.localName(); \
        if (!hasEventListenerInDispatchPath(this, eventType)) {                \
            return;                                                            \
        }                                                                      \
        Event* e =                                                             \
            new Event(executionContext(), eventType, EventInit(false, false)); \
        addEventToOperationQueue(this, e);                                     \
    }

ADD_DISPATCH_EVENT_DEF_IF_LISTENED(progress, Progress);
ADD_DISPATCH_EVENT_DEF(suspend, Suspend);
ADD_DISPATCH_EVENT_DEF(abort, Abort);
ADD_DISPATCH_EVENT_DEF(error, Error);
ADD_DISPATCH_EVENT_DEF(emptied, Emptied);
ADD_DISPATCH_EVENT_DEF(stalled, Stalled);
ADD_DISPATCH_EVENT_DEF(loadedmetadata, Loadedmetadata);
ADD_DISPATCH_EVENT_DEF(loadeddata, Loadeddata);
ADD_DISPATCH_EVENT_DEF(loadstart, Loadstart);
ADD_DISPATCH_EVENT_DEF(canplay, Canplay);
ADD_DISPATCH_EVENT_DEF(canplaythrough, Canplaythrough);
ADD_DISPATCH_EVENT_DEF(playing, Playing);
ADD_DISPATCH_EVENT_DEF(waiting, Waiting);
ADD_DISPATCH_EVENT_DEF(seeking, Seeking);
ADD_DISPATCH_EVENT_DEF(seeked, Seeked);
ADD_DISPATCH_EVENT_DEF(ended, Ended);
ADD_DISPATCH_EVENT_DEF(durationchange, Durationchange);
ADD_DISPATCH_EVENT_DEF_IF_LISTENED(timeupdate, Timeupdate);
ADD_DISPATCH_EVENT_DEF(play, Play);
ADD_DISPATCH_EVENT_DEF(pause, Pause);
ADD_DISPATCH_EVENT_DEF(ratechange, Ratechange);
ADD_DISPATCH_EVENT_DEF(volumechange, Volumechange);
#undef ADD_DISPATCH_EVENT_DEF
#undef ADD_DISPATCH_EVENT_DEF_IF_LISTENED

void HTMLMediaElement::abortEveryPendingOperation(
    DOMException* exceptionForPlayPromise)
{
    MEDIA_ELEMENT_LOG(this, "HTMLMediaElement::abortEveryPendingOperation()");
    m_operationQueueAbortGeneration++;
    if (m_currentOperation) {
        m_currentOperation->cancelOperation();
        m_currentOperation = nullptr;
    }

    // HTML load() step 4 removes only the media element's own tasks; the
    // events Media Source Extensions queues at a SourceBuffer, MediaSource
    // or SourceBufferList stay queued (e.g. updateend after an append
    // error). https://w3c.github.io/media-source/#sourcebuffer-append-error
    GCVector<MediaOperationQueueData*> kept;
    for (auto* op : m_operationQueue) {
        if (op->isMediaSourceTask() ||
            (op->isEventDispatchRequest() &&
             !((MediaOperationQueueDataRequestDispatchEvent*)op)
                  ->m_target->isNode())) {
            kept.push_back(op);
        } else {
            op->cancelOperation();
        }
    }
    m_operationQueue.swap(kept);

    for (auto* request : takePendingPlayPromises()) {
        ((MediaOperationQueueDataRequestPlay*)request)
            ->cancelOperationWithException(exceptionForPlayPromise);
    }

    if (m_currentPendingOperationHandle != MessageLoopInvalidID) {
        webView()->messageLoop()->removeIdler(m_currentPendingOperationHandle);
        m_currentPendingOperationHandle = MessageLoopInvalidID;
        m_currentPendingOperationCount = 0;
    }

    m_pendingSeek = std::numeric_limits<double>::quiet_NaN();
    STARFISH_ASSERT(m_currentPendingOperationCount == 0);
    STARFISH_ASSERT(m_currentPendingOperationHandle == MessageLoopInvalidID);
    startOperationQueueIfNeeded();
}

void HTMLMediaElement::processNextOperationQueue()
{
    m_currentOperation = nullptr;
    // abortEveryPendingOperation() restarts the queue for the media source
    // events it keeps, and the operation it cancelled may still hand the
    // queue back afterwards; the queue is then already running.
    if (m_currentPendingOperationCount) {
        return;
    }

    if (m_operationQueue.size()) {
        STARFISH_ASSERT(m_currentPendingOperationCount == 0);
        STARFISH_ASSERT(m_currentOperation == nullptr);
        STARFISH_ASSERT(m_currentPendingOperationHandle ==
                        MessageLoopInvalidID);

        m_currentPendingOperationCount++;
        // An entry leaves the queue only when its own task runs, so an
        // abort before then still sees it, cancels it or keeps it.
        m_currentPendingOperationHandle = webView()->messageLoop()->addIdler(
            window(),
            [](size_t, void* data) {
                HTMLMediaElement* self = (HTMLMediaElement*)data;
                self->m_currentPendingOperationHandle = MessageLoopInvalidID;
                self->m_currentPendingOperationCount--;
                STARFISH_ASSERT(self->m_currentPendingOperationCount == 0);
                // dispose() empties the queue without removing this task.
                if (!self->m_operationQueue.size()) {
                    return;
                }
                self->m_currentOperation = self->takeNextOperation();
                self->m_currentOperation->processOperationQueue();
            },
            this);
    }
}

MediaOperationQueueData* HTMLMediaElement::takeNextOperation()
{
    MediaOperationQueueData* next = m_operationQueue.front();
    STARFISH_ASSERT(!next->isPlayRequest());
    m_operationQueue.erase(m_operationQueue.begin());

    const size_t kMaxBatchedEventDispatch = 4;
    if (next->isEventDispatchRequest() && m_operationQueue.size() &&
        m_operationQueue.front()->isEventDispatchRequest()) {
        MediaOperationQueueDataBatchedDispatchEvent* batch =
            new MediaOperationQueueDataBatchedDispatchEvent(this);
        batch->m_ops.push_back(
            (MediaOperationQueueDataRequestDispatchEvent*)next);
        while (batch->m_ops.size() < kMaxBatchedEventDispatch &&
               m_operationQueue.size() &&
               m_operationQueue.front()->isEventDispatchRequest()) {
            batch->m_ops.push_back(
                (MediaOperationQueueDataRequestDispatchEvent*)
                    m_operationQueue.front());
            m_operationQueue.erase(m_operationQueue.begin());
        }
        next = batch;
    }
    return next;
}

void HTMLMediaElement::setPlayStartPos(double start)
{
    if (!std::isnan(m_currentPlayStart) && m_currentPlayStart <= start) {
        return;
    }
    m_currentPlayStart = start;
}

void HTMLMediaElement::setPlayEndPos(double end)
{
    if (!std::isnan(m_currentPlayStart) && m_currentPlayStart < end) {
        TimeRange::appendToNormalizedVector(m_pastPlayed, m_currentPlayStart,
                                            end);
    }
    m_currentPlayStart = std::numeric_limits<double>::quiet_NaN();
}

Optional<MediaError*> HTMLMediaElement::error()
{
    if (m_error) {
        return m_error;
    }
    return nullptr;
}

MediaOperationQueueData::MediaOperationQueueData(HTMLMediaElement* p)
    : m_mediaElement(p)
{
}

MediaPlayer* MediaOperationQueueData::mediaPlayer()
{
    return m_mediaElement->activeMediaPlayer();
}

HTMLSourceElement* ResourceSelectionContext::getNextCandidate()
{
    STARFISH_ASSERT(m_mode == ResourceSelectionContext::MODE_CHILDREN);
    Node* child;
    if (hasPointer()) {
        child = nodeBeforePointer()->nextSibling();
    } else {
        child = m_mediaElement->firstChild();
    }
    updatePointer(child);

    while (child) {
        if (child->isHTMLSourceElement()) {
            return child->asHTMLSourceElement();
        }
        child = child->nextSibling();
        updatePointer(child);
    }

    m_waiting = true;
    return nullptr;
}

void ResourceSelectionContext::failedWithElements(Element* candidate)
{
    // Failed with elements:
    // Queue a task to fire an event named error at the candidate element.
    String* eventType =
        m_mediaElement->starfish()->staticStrings()->m_error.localName();
    Event* e = new Event(candidate->executionContext(), eventType,
                         EventInit(false, false));
    m_mediaElement->addEventToOperationQueue(candidate, e);
}

// A blob: URL resolves only for the origin that created it (File API "obtain
// a blob object", the same-partition check), so another origin's Blob URL is
// a network error unless the embedder turned web security off. The URL
// carries its creator's WebOrigin::blobURLOrigin(), so file: pages keep their
// own Blob media while other opaque origins (all "null") are not told apart.
// https://w3c.github.io/FileAPI/#blob-url-obtain-object
// https://fetch.spec.whatwg.org/#scheme-fetch
static bool isOtherOriginBlobURL(ResourceURL* url, ExecutionContext* context)
{
    BlobURLStore store;
    return WebBase::stringToBlobURLString(url->urlString(), store) &&
           !store.m_origin->equals(context->webOrigin()->blobURLOrigin()) &&
           context->webBase()->getWebSecurityMode() !=
               LWE::WebSecurityMode::Disable;
}

// https://html.spec.whatwg.org/multipage/media.html#concept-media-load-algorithm
void MediaOperationQueueDataRequestResourceSelection::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(m_mediaElement,
                      "MediaOperationQueueDataRequestResourceSelection::"
                      "processOperationQueue()");
    HTMLMediaElement* self = m_mediaElement;
    self->processNextOperationQueue();

    STARFISH_ASSERT(self->m_resourceSelectionContext);
    ResourceSelectionContext* context = self->m_resourceSelectionContext;

    // An SVG document used as an image loads nothing external (SVG
    // Integration, secure animated and static modes), and the media player
    // fetches on its own, so its media elements are left without a source.
    if (self->document()->browsingContext()->isInSVGImage()) {
        self->m_networkState = HTMLMediaElement::NETWORK_EMPTY;
        return;
    }

    // TODO: 5. If the media element's blocked-on-parser flag is false, then
    // populate the list of pending text tracks.
    // 6. If the media element has an assigned media provider object, then
    // let mode be object.
    if (self->srcObject() != nullptr) {
        context->m_mode = ResourceSelectionContext::MODE_OBJECT;
    }

    // Otherwise, if the media element has no assigned media provider object but
    // has a src attribute, then let mode be attribute.
    // Otherwise, if the media element does not have an assigned media provider
    // object and does not have a src attribute,
    // but does have a source element child, then let mode be children and let
    // candidate be the first such source element child in tree order.
    if (context->m_mode == ResourceSelectionContext::MODE_NONE) {
        if (self->hasAttribute(self->starfish()->staticStrings()->m_src) !=
            SIZE_MAX) {
            context->m_mode = ResourceSelectionContext::MODE_ATTRIBUTE;
        } else if (self->hasSourceElementChild()) {
            context->m_mode = ResourceSelectionContext::MODE_CHILDREN;
        } else {
            // Otherwise the media element has no assigned media provider object
            // and has neither a src attribute nor a source element child: set
            // the networkState to NETWORK_EMPTY, and abort these steps; the
            // synchronous section ends.
            self->m_networkState = HTMLMediaElement::NETWORK_EMPTY;
            // NOTE: Firing emptied event and Detaching MediaSource must have
            // done in "load()"
            //       (or does not have to consider if m_networkState were
            //       already NETWORK_EMPTY)
            return;
        }

        // Set the media element's networkState to NETWORK_LOADING.
        self->m_networkState = HTMLMediaElement::NETWORK_LOADING;
        // Queue a task to fire a simple event named loadstart at the media
        // element.
        self->dispatchLoadstartEvent();
    }

    if (context->m_mode == ResourceSelectionContext::MODE_OBJECT) {
        // 9.1. Set the currentSrc attribute to the empty string.
        self->m_currentSrc = String::emptyString;

        // 9.2. End the synchronous section, continuing the remaining steps in
        // parallel.
        // 9.3. Run the resource fetch algorithm with the assigned
        // media provider object. If that algorithm returns without aborting
        // this one, then the load failed.
        // 9.4. Failed with media provider: Reaching this step indicates that
        // the media resource failed to load. Take pending play promises and
        // queue a task to run the dedicated media source failure steps with the
        // result.
        // 9.5. Wait for the task queued by the previous step to have executed.
        // 9.6 Return. The element won't attempt to load another resource until
        // this algorithm is triggered again.
        self->initMediaPlayer();
        self->appendToOperationQueue(
            new MediaOperationQueueDataRequestPrepare(self, self->srcObject()));
    } else if (context->m_mode == ResourceSelectionContext::MODE_ATTRIBUTE) {
        ResourceURL* url =
            new ResourceURL(self->src(), self->document()->urlString());
        // If the src attribute's value is the empty string, then end the
        // synchronous section, and jump down to the failed with attribute step
        // below.
        if (self->src()->containsOnlyWhitespace() ||
            !self->document()->contentSecurityPolicy()->allowSource(
                CSPDirectives::MediaSrc, url)) {
            self->dedicatedMediaSourceFailure();
            return;
        }

        // If urlString was obtained successfully, set the currentSrc attribute
        // to urlString.
        self->m_currentSrc = url->urlString();
        if (isOtherOriginBlobURL(url, self->executionContext())) {
            self->dedicatedMediaSourceFailure();
            return;
        }
        // End the synchronous section, continuing the remaining steps in
        // parallel.
        self->initMediaPlayer(url);
        self->appendToOperationQueue(
            new MediaOperationQueueDataRequestPrepare(self, url));
        self->appendToOperationQueue(
            new MediaOperationQueueDataRequestSeekToDefault(self));
        return;
    } else if (context->m_mode == ResourceSelectionContext::MODE_CHILDREN) {
        HTMLSourceElement* candidate = context->getNextCandidate();
        if (!candidate) {
            // Wait until the node after pointer is a node other than the end of
            // the list. (This step might wait forever.)
            self->m_networkState = HTMLMediaElement::NETWORK_NO_SOURCE;
            return;
        }
        // Process candidate:
        ResourceURL* url =
            new ResourceURL(candidate->src(), self->document()->urlString());
        if (candidate->src()->length() == 0 ||
            candidate->src()->containsOnlyWhitespace() ||
            !self->document()->contentSecurityPolicy()->allowSource(
                CSPDirectives::MediaSrc, url)) {
            // If candidate does not have a src attribute, or if its src
            // attribute's value is the empty string,
            // then end the synchronous section, and jump down to the failed
            // with elements step below.
            context->failedWithElements(candidate);
            self->appendToOperationQueue(
                new MediaOperationQueueDataRequestResourceSelection(self));
            return;
        } else if (candidate->type()->length() > 0 &&
                   MimeType::parseFromString(candidate->type()).isValid() &&
                   !MediaSource::isTypeSupported(candidate->type())) {
            // FIXME : MediaSource::isTypeSupported() -> replaced method to
            // proper one.

            // If candidate has a type attribute whose value, when parsed as a
            // MIME type,
            // represents a type that the user agent knows it cannot render,
            // then end the synchronous section,
            // and jump down to the failed with elements step below.
            context->failedWithElements(candidate);
            self->appendToOperationQueue(
                new MediaOperationQueueDataRequestResourceSelection(self));
            return;
        }
        self->m_currentSrc = url->urlString();
        if (isOtherOriginBlobURL(url, self->executionContext())) {
            context->failedWithElements(candidate);
            self->appendToOperationQueue(
                new MediaOperationQueueDataRequestResourceSelection(self));
            return;
        }
        // End the synchronous section, continuing the remaining steps in
        // parallel.
        self->initMediaPlayer(url);
        self->appendToOperationQueue(
            new MediaOperationQueueDataRequestPrepare(self, url));
        self->appendToOperationQueue(
            new MediaOperationQueueDataRequestSeekToDefault(self));
        return;
    } else {
        STARFISH_RELEASE_ASSERT_SHOULD_NOT_BE_HERE();
    }
}

void MediaOperationQueueDataRequestPrepare::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(
        m_mediaElement,
        "MediaOperationQueueDataRequestPrepare::processOperationQueue()");
    MediaPlayer* player = mediaPlayer();
    if (player) {
        if (player->isWebRtcPlayer()) {
#if defined(STARFISH_ENABLE_WEBRTC)
            player->asMediaPlayerWebRtc()->prepare(m_mediaProvider);
#endif
        } else {
            player->prepare(m_url);
        }
    }
}

void MediaOperationQueueDataRequestPrepare::cancelOperation()
{
    m_mediaElement->m_resourceSelectionContext = nullptr;
}

void MediaOperationQueueDataRequestSeek::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(
        m_mediaElement,
        "MediaOperationQueueDataRequestSeek::processOperationQueue()");
    // Seek task does not hold operation queue
    m_mediaElement->processNextOperationQueue();
    MediaPlayer* player = mediaPlayer();
    if (!player) {
        return;
    }
    // TODO Set the media element’s show poster flag to false.
    // If the media element’s readyState is HAVE_NOTHING, abort these steps.
    if (m_mediaElement->readyState() == HTMLMediaElement::HAVE_NOTHING) {
        return;
    }

    m_mediaElement->m_isEnded = false;
    m_mediaElement->m_isSeeking = true;
    if (player->seeking()) {
        // UNLIKELY
        m_mediaElement->m_pendingSeek = m_seekPosition;
        return;
    }

    if (m_seekPosition < 0) {
        m_seekPosition = 0;
    }
    m_mediaElement->m_officialPlaybackPosition = m_seekPosition;
    m_mediaElement->dispatchSeekingEvent();

    // Async Seek task
    player->seek(m_seekPosition);
}

void MediaOperationQueueDataRequestSeekToDefault::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(
        m_mediaElement,
        "MediaOperationQueueDataRequestSeekToDefault::processOperationQueue()"
        "");
    if (m_mediaElement->m_defaultPlaybackStartPosition != 0) {
        m_seekPosition = m_mediaElement->m_defaultPlaybackStartPosition;
        m_mediaElement->m_defaultPlaybackStartPosition = 0;
        MediaOperationQueueDataRequestSeek::processOperationQueue();
    } else {
        m_mediaElement->processNextOperationQueue();
    }
}

void MediaOperationQueueDataRequestPause::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(
        m_mediaElement,
        "MediaOperationQueueDataRequestPause::processOperationQueue()");
    m_mediaElement->processNextOperationQueue();
    MediaPlayer* player = mediaPlayer();
    if (!player) {
        return;
    }
    player->pause();
    double time = player->currentTime();
    m_mediaElement->setPlayEndPos(time);
    // Pause event observers must see the final playback position.
    // https://html.spec.whatwg.org/multipage/media.html#internal-pause-steps
    m_mediaElement->setOfficialPlaybackPosition(time);
    // Fire a simple event named timeupdate at the element.
    m_mediaElement->dispatchTimeupdateEventNow();
    // Fire a simple event named pause at the element.
    m_mediaElement->dispatchPauseEventNow();
    // Reject pending play promises with promises and an "AbortError"
    // DOMException.
    for (auto* request : m_mediaElement->takePendingPlayPromises()) {
        DOMException* exception = new DOMException(
            m_mediaElement->executionContext(), DOMException::ABORT_ERR,
            "play request is aborted by pause()");
        ((MediaOperationQueueDataRequestPlay*)request)
            ->m_promise->reject(exception->scriptValue());
    }
}

void MediaOperationQueueDataRequestDispatchEvent::processOperationQueue()
{
    auto s = m_event->type()->toUTF8NonGCString();
    // MEDIA_ELEMENT_LOG(
    //     "MediaOperationQueueDataRequestDispatchEvent::processOperationQueue()
    //     "
    //     "-> %s",
    //     s.data());
    m_mediaElement->processNextOperationQueue();
    m_target->dispatchEventByUA(m_event);
}

void MediaOperationQueueDataBatchedDispatchEvent::processOperationQueue()
{
    HTMLMediaElement* self = m_mediaElement;
    // Identical protocol to the single-event op: hand the queue back first.
    self->processNextOperationQueue();
    size_t generation = self->m_operationQueueAbortGeneration;
    for (size_t i = 0; i < m_ops.size(); i++) {
        // A handler may have run abortEveryPendingOperation (load(), src
        // change, MSE failure): as in the queue, the element's own events
        // are dropped and the media source events stay due.
        if (self->m_operationQueueAbortGeneration != generation &&
            m_ops[i]->m_target->isNode()) {
            continue;
        }
        m_ops[i]->m_target->dispatchEventByUA(m_ops[i]->m_event);
        // dispose() drops every pending event.
        if (!self->starfish()->isAlive() ||
            self->document()->browsingContext()->isDisposed()) {
            return;
        }
    }
}

MediaOperationQueueDataRequestPlay::MediaOperationQueueDataRequestPlay(
    HTMLMediaElement* p, Promise* pm)
    : MediaOperationQueueData(p)
{
    if (pm) {
        m_promise = pm;
    } else {
        m_promise = new Promise(p->scriptBindingInstance());
    }
}

void MediaOperationQueueDataRequestPlay::processOperationQueue()
{
    MEDIA_ELEMENT_LOG(
        m_mediaElement,
        "MediaOperationQueueDataRequestPlay::processOperationQueue()");
    MediaPlayer* player = mediaPlayer();
    if (player) {
        player->play();
        m_promise->fulfill(scriptUndefined());
    } else {
        DOMException* exception =
            new DOMException(m_mediaElement->executionContext(),
                             DOMException::ABORT_ERR, "Undefined player error");
        m_promise->reject(exception->scriptValue());
    }
}

void MediaOperationQueueDataSettlePlayPromises::processOperationQueue()
{
    // Same protocol as an event dispatch: hand the queue back first.
    m_mediaElement->processNextOperationQueue();
    settle();
}

void MediaOperationQueueDataSettlePlayPromises::cancelOperation()
{
    // A task of its own, since the queue being aborted may be walked by a
    // player callback that continuations must not run inside.
    m_mediaElement->webView()->messageLoop()->addIdler(
        m_mediaElement->window(),
        [](size_t, void* data) {
            static_cast<MediaOperationQueueDataSettlePlayPromises*>(data)
                ->settle();
        },
        this);
}

void MediaOperationQueueDataSettlePlayPromises::settle()
{
    GCVector<MediaOperationQueueData*> requests;
    requests.swap(m_requests);
    for (auto* request : requests) {
        Promise* promise =
            ((MediaOperationQueueDataRequestPlay*)request)->m_promise;
        if (m_started) {
            promise->fulfill(scriptUndefined());
        } else {
            DOMException* exception = new DOMException(
                m_mediaElement->executionContext(), DOMException::ABORT_ERR,
                "Undefined player error");
            promise->reject(exception->scriptValue());
        }
    }
}

void MediaOperationQueueDataRequestPlay::cancelOperationWithException(
    DOMException* exception)
{
    m_promise->reject(exception->scriptValue());
}
} // namespace Starfish

#undef MEDIA_ELEMENT_LOG

#endif
