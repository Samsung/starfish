# Lightweight Web Engine Specification

This document describes the complete list of features supported by the
lightweight Web engine (LWE).

## Table of Contents

- [Build-Conditional Surface](#build-conditional-surface)
- [HTML](#html)
- [DOM](#dom)
- [Events](#events)
- [Obsolete](#obsolete)
- [CSS](#css)
- [Obsolete CSS](#obsolete-css)
- [Selectors](#selectors)
- [SVG](#svg)
- [Cross-origin script API accessSection](#cross-origin-script-api-accesssection)
- [HTTP](#http)
    - [Cross-Origin Resource Sharing](#cross-origin-resource-sharing)
    - [Content Security Policy](#content-security-policy)
- [Additional Supported APIs](#additional-supported-apis)
    - [XMLHttpRequest](#xmlhttprequest)
    - [EventSource](#eventsource)
    - [Blob](#blob)
    - [Geolocation](#geolocation)
    - [Web Device API](#web-device-api)
    - [Accessible Rich Internet Applications (WAI-ARIA)](#accessible-rich-internet-applications-wai-aria)
    - [Web Speech APIs](#web-speech-apis)
    - [WebRTC](#webrtc)
    - [WebAudio](#webaudio)
    - [WebSocket](#websocket)

## Build-Conditional Surface

This spec is a **manually curated** description of the engine's web surface, and drifts from the implementation over time. The spec must stay consistent with three machine-readable sources: `src/**/*.idl` (interface/method/attribute exposure, plus `[Unimplemented]`, `[NoInterfaceObject]`, `[STARFISH_ENABLE_*]` extended attributes), `src/core/style/Style.h`'s `FOR_EACH_STYLE_ATTRIBUTE_*` macros (the exhaustive CSS property list), and the tag-mapping `if`/`else if` chain in `src/core/dom/HTMLDocument.cpp::createHTMLElement` (every HTML tag mapped to a dedicated `HTMLxxxElement` subclass vs. generic `HTMLElement`/`HTMLUnknownElement`, via `DEFINE_KNOWN_ELEMENT`). When this spec disagrees with those, **the IDL/source wins** — update the spec, not the code.

### Build-conditional flags table

The compile-time flags that gate large chunks of this spec. "Default" is for the `CMAKE_SYSTEM_NAME=Linux CMAKE_SYSTEM_PROCESSOR=x86_64 CMAKE_BUILD_TYPE=Release` build that `README.md` builds under **Compile Starfish**. Two kinds of flag appear here: `SET(... CACHE STRING ...)` options in `CMakeLists.txt`, which you pass as `-DNAME=1`, and `STARFISH_ENABLE_*` macros that `build/config.cmake` derives from `CMAKE_SYSTEM_PROCESSOR`/`CMAKE_SYSTEM_NAME`/`CUSTOM` and that have no `-D` option of their own.

> Note: `CMakeLists.txt` still defaults `BACKEND` to `efl_cairo_gl`, but `README.md` builds with `-DBACKEND=glib_cairo_gl -DSHELL=x11`. Backend choice does not change any row below.

| Spec section | CMake flag (or `STARFISH_ENABLE_*` macro) | Default | Effect when off |
|--------------|-------------------------------------------|---------|-----------------|
| HTML (`<canvas>`, `CanvasRenderingContext2D`) | `STARFISH_ENABLE_CANVAS` | on (every `CMAKE_SYSTEM_PROCESSOR`) | `<canvas>` parses but `getContext('2d')` returns null. |
| HTML (`<video>`, `<audio>`, `<source>`, `<track>`) | `STARFISH_ENABLE_MULTIMEDIA` (`STARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON` on Windows) | on for the documented Linux and Windows builds; off for the Tizen flutter port | Tags fall back to `HTMLUnknownElement`. |
| WebGL (`WebGL*` interfaces) | `WEBGL=1` (Tizen RPM: `--define 'enable_webgl {0\|1}'`) | **off**; on for the Tizen `prod_tv` RPM, and for the other non-headless Tizen RPMs on Tizen 9+ | `getContext('webgl')` returns null. |
| Workers | `WORKER=1`, `SHARED_WORKER=1`, `SERVICE_WORKER=1` | off, off, off | Worker globals undefined. Setting `SHARED_WORKER` or `SERVICE_WORKER` forces `WORKER=1`. |
| IndexedDB | `IDB=1` | off | `indexedDB` undefined. |
| WebRTC | `WEBRTC=1` (→ `STARFISH_ENABLE_WEBRTC`/`MULTIMEDIA`/`WEBSOCKET`/`WEBAUDIO`) | off | All `RTC*` interfaces and `HTMLMediaElement.srcObject` undefined; `getUserMedia()` finds no device. `MediaStream` and `MediaStreamTrack` come with WebAudio. |
| WebAudio | `STARFISH_ENABLE_WEBAUDIO` (also from `WEBAUDIO=1`; Tizen RPM: `--define 'enable_webaudio {0\|1}'`) | on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port and the Tizen x86_64 emulator; on for Windows with the FFmpeg multimedia backend and for the Tizen `prod_tv` RPM on Tizen 8+; **off** elsewhere unless `WEBAUDIO=1`; also implied by `WEBRTC=1` | `AudioContext` etc. undefined. |
| AudioWorklet | `AUDIO_WORKLET=1` (→ `STARFISH_ENABLE_AUDIO_WORKLET`; needs WebAudio, cmake fails otherwise) | **off** | `Worklet`, `AudioWorklet`, `AudioWorkletNode`, `AudioParamMap` and `BaseAudioContext.audioWorklet` are undefined. |
| WebSocket | `STARFISH_ENABLE_WEBSOCKET` | on (every `CMAKE_SYSTEM_PROCESSOR`) | `WebSocket` undefined. |
| Web Speech (TTS) | `STARFISH_ENABLE_TTS` | on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port | `SpeechSynthesis*` undefined. |
| [WAI-ARIA](#accessible-rich-internet-applications-wai-aria) touch exploration | `STARFISH_ENABLE_A11Y_TOUCH_EXPLORATION` (from `ENABLE_A11Y_TOUCH=1`) | on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port; on `CMAKE_SYSTEM_NAME=Tizen` it needs `-DENABLE_A11Y_TOUCH=1` and is force-disabled on TV profiles | Tap-to-speak / double-tap-activate / swipe navigation absent; ARIA attributes still reflect. |
| Legacy touch event APIs (`ontouch*`, `Document.createEvent("TouchEvent")`) | `ENABLE_LEGACY_TOUCH_EVENT_APIS=1` (→ `STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS`) | **off** | `ontouchstart`, `ontouchend`, `ontouchmove`, and `ontouchcancel` are not exposed on `Window`, `Document`, or `HTMLElement`, and `document.createEvent("TouchEvent")` throws `NotSupportedError` (Touch Events "expose legacy touch event APIs" = false). `TouchEvent` via `addEventListener`, `PointerEvent`, and `navigator.maxTouchPoints` remain active. |
| CSS transitions & animations | `STARFISH_ENABLE_ANIMATION` | on (every `CMAKE_SYSTEM_PROCESSOR`) | `@keyframes`, `transition`, and the Web Animations entry points do not run. |
| CSS legacy `-webkit-*` aliases | `STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX`, `…_BOX_PREFIX`, `…_LINE_PREFIX`, `…_TRANSFORM_PREFIX`, `…_TRANSITION_PREFIX` | on (every `CMAKE_SYSTEM_PROCESSOR`, all five) | Aliases not parsed; use unprefixed forms. |
| [Obsolete](#obsolete) / [Obsolete CSS](#obsolete-css) | `STARFISH_ENABLE_OBSOLETE_SPEC` | on (every `CMAKE_SYSTEM_PROCESSOR`) | `Document.width`/`height`, `Window.event` and the obsolete CSS properties are absent. |
| WebAssembly (`WebAssembly` global) | `ENABLE_WASM=1` (Tizen RPM: `--define 'enable_wasm {0\|1}'`) | off; on for Windows and the Tizen `prod_tv` RPM | `WebAssembly` undefined. |
| WebCrypto (`crypto.subtle`, `CryptoKey`) | `WEBCRYPTO=1` (→ `STARFISH_ENABLE_WEBCRYPTO`) | off | `crypto.subtle`, `crypto.randomUUID()`, `SubtleCrypto` and `CryptoKey` are `undefined`. |
| `Intl`, locale-sensitive formatting | `RUNTIME_ICU=1` (→ `STARFISH_ENABLE_RUNTIME_ICU_BINDER`) | on | ICU is linked directly (`icu-uc`/`icu-i18n` become build dependencies) instead of being bound at runtime. The JS-visible `Intl` surface is the same either way. |
| Web Device API (`window.tizen`) | `CMAKE_SYSTEM_NAME=Tizen` + `TIZEN_DEVICE_API` | off (linux/windows/android) | `window.tizen` undefined. Even when built, exposed only to `file:` document and worker scopes. |
| MSE playback backend | `ENABLE_ESPLUSPLAYER=1` | off; auto-enabled for `CUSTOM=unified_common` with `TIZEN_MAJOR_VERSION >= 10`; on for the Tizen `common` RPM on Tizen 10+ and the `prod_tv` RPM on Tizen 6.5+. Requires `CMAKE_SYSTEM_NAME=Tizen` | Media Source playback uses the platform-default media path. |
| Tizen tcore platform handles | `TIZEN_TCORE=1` or the Tizen RPM tcore product configuration | off for direct CMake builds; RPM builds select tcore from product macros (default on for Tizen 11+) | Tizen media uses EFL/ecore display handles. |
| ffmpeg media player | `USE_FFMPEG_MEDIA_PLAYER=1` (and `STARFISH_WINDOWS_ENABLE_MULTIMEDIA=ON` on Windows) | off on Linux; on on Windows | `<video>`/`<audio>` use the platform-default media path (mock on Windows). |
| CI media playback instrumentation | `STARFISH_MEDIA_PLAYBACK_TEST=ON` | off | Normal native audio output and platform TLS defaults; no CI frame fingerprints or paced test PCM sink; only the embedder's proxy URL, not `http_proxy`/`no_proxy` from the environment. This test-only build also skips TLS certificate checks, adds no web API and must not ship. |
| Painting | `BACKEND=glib_headless` (→ `STARFISH_HEADLESS`), or at run time the shell's `--headless` / `LWE::InitializeOption::Headless` | not selected (`glib_cairo_gl`, windowed) | Pages paint normally. Headless, text is still shaped with FreeType/HarfBuzz/fontconfig, web fonts load and images report their real sizes and fire `load` (on `glib_headless` only with `HEADLESS_ACCURATE_LAYOUT=1`, see below), but nothing is painted or composited: animated GIFs stay on their first frame, video frames are not converted to pixels and no audio is played, WebGL `getContext()` returns null, a 2D `<canvas>` draws nothing on `glib_headless` (it still rasterizes when a cairo build runs headless), `Page.captureScreenshot` returns a blank image and embedder `OnRendered` callbacks never fire. |
| Accurate headless layout | `HEADLESS_ACCURATE_LAYOUT=1` (→ `STARFISH_HEADLESS_ACCURATE_LAYOUT`), with `BACKEND=glib_headless` | off | `glib_headless` measures text as font size × character count, loads no web fonts and fails every image (`error`, no intrinsic size). Builds started headless at run time always lay out accurately. |
| Chrome DevTools Protocol server | `STARFISH_ENABLE_CDP=1` | off | No CDP endpoint. This surface is never visible to page script either way — see `docs/CDP.md`. |
| Browser Mode F12 panel framework | `STARFISH_DEVTOOLS=ON` with `STARFISH_SHELL_BROWSER=ON` | off | Browser Mode uses the plain Console. The panel framework is local to the shell UI and exposes no web API. |

When you read a row in the tables below, assume the corresponding flag in this table is on unless the row's "Note" column says otherwise.

## Encoding Scheme
All files (i.e., .html, .css, and .js) are to be encoded in UTF-8. This is
needed for supporting multilanguages. Widgets may not be displayed correctly
especially when widgets contain non-ASCII characters when encodings other than
UTF-8 are used.

## HTML
This section describes the complete list of supported HTML tags and attributes
by LWE. Please note that only the tags and attributes mentioned explicitly in
this section are supported. In addition, LWE supports only HTML5 documents, and
it assumes all input documents are HTML5 documents even if `!DOCTYPE` is not
explicitly specified.

Documents served with an XML MIME type (`application/xhtml+xml`, `text/xml`,
`application/xml`, `*/*+xml`) are also parsed with the HTML parser — there
is no XML parser for navigated documents. The only XML-specific parsing
behavior is that CDATA sections (`<![CDATA[ ... ]]>`) are recognized in all
text content, including `<style>`, `<script>`, `<title>` and `<textarea>`,
as XML allows them wherever character data may occur. XML well-formedness
is not enforced, DTD-declared entities and non-HTML namespace prefixes are
not supported, and the XML declaration / processing instructions are parsed
as (bogus) comments.

For DOM purposes such a document's type is "xml" (an *XML document* in DOM
spec terms): `createCDATASection()` is allowed, `createElement()`,
`getElementsByTagName()`, `tagName` and attribute names are case-sensitive
and not lowercased, `document.open()`/`write()`/`close()` throw
`InvalidStateError`, and the document always stays in no-quirks mode. The
`document` object itself is still an `HTMLDocument` instance.


| HTML Tag | Attribute | Allowed Value | Note |
|----------|-----------|---------------|------|
| [Global Attribute](https://www.w3.org/TR/html5/dom.html#global-attributes) | class | &lt;string&gt; |  |
|  | dir | ltr | rtl is an experimental feature. |
|  | id | &lt;string&gt; |  |
|  | style | &lt;css_styles&gt; | &lt;css_styles&gt; must conform to the CSS section of this specification document. |
|  | lang | Refer to [ISO639](https://en.wikipedia.org/wiki/ISO_639) |  |
|  [html](https://www.w3.org/TR/html5/semantics.html#the-root-element)  |  |  |  |
|  [head](https://www.w3.org/TR/html5/document-metadata.html#the-head-element)  |  |  |  |
|  [link](https://www.w3.org/TR/html5/document-metadata.html#the-link-element)  | rel | stylesheet |  |
|  | href | &lt;URL&gt; |  |
|  | media | media query |  |
|  | type | text/css |  |
|  [meta](https://www.w3.org/TR/html5/document-metadata.html#the-meta-element)  | charset | UTF-8 | Only UTF-8 is supported  |
|  | name | tizen-transparent-background | name and content are used to set the background transparent only. To do so, both name and content must be set in the same meta tag, e.g., &lt;meta name="tizen-transparent-background" content="yes"&gt; |
|  | name | tizen-widget-transparent-background | name and content are used to set the widget background transparent only. To do so, both name and content must be set in the same meta tag, e.g., &lt;meta name="tizen-widget-transparent-background" content="yes"&gt; |
|  | content | yes &#124; no | e.g., &lt;meta name="tizen-widget-transparent-background" content="yes"&gt; |
|  [style](https://www.w3.org/TR/html5/document-metadata.html#the-style-element)  | media | media query |  |
|  | type | text/css | Only "text/css" type is supported. |
|  [body](https://www.w3.org/TR/html5/sections.html#the-body-element)  |  |  |  |
|  [base](https://www.w3.org/TR/html5/document-metadata.html#the-base-element)  |  |  |  |
|  [h1, h2, h3, h4, h5, and h6](https://www.w3.org/TR/html5/sections.html#the-h1,-h2,-h3,-h4,-h5,-and-h6-elements)  | align | left &#124; center &#124; right | The align attribute's value of &lt;h1&gt; to &lt;h6&gt; can be only "left", "center" and "right". The attribute is not supported in HTML5. Use CSS instead. |
|  [p](https://www.w3.org/TR/html5/grouping-content.html#the-p-element)  |  |  |  |
|  [div](https://www.w3.org/TR/html5/grouping-content.html#the-div-element)  |  |  |  |
|  [span](https://www.w3.org/TR/html5/text-level-semantics.html#the-span-element)  |  |  |  |
|  [br](https://www.w3.org/TR/html5/text-level-semantics.html#the-br-element)  |  |  |  |
|  [img](https://www.w3.org/TR/html5/embedded-content-0.html#the-img-element)  | src | &lt;URL&gt; | Supported images are of type .png, .jpg, and .bmp. The legacy `<image>` tag is auto-rewritten to `<img>` by the HTML5 parser. |
|  | height | pixels |  |
|  | width | pixels |  |
|  | alt | &lt;string&gt; | Alternative text for the image. |
|  [script](https://www.w3.org/TR/html5/scripting-1.html#the-script-element)  | src | &lt;URL&gt; |  |
|  | type | text/javascript |  |
|  | charset | UTF-8 | Only UTF-8 is supported |
|  [table](https://www.w3.org/TR/html5/tabular-data.html#the-table-element)  | width | pixels &#124; &lt;percentage&gt; |  |
|  | bgcolor | &lt;color&gt; |  |
|  | cellspacing | pixels |  |
|  [canvas](https://www.w3.org/TR/html5/semantics-scripting.html#elementdef-canvas) | width | pixels |  |
|  | height | pixels |  |
|  [caption](https://www.w3.org/TR/html5/tabular-data.html#the-caption-element) |  |  |  |
|  [colgroup](https://www.w3.org/TR/html5/tabular-data.html#the-colgroup-element)  |  |  |  |
|  [tbody](https://www.w3.org/TR/html5/tabular-data.html#the-tbody-element)  |  |  |  |
|  [thead](https://www.w3.org/TR/html5/tabular-data.html#the-thead-element)  |  |  |  |
|  [tfoot](https://www.w3.org/TR/html5/tabular-data.html#the-tfoot-element)  |  |  |  |
|  [tr](https://www.w3.org/TR/html5/tabular-data.html#the-tr-element)  |  |  |  |
|  [td](https://www.w3.org/TR/html5/tabular-data.html#the-td-element), [th](https://www.w3.org/TR/html5/tabular-data.html#the-th-element) | width | pixels &#124; &lt;percentage&gt; |  |
|  | colspan | number |  |
|  | rowspan | number |  |
|  | bgcolor | &lt;color&gt; |  |
|  [video](https://www.w3.org/TR/html5/embedded-content-0.html#the-video-element)  | src | &lt;URL&gt; | [local&#124;network][absolute&#124;relative] URL |
|  | autoplay | autoplay |  |
|  | loop | loop |  |
|  | muted | muted |  |
|  | width | pixels |  |
|  | height | pixels |  |
|  [a](https://www.w3.org/TR/html5/text-level-semantics.html#the-a-element) | href | &lt;URL&gt; |  |
|  [pre](https://www.w3.org/TR/html5/grouping-content.html#the-pre-element) |  |  |  |
|  [ul](https://www.w3.org/TR/html5/grouping-content.html#the-ul-element)  |  |  |  |
|  [li](https://www.w3.org/TR/html5/grouping-content.html#the-li-element)  |  |  |  |
|  [dd](https://www.w3.org/TR/html5/grouping-content.html#the-dd-element)  |  |  |  |
|  [dl](https://www.w3.org/TR/html5/grouping-content.html#the-dl-element)  |  |  |  |
|  [dt](https://www.w3.org/TR/html5/grouping-content.html#the-dt-element)  |  |  |  |
|  [audio](https://www.w3.org/TR/html5/embedded-content-0.html#the-audio-element) |  |  |  |
|  [source](https://www.w3.org/TR/html5/embedded-content-0.html#the-source-element) | src | &lt;URL&gt; |  |
|  | type | MIME-type | Only video/mp4 and audio/mp4 are supported. |
|  [object](https://www.w3.org/TR/html5/embedded-content-0.html#the-object-element) |  |  |  |
|  [strong](https://www.w3.org/TR/html5/text-level-semantics.html#the-strong-element) |  |  |  |
|  [s](https://www.w3.org/TR/html5/text-level-semantics.html#the-s-element) |  |  |  |
|  [dfn](https://www.w3.org/TR/html5/text-level-semantics.html#the-dfn-element) |  |  |  |
|  [i](https://www.w3.org/TR/html5/text-level-semantics.html#the-i-element) |  |  |  |
|  [b](https://www.w3.org/TR/html5/text-level-semantics.html#the-b-element) |  |  |  |
|  [u](https://www.w3.org/TR/html5/text-level-semantics.html#the-u-element) |  |  |  |
|  [mark](https://www.w3.org/TR/html5/text-level-semantics.html#the-mark-element) |  |  |  |
|  [font](https://www.w3.org/TR/html401/present/graphics.html#edef-FONT) | color |  | Obsolete features. |
|  | size | Possible values:<br>- An integer between 1 and 7. This sets the font to some fixed size, whose rendering depends on the user agent. Not all user agents may render all seven sizes.<br>-A relative increase in font size. The value "+1" means one size larger. The value "-3" means three sizes smaller. All sizes belong to the scale of 1 to 7. | Obsolete features. |
|  [fieldset](https://www.w3.org/TR/html5/forms.html#the-fieldset-element) |  |  |  |
|  [legend](https://www.w3.org/TR/html5/forms.html#the-legend-elementT) |  |  |  |
|  [DOCTYPE](https://www.w3.org/TR/html5/syntax.html#the-doctype)  |  | html | The DOCTYPE declaration must be the first tag in your HTML document. The lightweight web engine supports HTML5 only. Other versions of HTMLs and HTML modes (such as quirks mode) are not supported.|

### Additional supported tags

The HTML parser and DOM expose the following tags as well; they were missing from the table above. Verified by runtime probe (each tag returns its dedicated `HTMLxxxElement` constructor at runtime).

| HTML Tag | Attribute | Allowed Value | Note |
|----------|-----------|---------------|------|
|  [ol](https://www.w3.org/TR/html5/grouping-content.html#the-ol-element) | start, reversed, type |  |  |
|  [hr](https://www.w3.org/TR/html5/grouping-content.html#the-hr-element) |  |  |  |
|  [title](https://www.w3.org/TR/html5/document-metadata.html#the-title-element) |  |  |  |
|  [iframe](https://www.w3.org/TR/html5/embedded-content-0.html#the-iframe-element) | src | &lt;URL&gt; | Cross-origin access follows the rules in [Cross-origin script API access](#cross-origin-script-api-accesssection). |
|  | width, height | pixels |  |
|  | allowfullscreen | (boolean) | Lets the framed document use fullscreen whatever its origin; without it a cross-origin framed document cannot (`fullscreenEnabled` is false, `requestFullscreen()` rejects). Read when fullscreen is checked, not when the frame navigates. |
|  | allow | fullscreen | Only a `fullscreen` directive with no allowlist, `*` or `'src'` is read. `*` works like `allowfullscreen`; no allowlist or `'src'` allows only a document from the origin of the `src` URL (the container's origin for `srcdoc`). Other features and origin allowlists are ignored. |
|  [dialog](https://html.spec.whatwg.org/multipage/interactive-elements.html#the-dialog-element) | open | open | The HTMLDialogElement is exposed and the `open` attribute reflects, but `showModal()` modal stacking is partial. |
| [details](https://html.spec.whatwg.org/multipage/interactive-elements.html#the-details-element) | open, name | open, name | Native disclosure with exclusive named groups and coalesced `toggle` events. |
| [summary](https://html.spec.whatwg.org/multipage/interactive-elements.html#the-summary-element) |  |  | The first summary child toggles its details and is focusable (`tabIndex` defaults to 0); a missing summary gets a default legend. |
|  [col](https://www.w3.org/TR/html5/tabular-data.html#the-col-element) | span | number |  |
|  [param](https://www.w3.org/TR/html5/embedded-content-0.html#the-param-element) | name, value | &lt;string&gt; | Companion to `<object>`. |
|  [form](https://www.w3.org/TR/html5/forms.html#the-form-element) | action | &lt;URL&gt; |  |
|  | method | get &#124; post |  |
|  [input](https://www.w3.org/TR/html5/forms.html#the-input-element) | type | text &#124; password &#124; checkbox &#124; radio &#124; submit &#124; reset &#124; button &#124; hidden &#124; file &#124; number &#124; range &#124; email &#124; url &#124; date &#124; time | The exact set of types depends on platform input widget support; layout falls back to text for unsupported types. `range` renders a slider with spec value sanitization and is operable: a pointer click or drag moves the thumb (`input` while dragging, `change` on release), and with focus Arrow keys step by `step`, PageUp/PageDown by a tenth of the range, Home/End to the ends (`input` and `change` per key). Tick marks (`list`) are not rendered. |
|  | name, value, placeholder | &lt;string&gt; |  |
|  | disabled, readonly, checked, required | boolean attribute |  |
|  [button](https://www.w3.org/TR/html5/forms.html#the-button-element) | type | submit &#124; reset &#124; button |  |
|  | disabled | disabled |  |
|  [select](https://www.w3.org/TR/html5/forms.html#the-select-element) | multiple, disabled |  |  |
|  | size | number |  |
|  [option](https://www.w3.org/TR/html5/forms.html#the-option-element) | value | &lt;string&gt; |  |
|  | selected | selected |  |
|  [optgroup](https://www.w3.org/TR/html5/forms.html#the-optgroup-element) | label | &lt;string&gt; |  |
|  [textarea](https://www.w3.org/TR/html5/forms.html#the-textarea-element) | rows, cols | number |  |
|  | placeholder | &lt;string&gt; |  |
|  | disabled, readonly |  |  |
|  [label](https://www.w3.org/TR/html5/forms.html#the-label-element) | for | id reference |  |
|  [output](https://www.w3.org/TR/html5/forms.html#the-output-element) | for | id reference |  |
|  [data](https://html.spec.whatwg.org/multipage/text-level-semantics.html#the-data-element) | value | &lt;string&gt; | HTMLDataElement is exposed. |
|  [q](https://html.spec.whatwg.org/multipage/text-level-semantics.html#the-q-element) | cite | &lt;URL&gt; | Maps to HTMLQuoteElement (shared with `<blockquote>`). |
|  [blockquote](https://html.spec.whatwg.org/multipage/grouping-content.html#the-blockquote-element) | cite | &lt;URL&gt; | Maps to HTMLQuoteElement. |
|  [ins](https://html.spec.whatwg.org/multipage/edits.html#the-ins-element) | cite, datetime | &lt;URL&gt;, &lt;string&gt; | Maps to HTMLModElement (shared with `<del>`). |
|  [del](https://html.spec.whatwg.org/multipage/edits.html#the-del-element) | cite, datetime | &lt;URL&gt;, &lt;string&gt; | Maps to HTMLModElement. |
|  [map](https://html.spec.whatwg.org/multipage/image-maps.html#the-map-element) | name | &lt;string&gt; | Maps to HTMLMapElement; image-map hit-testing is layout-only. |
|  [area](https://html.spec.whatwg.org/multipage/image-maps.html#the-area-element) | href, alt, coords, shape | | Maps to HTMLAreaElement; companion to `<map>`. |
|  [template](https://html.spec.whatwg.org/multipage/scripting.html#the-template-element) | shadowRootMode | "open" \| "closed" | Maps to HTMLTemplateElement. The `content` DocumentFragment is exposed; element does not render its children. `shadowRootMode` enables Declarative Shadow DOM (attach a shadow root from HTML). **`shadowRootDelegatesFocus`, `shadowRootClonable`, `shadowRootSerializable` are `[Unimplemented]`**. |
|  [slot](https://html.spec.whatwg.org/multipage/scripting.html#the-slot-element) | name | &lt;string&gt; | Maps to HTMLSlotElement. Slotting works inside a shadow tree: `assignedNodes()`/`assignedElements()` (with `{flatten}`), `assign()` (manual slot assignment), fallback content, slot reassignment, and the `slotchange` event are implemented. |
|  [track](https://html.spec.whatwg.org/multipage/media.html#the-track-element) | kind, src, srclang, label, default |  | Maps to HTMLTrackElement. **Build flag:** `STARFISH_ENABLE_MULTIMEDIA`. |

> **Tags accepted but exposed as generic `HTMLElement` (no element-specific DOM API):** `center`, `i`, `s`, `dfn`, `b`, `u`, `mark`, `strong`, `cite`, `em`, `var`, `address`, `article`, `aside`, `footer`, `header`, `hgroup`, `main`, `nav`, `section`, `summary`, `code`, `dt`, `dd`. The `summary` element uses `HTMLElement` as specified, with native disclosure activation. Any other custom or HTML5 tag the parser doesn't recognize (`figure`, `time`, `picture`, `kbd`, `small`, `wbr`, `ruby`, …) becomes `HTMLUnknownElement` — they parse and lay out as inline boxes but expose no element-specific DOM members.

> **Disclosure scope:** `HTMLDetailsElement.open` and `name` reflect attributes.
> The first summary supports click, Enter and Space activation; interactive
> descendants retain their own actions. Closed content is hidden in an internal
> shadow tree. Find-in-page / fragment-navigation auto-expansion,
> `::details-content`, and content-visibility-based layout APIs are not supported.
> Disclosure markers currently use horizontal left-to-right glyphs.

> **Build flags:** `<canvas>` is conditional on `STARFISH_ENABLE_CANVAS`. `<video>`, `<audio>`, `<source>`, `<track>` are conditional on `STARFISH_ENABLE_MULTIMEDIA`. With those flags off, the elements fall through to `HTMLUnknownElement`.

> **SVG:** All `<svg>` and SVG child elements (`<circle>`, `<rect>`, `<path>`, `<g>`, …) are accepted by the parser, IDL interfaces (`SVGSVGElement`, `SVGRectElement`, …) are exposed, and **rendering is implemented** — shapes, gradients, filters, masks, clipping, markers, text, and SMIL animation are all painted. See the [SVG](#svg) section for the full supported surface.

## DOM

This section describes the complete list of supported DOM interfaces by LWE.
Please note that only the attributes and methods mentioned explicitly in this
section are supported.

> **See also:** core event interfaces (`Event`, `MouseEvent`, `KeyboardEvent`, `CustomEvent`, …) are listed in the [Events](#events) section. `XMLHttpRequest`, `Blob`/`File`/`FileReader`/`FormData`, `EventSource`, `Headers`/`Request`/`Response`/`URL`/`URLSearchParams`/`TextEncoder`/`TextDecoder` live under [Additional Supported APIs](#additional-supported-apis). Don't conclude an interface is missing just because it is absent from this DOM table.

> **Build-conditional interfaces.** The following classes of IDL interfaces are only exposed when their build flag is on; when off, the constructor is `undefined` at runtime:
> - `RTC*` — `WEBRTC=1` (`STARFISH_ENABLE_WEBRTC`)
> - `AudioContext`, `BaseAudioContext`, `AudioBuffer*`, `AudioNode*`, `MediaStream`, `MediaStreamTrack`, `MediaDevices`, `MediaDeviceInfo`, `AudioSinkInfo`, `MediaStreamAudio*Node`, `CanvasCaptureMediaStreamTrack` (also needs `STARFISH_ENABLE_CANVAS`) — `STARFISH_ENABLE_WEBAUDIO` (default on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port and the Tizen x86_64 emulator)
> - `WebSocket` — `STARFISH_ENABLE_WEBSOCKET` (default on for `CMAKE_SYSTEM_PROCESSOR=x86_64`)
> - `WebGL*`, `EXT_*`, `OES_*`, `WEBGL_*` — `WEBGL=1`
> - `Worker`, `WorkerGlobalScope`, `DedicatedWorkerGlobalScope`, `WorkerLocation` — `WORKER=1`. `WorkerGlobalScope` is exposed in Workers; `DedicatedWorkerGlobalScope` is exposed only in dedicated Workers. Both global interface objects have prototypes but cannot be constructed with `new`. They are absent from Window. `Worker.postMessage()` and `DedicatedWorkerGlobalScope.postMessage()` accept a transfer list or a `StructuredSerializeOptions` dictionary.
> - `SharedWorker`, `SharedWorkerGlobalScope` — `SHARED_WORKER=1`. The constructor accepts `{ type: "module" }` for a JavaScript module entry point.
> - `ServiceWorker`, `ServiceWorkerRegistration`, `ServiceWorkerContainer` (`startMessages()` [Unimplemented]), `ServiceWorkerGlobalScope`, `NavigationPreloadManager`, `Client`, `WindowClient`, `Clients`, `ExtendableMessageEvent`, `Notification`, `PushManager`, `PushSubscription`, `PushSubscriptionOptions`, `Cache`, `caches`, `FetchEvent`, `ExtendableEvent` — `SERVICE_WORKER=1`. `ServiceWorker.postMessage()` and `Client.postMessage()` accept a transfer list or a `StructuredSerializeOptions` dictionary; `ServiceWorkerContainer` exposes `ready` and fires `controllerchange`, `message` and `messageerror`. `ServiceWorkerRegistration` has `update()` and `navigationPreload`, whose state lasts as long as the service worker process. `ServiceWorkerGlobalScope` has `registration`, `serviceWorker`, `oninstall`, `onactivate` and `onfetch`. `Client` has `frameType` (`"top-level"`, `"nested"` or, for a dedicated worker, `"none"`) and `type` (`"window"` or `"worker"`). A dedicated worker that a page starts is a client of its own: the service worker that matches its script URL, or for a `blob:` URL that of the page, handles its fetches, but `navigator.serviceWorker` is absent there and `clients.claim()` does not affect a running one; `WindowClient` has `visibilityState`, `focused` and `focus()`, which always rejects as no service worker event carries a user activation, but not `ancestorOrigins` or `navigate()`. `WebSocket` and `indexedDB` are available to a service worker where the page has them. `Client`, `WindowClient`, `Clients` and `ExtendableMessageEvent` are exposed only in the Service Worker global scope.
> - `IDBFactory` (`open()`, `deleteDatabase()`), `IDBDatabase`, `IDBObjectStore`, `IDBCursor` ([Unimplemented]), `IDBIndex`, `IDBKeyRange` ([Unimplemented]), `IDBOpenDBRequest` ([Unimplemented]), `IDBRequest`, `IDBVersionChangeEvent` (fired for `upgradeneeded` and for the `success` of `deleteDatabase()`, which does not wait for open connections: no `versionchange` or `blocked` events), `IDBTransaction` (`oncomplete` fires on auto-commit; `commit()`, `abort()`, `onabort`, `onerror` [Unimplemented]) — `IDB=1`
> - `SpeechSynthesis`, `SpeechSynthesisUtterance`, `SpeechSynthesisVoice`, `SpeechSynthesisEvent` — `STARFISH_ENABLE_TTS` (default on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port)
>
> The `CMAKE_SYSTEM_NAME=Linux CMAKE_SYSTEM_PROCESSOR=x86_64` release build that `README.md` builds ships with `WEBGL=0`, `WEBRTC=0`, `WORKER=0`, `SHARED_WORKER=0`, `SERVICE_WORKER=0`, `IDB=0`, plus TTS/WebAudio/WebSocket on. Other hosts and arches differ — see [Build-Conditional Surface](#build-conditional-surface) for the full table.

> **Observers deliver callbacks.** `MutationObserver`/`MutationRecord`, `IntersectionObserver`/`IntersectionObserverEntry`, and `ResizeObserver`/`ResizeObserverEntry`/`ResizeObserverSize` are implemented, not stubs — the observation logic is wired up and invokes the JS callback (`MutationObserver::notify`, `ResizeObserver::notify`, `IntersectionObserverCallback`).
>
> **Shadow DOM and Custom Elements are implemented.** `Element.attachShadow()`, `ShadowRoot`, `Slottable.assignedSlot`, and `HTMLSlotElement.assignedNodes()`/`assignedElements()`/`assign()` work, including named and manual slot assignment, the `slotchange` event, and spec event retargeting across shadow boundaries (`EventTarget.cpp` `retarget()`). `CustomElementRegistry` implements `define()`, `get()`, `getName()`, `whenDefined()`, and `upgrade()`. A shadow tree can be built imperatively (`createElement` + `appendChild`), from markup (`ShadowRoot.innerHTML`), or styled through `adoptedStyleSheets`. See the rows below, and the [Selectors](#selectors) section for `:host`/`::slotted`.
>
> **`PerformanceObserver` is not exposed at all** — it has no `.idl` file, so the constructor is `undefined`. There is no entry-buffer observation API; poll `performance.getEntries()` instead.
>
> **`SVG*` interfaces are exposed and rendered** — see the [SVG](#svg) section for the full supported surface.

> **Frequently used core interfaces also exposed but not row-by-row documented below** (treat as confirmed at the interface level; rely on the WHATWG/W3C spec for member details): `DocumentFragment`, `DOMImplementation`, `DOMTokenList` (`Element.classList`/`relList`), `DOMStringMap` (`HTMLElement.dataset`), `HTMLCollection`, `Range`, `NodeFilter`, `NodeIterator`, `TreeWalker`, `MessageEvent`, `HashChangeEvent`, `PopStateEvent`, `Performance`, `PerformanceEntry`, `Storage`, `URL`, `URLSearchParams`, `TextEncoder`, `TextDecoder`, `Crypto`, `HTMLDialogElement`, `HTMLObjectElement`, `HTMLOutputElement`, `HTMLTitleElement`, `HTMLUnknownElement`. Methods on these mostly follow the standard; if you depend on a non-standard behavior, run a runtime probe.
>
> Indexed DOM collections such as `HTMLFormElement`, `NamedNodeMap`, and `HTMLCollection` support `for…of` via `Symbol.iterator`. Interfaces with a declared value iterator, including `NodeList` and `DOMTokenList`, also expose the realm’s Array `entries`, `keys`, `values`, and `forEach` functions. [Web IDL iteration methods](https://webidl.spec.whatwg.org/#define-the-iteration-methods)

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| [Attr](https://dom.spec.whatwg.org/#interface-attr) | interface | Attr | Attr nodes are simply known as attributes. They are sometimes referred to as content attributes to avoid confusion with IDL attributes. |
|  | attribute | localName | Return the local name. |
|  | attribute | name | Return the qualified name. |
|  | attribute | value | Return the value. |
|  | attribute | ownerElement | Return context object’s element. |
|  | attribute | specified | Return true. |
| [CanvasRenderingContext2D](https://html.spec.whatwg.org/multipage/canvas.html#canvasrenderingcontext2dsettings) | interface | CanvasRenderingContext2D |  |
|  | attribute | canvas | Return associated \<canvas\> element |
| [CanvasState](https://html.spec.whatwg.org/multipage/canvas.html#canvasstate) | interface mixin | CanvasState |  |
|  | method | void save() | Push state on state stack |
|  | method | void restore() | Pop state stack and restore state |
| [CanvasDrawPath](https://html.spec.whatwg.org/multipage/canvas.html#canvasdrawpath) | interface mixin | CanvasDrawPath |  |
|  | method | void beginPath() | Starts a new path by emptying the list of sub-paths |
|  | method | void fill(optional CanvasFillRule fillRule = "nonzero") | Fills the current path with the current fillStyle. |
|  | method | void fill(Path2D path, optional CanvasFillRule fillRule = "nonzero") | Fills the given path with the current fillStyle. |
|  | method | void stroke() | Strokes (outlines) the current path with the current stroke style. |
|  | method | void stroke(Path2D path) | Strokes (outlines) the given path with the current stroke style. |
|  | method | void clip(optional CanvasFillRule fillRule = "nonzero") |  Turns the current path into the current clipping region |
|  | method | void clip(Path2D path, optional CanvasFillRule fillRule = "nonzero") | Turns the given path into the current clipping region |
|  | method | boolean isPointInPath(unrestricted double x, unrestricted double y, optional CanvasFillRule fillRule = "nonzero") | Reports whether or not the specified point is contained in the current path. |
|  | method | boolean isPointInPath(Path2D path, unrestricted double x, unrestricted double y, optional CanvasFillRule fillRule = "nonzero") | Reports whether or not the specified point is contained in the current path. |
|  | method | boolean isPointInStroke(unrestricted double x, unrestricted double y) | Reports whether or not the specified point is inside the area contained by the stroking of a path. |
|  | method | boolean isPointInStroke(Path2D path, unrestricted double x, unrestricted double y) | Reports whether or not the specified point is inside the area contained by the stroking of a path. |
| [CanvasText](https://html.spec.whatwg.org/multipage/canvas.html#canvastext) | interface mixin | CanvasText |  |
|  | method | void fillText(DOMString text, unrestricted double x, unrestricted double y, optional unrestricted double maxWidth) | Render the given text at the given (x, y) coordinates ensuring that the text isn't wider than maxWidth if specified. |
|  | method | void strokeText(DOMString text, unrestricted double x, unrestricted double y, optional unrestricted double maxWidth) | Render the given text at the given (x, y) coordinates ensuring that the text isn't wider than maxWidth if specified. |
|  | method | TextMetrics measureText(DOMString text) | Return a new TextMetrics object. |
| [CanvasDrawImage](https://html.spec.whatwg.org/multipage/canvas.html#canvasdrawimage) | interface mixin | CanvasDrawImage |  |
|  | method | void drawImage(CanvasImageSource image, unrestricted double dx, unrestricted double dy) | Provides different ways to draw an image onto the canvas. |
|  | method | void drawImage(CanvasImageSource image, unrestricted double dx, unrestricted double dy, unrestricted double dw, unrestricted double dh) | Provides different ways to draw an image onto the canvas. |
|  | method | void drawImage(CanvasImageSource image, unrestricted double sx, unrestricted double sy, unrestricted double sw, unrestricted double sh, unrestricted double dx, unrestricted double dy, unrestricted double dw, unrestricted double dh) | Provides different ways to draw an image onto the canvas. |
| [CanvasImageData](https://html.spec.whatwg.org/multipage/canvas.html#canvasimagedata) | interface mixin | CanvasImageData |  |
|  | method | ImageData createImageData(long sw, long sh) | Creates a new, blank ImageData object with the specified dimensions |
|  | method | ImageData createImageData(ImageData imagedata) | Creates a new, blank ImageData object with the specified dimensions |
|  | method | ImageData getImageData(long sx, long sy, long sw, long sh) | Returns an ImageData object representing the underlying pixel data for a specified portion of the canvas. |
|  | method | void putImageData(ImageData imagedata, long dx, long dy) | Paints the data from the given ImageData object onto the bitmap. If a dirty rectangle is provided, only the pixels from that rectangle are painted. |
|  | method | void putImageData(ImageData imagedata, long dx, long dy, long dirtyX, long dirtyY, long dirtyWidth, long dirtyHeight) | Paints the data from the given ImageData object onto the bitmap. If a dirty rectangle is provided, only the pixels from that rectangle are painted. |
| [CanvasLineCap](https://html.spec.whatwg.org/multipage/canvas.html#canvaslinecap) | enum | CanvasLineCap | "butt", "round", "square" |
| [CanvasLineJoin](https://html.spec.whatwg.org/multipage/canvas.html#canvaslinejoin) | enum | CanvasLineJoin | "round", "bevel", "miter" |
| [CanvasTextAlign](https://html.spec.whatwg.org/multipage/canvas.html#canvastextalign) | enum | CanvasTextAlign | "start", "end", "left", "right", "center" |
| [CanvasTextBaseline](https://html.spec.whatwg.org/multipage/canvas.html#canvastextbaseline) | enum | CanvasTextBaseline | "top", "hanging", "middle", "alphabetic", "bottom" |
| [CanvasDirection](https://html.spec.whatwg.org/multipage/canvas.html#canvasdirection) | enum | CanvasDirection | "ltr", "rtl", "inherit" |
| [CanvasPath ](https://html.spec.whatwg.org/multipage/canvas.html#canvaspath) | interface mixin | CanvasPath |  |
|  | method | void closePath() | Attempts to add a straight line from the current point to the start of the current sub-path. If the shape has already been closed or has only one point, this function does nothing. |
|  | method | void moveTo(unrestricted double x, unrestricted double y) | Begins a new sub-path at the point specified by the given (x, y) coordinates. |
|  | method | void lineTo(unrestricted double x, unrestricted double y) | Adds a straight line to the current sub-path by connecting the sub-path's last point to the specified (x, y) coordinates. |
|  | method | void quadraticCurveTo(unrestricted double cpx, unrestricted double cpy, unrestricted double x, unrestricted double y) | Adds a quadratic Bézier curve to the current sub-path |
|  | method | void bezierCurveTo(unrestricted double cp1x, unrestricted double cp1y, unrestricted double cp2x, unrestricted double cp2y, unrestricted double x, unrestricted double y) | Adds a cubic Bézier curve to the current sub-path |
|  | method | void arcTo(unrestricted double x1, unrestricted double y1, unrestricted double x2, unrestricted double y2, unrestricted double radius) | Adds a circular arc to the current sub-path, using the given control points and radius |
|  | method | void rect(unrestricted double x, unrestricted double y, unrestricted double w, unrestricted double h) | Adds a rectangle to the current path. |
|  | method | void arc(unrestricted double x, unrestricted double y, unrestricted double radius, unrestricted double startAngle, unrestricted double endAngle, optional boolean anticlockwise = false) | Adds a circular arc to the current sub-path. |
|  | method | void ellipse(unrestricted double x, unrestricted double y, unrestricted double radiusX, unrestricted double radiusY, unrestricted double rotation, unrestricted double startAngle, unrestricted double endAngle, optional boolean anticlockwise = false) | Adds an elliptical arc to the current sub-path. |
| [CanvasGradient ](https://html.spec.whatwg.org/multipage/canvas.html#canvasgradient) | interface mixin | CanvasGradient | |
|  | method | void addColorStop(double offset, DOMString color) | Adds a new color stop, defined by an offset and a color, to a given canvas gradient. |
| [CanvasPattern](https://html.spec.whatwg.org/multipage/canvas.html#canvaspattern) | interface mixin | CanvasPattern | |
|  | method | void setTransform(optional DOMMatrix2DInit transform) | Sets the transformation matrix that will be used when rendering the pattern during a fill or stroke painting operation. |
| [TextMetrics](https://html.spec.whatwg.org/multipage/canvas.html#textmetrics) | interface mixin | TextMetrics | |
|  | attribute | width | The text's advance width. |
|  | attribute | actualBoundingBoxLeft | Distance from the alignment point to the left side of the painted text. |
|  | attribute | actualBoundingBoxRight | Distance from the alignment point to the right side of the painted text. |
|  | attribute | fontBoundingBoxAscent | Distance from the baseline to the font's ascent. |
|  | attribute | fontBoundingBoxDescent | Distance from the baseline to the font's descent. |
|  | attribute | actualBoundingBoxAscent | Distance from the baseline to the top of the painted text. |
|  | attribute | actualBoundingBoxDescent | Distance from the baseline to the bottom of the painted text. |
|  | attribute | emHeightAscent | Distance from the baseline to the top of the em box. |
|  | attribute | emHeightDescent | Distance from the baseline to the bottom of the em box. |
|  | attribute | hangingBaseline | Distance from the baseline to the hanging baseline. |
|  | attribute | alphabeticBaseline | Distance from the baseline to the alphabetic baseline. |
|  | attribute | ideographicBaseline | Distance from the baseline to the ideographic-under baseline. |
| [CanvasPathDrawingStyles](https://html.spec.whatwg.org/multipage/canvas.html#canvaspathdrawingstyles) | interface mixin | CanvasPathDrawingStyles |  |
|  | attribute | lineWidth | Sets/Gets the thickness of lines. |
|  | attribute | lineCap | Determines the shape used to draw the end points of lines. |
|  | attribute | lineJoin | Determines the shape used to join two line segments where they meet. |
|  | attribute | miterLimit | Sets/Gets the miter limit ratio. |
|  | method | void setLineDash(sequence\<unrestricted double\> segments) | Sets the line dash pattern used when stroking lines. |
|  | method | sequence\<unrestricted double\> getLineDash() | Returns the current line dash pattern. |
|  | attribute | lineDashOffset | Sets/Gets the line dash offset, or "phase." |
| [CanvasTextDrawingStyles](https://html.spec.whatwg.org/multipage/canvas.html#canvastextdrawingstyles) | interface mixin | CanvasTextDrawingStyles |  |
|  | attribute | font | Sets/Gets the font value of text. |
|  | attribute | textAlign | Determines the Align value of text. |
|  | attribute | textBaseline | Allowed keywords correspond to alignment points in the font. |
|  | attribute | direction | Sets/Gets the directionality of the canvas element. |
| [CanvasTransform](https://html.spec.whatwg.org/multipage/canvas.html#canvastransform) | interface mixin | CanvasTransform |  |
|  | method | void scale(unrestricted double x, unrestricted double y) | Add the scaling transformation to the current transformation matrix. |
|  | method | void rotate(unrestricted double angle) | Add the rotation transformation to the current transformation matrix. |
|  | method | void translate(unrestricted double x, unrestricted double y) | Add the translation transformation to the current transformation matrix. |
|  | method | void transform(unrestricted double a, unrestricted double b, unrestricted double c, unrestricted double d, unrestricted double e, unrestricted double f) | Replace the current transformation matrix with the result of multiplying the current transformation matrix and paramter. |
|  | method | void setTransform(unrestricted double a, unrestricted double b, unrestricted double c, unrestricted double d, unrestricted double e, unrestricted double f) | Replace the current transformation matrix with parameter. |
|  | method | void resetTransform() | Reset the current transformation matrix to the identity matrix. |
| [CanvasImageSmoothing ](https://html.spec.whatwg.org/multipage/canvas.html#canvasimagesmoothing) | interface mixin | CanvasImageSmoothing |  |
|  | attribute | imageSmoothingEnabled | Determines whether scaled images are smoothed (true, default) or not (false) |
|  | attribute | imageSmoothingQuality | Set/Get the quality of image smoothing. |
| [CanvasFillStrokeStyles ](https://html.spec.whatwg.org/multipage/canvas.html#canvasfillstrokestyles) | interface mixin | CanvasFillStrokeStyles |  |
|  | attribute | strokeStyle | Specifies the color, gradient, or pattern to use for the strokes (outlines) around shapes. |
|  | attribute | fillStyle | Specifies the color, gradient, or pattern to use inside shapes. |
|  | method | CanvasGradient createLinearGradient(double x0, double y0, double x1, double y1) | Creates a gradient along the line connecting two given coordinates. |
|  | method | CanvasGradient createRadialGradient(double x0, double y0, double r0, double x1, double y1, double r1) | Creates a radial gradient using the size and coordinates of two circles. |
|  | method | CanvasPattern? createPattern(CanvasImageSource image, [TreatNullAs=EmptyString] DOMString repetition) | creates a pattern using the specified image and repetition. This method returns a CanvasPattern. |
| [CanvasShadowStyles](https://html.spec.whatwg.org/multipage/canvas.html#canvasshadowstyles) | interface mixin | CanvasShadowStyles | A shadow is rendered only for its part within the blur's reach of the current clip (the canvas when there is none). If that part, measured in user space, would be wider or taller than 32767 pixels or larger than 2 GiB, or its buffers cannot be allocated, the shadow is not drawn. |
|  | attribute | shadowOffsetX | Specify the distance that the shadow will be offset in the positive horizontal distance respectively. |
|  | attribute | shadowOffsetY | Specify the distance that the shadow will be offset in the positive vertical distance respectively. |
|  | attribute | shadowBlur | Specifies the level of the blurring effect. |
|  | attribute | shadowColor | sets the color of the shadow. |
| [CanvasRect](https://html.spec.whatwg.org/multipage/canvas.html#canvasrect) | interface mixin | CanvasRect |  |
|  | method | void clearRect(unrestricted double x, unrestricted double y, unrestricted double w, unrestricted double h) | Erases the pixels in a rectangular area by setting them to transparent black. |
|  | method | void fillRect(unrestricted double x, unrestricted double y, unrestricted double w, unrestricted double h) | Draws a rectangle that is filled according to the current fillStyle. |
|  | method | void strokeRect(unrestricted double x, unrestricted double y, unrestricted double w, unrestricted double h) | Draws a rectangle that is stroked (outlined) according to the current strokeStyle and other context settings |
| [CDATASection](https://dom.spec.whatwg.org/#interface-cdatasection) | interface | CDATASection |  |
| [CharacterData](https://dom.spec.whatwg.org/#interface-characterdata) | interface | CharacterData | CharacterData is an abstract interface and does not exist as node. It is used by Text, ProcessingInstruction, and Comment nodes. |
|  | attribute | data | Getter must return context object’s data. Its setter must replace data with node context object, offset 0, count context object’s length, and data new value. |
|  | attribute | length | Return context object’s length. |
|  | method | void appendData(DOMString data) | Append data |
|  | method | void insertData(unsigned long offset, DOMString data) | Insert data |
|  | method | void deleteData(unsigned long offset, unsigned long count) | Replace data to empty string |
|  | method | void replaceData(unsigned long offset, unsigned long count, DOMString data) | Replace data |
| [ChildNode](https://dom.spec.whatwg.org/#childnode) | interface | ChildNode | Mixin implemented by `Element`, `CharacterData`, and `DocumentType`. |
|  | method | void remove() | Removes the node from its parent's children list. |
|  | method | void before((Node or DOMString)... nodes) | Inserts *nodes* in the parent just before this node, replacing strings with Text nodes. |
|  | method | void after((Node or DOMString)... nodes) | Inserts *nodes* in the parent just after this node. |
|  | method | void replaceWith((Node or DOMString)... nodes) | Replaces this node in its parent with *nodes*. |
| [Comment](https://dom.spec.whatwg.org/#interface-comment) | interface | Comment | The Comment interface represents textual notations within markup; although it is generally not visually shown, such comments are available to be read in the source view |
| | constructor | Comment(optional DOMString data = "") | Returns a Comment object with the parameter as its textual content. |
| [CSSRule](https://drafts.csswg.org/cssom/#the-cssrule-interface) | interface | CSSRule | The CSSRule interface represents an abstract, base CSS style rule. Each distinct CSS style rule type is represented by a distinct interface that inherits from this interface. |
|  | constant | STYLE_RULE = 1 |  |
|  | constant | CHARSET_RULE = 2 |  |
|  | constant | IMPORT_RULE = 3 |  |
|  | constant | MEDIA_RULE = 4 |  |
|  | constant | FONT_FACE_RULE = 5 |  |
|  | constant | PAGE_RULE = 6 |  |
|  | constant | KEYFRAMES_RULE = 7 |  |
|  | constant | KEYFRAME_RULE = 8 |  |
|  | constant | MARGIN_RULE = 9 |  |
|  | constant | NAMESPACE_RULE = 10 |  |
|  | constant | COUNTER_STYLE_RULE = 11 |  |
|  | constant | SUPPORTS_RULE = 12 |  |
|  | constant | DOCUMENT_RULE = 13 |  |
|  | constant | FONT_FEATURE_VALUES_RULE = 14 |  |
|  | constant | VIEWPORT_RULE = 15 |  |
|  | constant | REGION_STYLE_RULE = 16 |  |
|  | attribute | type | One of the Type constants indicating the type of CSS rule. |
|  | attribute | cssText | Returns a serialization of the CSS rule. |
|  | attribute | parentRule | Returns the parent CSS rule. |
|  | attribute | parentStyleSheet | Returns the parent CSS style sheet. |
| [CSSStyleDeclaration](https://dev.w3.org/csswg/cssom/#the-cssstyledeclaration-interface) | interface | CSSStyleDeclaration | The CSSStyleDeclaration interface represents a CSS declaration block, including its underlying state, where this underlying state depends upon the source of the CSSStyleDeclaration instance. |
|  | attribute | cssText | Returns the result of serializing the declarations, or sets cssText attribute if after parsing the given value, the return value is not null. |
|  | attribute | length | Returns the number of CSS declarations in the declarations. |
|  | method | getter DOMString item(unsigned long index) | Returns the property name of the CSS declaration at position index. |
|  | method | DOMString getPropertyValue(DOMString property) | Returns the property value |
|  | method | void setProperty(DOMString property, [TreatNullAs=EmptyString] DOMString value, [TreatNullAs=EmptyString] optional DOMString priority = "") | Sets the property |
|  | attribute | parentRule | Returns the parent CSS rule. |
|  | attribute | cssFloat | Returns the result of invoking getPropertyValue() with float as argument. |
| [CSSStyleRule](https://dev.w3.org/csswg/cssom/#the-cssstylerule-interface) | interface | CSSStyleRule | Represents a style rule. |
|  | attribute | selectorText | Returns the result of serializing the associated group of selectors. (Note: We will support result separated by ',' for a while.)|
|  | attribute | style | Returns a CSSStyleDeclaration object for the style rule. |
| [CSSImportRule](https://drafts.csswg.org/cssom/#the-cssimportrule-interface) | interface | CSSImportRule | Represents an @import at-rule. |
|  | attribute | href | Returns the URL specified by the @import at-rule. |
|  | attribute | media | Returns the value of the media attribute of the associated CSS style sheet. |
|  | attribute | styleSheet | Returns a CSS style sheet downloaded by @import at-rule. |
|  | attribute | layerName | Returns the layer name of the at-rule, an empty string for an anonymous layer, or null when the rule has no layer. |
| [CSSGroupingRule](https://drafts.csswg.org/cssom/#the-cssgroupingrule-interface) | interface | CSSGroupingRule | Represents an at-rule that contains other rules nested inside itself. |
|  | attribute | cssRules | Returns a CSSRuleList object for the child CSS rules. |
|  | method | unsigned long insertRule(CSSOMString rule, optional unsigned long index = 0) | Returns the result of invoking insert a CSS rule rule into the child CSS rules at index. |
|  | method | void deleteRule(unsigned long index) | Removes a CSS rule from the child CSS rules at index. |
| [CSSConditionRule](https://drafts.csswg.org/css-conditional-3/#cssconditionrule) | interface | CSSConditionRule | Represents all the “conditional” at-rules, which consist of a condition and a statement block. |
|  | attribute | conditionText | Experimental. Partial support (only getter works). Returns the result of serializing the associated condition. |
| [CSSMediaRule](https://drafts.csswg.org/css-conditional-3/#cssmediarule) | interface | CSSMediaRule | Represents a @media at-rule. |
|  | attribute | media | Returns a MediaList object for the list of media queries specified with the @media at-rule.|
| [CSSFontFaceRule](https://drafts.csswg.org/css-fonts-4/#om-fontface) | interface | CSSFontFaceRule | Represents an @font-face at-rule. |
|  | attribute | style | Returns a CSSStyleDeclaration object for the descriptors of the @font-face at-rule. |
| [CSSSupportsRule](https://drafts.csswg.org/css-conditional-3/#csssupportsrule) | interface | CSSSupportsRule | Represents a @supports at-rule. |
|  | attribute | conditionText | Returns the value of conditionText on the rule. (CSSSupportsRule-specific definition for attribute on CSSConditionRule) On setting, if the given conditionText evaluates to true, the original conditionText is replaced by the given conditionText. |
| [CSSPropertyRule](https://drafts.css-houdini.org/css-properties-values-api/#the-css-property-rule-interface) | interface | CSSPropertyRule | Represents a valid @property at-rule. `type` is 0, as the spec gives it no constant. |
|  | attribute | name | Returns the custom property name the rule registers. |
|  | attribute | syntax | Returns the syntax descriptor, without its quotes. |
|  | attribute | inherits | Returns the inherits descriptor. |
|  | attribute | initialValue | Returns the initial-value descriptor, or null when the rule has none. |
| [CSSLayerBlockRule](https://drafts.csswg.org/css-cascade-5/#the-csslayerblockrule-interface) | interface | CSSLayerBlockRule | Represents an @layer block at-rule. `type` is 0, as the spec gives it no constant. |
|  | attribute | name | Returns the layer name, or an empty string for an anonymous layer. |
| [CSSLayerStatementRule](https://drafts.csswg.org/css-cascade-5/#the-csslayerstatementrule-interface) | interface | CSSLayerStatementRule | Represents an @layer statement at-rule. `type` is 0, as the spec gives it no constant. |
|  | attribute | nameList | Returns the layer names the rule declares. |
| [CSSContainerRule](https://drafts.csswg.org/css-conditional-5/#the-csscontainerrule-interface) | interface | CSSContainerRule | Represents an @container at-rule. `type` is 0, as the spec gives it no constant. |
|  | attribute | containerName | Returns the container name of the rule's only condition, or an empty string. |
|  | attribute | containerQuery | Returns the query of the rule's only condition, or an empty string. |
|  | attribute | conditions | Returns the container name and the query of each condition. |
| [CSSKeyframesRule](https://drafts.csswg.org/css-animations/#interface-csskeyframesrule) | interface | CSSKeyframesRule | Represents a complete set of keyframes for a single animation. |
|  | attribute | name | Returns the name of the keyframes, used by the animation-name property. |
|  | attribute | cssRules | Gives access to the keyframes in the list. |
|  | method | void appendRule(CSSOMString rule) | Appends the passed CSSKeyframeRule at the end of the keyframes rule. |
|  | method | void deleteRule(CSSOMString select) | Deletes the last declared CSSKeyframeRule matching the specified keyframe selector. If no matching rule exists, the method does nothing. |
|  | method | CSSKeyframeRule? findRule(CSSOMString select) | Returns the last declared CSSKeyframeRule matching the specified keyframe selector. If no matching rule exists, the method does nothing. |
| [CSSKeyframeRule](https://drafts.csswg.org/css-animations/#interface-csskeyframerule) | interface | CSSKeyframeRule | Represents the style rule for a single key. |
|  | attribute | keyText | Represents the keyframe selector as a comma-separated list of percentage values. |
|  | attribute | style | Return a CSSStyleDeclaration object for the keyframe rule |
| [CSSStyleSheet](https://drafts.csswg.org/cssom/#the-cssstylesheet-interface) | interface | CSSStyleSheet | Represents a CSS style sheet. |
| | attribute | ownerRule | If this style sheet is imported into the document using an @import rule, the ownerRule property will return that CSSImportRule, otherwise it returns null. |
| | attribute | cssRules | Returns a live CSSRuleList, listing the CSSRule objects in the style sheet. |
| | attribute | rules | Non-standard. Synonym for cssRules. |
| | method | unsigned long insertRule(CSSOMString rule, optional unsigned long index = 0) | Inserts a new rule at the specified position in the style sheet, given the textual representation of the rule. |
| | method | void deleteRule(unsigned long index) | Deletes a rule at the specified position from the style sheet. |
| [FontFace](https://drafts.csswg.org/css-font-loading/#fontface-interface) | interface | FontFace | `new FontFace(family, source, descriptors)` takes a CSS `src` string (not `BinaryData`); of the descriptors only `style`, `weight`, and `unicodeRange` are honored, and one that does not parse is ignored; the family argument is not validated as a `<family-name>`. Exposes read-only `family`, `status`, `load()`, and `loaded`; the other descriptor attributes are not supported. |
| [FontFaceSet](https://drafts.csswg.org/css-font-loading/#fontfaceset-interface) | interface | FontFaceSet | An EventTarget representing the set of fonts available to a Document. Window only. Tracks the document's `@font-face` fonts. `load()` requests matching CSS-connected faces and resolves with those faces. `add()`, `delete()`, and `clear()` manage script-created faces, which take part in font matching while in the set; `load()` does not match them. The setlike members (`size`, `has()`, `entries()`, `keys()`, `values()`, `forEach()`, and `@@iterator`) cover both kinds, those of the rules first; an iteration goes over the faces that the set had when it started. |
| | attribute | status | Returns the loading status ("loading" or "loaded"). |
| | attribute | ready | Returns a Promise that fulfills when font loading completes. |
| | method | boolean check(DOMString font, optional DOMString text = " ") | Returns false if a web font of a listed family is still loading. Throws `SyntaxError` for an unparsable font. Style/weight matching and `text` (unicode-range) are ignored. |
| | attribute | onloading | Event handler for loading event. |
| | attribute | onloadingdone | Event handler for loadingdone event. Fired as a plain `Event` (no `fontfaces`). |
| | attribute | onloadingerror | Event handler for loadingerror event. Fired as a plain `Event` (no `fontfaces`) after `loadingdone` when a font failed to load. |
| [CSSRuleList](https://drafts.csswg.org/cssom/#the-cssrulelist-interface) | interface | CSSRuleList | Represents an ordered collection of CSS style rules. |
| | method | getter CSSRule? item(unsigned long index) | Returns the indexth CSSRule object in the collection. |
| | attribute | length | Returns the number of CSSRule objects represented by the collection. |
| [Document](https://www.w3.org/TR/dom/#interface-document) | interface | Document | Also refer to Document [1](https://drafts.csswg.org/cssom/#extensions-to-the-document-interface), [2](https://www.w3.org/TR/dom/#interface-nonelementparentnode) and [3](https://www.w3.org/TR/dom/#parentnode)   |
|  | attribute | documentURI | Returns document's URL. |
|  | attribute | URL | Returns document's URL (legacy alias of `documentURI`). |
|  | attribute | domain | Gets/sets the document's effective domain. (Sets only — same-origin checks are not enforced in LWE.) |
|  | attribute | referrer | Returns the URL of the Document from which the user navigated to this one, unless it was blocked or there was no such document, in which case it returns the empty string. |
|  | attribute | origin | Returns document's origin. |
|  | attribute | compatMode | Returns the string "CSS1Compat". |
|  | attribute | charset | Returns document's encoding type ""UTF8"". |
|  | attribute | inputEncoding | Returns document's encoding (alias of `characterSet`; legacy). |
|  | attribute | characterSet | Returns document's encoding type ""UTF8"". |
|  | attribute | contentType | Returns document's content type. |
|  | attribute | doctype | Returns the doctype or null if there is none. |
|  | attribute | implementation | Returns the DOMImplementation object associated with the document. |
|  | attribute | documentElement | Returns the document element. |
|  | attribute | title | Returns the title of document. |
|  | attribute | dir | Returns the dir attribute of html element. |
|  | attribute | currentScript | Returns HTMLScriptElement, or SVGScriptElement, that is currently executing |
|  | attribute | readyState | Returns loading state of the document |
|  | attribute | onreadystatechange | Event handler related with document's readyState |
|  | method | HTMLCollection getElementsByTagName(DOMString qualifiedName) | If localName is "\*" returns an HTMLCollection of all descendant elements.Otherwise, returns an HTMLCollection of all descendant elements whose local name is localName. |
|  | method | HTMLCollection getElementsByTagNameNS(DOMString namespace, DOMString localName) | Returns a HTMLCollection of all descendant elements whose namespace is namespace and local name is localName. |
|  | method | NodeList getElementsByName(DOMString name) | returns an NodeList of all descendant elements whose name is name. |
|  | method | HTMLCollection getElementsByClassName(DOMString classNames) | Returns an HTMLCollection of the elements in the object on which the method was invoked (a document or an element) that have all the classes given by classes. |
|  | method | Element createElement(DOMString localName) | Returns an element in the HTML namespace with localName as local name. |
|  | method | Element createElementNS(DOMString namespace, DOMString localName) | Returns an element with namespace namespace. Its namespace prefix will be everything before ":" (U+003E) in qualifiedName or null. Its local name will be everything after ":" (U+003E) in qualifiedName or qualifiedName. |
|  | method | DocumentFragment createDocumentFragment() | Returns a new DocumentFragment node with its node document set to the context object. |
|  | method | Text createTextNode(DOMString data) | Returns a Text node whose data is data. |
|  | method | Comment createComment(DOMString data) | Returns a Comment node whose data is data. |
| [Document](https://dom.spec.whatwg.org/#interface-document) | method | CDATASection createCDATASection(DOMString data) | Returns a CDATASection node whose data is data. |
|  | method | ProcessingInstruction createProcessingInstruction(DOMString target, DOMString data) | Return a new ProcessingInstruction node, with target set to target, data set to data |
|  | method | Attr createAttribute(DOMString localName) | Return a new attribute whose local name is localName and node document is context object. |
|  | method | Attr createAttributeNS(DOMString? namespace, DOMString qualifiedName) | Creates an attribute of the given qualified name and namespace URI. |
|  | method | Document open( [ type [, replace ] ] ) | Causes the Document to be replaced in-place |
|  | method | void close() | Closes the input stream that was opened by the document.open() method |
|  | method | void write(text...) | In general, adds the given string(s) to the Document's input stream. |
|  | method | void writeln(text...) | Adds the given string(s) to the Document's input stream, followed by a newline character |
|  | method | Node importNode(Node node, optional boolean deep = false) | Creates a new copy of the specified Node or DocumentFragment from another document. |
|  | method | Node adoptNode(Node node) | Moves node from another document and returns it. |
|  | method | Event createEvent(DOMString type) | Returns a new Event object whose type is `type` (e.g. `"Event"`, `"CustomEvent"`). |
|  | method | Range createRange() | Returns a new live `Range` whose start and end are `(this, 0)`. |
|  | method | NodeIterator createNodeIterator(Node root, optional unsigned long whatToShow = 0xFFFFFFFF, optional any filter = null) | Returns a new `NodeIterator` rooted at `root`. **Iteration is not actually wired up — `nextNode()` returns null immediately.** Use `createTreeWalker` instead. |
|  | method | TreeWalker createTreeWalker(Node root, optional unsigned long whatToShow = 0xFFFFFFFF, optional any filter = null) | Returns a new `TreeWalker` rooted at `root`. Fully functional. |
|  | method | boolean hasFocus() | Returns whether the document has focus. |
| [Document](https://html.spec.whatwg.org/multipage/dom.html#the-document-object) | attribute | location | Return this Document object's relevant global object's Location object |
|  | attribute | body | Returns body element or null if not exists |
|  | attribute | head | Returns head element or null if not exists |
|  | attribute | all | Returns the same live, callable HTMLAllCollection for the document. Supports indexed and named lookup, length, item(), and namedItem(). Indexed and named properties are inherited from the generated collection wrapper. It is falsy, reports `"undefined"` for `typeof`, and compares loosely equal to `null` and `undefined`. |
|  | attribute | images | Returns an HTMLCollection rooted at the Document node, whose filter matches only img elements |
|  | attribute | forms | Returns an HTMLCollection rooted at the Document node, whose filter matches only form elements |
|  | attribute | scripts | Returns an HTMLCollection rooted at the Document node, whose filter matches only script elements |
|  | attribute | links | Returns an HTMLCollection of all `a` and `area` elements with an `href` attribute. |
|  | attribute | anchors | Returns an HTMLCollection of all `a` elements with a `name` attribute. |
|  | attribute | defaultView | Returns this Document's browsing context's WindowProxy object, if this Document has an associated browsing context, or null otherwise |
|  | attribute | activeElement | Returns the currently focused element. |
|  | attribute | designMode | Returns "on" if the document is editable, and "off" if it isn't. Can be set, to change the document's current state. This focuses the document and resets the selection in that document. |
|  | attribute | cookie | Represents the cookies of the resource identified by the document's URL. |
|  | misc | **Unsupported in LWE** (`[Unimplemented]` in IDL — these return `undefined` at runtime) | `lastModified`, `embeds`, `plugins`, `applets`, `all`, `caretPositionFromPoint`, `execCommand`, `queryCommandEnabled`, `queryCommandIndeterm`, `queryCommandState`, `queryCommandSupported`, `queryCommandValue`. |
| [Document](https://drafts.csswg.org/cssom-view/#extensions-to-the-document-interface) | method | Element? elementFromPoint(double x, double y); | If there is a layout box in the viewport that would be a target for hit testing at coordinates x,y, return the associated element. If the document has a root element, returns the root element. Otherwise returns null |
|  | method | sequence<Element> elementsFromPoint(double x, double y); | Returns every element with a box under the point, topmost first, ending with the root element. Empty outside the viewport or for a document that is not rendered. Shares `elementFromPoint`'s hit-testing limits: table rows and row groups are listed, and SVG shapes, shadow-tree retargeting, inline boxes without text and vertical writing modes are not handled. |
| | attribute | scrollingElement | Returns a reference to the Element that scrolls the document. |
| [Document](https://drafts.csswg.org/cssom/#extensions-to-the-document-interface) | attribute | styleSheets | Returns a StyleSheetList collection representing the document CSS style sheets. |
| [Document](https://drafts.csswg.org/css-font-loading/#dom-fontfacesource-fonts) | attribute | fonts | Returns the FontFaceSet for that document. |
| [Document](https://www.w3.org/TR/page-visibility/#sec-document-interface) | attribute | hidden | Returns true if the Document contained by the top level browsing context (root window in the browser's viewport) is not visible at all. |
| | attribute | visibilityState | Returns one of the following strings: "hidden", or "visible" |
| [Document](https://fullscreen.spec.whatwg.org/#api) | attribute | fullscreenElement | Returns the element currently displayed fullscreen, or null. `webkitFullscreenElement` is an alias. |
| | attribute | fullscreenEnabled | Returns whether fullscreen is available. `webkitFullscreenEnabled` is an alias. False in a document that is not fully active, or in an iframe whose document is cross-origin with an ancestor's unless the iframe has `allowfullscreen` or `allow="fullscreen"`. Always true (when fully active) if the embedder sets `WebSecurityMode::Disable` (`--disable-web-security` in the shells). |
| | method | void exitFullscreen() | Exits fullscreen. `webkitExitFullscreen()` is an alias. |
| Document (non-standard) | method | (HTMLCollection or Node or null) document._nodeName_ | Returns elements of type a, applet, area, embed, form, frameset, img, or object with name="_nodeName_". Returns an element if there is only one such element. |
| [VisibilityChange Event](https://www.w3.org/TR/page-visibility/#sec-visibilitychange-event) | Event Handler | visibilitychange | Fire when the content of a tab has become visible or has been hidden. |
| [DocumentFragment](https://dom.spec.whatwg.org/#interface-documentfragment) | interface | DocumentFragment | A minimal node container; siblings inserted into the live tree via `appendChild` are moved out of the fragment. The `DocumentFragment()` constructor is **not** implemented — calling `new DocumentFragment()` throws `TypeError: Illegal constructor`; use `document.createDocumentFragment()` instead. Implements `NonElementParentNode` + `ParentNode` (so `getElementById`, `children`, `firstElementChild`, `lastElementChild`, `childElementCount`, `prepend`, `append`, `replaceChildren`, `querySelector`, `querySelectorAll`). |
| [DocumentType](https://dom.spec.whatwg.org/#documenttype) | interface | DocumentType | Document type |
|  | attribute | name | Return the context object’s name. |
|  | attribute | publicId | Return the context object’s public ID. |
|  | attribute | systemId | Return the context object’s system ID. |
| [DOMStringList](https://html.spec.whatwg.org/#domstringlist) | interface | DOMStringList | |
|  | attribute | length | Returns the number of strings in strings. |
|  | method | DOMString? item(unsigned long index) | Returns the string with index index from strings. |
|  | method | contain | Returns true if strings contains string, and false otherwise. |
| [DOMException](https://heycam.github.io/webidl/#idl-exceptions) | interface | DOMException |  |
|  | attribute | code | Exception code |
|  | attribute | name | optional exception name |
|  | attribute | message | optional exception message |
|  | constant | INDEX_SIZE_ERR = 1 | Deprecated. Use RangeError instead. |
|  | constant | HIERARCHY_REQUEST_ERR = 3 | The operation would yield an incorrect node tree. |
|  | constant | WRONG_DOCUMENT_ERR = 4 | The object is in the wrong document. |
|  | constant | INVALID_CHARACTER_ERR = 5 | The string contains invalid characters. |
|  | constant | NO_MODIFICATION_ALLOWED_ERR = 7 | The object can not be modified. |
|  | constant | NOT_FOUND_ERR = 8 | The object can not be found here. |
|  | constant | NOT_SUPPORTED_ERR = 9 | The operation is not supported. |
|  | constant | INUSE_ATTRIBUTE_ERR = 10 | The attribute is in use. |
|  | constant | INVALID_STATE_ERR = 11 | The object is in an invalid state. |
|  | constant | SYNTAX_ERR = 12 | The string did not match the expected pattern. |
|  | constant | INVALID_MODIFICATION_ERR = 13 | The object can not be modified in this way. |
|  | constant | NAMESPACE_ERR = 14 | The operation is not allowed by Namespaces in XML.  |
|  | constant | INVALID_ACCESS_ERR = 15 | Deprecated. Use TypeError for invalid arguments, "NotSupportedError" DOMException for unsupported operations, and "NotAllowedError" DOMException for denied requests instead. |
|  | constant | SECURITY_ERR = 18 | The operation is insecure. |
|  | constant | NETWORK_ERR = 19 | A network error occurred. |
|  | constant | ABORT_ERR = 20 | The operation was aborted. |
|  | constant | URL_MISMATCH_ERR = 21 | The quota has been exceeded.The given URL does not match another URL. |
|  | constant | QUOTA_EXCEEDED_ERR = 22 | The quota has been exceeded. |
|  | constant | TIMEOUT_ERR = 23 | The operation timed out. |
|  | constant | INVALID_NODE_TYPE_ERR = 24 | The supplied node is incorrect or has an incorrect ancestor for this operation. |
|  | constant | DATA_CLONE_ERR = 25 | The object can not be cloned. |
| [QuotaExceededError](https://webidl.spec.whatwg.org/#quotaexceedederror) | interface | QuotaExceededError : DOMException | The name is "QuotaExceededError" and the code is 22. |
|  | constructor | QuotaExceededError(optional DOMString message = "", optional QuotaExceededErrorOptions options = {}) | Throws a RangeError when quota or requested is negative, or when requested is greater than quota. |
|  | attribute | quota | The quota from the options, or null. |
|  | attribute | requested | The requested amount from the options, or null. |
| [DOMParser](https://w3c.github.io/DOM-Parsing/#the-domparser-interface) | interface | DOMParser | DOMParser can parse XML or HTML source stored in a string into a DOM Document.  |
|  | constructor | DOMParser() | Create a new DOMParser |
|  | enum | SupportedType | "text/html", "text/xml", "application/xml", "application/xhtml+xml", "image/svg+xml" |
|  | method | Document parseFromString(DOMString str, SupportedType type) | Parse str using a parser that matches type's supported MIME types. |
| [XMLSerializer](https://w3c.github.io/DOM-Parsing/#the-xmlserializer-interface) | interface | XMLSerializer | Serializes a DOM tree into an XML string. |
|  | constructor | XMLSerializer() | Creates a new `XMLSerializer`. |
|  | method | DOMString serializeToString(Node root) | Serializes `root` into an XML string following the XML serialization algorithm. |
| [DOMPoint](https://drafts.fxtf.org/geometry/#DOMPoint) | interface | DOMPoint |  |
|  | constructor | DOMPoint(optional unrestricted double x = 0, optional unrestricted double y = 0, optional unrestricted double z = 0, optional unrestricted double w = 1) | Creates a new DOMPoint object. |
|  | attribute | x | Return the x coordinate value of the object it was invoked on. |
|  | attribute | y | Return the y coordinate value of the object it was invoked on. |
|  | attribute | z | Return the z coordinate value of the object it was invoked on. |
|  | attribute | w | Return the w perspective value of the object it was invoked on. |
| [DOMPointInit](https://drafts.fxtf.org/geometry/#dictdef-dompointinit) | dictionary | DOMPointInit | Members `x`, `y`, `z`, `w` (all `unrestricted double`) used to initialize a `DOMPoint`/`DOMPointReadOnly`. |
|  [DOMPointReadOnly](https://drafts.fxtf.org/geometry/#dompointreadonly)  |  attribute  |  x  |  Return  x coordinate value of the object  |
|    |  attribute  |  y  |  Return y coordinate value of the object  |
|    |  attribute  |  z  |  Return z coordinate value of the object  |
|    |  attribute  |  w  |  Return w perspective value of the object  |
| [DOMQuad](https://drafts.fxtf.org/geometry/#DOMQuad) | interface | DOMQuad | Objects implementing the DOMQuad interface represents a quadrilateral. |
| | constructor | DOMQuad(optional DOMPointInit p1, optional DOMPointInit p2, optional DOMPointInit p3, optional DOMPointInit p4) | |
|  | attribute | p1 | Return a DOMPoint that represents p1 of the quadrilateral |
|  | attribute | p2 | Return a DOMPoint that represents p2 of the quadrilateral |
|  | attribute | p3 | Return a DOMPoint that represents p3 of the quadrilateral |
|  | attribute | p4 | Return a DOMPoint that represents p4 of the quadrilateral |
|  | method | DOMRect getBounds() | Return bounds |
|  [DOMRect](https://drafts.fxtf.org/geometry/#domrect) | interface | DOMRect | Represents a rectangle. |
|    |  attribute  |  x  |  Return x coordinate value of the object   |
|    |  attribute  |  y  |  Return y coordinate value of the object   |
|    |  attribute  |  width  |  Return width dimension value of the object  |
|    |  attribute  |  height  |  Return height dimension value of the object  |
| [DOMRectList](https://dxr.mozilla.org/mozilla-central/source/dom/webidl/DOMRectList.webidl) | interface | DOMRectList | The DOMRectList objects are collections of DOMRects. DOMRectList must be supported for legacy reasons. New interfaces must not use DOMRectList and may use Sequences instead. |
|  | attribute | length | Returns the total number of DOMRect objects associated with the object. |
|  | method | DOMRect? item(unsigned long index) | Returns the DOMRect with the index number. |
|  [DOMRectReadOnly](https://drafts.fxtf.org/geometry/#domrectreadonly)  | interface | DOMRectReadOnly | Specifies the standard properties used by DOMRect to define a rectangle. |
|    |  attribute  |  x  |  Return x coordinate value of the object   |
|    |  attribute  |  y  |  Return y coordinate value of the object   |
|    |  attribute  |  width  |  Return width dimension value of the object  |
|    |  attribute  |  height  |  Return height dimension value of the object  |
|    |  attribute  |  top  |  Return min(y coordinate, y coordinate + height dimension) of the object  |
|    |  attribute  |  right  |  Return max(x coordinate, x coordinate + width dimension) of the object  |
|    |  attribute  |  bottom  |  Return max(y coordinate, y coordinate + height dimension) of the object  |
|    |  attribute  |  left  |  Return min(x coordinate, x coordinate + width dimension) of the object  |
| [DOMMatrixReadOnly](https://drafts.fxtf.org/geometry/#dommatrixreadonly) | interface | DOMMatrixReadOnly | Represents the read-only base of a 4×4 matrix. `DOMMatrix` inherits all members. |
|  | static method | DOMMatrixReadOnly fromMatrix(optional DOMMatrixInit other) | Creates a new DOMMatrixReadOnly from a DOMMatrixInit dictionary. |
|  | static method | DOMMatrixReadOnly fromFloat32Array(Float32Array array32) | Creates a new DOMMatrixReadOnly from a Float32Array. |
|  | static method | DOMMatrixReadOnly fromFloat64Array(Float64Array array64) | Creates a new DOMMatrixReadOnly from a Float64Array. |
|  | attribute | a, b, c, d, e, f | 2D matrix aliases for m11, m12, m21, m22, m41, m42. |
|  | attribute | m11–m44 | The 16 elements of the 4×4 matrix (read-only). |
|  | attribute | is2D | Whether the matrix can be represented in 2D. |
|  | attribute | isIdentity | Whether the matrix is the identity matrix. |
|  | method | DOMMatrix translate / scale / scaleNonUniform / scale3d / rotate / rotateFromVector / rotateAxisAngle / skewX / skewY / multiply / flipX / flipY / inverse | Immutable transform methods returning new DOMMatrix. |
|  | method | Float32Array toFloat32Array() / Float64Array toFloat64Array() | Serializes the matrix to a typed array. |
|  | method | **`transformPoint(optional DOMPointInit)` is `[Unimplemented]`** | Would return a DOMPoint transformed by this matrix. |
|  | method | **`toJSON()` is `[Unimplemented]`** | Would return a JSON-serializable object. |
|  | stringifier | | Returns the matrix as a `matrix(…)` or `matrix3d(…)` string. |
| [DOMMatrix](https://drafts.fxtf.org/geometry/#DOMMatrix) | interface | DOMMatrix | Mutable 4×4 matrix; inherits DOMMatrixReadOnly. `LegacyWindowAlias`: `SVGMatrix`, `WebKitCSSMatrix`. |
|  | constructor | DOMMatrix(optional (DOMString or sequence\<unrestricted double\>) init) | Creates a matrix from a transform string or array of 6/16 numbers. |
|  | static method | DOMMatrix fromMatrix / fromFloat32Array / fromFloat64Array | Factory methods (mutable variants). |
|  | attribute | a–f, m11–m44 (inherit, mutable) | Same elements as DOMMatrixReadOnly but writable. |
|  | method | DOMMatrix multiplySelf / preMultiplySelf / translateSelf / scaleSelf / scale3dSelf / skewXSelf / skewYSelf / invertSelf | Mutable transform methods (modify in place, return self). |
|  | method | **`rotateSelf` is `[Unimplemented]`** | Would apply a rotation to the matrix in place. |
|  | method | **`rotateFromVectorSelf` is `[Unimplemented]`** | Would apply a rotation from a vector in place. |
|  | method | **`rotateAxisAngleSelf` is `[Unimplemented]`** | Would apply a rotation around an arbitrary axis in place. |
|  | method | **`setMatrixValue(DOMString transformList)` is `[Unimplemented]`** | Would replace the matrix from a CSS transform string. |

|  [DOMTokenList](https://dom.spec.whatwg.org/#interface-domtokenlist)  |  attribute  |  length  |  Returns the number of tokens. |
|    | method | DOMString? item(unsigned long index) (or tokenlist[index])  |  Returns the token with the index index number. |
|    | method | boolean contains(DOMString token)  |  Returns true if token is present, and false otherwise. |
|    | method | void add(DOMString... tokens)  |  Adds all arguments passed, except those already present. |
|    | method | void remove(DOMString... tokens)  |  Removes arguments passed, if they are present. |
|    | method | boolean toggle(DOMString token, optional boolean force = false)  |  If force is not specified, "toggles" token, removing it if it is present and adding it if it is not. If force is true, adds token (same as add()). If force is false, removes token (same as remove()). |
|    | method | boolean replace(DOMString token, DOMString newToken)  |  Replaces an existing token with a new token. |
|    | method | boolean supports(DOMString token)  |  Returns true if a given token is in the associated attribute's supported tokens. |
|    | attibute | value | Represents The value of the list as a DOMString. |
|  [DOMImplementation](https://dom.spec.whatwg.org/#domimplementation)  |  method  |  DocumentType createDocumentType(DOMString qualifiedName, DOMString publicId, DOMString systemId)  |  Returns a doctype, with the given qualifiedName, publicId, and systemId. If qualifiedName does not match the Name production, an InvalidCharacterError is thrown, and if it does not match the QName production, a NamespaceError is thrown. |
|    |  method  |    XMLDocument createDocument(DOMString? namespace, [TreatNullAs=EmptyString] DOMString qualifiedName, optional DocumentType? doctype = null)  |  Returns an XMLDocument, with a document element whose local name is qualifiedName and whose namespace is namespace (unless qualifiedName is the empty string), and with doctype, if it is given, as its doctype. |
|    |  method  |  Document createHTMLDocument(optional DOMString title);  |  Returns a document, with a basic tree already constructed including a title element, unless the title argument is omitted. |
|    |  method  |  boolean hasFeature(); |  useless; always returns true |
| [Element](https://dom.spec.whatwg.org/#interface-element) | interface | Element | Element nodes are simply known as elements. |
|  | attribute | prefix | Return the context object’s namespace prefix. |
|  | attribute | namespaceURI | Return the context object’s namespace. |
|  | attribute | localName | Return the value of the attribute in element's attribute list whose namespace is namespace and local name is localName, if it has one, and null otherwise. |
|  | attribute | tagName | If namespace prefix is not null, returns the concatenation of namespace prefix, ":", and local name. Otherwise it returns the local name. |
|  | attribute | id | Reflects the "id" content attribute. |
|  | attribute | className | Reflects the "class" content attribute. |
|  | attribute | classList | Returns the associated DOMTokenList object representing the context object's classes. |
|  | attribute | attributes | Returns a NamedNodeMap. |
|  | method | DOMString? getAttribute(DOMString qualifiedName) | Returns the value of the first attribute in the context object's attribute list whose name is *qualifiedName*, or null otherwise. |
|  | method | DOMString? getAttributeNS(DOMString? namespace, DOMString localName) | Returns the value of the first attribute in the context object's attribute list whose name is *localName* and namespace is *namespace*, or null otherwise. |
|  | method | void setAttribute(DOMString qualifiedName, DOMString value) | Changes the attribute from context object whose name is *qualifiedName* to *value*. |
|  | method | void setAttributeNS(DOMString? namespace, DOMString localName, DOMString value) | Changes the attribute from context object whose name is *localName* and namespace is *namespace*  to *value*. |
|  | method | void removeAttribute(DOMString qualifiedName) | Removes the first attribute from the context object whose name is *qualifiedName*, if exists. |
|  | method | void removeAttributeNS(DOMString? namespace, DOMString localName) | Removes the first attribute from the context object whose name is *localName* and namespace is *namespace*, if exists. |
|  | method | boolean hasAttribute(DOMString qualifiedName) | Returns true if the context object has an attribute whose name is *qualifiedName*, or false otherwise. |
|  | method | boolean hasAttributeNS(DOMString? namespace, DOMString localName) | Returns true if the context object has an attribute whose name is *localName* and namespace is *namespace*, or false otherwise. |
|  | method | Attr? getAttributeNode(DOMString qualifiedName) | Returns the specified attribute of the specified element, as an Attr node. |
|  | method | Attr? getAttributeNodeNS(DOMString? namespace, DOMString localName) | Retrieves an Attr node by local name and namespace URI. |
|  | method | Attr? setAttributeNode(Attr attr) | Adds a new Attr node to the specified element. If the attribute named already exists on the element, that attribute is replaced with the new one and the replaced one is returned. |
|  | method | Attr? setAttributeNodeNS(Attr attr) | Adds a new Attr node. If an attribute with that local name and that namespace URI is already present in the element, it is replaced by the new one. |
|  | method | Attr removeAttributeNode(Attr attr) | Removes the specified attribute from the current element. |
|  | method | boolean hasAttributes() | Returns true if element has any attribute. |
|  | method | sequence&lt;DOMString&gt; getAttributeNames() | Returns sequence of Attributes's QualifiedName. |
|  | method | Element? closest(DOMString selectors) | Returns the closest ancestor of the current element (or the current element itself) which matches the selectors given in parameter. If there isn't such an ancestor, it returns null. |
|  | method | boolean matches(DOMString selectors) | Returns true if matching selectors against element’s root yields element, and false otherwise. |
|  | method | HTMLCollection getElementsByTagName(DOMString qualifiedName) | Returns the list of elements with local name localName for the context object. |
|  | method | HTMLCollection getElementsByTagNameNS(DOMString namespace, DOMString localName) | Returns a HTMLCollection of all descendant elements whose namespace is namespace and local name is localName. |
|  | method | HTMLCollection getElementsByClassName(DOMString classNames) | Returns the list of elements with class names classNames for the context object. |
|  | method | Node? insertAdjacentElement(DOMString where, Element element) | Inserts *element* into the tree at the position given by *where* (`beforebegin`/`afterbegin`/`beforeend`/`afterend`). |
|  | method | void insertAdjacentText(DOMString where, DOMString data) | Inserts a Text node at the position given by *where*. |
|  | attribute | slot | Reflects the `slot` content attribute. |
|  | method | boolean toggleAttribute(DOMString qualifiedName, optional boolean force) | Toggles the named attribute; with `force` set, conditionally adds or removes it. Returns the new presence state. |
|  | method | ShadowRoot attachShadow(ShadowRootInit init) | Creates a shadow root for the element. `ShadowRootInit` accepts `mode` (required), `delegatesFocus`, `slotAssignment`, `clonable`, and `serializable`. |
|  | attribute | shadowRoot | Returns the open shadow root attached via `attachShadow({mode:"open"})`, or `null`. |
|  | method | void setPointerCapture(long pointerId) | Sets the element as the pending pointer capture target override (no-op if disconnected). Settled on the next pointer event, dispatching `gotpointercapture` and retargeting subsequent pointer events until released or `pointerup`/`pointercancel`/disconnect. Single active pointer assumed (`pointerId` is ignored). |
|  | method | void releasePointerCapture(long pointerId) | Clears the pending pointer capture target override if it is this element; `lostpointercapture` fires when pending capture is processed. |
|  | method | boolean hasPointerCapture(long pointerId) | Returns `true` if this element is connected and currently the pending pointer capture target. |
| [Element](https://w3c.github.io/DOM-Parsing/#extensions-to-the-element-interface) | attribute | innerHTML | Return a fragment of HTML or XML that represents the element's contents.|
|| attribute | outerHTML | Return a fragment of HTML or XML that represents the element|
|| method | insertAdjacentHTML | Parses the given string text as HTML or XML and inserts the resulting nodes into the tree in the position given by the position argument |
| [ShadowRoot](https://html.spec.whatwg.org/multipage/dynamic-markup-insertion.html#dom-innerhtml) | attribute | innerHTML | Same `InnerHTML` mixin member as on `Element`, exposed on `ShadowRoot` too: builds the shadow tree from markup (parsed with the shadow host as the context element) and serializes it back. `outerHTML`/`insertAdjacentHTML` are Element-only per spec. |
| [Element](https://drafts.csswg.org/cssom-view/#extension-to-the-element-interface) | method | getClientRects | Return a collection of rectangles that indicate the bounding rectangles for each box in a client. (Note: This API is supported only in case of that display property is `BLOCK`.)|
|  | method | getBoundingClientRect | Return the size of an element and its position relative to the viewport. (Note: This API is supported only in case of that display property is `BLOCK`.)|
|  | attribute | clientTop | Return the width of the top border of an element in pixels. |
|  | attribute | clientLeft | Return the width of the left border of an element in pixels. |
|  | attribute | clientWidth | Return zero for elements with no CSS or inline layout boxes, otherwise the inner width of an element in pixels. |
|  | attribute | clientHeight | Return zero for elements with no CSS or inline layout boxes, otherwise the inner height of an element in pixels. |
|  | attribute | scrollLeft | gets or sets the number of pixels that an element's content is scrolled to the left |
|  | attribute | scrollTop | gets or sets the number of pixels that an element's content is scrolled to the top |
|  | attribute | scrollWidth | returns either the width in pixels of the content of an element or the width of the element itself, whichever is greater |
|  | attribute | scrollHeight | returns either the height in pixels of the content of an element or the height of the element itself, whichever is greater |
|  | method | scrollIntoView | scrolls the element on which it's called into the visible area of the browser window. |
|  | method | scrollIntoView(bool alignToTop) | scrolls the element on which it's called into the visible area of the browser window. |
|  | method | scrollIntoView(ScrollIntoViewOptions options) | Accepts `{block, inline}` (`start`/`center`/`end`/`nearest`). |
|  | method | scroll(x, y) / scroll(ScrollToOptions) | Scrolls the element's scrolling box. |
|  | method | scrollTo(x, y) / scrollTo(ScrollToOptions) | Same as `scroll`. |
|  | method | scrollBy(x, y) / scrollBy(ScrollToOptions) | Scrolls the element's scrolling box by the given delta. |
| [EventTarget](https://dom.spec.whatwg.org/#interface-eventtarget) | interface | EventTarget | Represents the target to which an event is dispatched when something has occurred. |
| | method | void addEventListener(DOMString type, EventListener? callback, optional (AddEventListenerOptions or boolean) options = {}) | Adds the specified EventListener-compatible object to the list of event listeners for the specified event type on the EventTarget on which it's called. Options: `capture`, `once`, `passive`, `signal`. Touch and wheel listeners on Window, Document, html and body default to passive. |
| | method | void removeEventListener(DOMString type, EventListener? callback, optional (EventListenerOptions or boolean) options = {}) | Removes from the EventTarget an event listener previously registered with EventTarget.addEventListener(). Options: `capture`. |
| | method | boolean dispatchEvent(Event event) | Dispatches an Event at the specified EventTarget, invoking the affected EventListeners in the appropriate order. |
| [ElementCSSInlineStyle](https://drafts.csswg.org/cssom/#elementcssinlinestyle) | interface | ElementCSSInlineStyle | The ElementCSSInlineStyle interface provides access to inline style properties of an element. |
|  | attribute | style | Return a live CSS declaration block. |
| [HTMLAnchorElement](https://html.spec.whatwg.org/multipage/semantics.html#the-a-element) | interface | HTMLAnchorElement | The HTMLAnchorElement interface represents hyperlink elements and provides special properties and methods (beyond those of the regular HTMLElement object interface that they inherit from) for manipulating the layout and presentation of such elements. |
|  | attribute | target | Reflect the respective content attribute of the same name |
|  | attribute | rel | Is a DOMString that reflects the rel HTML attribute, specifying the relationship of the target object to the linked object. |
|  | attribute | relList | Returns a DOMTokenList that reflects the rel HTML attribute, as a list of tokens. |
|  | attribute | hreflang | Is a DOMString that reflects the hreflang HTML attribute, indicating the language of the linked resource. |
|  | attribute | type | Is a DOMString that reflects the type HTML attribute, indicating the MIME type of the linked resource. |
|  | attribute | text| Is a DOMString being a synonym for the Node.textContent property. |
|  | attribute | coord | Is a DOMString representing a comma-separated list of coordinates. |
|  | attribute | charset | Is a DOMString representing the character encoding of the linked resource. |
|  | attribute | name | Is a DOMString representing the anchor name. |
|  | attribute | rev | Is a DOMString representing that the rev HTML attribute, specifying the relationship of the link object to the target object. |
|  | attribute | shape | Is a DOMString representing the shape of the active area. |
| [HTMLAreaElement](https://html.spec.whatwg.org/multipage/image-maps.html#the-area-element) | interface | HTMLAreaElement | The area element represents either a hyperlink with some text and a corresponding area on an image map, or a dead area on an image map. |
|  | attribute | target | Reflect the target HTML attribute, indicating the browsing context in which to open the linked resource. |
|  | attribute | noHref | Indicate if the area is inactive (true) or active (false). |
|  | attribute | rel | Is a DOMString that reflects the rel HTML attribute, indicating relationships of the current document to the linked resource. |
|  | attribute | relList | Returns a DOMTokenList that reflects the rel HTML attribute, indicating relationships of the current document to the linked resource, as a list of tokens. |
|  | attribute | referrerPolicy | Reflects the referrerpolicy HTML attribute indicating which referrer to use when fetching the linked resource. |
| [HTMLHyperlinkElementUtils](https://html.spec.whatwg.org/multipage/links.html#api-for-a-and-area-elements) | interface | HTMLHyperlinkElementUtils | The HTMLHyperlinkElementUtils mixin defines utility methods and properties to work with HTMLAnchorElement and HTMLAreaElement. These utilities allow to deal with common features like URLs. |
|  | attribute | href | Return the whole URL. Also the stringifier: `toString()` returns it. |
|  | attribute | origin | Return the origin. |
|  | attribute | protocol | Return the whole protocol. |
|  | attribute | host | Return the whole host. |
|  | attribute | hostname | Return the hostname. |
|  | attribute | port | Return the port. |
|  | attribute | username | Return the username. |
|  | attribute | password | Return the password. |
|  | attribute | search | Return the search. |
|  | attribute | hash | Return the hash. |
| [HTMLAudioElement](https://www.w3.org/TR/html5/embedded-content-0.html#the-audio-element) | interface | HTMLAudioElement | The audio element represents a sound or audio stream. (Note: Currently, elements related to multimedia are checked on Tizen 2.4 TV Product.)|
|  | constructor | Audio(optional DOMString src="") | |
| [HTMLBodyElement](https://html.spec.whatwg.org/multipage/semantics.html#the-body-element) | interface | HTMLBodyElement | The body element represents the main content of the document. |
|  | attribute | onblur | Is an EventHandler for Window representing the code to be called when the blur event is raised. |
|  | attribute | onerror | Is an OnErrorEventHandler for Window representing the code to be called when the error event is raised. |
|  | attribute | onfocus | Is an EventHandler for Window representing the code to be called when the focus event is raised. |
|  | attribute | onload | Fired at the Window when the document has finished loading; fired at an element containing a resource (e.g. img, embed) when its resource has finished loading |
|  | attribute | onresize | Is an EventHandler for Window representing the code to be called when the resize event is raised. |
|  | attribute | bgColor | Is a DOMString that represents the background color for the document. |
|  | attribute | background | Is a DOMString that represents the description of the location of the background image resource. |
|  | attribute | text | Is a DOMString that represents the foreground color of text. |
|  | attribute | fgColor | Obsolete DOMString for the document foreground (text) color. |
|  | attribute | linkColor | Obsolete DOMString for the color of unvisited hyperlinks. |
|  | attribute | vlinkColor | Obsolete DOMString for the color of visited hyperlinks. |
|  | attribute | alinkColor | Obsolete DOMString for the color of active hyperlinks. |
| [HTMLBaseElement](https://html.spec.whatwg.org/multipage/semantics.html#the-base-element) | interface | HTMLBaseElement | The base element specifies the base URL to use for all relative URLs contained within a document. |
|  | attribute | href | The base URL to be used throughout the document for relative URL addresses. |
|  | attribute | target | A name or keyword indicating the default location to display the result when hyperlinks or forms cause navigation |
| [HTMLButtonElement](https://html.spec.whatwg.org/#the-button-element) | interface | HTMLButtonElement | The button element represents a button labeled by its contents. |
|  | attribute | disabled | Returns whether the button is disabled. |
|  | attribute | form | Returns the element's form element, if any, or null otherwise. |
|  | attribute | formAction | Specifies the URL of the file that will process the input control when the form is submitted. |
|  | attribute | formEnctype | Specifies how the form-data should be encoded when submitting it to the server. |
|  | attribute | formMethod | Defines the HTTP method for sending data to the action URL. |
|  | attribute | name | Returns the name of the input element. |
|  | attribute | type | Returns the type of the input element. |
|  | attribute | value | Returns the value of the input element. |
|  | attribute | labels | Is a NodeList that represents a list of label elements that are labels for this button. |
| [HTMLBRElement](https://html.spec.whatwg.org/multipage/semantics.html#the-br-element) | interface | HTMLBRElement | The br element represents a line break. |
| [HTMLCanvasElement](https://html.spec.whatwg.org/#the-canvas-element) | interface | HTMLCanvasElement | The canvas element provides scripts with a resolution-dependent bitmap canvas, which can be used for rendering graphs, game graphics, art, or other visual images on the fly. |
|  | attribute | width | Reflects the width HTML attribute. |
|  | attribute | height | Reflects the height HTML attribute. |
|  | method | getContext | Returns a drawing context on the canvas, or null if the context identifier is not supported. |
| [HTMLCollection](https://dom.spec.whatwg.org/#htmlcollection) | interface | HTMLCollection | A live, ordered collection of `Element` objects. Returned by `getElementsByTagName(NS)`, `getElementsByClassName`, and HTML form/`tbody`/`select` accessors. |
|  | attribute | length | Returns the number of elements in the collection. |
|  | method | Element? namedItem(DOMString name) | Returns the first element whose `id` or (for HTML form-associated elements) `name` matches. Named property access (`coll['someId']`) is equivalent. |
|  | iterable | iterable&lt;Node&gt; | Supports `for..of`, `forEach`. |
|  [HTMLCollection — legacy entry](https://dom.spec.whatwg.org/#htmlcollection)  |  attribute  |  length  |  (duplicate row preserved for legacy spec compatibility) |
|    |  method  |  Element? item(unsigned long index) (or collection[index])  |  Returns the element with index index number from the collection. The elements are sorted in tree order.  |
| [HTMLDetailsElement](https://html.spec.whatwg.org/multipage/interactive-elements.html#htmldetailselement) | interface | HTMLDetailsElement | Disclosure widget: the first summary child toggles it, and closed content is hidden inside an internal shadow tree. |
|  | attribute | open | Reflects the `open` content attribute; each change queues one coalesced `toggle` event. |
|  | attribute | name | Reflects the `name` content attribute; open details sharing a non-empty name in the same tree are mutually exclusive. |
| [HTMLDivElement](https://www.w3.org/TR/html5/grouping-content.html#the-div-element) | interface | HTMLDivElement | Offers a generic mechanism for adding structure to documents |
| [HTMLDocument](https://www.w3.org/TR/DOM-Level-2-HTML/html.html#ID-26809268) | interface | HTMLDocument | An HTMLDocument is the root of the HTML hierarchy and holds the entire content. |
| [HTMLElement](https://html.spec.whatwg.org/multipage/dom.html#htmlelement) | interface | HTMLElement |  |
|  | attribute | dir | Returns the dir attribute specifies the element's text directionality |
|  | attribute | title | Reflects the "title" content attribute of HTMLElement. |
|  | attribute | lang |  Reflects the "lang" content attribute of HTMLElement. |
|  | attribute | hidden | Reflects the `hidden` boolean content attribute. The content attribute value `until-found` keeps the element box and hides its contents, like `content-visibility: hidden`. Find-in-page and fragment navigation do not reveal the contents, and `beforematch` is not fired. |
|  | attribute | innerText | Getter returns the rendered text (CSS `display`, `visibility`, `white-space`, `text-transform`; line breaks at blocks, `br`, table rows; tabs between cells); for an element that is not rendered, its descendant text content. Setter replaces the children with text nodes and `br`s. |
|  | attribute | outerText | Getter as `innerText`. Setter replaces the element itself and merges the new text with adjacent text nodes; throws `NoModificationAllowedError` without a parent. |
|  | attribute | dataset | Returns a `DOMStringMap` for `data-*` attributes (kebab-case → camelCase). |
|  | mixin | ElementContentEditable | Provides `contentEditable`/`isContentEditable`. |
|  | mixin | ElementCSSInlineStyle | Provides `style` (`CSSStyleDeclaration`). |
|  | mixin | ElementAnimation | Provides `animate()`; `getAnimations()` is unimplemented. |
|  | misc | **Unsupported in LWE** (IDL `[Unimplemented]` — return `undefined`) | `translate`, `accessKey`, `accessKeyLabel`, `draggable`, `contextMenu`, `spellcheck`, `forceSpellCheck`, `nonce`, `autofocus`. |
|  | misc | **Not exposed at all** | `popover`/`togglePopover`/`showPopover`/`hidePopover`, `inert`, `enterKeyHint`, `inputMode`. The `inert` content attribute is honored: the element and its descendants cannot be focused and are left out of the CDP accessibility tree. It does not block hit testing or pointer events. |
|  | method | Promise&lt;void&gt; requestFullscreen() | Requests that the element be displayed fullscreen. `webkitRequestFullscreen()`/`webkitRequestFullScreen()` are aliases of the same operation. |
|  | method | void click() | Acts as if the element was clicked. |
|  | attribute | tabIndex | Reflects the value of the "tabindex" content attribute of HTMLElement. Its default value is 0 for elements that are focusable and −1 for elements that are not focusable. |
|  | method | void focus(optional FocusOptions options) | This method sets focus on the specified element, if it can be focused. `FocusOptions` accepts `preventScroll` (default `false`) and `focusVisible`. |
|  | method | void blur() | This method removes focus from the current element. |
| [HTMLElement 2](https://drafts.csswg.org/cssom-view/#extensions-to-the-htmlelement-interface) | attribute | offsetParent | Returns a reference to the object which is the closest (nearest in the containment hierarchy) positioned containing element. |
| | attribute | offsetTop | Returns the distance of the current element relative to the top of the offsetParent node. |
| | attribute | offsetLeft | Returns the number of pixels that the upper left corner of the current element is offset to the left within the HTMLElement.offsetParent node. |
| | attribute | offsetWidth | Returns the border edge width of the first CSS layout box associated with the element. |
| | attribute | offsetHeight | Returns the border edge height of the first CSS layout box associated with the element. |
| [HTMLFieldSetElement](https://html.spec.whatwg.org/multipage/form-elements.html#the-fieldset-element) | interface | HTMLFieldSetElement |  represents a set of form controls optionally grouped under a common name. |
|  | attribute | form | Returns the element's form element, if any, or null otherwise. |
|  | attribute | name | Returns the element's name. |
|  | attribute | type | Returns the string "fieldset". |
|  | attribute | elements | A live HTMLCollection of listed descendants in tree order, including image buttons and form-associated custom elements. |
|  | attribute | disabled | Returns whether the form control is disabled. |
| [HTMLFontElement](https://html.spec.whatwg.org/#htmlfontelement) | interface | HTMLFontElement | The font element defines the font size, font face, and color of text. |
|  | attribute | color | This attribute sets the text color. |
|  | attribute | size | This attribute sets the size of the font. |
| [HTMLFormElement](https://html.spec.whatwg.org/#forms) | interface | HTMLFormElement | The HTMLFormElement interface provides methods to create and modify form elements. |
|  | attribute | action | Returns action attribute that specifies where to send the form-data when a form is submitted. |
|  | attribute | enctype | Returns enctype attribute that specifies how the form-data should be encoded when submitting it to the server. |
|  | attribute | encoding | Reflect the enctype content attribute. |
|  | attribute | method | Returns method attribute that specifies the HTTP method to use when sending form-data |
|  | attribute | name | Returns the name of the form. |
|  | attribute | target | Reflecting the value of the form's target HTML attribute, indicating where to display the results received from submitting the form. |
|  | attribute | elements | A live HTMLFormControlsCollection of listed controls belonging to this form, excluding image buttons. |
|  | attribute | length | A long reflecting  the number of controls in the form. |
| [HTMLFormControlsCollection](https://html.spec.whatwg.org/multipage/common-dom-interfaces.html#htmlformcontrolscollection) | method | namedItem(name) | Returns null for no match, the element for one match, or a live RadioNodeList for multiple matches by ID or name. |
| [RadioNodeList](https://html.spec.whatwg.org/multipage/common-dom-interfaces.html#radionodelist) | attribute | value | Reads the first checked radio's value or the empty string. Assigning a value selects the first matching radio. |
| [HTMLHeadElement](https://html.spec.whatwg.org/multipage/semantics.html#the-head-element) | interface | HTMLHeadElement | The head element represents a collection of metadata for the Document. |
| [HTMLHRElement](https://html.spec.whatwg.org/multipage/grouping-content.html#the-hr-element) | interface | HTMLHRElement | The hr element represents a thematic break between paragraph-level elements. |
|  | attribute | noShade | Obsolete boolean attribute; sets the rule to a solid color rather than a shaded groove. |
| [HTMLHeadingElement](https://html.spec.whatwg.org/#htmlheadingelement) | interface | HTMLHeadingElement | The h1, h2, h3, h4, h5 and h6 elements represent headings for their sections. |
|  | attribute | align | Returns the current value of the align content attribute. |
| [HTMLHtmlElement](https://html.spec.whatwg.org/multipage/semantics.html#the-html-element) | interface | HTMLHtmlElement | The html element represents the root of an HTML document. |
| [HTMLImageElement](https://html.spec.whatwg.org/multipage/embedded-content.html#the-img-element) | interface | HTMLImageElement | Represents an image. |
|  | constructor | Image(optional unsigned long width = 0, optional unsigned long height = 0) |  |
|  | attribute | src | Reflects the src HTML attribute, containing the full URL of the image including base URI. |
|  | attribute | crossOrigin | A DOMString representing the CORS setting for this image element. |
|  | attribute | width | Reflects the width HTML attribute, indicating the rendered width of the image in CSS pixels. |
|  | attribute | height | Reflects the height HTML attribute, indicating the rendered height of the image in CSS pixels. |
|  | attribute | referrerPolicy | Reflects the referrerpolicy HTML attribute indicating which referrer to use when fetching the linked resource. |
|  | attribute | name | Represents the name of the element. |
|  | method | Promise<undefined> decode() | Resolves once the current image has loaded, after its `load` event; rejects with an "EncodingError" DOMException when there is no image or it fails to load, when the src or crossorigin changes or the element is adopted into another document (`adoptNode()` or insertion) before `decode()` has seen the image loaded, or when the document is not fully active. Nothing is decoded ahead of time. |
| [HTMLInputElement](https://html.spec.whatwg.org/multipage/input.html#the-input-element) | interface | HTMLInputElement | The input element represents a typed data field, usually with a form control to allow the user to edit the data. |
|  | attribute | autofocus | Returns / Sets the element's autofocus attribute, which specifies that a form control should have input focus when the page loads. |
|  | attribute | defaultChecked | Returns / Sets the default state of a radio button or checkbox as originally specified in HTML that created this object. |
|  | attribute | checked | Returns / Sets the current state of the element when type is checkbox or radio. |
|  | attribute | disabled | Returns / Sets the element's disabled attribute, indicating that the control is not available for interaction. |
|  | attribute | form | Returns the element's form owner, or null if there is not one. |
|  | attribute | formAction | Specifies the URL of the file that will process the input control when the form is submitted. |
|  | attribute | formEnctype | Specifies how the form-data should be encoded when submitting it to the server. |
|  | attribute | formMethod | Defines the HTTP method for sending data to the action URL. |
|  | attribute | formTarget | Returns / Sets the element's formtarget attribute, containing a name or keyword indicating where to display the response that is received after submitting the form. |
|  | attribute | max | Returns / Sets the element's max attribute, containing the maximum (numeric or date-time) value for this item, which must not be less than its minimum (min attribute) value. |
|  | attribute | maxLength | Returns / Sets the element's maxlength attribute, containing the maximum length of characters (in Unicode code points) that the value can have. |
|  | attribute | min | Returns / Sets the element's min attribute, containing the minimum (numeric or date-time) value for this item, which must not be greater than its maximum (max attribute) value. |
|  | attribute | minLength | Returns / Sets the element's minlength attribute, containing the minimum length of characters (in Unicode code points) that the value can have. |
|  | attribute | multiple | Returns / Sets the element's multiple attribute, indicating whether more than one value is possible (e.g., multiple files). |
|  | attribute | name | Returns the name of the input element. |
|  | attribute | placeholder | Returns / Sets the element's placeholder attribute, containing a hint to the user of what can be entered in the control. |
|  | attribute | required | Returns / Sets the element's required attribute, indicating that the user must fill in a value before submitting a form. |
|  | attribute | size | Returns / Sets the element's size attribute, containing size of the control. |
|  | attribute | step | Granularity to be matched by the form control's value |
|  | attribute | type | Returns the type of the input element. |
|  | attribute | defaultValue | Returns / Sets the default value as originally specified in the HTML that created this object. |
|  | attribute | valueAsNumber | Returns / Sets the value of the element interpreted as a number. Implemented for `type=range`; other types return NaN and throw `InvalidStateError` on set. |
|  | attribute | labels | Is a NodeList that represents a list of label elements that are labels for this button. |
|  | method | stepUp(n) | Increments the value by the allowed value step times `n`. Implemented for `type=range`. |
|  | method | stepDown(n) | Decrements the value by the allowed value step times `n`. Implemented for `type=range`. |
|  | attribute | selectionStart / selectionEnd / selectionDirection | Apply to `text`, `search`, `url`, `tel` and `password`; `null` (getters) or `InvalidStateError` (setters, `setSelectionRange`) for other types. UTF-16 code-unit offsets and direction of the selection (`"forward"` or `"backward"`; `"none"` maps to `"forward"`). Setting a new value moves the cursor to its end. No selection highlight is painted. |
|  | method | select() / setSelectionRange(start, end, direction) | Select the whole value / a range. Typing, IME input, Backspace and Delete replace a non-empty selection. Fires `select` and `selectionchange` at the control. |
| [HTMLIFrameElement](https://html.spec.whatwg.org/multipage/iframe-embed-object.html#the-iframe-element) | interface | HTMLIFrameElement |  |
|  | attribute | src | Reflects the src HTML attribute, containing the full URL of the frame including base URI. |
|  | attribute | name | Reflects the name HTML attribute, containing a name by which to refer to the frame. |
|  | attribute | width | Reflects the width HTML attribute, indicating the rendered width of the frame in CSS pixels. |
|  | attribute | height | Reflects the height HTML attribute, indicating the rendered height of the frame in CSS pixels. |
|  | attribute | contentDocument | Returns the iframe element's content document. |
|  | attribute | contentWindow | Returns the WindowProxy object of the iframe element's nested browsing context, if its nested browsing context is non-null, or null otherwise. |
|  | attribute | referrerPolicy | Reflects the referrerpolicy HTML attribute indicating which referrer to use when fetching the linked resource. |
|  | attribute | scrolling | Specifies whether or not to display scrollbars in an iframe |
| [HTMLLabelElement](https://html.spec.whatwg.org/#the-label-element) | interface | HTMLLabelElement | Represents a caption in a user interface. |
|  | attribute  | form | Is a HTMLFormElement object representing the form with which the labeled control is associated |
|  | attribute  | htmlFor | Is a string containing the ID of the labeled control. This reflects the for attribute. |
|  | attribute  | control | Is a HTMLElement representing the control with which the label is associated. |
| [HTMLLegendElement](https://html.spec.whatwg.org/multipage/form-elements.html#the-legend-element) | interface | HTMLLegendElement | Represents a caption for the rest of the contents of the legend element's parent fieldset element, if any. |
|  | attribute  | form | Returns the element's form owner, or null if there is not one. |
| [HTMLLIElement](https://html.spec.whatwg.org/#htmllielement) | interface | HTMLLIElement | Represents a list item. |
|  | attribute  | value | Returns the ordinal value of the list item, or 1 if there is no one. |
|  | attribute  | type | Returns the style of the bullet point of a list item in a list. |
| [HTMLLinkElement](https://html.spec.whatwg.org/multipage/semantics.html#the-link-element) | interface | HTMLLinkElement | The HTMLLinkElement interface represents reference information for external resources and the relationship of those resources to a document and vice-versa |
|  | attribute | href | Is a DOMString representing the URI for the target resource. |
|  | attribute | crossOrigin | A DOMString that corresponds to the CORS setting for this link element. |
|  | attribute | rel | Is a DOMString representing the forward relationship of the linked resource from the document to the resource. |
|  | attribute | relList | Is a DOMTokenList that reflects the rel HTML attribute, as a list of tokens. |
|  | attribute | media | Is a DOMString representing a list of one or more media formats to which the resource applies. |
|  | attribute | hreflang | Is a DOMString representing the language code for the linked resource. |
|  | attribute | type | Is a DOMString representing the MIME type of the linked resource. |
|  | attribute | referrerPolicy | Is a DOMString the referrerpolicy HTML attribute indicating which referrer to use when fetching the linked resource. |
|  | attribute | charset | Is a DOMString representing the character encoding for the target resource. |
|  | attribute | rev | Is a DOMString representing the reverse relationship of the linked resource from the resource to the document. |
|  | attribute | target | Is a DOMString representing the name of the target frame to which the resource applies. |
| [HTMLOListElement](https://html.spec.whatwg.org/#htmlolistelement)  | interface | HTMLOListElement |  |
|  | attribute | reversed | Specifies that the list order should be descending. |
|  | attribute | start | Specifies the start value of an ordered list. |
|  | attribute | type | Specifies the kind of marker to use in the list. |
|  | attribute | compact | This variable just relect attribute 'compact' |
| [HTMLUListElement](https://html.spec.whatwg.org/#htmlulistelement)  | interface | HTMLUListElement |  |
|  | attribute | type | This variable just relect attribute 'type' |
|  | attribute | compact | This variable just relect attribute 'compact' |
| [HTMLDListElement](https://html.spec.whatwg.org/#htmldlistelement)  | interface | HTMLDListElement |  |
|  | attribute | compact | This variable just relect attribute 'compact' |
| [HTMLMapElement](https://html.spec.whatwg.org/multipage/image-maps.html#the-map-element) | interface | HTMLMapElement | The map element, in conjunction with an img element and any area element descendants, defines an image map. |
|  | attribute | name | Represents the map element for referencing it other context. |
|  | attribute | areas | Represents the area elements associated to this map. |
| [HTMLMediaElement](https://html.spec.whatwg.org/multipage/embedded-content.html#htmlmediaelement) | interface | HTMLMediaElement | The HTMLMediaElement interface adds to HTMLElement the properties and methods needed to support basic media-related capabilities that are common to audio and video. The HTMLVideoElement and HTMLAudioElement elements both inherit this interface. (Note: Currently, elements related to multimedia are checked on Tizen 2.4 TV Product.)|
|  | enum | CanPlayTypeResult | "", "maybe", "probably" |
|  | attribute | src | Is a DOMString that reflects the src HTML attribute, which contains the URL of a media resource to use. |
|  | attribute | currentSrc | Returns a DOMString with the absolute URL of the chosen media resource. |
|  | attribute | crossOrigin | A DOMString indicating the CORS setting for this media element. |
|  | constant | NETWORK_EMPTY = 0 |  |
|  | constant | NETWORK_IDLE = 1 |  |
|  | constant | NETWORK_LOADING = 2 |  |
|  | constant | NETWORK_NO_SOURCE = 3 |  |
|  | attribute | networkState | Returns a unsigned short (enumeration) indicating the current state of fetching the media over the network. |
|  | attribute | preload | Is a DOMString that reflects the preload HTML attribute, indicating what data should be preloaded, if any. Possible values are: none, metadata, auto. |
|  | attribute | buffered | Returns a TimeRanges object that indicates the ranges of the media source that the browser has buffered (if any) at the moment the buffered property is accessed. |
|  | method |  void load() | Resets the media element and restarts the media resource. Any pending events are discarded. How much media data is fetched is still affected by the preload attribute. This method can be useful for releasing resources after any src attribute and source element descendants have been removed. Otherwise, it is usually unnecessary to use this method, unless required to rescan source element children after dynamic changes. |
|  | method | CanPlayTypeResult canPlayType(DOMString type) | Determines whether the specified media type can be played back. |
|  | constant | HAVE_NOTHING = 0 |  |
|  | constant | HAVE_METADATA = 1 |  |
|  | constant | HAVE_CURRENT_DATA = 2 |  |
|  | constant | HAVE_FUTURE_DATA = 3 |  |
|  | constant | HAVE_ENOUGH_DATA = 4 |  |
|  | attribute | readyState | Returns a unsigned short (enumeration) indicating the readiness state of the media. |
|  | attribute | seeking | Returns true if the media element is currently seeking. |
|  | attribute | currentTime | Is a double indicating the current playback time in seconds. Setting this value seeks the media to the new time. |
|  | attribute | duration | Returns a double indicating the length of the media in seconds, or 0 if no media data is available. |
|  | attribute | paused | Returns a Boolean that indicates whether the media element is paused. |
|  | attribute | played | Returns a TimeRanges object that contains the ranges of the media source that the browser has played, if any. |
|  | attribute | seekable | Returns a TimeRanges object that contains the time ranges that the user is able to seek to, if any. |
|  | attribute | ended | Returns a Boolean that indicates whether the media element has finished playing. |
|  | attribute | autoplay | A Boolean that reflects the autoplay HTML attribute, indicating whether playback should automatically begin as soon as enough media is available to do so without interruption. |
|  | attribute | loop | Is a Boolean that reflects the loop HTML attribute, which indicates whether the media element should start over when it reaches the end. |
|  | method | Promise\<void\> play() | Begins playback of the media. |
|  | method | void pause() | Pauses the media playback. |
|  | attribute | controls | Is a Boolean that reflects the controls HTML attribute, indicating whether user interface items for controlling the resource should be displayed. |
|  | attribute | controlsList | Returns a DOMTokenList that helps the user agent select what controls to show on the media element whenever the user agent shows its own set of controls. |
|  | attribute | volume | Is a double indicating the audio volume, from 0.0 (silent) to 1.0 (loudest). |
|  | attribute | muted | Is a Boolean that determines whether audio is muted. true if the audio is muted and false otherwise. |
|  | attribute | textTracks | Returns the list of TextTrack objects contained in the element. |
|  | method | TextTrack addTextTrack(TextTrackKind kind, optional DOMString label = "", optional DOMString language = "") |  |
| [HTMLModElement](https://html.spec.whatwg.org/#htmlmodelement) | interface | HTMLModElement | The mod element represents edits to the document. |
|  | attribute | cite | Containing a URI of a resource explaining the change. |
|  | attribute | datetime | Containing a date-and-time string representing a timestamp for the change. |
| [HTMLParagraphElement](https://html.spec.whatwg.org/multipage/semantics.html#the-p-element)  | interface | HTMLParagraphElement |  |
| [HTMLParamElement](https://html.spec.whatwg.org/multipage/iframe-embed-object.html#the-param-element) | interface | HTMLParamElement | The param element defines parameters for plugins invoked by object elements. It does not represent anything on its own. |
|  | attribute | name | Represents the name of the parameter. |
|  | attribute | value | Represents the value associated to the parameter. |
|  | attribute | type | Contains the type of the parameter. |
|  | attribute | valueType | Contains the type of the value. |
| [HTMLPreElement](https://html.spec.whatwg.org/multipage/semantics.html#the-pre-element) | interface | HTMLPreElement | The HTMLPreElement interface expose specific properties and methods for manipulating block of preformatted text. |
| [HTMLQuoteElement](https://html.spec.whatwg.org/multipage/grouping-content.html#the-blockquote-element) | interface | HTMLQuoteElement | The blockquote element represents a section that is quoted from another source. |
|  | attribute | cite | Containing a URL for the source of the quotation. |
| [HTMLScriptElement](https://html.spec.whatwg.org/multipage/scripting.html#the-script-element) | interface | HTMLScriptElement | The script element allows authors to include dynamic script and data blocks in their documents. |
|  | attribute | src | URL of an external classic or module script. |
|  | attribute | type | Supports classic JavaScript types, `module` (inline or external), and inline `importmap`. |
|  | static method | supports(type) | Reports support for `classic`, `module`, and `importmap`. |
|  | attribute | noModule | Reflects `nomodule`, which prevents a classic script from executing. |
|  | attribute | charset | Character encoding of the external script resource.<br>Allowed value: UTF-8 |
|  | attribute | text | Return the child text content of the script element |
|  | attribute | crossOrigin | A DOMString reflecting the CORS setting for the script element. |
|  | attribute | event | An old, quirky way of registering event handlers on elements in an HTML document. |
|  | attribute | htmlFor | Use DOM events mechanisms to register event listeners. |
| [HTMLSelectElement](https://html.spec.whatwg.org/#the-select-element) | interface | HTMLSelectElement |  The select element represents a control for selecting amongst a set of options. |
|  | attribute | disabled | Returns whether the select element is disabled. |
|  | attribute | form | Returns the element's form owner, or null if there is not one. |
|  | attribute | name | Returns the name of the select element. |
|  | attribute | selectedOptions | Returns an HTMLCollection that contains options that have their selectedness set to true. |
|  | attribute | options | Returns an HTMLOptionsCollection containing all options rooted at this select node |
|  | attribute | selectedIndex | Returns the index of the first selected item, if any, or −1 if there is no selected item. Can be set, to change the selection. |
|  | attribute | value | Returns the value of the first selected item, if any, or the empty string if there is no selected item. Can be set, to change the selection. |
|  | attribute | type | Returns "select-multiple" if the element has a multiple attribute, and "select-one" otherwise. |
|  | attribute | multiple | Whether to allow multiple values |
|  | attribute | required | Whether the control is required for form submission |
|  | attribute | size | Size of the control |
|  | attribute | length | The number of \<option\> elements in this select element. |
|  | method | getter Element? item(unsigned long index) | Gets an item from the options collection for this \<select\> element. |
|  | method | HTMLOptionElement? namedItem(DOMString name) | Gets the item in the options collection with the specified name. |
|  | method | void add((HTMLOptionElement or HTMLOptGroupElement) element, optional (HTMLElement or long)? before = null) | Adds an element to the collection of option elements for this select element. |
|  | method | void remove() | Removes the element from the options collection for this select element. |
|  | method | void remove(long index) | Removes the element at the specified index from the options collection for this select element. |
|  | method | setter void (unsigned long index, HTMLOptionElement? option) | Access an item by specifying the index in array-style brackets or parentheses, without calling this method explicitly. |
|  | attribute | labels | Is a NodeList that represents a list of label elements that are labels for this button. |
| [HTMLOptionElement](https://html.spec.whatwg.org/#htmloptionelement) | interface | HTMLOptionElement | The option element represents an option in a select element or as part of a list of suggestions in a datalist element. |
|  | attribute | defaultSelected | Contains the initial value of the selected HTML attribute, indicating whether the option is selected by default or not. |
|  | attribute | disabled | Returns whether the option element is disabled. |
|  | attribute | form | Returns the element's form owner, or null if there is not one. |
|  | attribute | selected | Returns true if the element's selectedness is true, or false otherwise. |
|  | attribute | value | Returns the value of the option element. |
|  | attribute | text | Same as textContent, except that spaces are collapsed and script elements are skipped. |
|  | attribute | index | The position of the option within the list of options it belongs to, in tree-order. |
| [HTMLOptGroupElement](https://html.spec.whatwg.org/#htmloptgroupelement) | interface | HTMLOptGroupElement | The optgroup element represents a group of option elements with a common label. |
|  | attribute | disabled | Whether the form control is disabled. |
| [HTMLOptionsCollection](https://html.spec.whatwg.org/multipage/common-dom-interfaces.html#dom-htmloptionscollection) | interface | HTMLOptionsCollection | The HTMLOptionsCollection interface is used for collections of option elements. It is always rooted on a select element and has attributes and methods that manipulate that element's descendants. |
|  | attribute | length | Returns the number of elements in the collection. |
|  | attribute | selectedIndex | Returns the index of the first selected item, if any, or −1 if there is no selected item. Can be set, to change the selection. |
|  | method | add | Inserts element before the node given as argument. |
|  | method | remove | Removes the item with index index from the collection. |
| [HTMLSourceElement](https://developer.mozilla.org/en-US/docs/Web/API/HTMLSourceElement) | interface | HTMLSourceElement | The HTMLSourceElement interface provides special properties for manipulating <source> elements. |
|  | attribute | src | DOMString reflecting the src HTML attribute, containing the URL for the media resource. (Note: Current version of HTMLSourceElement considers only media element related case, not picture case.) |
|  | attribute | type | DOMString reflecting the type HTML attribute, containing the type of the media resource. |
| [HTMLSpanElement](https://html.spec.whatwg.org/multipage/semantics.html#the-span-element) | interface | HTMLSpanElement | The span element is a generic inline container for phrasing content. |
| [HTMLStyleElement](https://html.spec.whatwg.org/multipage/semantics.html#the-style-element) | interface | HTMLStyleElement | The style element allows authors to embed style information in their documents. |
|  | attribute | disabled | Represent whether or not the stylesheet is disabled (true) or not (false). |
|  | attribute | media | Applicable media. |
|  | attribute | type | Type of embedded resource.<br>&lt;URL&gt; must be a local path.<br>Allowed value: text/css |
| [HTMLTableElement](https://html.spec.whatwg.org/#the-table-element) | interface | HTMLTableElement | The HTMLTableElement interface provides special properties and methods for manipulating the layout and presentation of tables in an HTML document. |
|    | attribute |  caption  |  Represents the first &lt;caption&gt;.  |
|    | attribute |  tHead  |  Represents the first &lt;thead&gt; that is a child of the element, or null if none is found.  |
|    | attribute |  tFoot  |  Represents the first &lt;tfoot&gt; that is a child of the element, or null if none is found.  |
|    | attribute |  tBodies  |  Contains all the &lt;tbody&gt; of the element.  |
|    | attribute |  rows  |  Returns a live HTMLCollection containing all the rows of the element, that is all &lt;tr&gt; that are a child of the element, or a child or one of its &lt;thead&gt;, &lt;tbody&gt; and &lt;tfoot&gt; children. |
|    | attribute |  align  |  Returns an enumerated value reflecting the align attribute.  |
|    | attribute |  border  |  Contains the width in pixels of the border of the table.  |
|    | attribute |  frame  |  Contains the type of the external borders of the table.  |
|    | attribute |  rules  |  Contains the type of the internal borders of the table.  |
|    | attribute |  summary  |  Contains a description of the purpose or the structure of the table.  |
|    | attribute |  width  |  Contains the length in pixels or in percentage of the desired width fo the entire table.  |
|    | attribute |  bgColor  | Contains the background color of the cells.  |
|    | attribute |  cellPadding  |  Contains the width in pixels of the horizontal and vertical sapce between cell content and cell borders.  |
|    | attribute |  cellSpacing  |  Contains the width in pixels of the horizontal and vertical separation between cells.  |
|    | method |  createCaption  |  Returns an HTMLElement representing the first &lt;caption&gt; that is a child of the element. If none is found, a new one is created and inserted in the tree as the first child of the &lt;table&gt; element.  |
|    | method |  deleteCaption  |  Removes the first &lt;caption&gt; that is a child of the element.  |
|    | method |  createTHead  |  Returns an HTMLElement representing the first &lt;thead&gt; that is a child of the element.  |
|    | method |  deleteTHead  |  Removes the first &lt;thead&gt; that is a child of the element.  |
|    | method |  createTFoot  |  Returns an HTMLElement representing the first &lt;tfoot&gt; that is a child of the element.  |
|    | method |  deleteTFoot  |  Removes the first &lt;tfoot&gt; that is a child of the element.  |
|    | method |  insertRow  |  Returns an HTMLTableRowElement representing a new row of the table.  |
|    | method |  deleteRow  |  Removes the row corresponding to the index given in parameter.  |
| [HTMLTableRowElement](https://html.spec.whatwg.org/#htmltablerowelement) | interface | HTMLTableRowElement | The HTMLTableRowElement interface provides special properties and methods for manipulating the layout and presentation of rows in an HTML table. |
|    | attribute |  rowIndex  |  Returns a long value which gives the logical position of the row within the entire table. If the row is not part of a table, returns -1.  |
|    | attribute |  sectionRowIndex  |  Returns a long value which gives the logical position of the row within the table section it belongs to.  |
|    | attribute |  cells  |  Returns the cells in the row.  |
|    | attribute |  insertCell  |  Inserts a new cell just before the given position in the row.  |
|    | attribute |  deleteCell  |  Removes the cell at the given position in the row.  |
|    | attribute |  bgColor  |  Returns the background color of the cells. |
|    | attribute |  align  |  Returns an enumerated value reflecting the align attribute.  |
| [HTMLTableCaptionElement](https://html.spec.whatwg.org/multipage/tables.html#htmltablecaptionelement) | interface |  HTMLTableCaptionElement | Represents the title of the table that is its parent, if it has a parent and that is a table element. |
|  | attribute |  align | Represents an enumerated attribute indicating alignment of the caption with respect to the table. |
|  [HTMLTableCellElement](https://html.spec.whatwg.org/#htmltablecellelement)  |  attribute  |  colSpan  |  colspan content attribute  |
|    | attribute |  rowSpan  |  rowspan content attribute  |
|    | attribute |  headers  |  Describe a list of id of \<th\> elements that represents headers associated with the cell.  |
|    | attribute |  cellIndex  | Returns the cell's position in the cells collection of the \<tr\> the cell is contained within.  |
|    | attribute |  scope  |  Indicates the scope of a \<th\> cell.  |
|    | attribute |  abbr  |  Speicify an alternative label for the header cell.  |
|    | attribute |  align  |  Returns an enumerated value reflecting the align attribute.  |
|    | attribute |  ch  |  Obsolete alignment character for cell content.  |
|    | attribute |  chOff  |  Obsolete offset of the alignment character.  |
|    | attribute |  axis  |  Contains a name grouping cells in virtual. It reflects the obsolete axis attribute.  |
|    | attribute |  height  |  Contains a length of pixel of the hinted height of the cell.  |
|    | attribute |  width  |  Specify the number of pixels wide the cell should be drawn, if possible.  |
|    | attribute |  noWrap |  Reflects the nowrap attribute and indicating if cell content can be broken in several lines.  |
|    | attribute |  vAlign  |  Returns an enumerated value indicating how the content of the cell must be vertically aligned.  |
|    | attribute |  bgColor  |  bgcolor content attributes  |
| [HTMLTableColElement](https://html.spec.whatwg.org/#htmltablecolelement) | interface | HTMLTableColElement |  |
|  | attribute | span | Number of columns spanned by the element. |
|  | attribute | align |  Returns an enumerated value reflecting the align attribute.  |
|  | attribute | vAlign |  Returns an enumerated value indicating how the content of the cell must be vertically aligned.  |
|  | attribute | width |  Returns default column width. |
| [HTMLTableSectionElement](https://html.spec.whatwg.org/#htmltablesectionelement) | interface | HTMLTableSectionElement |  |
|    | attribute |  align  |  Returns an enumerated value reflecting the align attribute.  |
|    | attribute |  rows   |  Returns containing the rows in the section.  |
|    | attribute |  vAlign  |  Returns an enumerated value indicating how the content of the cell must be vertically aligned.  |
|    | method |  insertRow  |  Inserts a new row just before the given position in the section.  |
|    | method |  deleteRow  |  Removes the cell at the given position in the section.  |
| [HTMLTextAreaElement](https://html.spec.whatwg.org/#the-textarea-element) | interface | HTMLTextAreaElement | Provides special properties and methods for manipulating the layout and presentation of textarea elements. |
|  | attribute | autofocus | Returns / Sets the element's autofocus attribute, indicating that the control should have input focus when the page loadsApplicable media. |
|  | attribute | cols | Returns / Sets the element's cols attribute, indicating the visible width of the text area. |
|  | attribute | dirName |  |
|  | attribute | disabled | Returns / Sets the element's disabled attribute, indicating that the control is not available for interaction. |
|  | attribute | form | Returns a reference to the parent form element. |
|  | attribute | maxLength | Returns / Sets the element's maxlength attribute, indicating the maximum number of characters the user can enter. |
|  | attribute | minLength | Returns / Sets the element's minlength attribute, indicating the minimum number of characters the user can enter.  |
|  | attribute | name | Returns / Sets the element's name attribute, containing the name of the control. |
|  | attribute | placeholder | Returns / Sets the element's placeholder attribute, containing a hint to the user about what to enter in the control. |
|  | attribute | readOnly | Returns / Sets the element's readonly attribute, indicating that the user cannot modify the value of the control. |
|  | attribute | required | Returns / Sets the element's required attribute, indicating that the user must specify a value before submitting the form. |
|  | attribute | rows | Returns / Sets the element's rows attribute, indicating the number of visible text lines for the control. |
|  | attribute | type | Returns the string textarea. |
|  | attribute | defaultValue | Returns / Sets the control's default value, which behaves like the Node.textContent property. |
|  | attribute | value | Returns / Sets the raw value contained in the control. |
|  | attribute | textLength | Returns the codepoint length of the control's value. Same as calling value.length |
|  | attribute | labels | Returns a list of label elements associated with this select element. |
|  | attribute | selectionStart / selectionEnd / selectionDirection | UTF-16 code-unit offsets and direction of the selection (`"forward"` or `"backward"`; `"none"` maps to `"forward"`). Setting a new value moves the cursor to its end. No selection highlight is painted. |
|  | method | select() / setSelectionRange(start, end, direction) | Select the whole value / a range. Typing, IME input, Backspace and Delete replace a non-empty selection. Fires `select` and `selectionchange` at the control. |
| [HTMLTrackElement](https://html.spec.whatwg.org/multipage/embedded-content.html#the-track-element) | interface | HTMLTrackElement | The track element allows authors to specify explicit external timed text tracks for media elements. It does not represent anything on its own. |
|  | attribute | kind | Return value of keywords such as subtitles, captions, descriptions, chapters and metadata. |
|  | attribute | src | Gives the URL of the text track data. |
|  | attribute | srclang | Gives the language of the text track data. |
|  | attribute | label | Gives a user-readable title for the track. |
|  | attribute | default | Indicates that the track is to be enabled if the user's preferences do not indicate that another track would be more appropriate. |
|  | constant | NONE | Indicates that the text track's cues have not been obtained. |
|  | constant | LOADING | Indicates that the text track is loading and there have been no fatal errors encountered so far. Further cues might still be added to the track by the parser. |
|  | constant | LOADED | Indicates that the text track has been loaded with no fatal errors. |
|  | constant | ERROR | Indicates that the text track was enabled, but when the user agent attempted to obtain it, this failed in some way. Some or all of the cues are likely missing and will not be obtained. |
|  | attribute | readyState | Returns the numeric value corresponding to the text track readiness state  |
|  | attribute | track | Returns the TextTrack object corresponding to the text track of the track element. |
| [HTMLVideoElement](https://html.spec.whatwg.org/#htmlvideoelement) | interface | HTMLVideoElement | A video element is used for playing videos or movies, and audio files with captions. (Note: Currently, elements related to multimedia are checked on Tizen 2.4 TV Product.)|
|  | attribute | width | Returns the dimensions of the visual content of the video. |
|  | attribute | height | Returns the dimensions of the visual content of the video. |
|  | attribute | videoWidth | Returns the intrinsic dimensions of the video, or zero if the dimensions are not known. |
|  | attribute | videoHeight | Returns the intrinsic dimensions of the video, or zero if the dimensions are not known. |
| [ImageData](https://html.spec.whatwg.org/multipage/canvas.html#imagedata) | interface | ImageData | The ImageData interface represents the underlying pixel data of an area of a <canvas> element. It is created using the ImageData() constructor or creator methods on the CanvasRenderingContext2D object associated with a canvas: createImageData() and getImageData(). It can also be used to set a part of the canvas by using putImageData(). |
|  | attribute | width | Returns the number of pixels per row in the ImageData object. |
|  | attribute | height | Returns the number of rows in the ImageData object. |
|  | attribute | data | Returns a Uint8ClampedArray that contains the ImageData object's pixel data. Data is stored as a one-dimensional array in the RGBA order, with integer values between 0 and 255 (inclusive). |
| [ImageBitmap](https://html.spec.whatwg.org/multipage/imagebitmap-and-animations.html#imagebitmap) | interface | ImageBitmap | Represents a bitmap image which can be drawn to a <canvas> without undue latency. It can be created from a variety of source objects using the createImageBitmap() factory method |
|  | attribute | width | Returns the ImageBitmap object's width in CSS pixels. |
|  | attribute | height | Returns the ImageBitmap object's height in CSS pixels. |
| [LinkStyle](https://drafts.csswg.org/cssom/#the-linkstyle-interface) | interface | LinkStyle | The associated CSS style sheet of a node is the CSS style sheet in the list of document CSS style sheets of which the owner node implements the LinkStyle interface. |
|  | attribute | sheet | Returns the associated CSS style sheet for the node or null if there is no associated CSS style sheet. |
| [MediaList](https://drafts.csswg.org/cssom/#the-medialist-interface) | interface | MediaList | MediaList interface has an associated collection of media queries. |
|  | attribute | mediaText | Returns a serialization of the collection of media queries. |
|  | attribute | length | Returns the number of media queries in the collection of media queries. |
|  | method | getter CSSOMString? item(unsigned long index) | Returns a serialization of the media query in the collection of media queries given by index, or null, if index is greater than or equal to the number of media queries in the collection of media queries. |
|  | method | void appendMedium(CSSOMString medium) | Adds a media type to the mediaList collection. |
|  | method | void deleteMedium(CSSOMString medium) | Removes a media type from the mediaList collection. |
| [MediaQueryList](https://drafts.csswg.org/cssom-view/#mediaquerylist) | interface | MediaQueryList | A MediaQueryList object stores information on a media query applied to a document, and handles sending notifications to listeners when the media query state change (i.e. when the media query test starts or stops evaluating to true). |
|  | attribute | media | Returns the associated media. |
|  | attribute | matches | Returns the associated matches state. |
|  | methods | addListener | Adds a listener to associated list of event listeners that will run a custom callback function in response to the media query status changing. |
|  | methods | removeListener | Removes a listener from the associated list of event listeners. |
|  | attribute | onchange | An event handler property representing a function that is invoked when the change event fires. |
| [BroadcastChannel](https://html.spec.whatwg.org/multipage/web-messaging.html#broadcasting-to-other-browsing-contexts) | interface | BroadcastChannel | Sends messages to every other channel of the same name and origin. Reaches the documents of every window of the process and their dedicated workers. Not exposed in shared and service workers, which run in processes of their own. |
|  | constructor | new BroadcastChannel(name) | Opens a channel. |
|  | attribute | name | Returns the name of the channel. |
|  | method | postMessage(message) | Sends a structured clone of the message to the other channels. |
|  | method | close() | Closes the channel. |
|  | attribute | onmessage | An event handler invoked when a message arrives. |
|  | attribute | onmessageerror | An event handler invoked when a message that arrived cannot be deserialized. |
| [MessageChannel](https://www.w3.org/TR/webmessaging/#messagechannel) | interface | MessageChannel | To enable independent pieces of code (e.g. running in different browsing contexts) to communicate directly, authors can use channel messaging. |
|  | attribute | port1 | Returns the first MessagePort object. |
|  | attribute | port2 | Returns the second MessagePort object. |
| [MessagePort](https://html.spec.whatwg.org/multipage/web-messaging.html#messageport) | interface | MessagePort | Each channel has two message ports. Data sent through one port is received by the other port, and vice versa. |
|  | method | postMessage(message, transferOrOptions) | Posts a message through the channel. Accepts a transfer list or a `StructuredSerializeOptions` dictionary. |
|  | method | start | Begins dispatching messages received on the port. |
|  | method | close | Disconnects the port, so that it is no longer active. |
|  | attribute | onmessage | Fired at an object when it receives a message. |
|  | attribute | onmessageerror | Fired at an object when it receives a message that cannot be deserialized. |
| [NamedNodeMap](https://dom.spec.whatwg.org/#interface-namednodemap) | interface | NamedNodeMap |  |
|  | attribute | length | Return the attribute list’s size. |
|  | method | Attr? item(unsigned long index) | Return the attribute at the given index, or null if the index is higher or equal to the number of nodes. |
|  | method | Attr? getNamedItem(DOMString qualifiedName) | Return the result of getting an attribute given qualifiedName and element. |
|  | method | Attr? getNamedItemNS(DOMString? namespace, DOMString localName) | Retrieves a node specified by local name and namespace URI. |
|  | method | Attr? setNamedItem(Attr attr) | Return the result of setting an attribute given attr and element. |
|  | method | Attr? setNamedItemNS(Attr attr) | Return the result of setting an attribute given attr and element. |
|  | method | Attr removeNamedItem(DOMString qualifiedName) | Remove the attribute identified by the given map. |
|  | method | Attr removeNamedItemNS(DOMString? namespace, DOMString localName) | Removes a node specified by local name and namespace URI. |
| [Node](https://dom.spec.whatwg.org/#interface-node) | interface | Node | Node is an abstract interface and does not exist as node. It is used by all nodes (Document, DocumentType, DocumentFragment, Element, Text, ProcessingInstruction, and Comment). |
|  | constant | ELEMENT_NODE | Node is an element. |
|  | constant | ATTRIBUTE_NODE | Node is an attribute |
|  | constant | TEXT_NODE | Node is a Text node. |
|  | constant | CDATA_SECTION_NODE | Node is a CDATASection node. |
|  | constant | ENTITY_REFERENCE_NODE | Node is an entry preference node |
|  | constant | ENTITY_NODE | Node is an entry node |
|  | constant | PROCESSING_INSTRUCTION_NODE | Node is a ProcessingInstruction node. |
|  | constant | COMMENT_NODE | Node is a Comment node. |
|  | constant | DOCUMENT_NODE | Node is a document. |
|  | constant | DOCUMENT_TYPE_NODE | Node is a doctype. |
|  | constant | DOCUMENT_FRAGMENT_NODE | Node is a DocumentFragment node. |
|  | constant | NOTATION_NODE | Node is a notation node |
|  | attribute | nodeType | Returns the node type. |
|  | attribute | nodeName | Returns the node name. |
|  | attribute | baseURI | Returns the document base URL (resolved against `<base href>` if present). |
|  | attribute | isConnected | Returns true if the node is in the document tree. |
|  | attribute | ownerDocument | Returns the node document. Returns null for documents. |
|  | method | Node getRootNode(optional GetRootNodeOptions options) | Returns the context object's root. With `{composed: true}` the shadow-including root is returned; otherwise the walk stops at the containing `ShadowRoot`. |
|  | attribute | parentNode | Returns the parent. |
|  | attribute | parentElement | Returns the parent element, or null if the parent is not an Element. |
|  | method | boolean hasChildNodes() | Returns whether node has children. |
|  | attribute | childNodes | Returns a live `NodeList` of the children. |
|  | attribute | firstChild | Returns the first child. |
|  | attribute | lastChild | Returns the last child. |
|  | attribute | previousSibling | Returns the previous sibling. |
|  | attribute | nextSibling | Returns the next sibling. |
|  | attribute | nodeValue | Gets/sets the value for `Attr`/`Text`/`ProcessingInstruction`/`Comment`; null for other node types. |
|  | attribute | textContent | Gets/sets the textual content of `DocumentFragment`/`Element`/`Attr`/`Text`/`ProcessingInstruction`/`Comment`; null for `Document`/`DocumentType`. |
|  | method | void normalize() | Removes empty exclusive `Text` nodes and concatenates contiguous text. |
|  | method | Node cloneNode(optional boolean deep = false) | Returns a copy of node. If `deep` is true, the copy also includes the node's descendants. |
|  | method | boolean isEqualNode(Node? otherNode) | Returns whether node and otherNode have equal properties. |
|  | method | boolean isSameNode(Node? otherNode) | Historical alias for `===` reference equality. |
|  | constant | DOCUMENT_POSITION_DISCONNECTED = 0x01; | Set when node and other are not in the same tree. |
|  | constant | DOCUMENT_POSITION_PRECEDING = 0x02; | Set when other is preceding node. |
|  | constant | DOCUMENT_POSITION_FOLLOWING = 0x04; | Set when other is following node. |
|  | constant | DOCUMENT_POSITION_CONTAINS = 0x08; | Set when other is an ancestor of node. |
|  | constant | DOCUMENT_POSITION_CONTAINED_BY = 0x10; | Set when other is a descendant of node. |
|  | constant | DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC = 0x20; |  |
|  | method | unsigned short compareDocumentPosition(Node other) | Returns a bitmask indicating the position of other relative to node.  |
|  | method | boolean contains(Node? other) | Returns true if other is an inclusive descendant of context object, and false otherwise |
|  | method | Node insertBefore(Node node, Node? child) | Returns the result of pre-inserting node into context object before child. |
|  | method | Node appendChild(Node node) | Returns the result of appending node to context object. |
|  | method | Node replaceChild(Node node, Node child) | Returns the result of replacing child with node within context object. |
|  | method | Node removeChild(Node child) | Returns the result of pre-removing child from context object. |
|  | method | DOMString? lookupPrefix(DOMString? namespace) | Returns the prefix associated with the given namespace, or null. |
|  | method | DOMString? lookupNamespaceURI(DOMString? prefix) | Returns the namespace URI associated with the given prefix (HTML elements default to `http://www.w3.org/1999/xhtml`). |
|  | method | boolean isDefaultNamespace(DOMString? namespace) | Returns whether the given namespace is the default namespace at the context node. |
| [GetRootNodeOptions](https://dom.spec.whatwg.org/#dictdef-getrootnodeoptions) | dictionary | GetRootNodeOptions | `{ boolean composed = false }`. With `composed: true`, `getRootNode()` crosses shadow boundaries and returns the shadow-including root. |
| [NodeList](https://dom.spec.whatwg.org/#nodelist) | interface | NodeList | A `NodeList` object is a collection of nodes. Live for `Node.childNodes`; static for `querySelectorAll`. |
|  | attribute | length | Returns the number of nodes in the collection. |
|  | method | Node? item(unsigned long index) | Returns the node at the given tree-ordered index, or null. Indexed access (`list[i]`) is equivalent. |
|  | iterable | iterable&lt;Node&gt; | Supports `for..of`, `forEach`, `entries`, `keys`, `values`. |
| [NonDocumentTypeChildNode](https://dom.spec.whatwg.org/#nondocumenttypechildnode) | interface | NonDocumentTypeChildNode | The NonDocumentTypeChildNode interface contains methods that are particular to Node Object that can have a sibling. |
|  | attribute | previousElementSibling | Returns the Element immediately prior to this node in its parent's children list, or null if there is no Element in the list prior to this node. |
|  | attribute | nextElementSibling | Returns the Element immediately following this node in its parent's children list, or null if there is no Element in the list following this node. |
| [NonElementParentNode](https://www.w3.org/TR/dom/#interface-nonelementparentnode) | interface | NonElementParentNode |  |
|  | method | Element? getElementById(DOMString elementId) | Returns the first element within node's descendants whose ID is elementId. |
| ParentNode | interface | ParentNode | The ParentNode interface contains methods that are particular to Node objects that can have children. |
|  | attribute | firstElementChild | Returns the Element that is the first child of this ParentNode, or null if there is none. |
|  | attribute | lastElementChild | Returns the Element that is the last child of this ParentNode, or null if there is none. |
|  | attribute | childElementCount | Returns an unsigned long giving the amount of children that the object has. |
|  | method | void prepend((Node or DOMString)... nodes) | Inserts nodes before the first child of node, while replacing strings in nodes with equivalent Text nodes. |
|  | method | void append((Node or DOMString)... nodes) | Inserts nodes after the last child of node, while replacing strings in nodes with equivalent Text nodes. |
|  | method | void replaceChildren((Node or DOMString)... nodes) | Replaces all children of node with nodes, while replacing strings in nodes with equivalent Text nodes. |
|  | method | Element? querySelector(DOMString selectors) | Returns the first Element with the current element as root that matches the specified group of selectors. |
|  | method | NodeList querySelectorAll(DOMString selectors) | Returns a NodeList representing a list of elements with the current element as root that matches the specified group of selectors. |
| [Slottable](https://dom.spec.whatwg.org/#slotable) | interface | Slottable | Mixin implemented by `Element` and `Text`. |
|  | attribute | assignedSlot | Returns the assigned `<slot>` element, or `null`. |
| [ElementAnimation](https://www.w3.org/TR/web-animations-1/#extensions-to-the-element-interface) | interface | ElementAnimation | Mixin on `Element`. |
|  | method | Animation animate(object? keyframes, optional (unrestricted double or KeyframeAnimationOptions) options = {}) | Accepts iterable and property-indexed keyframes, validates offsets, easing and composite names, and returns an `Animation`. Rendering uses the engine’s supported CSS properties and easing functions. Per-keyframe additive composition is not implemented. |
|  | method | sequence&lt;Animation&gt; getAnimations() | **Not implemented** (returns `undefined`). |
| [Animation](https://www.w3.org/TR/web-animations-1/#the-animation-interface) | interface | Animation | Returned by `Element.animate()`. An `EventTarget`; not constructible. `KeyframeEffect`, `AnimationEffect`, `AnimationTimeline` and `document.timeline` are not exposed. |
|  | method | void cancel() | Drops the animation and any value it was filling, then fires `cancel`. |
|  | misc | `finish` / `cancel` / `remove` events | Dispatched on the `Animation`; reachable through `addEventListener()` only, as `onfinish`/`oncancel`/`onremove` are unimplemented. |
|  | misc | [Replacing animations](https://www.w3.org/TR/web-animations-1/#replacing-animations) | A finished script animation whose filled properties are all animated by a later `Element.animate()` on the same element is removed (fires `remove`). The check runs when `Element.animate()` starts a new animation. |
|  | misc | **Unsupported in LWE** (IDL `[Unimplemented]` — return `undefined`) | `id`, `effect`, `timeline`, `startTime`, `currentTime`, `playbackRate`, `playState`, `pending`, `ready`, `finished`, `onfinish`, `oncancel`, `finish()`, `play()`, `pause()`, `updatePlaybackRate()`, `reverse()`. |
| [Range](https://dom.spec.whatwg.org/#interface-range) | interface | Range | Represents a contiguous range of content. Constructor: `new Range()` (range starts collapsed at `(document, 0)`). Also returned by `document.createRange()`. |
|  | attribute | startContainer / startOffset / endContainer / endOffset | Boundary points of the range. |
|  | attribute | collapsed | True iff start === end. |
|  | attribute | commonAncestorContainer | Deepest node containing both endpoints. |
|  | constant | START_TO_START / START_TO_END / END_TO_END / END_TO_START | Selectors for `compareBoundaryPoints` (0/1/2/3). |
|  | method | setStart / setEnd / setStartBefore / setStartAfter / setEndBefore / setEndAfter / collapse / selectNode / selectNodeContents / compareBoundaryPoints / isPointInRange / comparePoint / intersectsNode / deleteContents / extractContents / insertNode / surroundContents / cloneRange / detach / createContextualFragment | Standard `Range` operations — all implemented. |
|  | method | DOMRectList getClientRects() / DOMRect getBoundingClientRect() | (CSSOM-View) Per-fragment client rects. |
|  | stringifier |  | Returns the textual content of the range. |
|  | misc | **Not implemented** | `cloneContents`, `expand` are `[Unimplemented]` and raise `TypeError` on call. |
| [Selection](https://w3c.github.io/selection-api/#selection-interface) | interface | Selection | The document's selection, returned by `window.getSelection()` / `document.getSelection()` (`null` without a browsing context). Holds at most one `Range`, kept by reference. |
|  | attribute | anchorNode / anchorOffset / focusNode / focusOffset / isCollapsed / rangeCount / type / direction | Anchor and focus follow the direction; a selection made by `addRange`/`collapse` reads like a forwards one. |
|  | method | getRangeAt / addRange / removeRange / removeAllRanges / empty / collapse / setPosition / collapseToStart / collapseToEnd / extend / setBaseAndExtent / selectAllChildren / deleteFromDocument / containsNode | Implemented. Changes fire `selectionchange` at the document. |
|  | stringifier |  | The selected range's text. |
|  | misc | **Limits** | `getComposedRanges` and `modify` are `[Unimplemented]`. User selection gestures do not create a selection, and nothing is painted. |
| [NodeIterator](https://dom.spec.whatwg.org/#interface-nodeiterator) | interface | NodeIterator | **Use `TreeWalker` instead.** The interface and `createNodeIterator` factory are exposed and configuration attributes (`root`, `referenceNode`, `pointerBeforeReferenceNode`, `whatToShow`, `filter`) report correct values, but `nextNode()` returns null immediately on the first call. Iteration is not actually wired up. |
| [TreeWalker](https://dom.spec.whatwg.org/#interface-treewalker) | interface | TreeWalker | Created via `document.createTreeWalker(root, whatToShow=SHOW_ALL, filter=null)`. Fully functional — supports custom `acceptNode` filter callbacks (callable or `{acceptNode}` object). |
|  | attribute | root / whatToShow / filter / currentNode | Configuration; `currentNode` is writable. |
|  | method | parentNode / firstChild / lastChild / previousSibling / nextSibling / previousNode / nextNode | Standard traversal that respects `whatToShow` and `filter`. |
| [NodeFilter](https://dom.spec.whatwg.org/#interface-nodefilter) | callback interface | NodeFilter | Pass either a function `(node)=>FILTER_*` or an object `{acceptNode(node){…}}` to `TreeWalker`. |
|  | constant | FILTER_ACCEPT (1) / FILTER_REJECT (2) / FILTER_SKIP (3) |  |
|  | constant | SHOW_ALL (0xFFFFFFFF) / SHOW_ELEMENT (0x1) / SHOW_TEXT (0x4) / SHOW_COMMENT (0x80) / SHOW_PROCESSING_INSTRUCTION (0x40) / SHOW_DOCUMENT (0x100) / SHOW_DOCUMENT_TYPE (0x200) / SHOW_DOCUMENT_FRAGMENT (0x400) | |
|  | constant | SHOW_ATTRIBUTE / SHOW_CDATA_SECTION / SHOW_ENTITY_REFERENCE / SHOW_ENTITY / SHOW_NOTATION | Historical — present for spec parity, no nodes of these types are produced by HTML parsing. |
| [Text](https://dom.spec.whatwg.org/#text) | interface | Text | Text node whose data is data and node document is current global object's associated Document. |
|  | method | Text splitText(unsigned long offset) | Breaks the node into two nodes at a specified offset. |
|  | attribute | wholeText | Returns the combined data of all direct Text node siblings. |
| [TextTrack](https://html.spec.whatwg.org/#texttrack)  | interface | TextTrack |  |
|  | enum | TextTrackMode | "disabled",  "hidden",  "showing" |
|  | enum | TextTrackKind | "subtitles",  "captions",  "descriptions",  "chapters",  "metadata" |
|  | attribute  | kind | Returns the text track kind string. |
|  | attribute  | label | Returns the text track label, if there is one, or the empty string otherwise  |
|  | attribute  | language | Returns the text track language string. |
|  | attribute  | id | Returns the ID of the given track. |
|  | attribute  | mode | Gets and sets the text track mode |
|  | attribute  | cues | Returns the text track list of cues, as a TextTrackCueList object. |
|  | attribute  | activeCues | Returns a live TextTrackCueList object  |
|  | method | void addCue(TextTrackCue cue) | Adds cue to the method's TextTrack object's text track's text track list of cues. |
|  | method | void removeCue(TextTrackCue cue) | Removes cue from the method's TextTrack object's text track's text track list of cues. |
|  | attribute  | oncuechange | The event handler for the cue change event  |
| [TextTrackCue](https://html.spec.whatwg.org/#texttrackcue) | interface | TextTrackCue | A text track cue is the unit of time-sensitive data in a text track, corresponding for instance for subtitles and captions to the text that appears at a particular time and disappears at another time. |
|  | attribute | track | Returns the TextTrack object to which this text track cue belongs, if any, or null otherwise. |
|  | attribute | id | Gets and sets the text track cue identifier. |
|  | attribute | startTime | Gets and setsthe text track cue start time, in seconds. |
|  | attribute | endTime | Gets and sets the text track cue end time, in seconds. |
|  | attribute | onenter | The event handler for the enter event  |
|  | attribute | onexit | The event handler for the exit event  |
|  [TextTrackCueList](https://html.spec.whatwg.org/#texttrackcuelist)  |  attribute  |  length |  Return the number of cues in the list represented by the TextTrackCueList object  |
|    |  method  |  TextTrackCue[unsigned long index]  |  Return Text track cue object with index  |
| [TextTrackList](https://html.spec.whatwg.org/#texttracklist) | interface | TextTrackList | A TextTrackList object represents a dynamically updating list of text tracks in a given order. |
|  | attribute | length | Returns the number of text tracks associated with the media element. |
|  | method | TextTrack (unsigned long index) | Returns the TextTrack object representing the nth text track in the media element's list of text tracks. |
|  | method | TextTrack? getTrackById(DOMString id) | Returns the TextTrack object with the given identifier, or null if no track has that identifier. |
| [VTTCue](https://w3c.github.io/webvtt/#vttcue) | interface | VTTCue | VTTCues represent a cue in a text track. |
| | constructor | VTTCue(double startTime, double endTime, DOMString text) | Create a new VTTCue |
|  | enum | AutoKeyword | "auto" |
|  | typedef | (double or AutoKeyword) LineAndPositionSetting |  |
|  | enum | DirectionSetting | "", "rl", "lr" |
|  | enum | LineAlignSetting | "start", "center", "end" |
|  | enum | PositionAlignSetting | "line-left", "center", "line-right", "auto" |
|  | enum | AlignSetting | "start", "center", "end", "left", "right" |
|  | attribute | text | Return the raw text track cue text of the WebVTT cue that the VTTCue object represents. On setting, the text track cue text must be set to the new value. |
|  | method | DocumentFragment getCueAsHTML() | Convert the text track cue text to a DocumentFragment for the responsible document specified by the entry settings object by applying the WebVTT cue text DOM construction rules to the result of applying the WebVTT cue text parsing rules to the text track cue text. |
| [XMLDocument](https://www.w3.org/TR/dom/#interface-document) | interface | XMLDocument | The XMLDocument interface represent an XML document. |
| [History](https://html.spec.whatwg.org/multipage/browsers.html#the-history-interface) | interface | History | The History interface allows to manipulate the browser session history, that is the pages visited in the tab or frame that the current page is loaded in. |
|  | attribute | length | Returns an Integer representing the number of elements in the session history, including the currently loaded page. For example, for a page loaded in a new tab this property returns 1. |
|  | attribute | state | Returns an any value representing the state at the top of the history stack. This is a way to look at the state without having to wait for a popstate event. |
|  | method | void go(optional long delta = 0) | Loads a page from the session history, identified by its relative location to the current page, for example -1 for the previous page or 1  for the next page. Throws `SecurityError` if the associated document is not fully active. |
|  | method | void back() | Goes to the previous page in session history, the same action as when the user clicks the browser's Back button. Equivalent to history.go(-1). |
|  | method | void forward() | Goes to the next page in session history, the same action as when the user clicks the browser's Forward button; this is equivalent to history.go(1). |
|  | method | void pushState(any data, DOMString title, optional DOMString? url = null) | Pushes the given data onto the session history stack with the specified title and, if provided, URL. |
|  | method | void replaceState(any data, DOMString title, optional DOMString? url = null) | Updates the most recent entry on the history stack to have the specified data, title, and, if provided, URL |
|  | misc | Not implemented | `scrollRestoration` is in `History.idl` with `[Unimplemented]` and returns `undefined`. |
|  [Location](https://html.spec.whatwg.org/multipage/browsers.html#location) | interface | Location | Represents the location (URL) of the object it is linked to. |
|    |  misc  |  Not implemented  |  `ancestorOrigins` is in `Location.idl` with `[Unimplemented]` and returns `undefined`. |
|    |  attribute  |  protocol  |  Return  Location object's url's scheme, followed by ":".  |
|    |  attribute  |  href  |  Return this Location object's url, serialized.  |
|    |  attribute  |  origin  | Return the serialization of this Location object's url's origin.  |
|    |  attribute  |  host  |  Return url's host, serialized, followed by ":" and url's port, serialized.  |
|    |  attribute  |  hostname  | Return this Location object's url's host, serialized.  |
|    |  attribute  |  port  | Return this Location object's url's port. Can be set, to navigate to the same URL with a changed port.  |
|    |  attribute  |  pathname  |  Return "/", followed by the strings in url's path (including empty strings), separated from each other by "/".  |
|    |  attribute  |  search  |  Return "?", followed by this Location object's url's query.  |
|    |  attribute  |  hash  |  Return "#", followed by this Location object's url's fragment.  |
|    |  method  |  assign(DOMString url)  |  Loads the resource at the URL provided in parameter.  |
|    |  method  |  replace(DOMString url)  |  Replaces the current resource with the URL provided in parameter.  |
|    |  method  |  reload()  |  Reloads the resource from the current URL.  |
| [MediaSource](https://w3c.github.io/media-source/#mediasource) | interface | MediaSource |The MediaSource object represents a source of media data for an HTMLMediaElement. |
|  | enum | ReadyState | "closed", "open", "ended" |
|  | enum | EndOfStreamError  | "network", "decode" |
|  | attribute | sourceBuffers | Contains the list of SourceBuffer objects associated with this MediaSource. |
|  | attribute | activeSourceBuffers | Contains the subset of sourceBuffers that are providing the selected video track, the enabled audio track(s), and the "showing" or "hidden" text track(s). |
|  | attribute | readyState | Indicates the current state of the MediaSource object. |
|  | attribute | duration | Allows the web application to set the presentation duration. |
|  | method | void endOfStream(optional EndOfStreamError error) | Signals the end of the stream. |
|  [SourceBuffer](https://w3c.github.io/media-source/#sourcebuffer)  | interface | SourceBuffer | Represents a chunk of media to be passed into an HTMLMediaElement and played, via a MediaSource object. |
|    |  enum  |  AppendMode  |  "segments", "sequence"  |
|    |  attribute  |  mode  |  Controls how a sequence of media segments are handled  |
|    |  attribute  |  updating  |  Return whether the asynchronous continuation of an appendBuffer() or remove() operation is still being processed  |
|    |  attribute  |  buffered  |  Return what TimeRanges are buffered in the SourceBuffer  |
|    |  attribute  |  textTracks  |  Return The list of TextTrack objects created by this object  |
|    |  attribute  |  appendWindowStart  |  The presentation timestamp for the start of the append window  |
|    |  attribute  |  appendWindowEnd  |  The presentation timestamp for the end of the append window  |
|    |  attribute  |  onupdatestart  |  The event handler for the updatestart event  |
|    |  attribute  |  onupdate  |  The event handler for the update event  |
|    |  attribute  |  onupdateend  |  The event handler for the updateend event  |
|    |  attribute  |  onerror  |  The event handler for the error event  |
|    |  attribute  |  onabort  |  The event handler for the abort event  |
|    |  method  |  void appendBuffer(BufferSource data)  |  Appends the segment data in an BufferSource to the source buffer |
|    |  method  |  void remove(double start, unrestricted double end)  |  Removes media for a specific time range  |
| [SourceBufferList](https://w3c.github.io/media-source/#sourcebufferlist) | interface | SourceBufferList | Represents a simple container list for multiple SourceBuffer objects. |
|    | attribute | length |  Return number of SourceBuffer objects in the list.  |
|    |  method  |  SourceBuffer[unsigned long index]  |  Return SourceBuffer object with index  |
| [StyleSheet](https://drafts.csswg.org/cssom/#the-stylesheet-interface) | interface | StyleSheet | The StyleSheet interface represents an abstract, base style sheet. |
| | attribute | type | Specifies the style sheet language for this style sheet. |
| | attribute | href | If the style sheet is a linked style sheet, the value of its attribute is its location. |
| | attribute | parentStyleSheet | Returns the parent CSS style sheet. |
| | attribute | title | Returns the advisory title of the current style sheet. |
| | attribute | media | Returns the MediaList object that is associated with the CSS style sheet. |
| | attribute | disabled | Indicates whether the style sheet is prevented from applying to the document. A style sheet may be disabled by manually setting this property to true. |
| | attribute | ownerNode | Returns a Node associating this style sheet with the current document. |
| [StyleSheetList](https://drafts.csswg.org/cssom/#the-stylesheetlist-interface) | interface | StyleSheetList | The StyleSheetList interface represents an ordered collection of CSS style sheets. |
| | method | getter StyleSheet? item(unsigned long index) | Return the indexth CSS style sheet in the collection. |
| | attribute | length | Return the number of CSS style sheets represented by the collection. |
| [TimeRanges](https://html.spec.whatwg.org/multipage/embedded-content.html#time-ranges) | interface | TimeRanges | The TimeRanges interface represent a list of ranges (periods) of time. |
|  | attribute | length | Returns the number of ranges in the object. |
|  | method | double start(unsigned long index) | Returns the time for the start of the range with the given index. |
|  | method | double end(unsigned long index) | Returns the time for the end of the range with the given index. |
| [Touch](https://w3c.github.io/touch-events/#idl-def-touch) | interface | Touch | Describes an individual touch point for a touch event. |
| | attribute | target | The EventTarget on which the touch point started when it was first placed on the surface. |
| | attribute | screenX | The horizontal coordinate of point relative to the screen in pixels. |
| | attribute | screenY | The vertical coordinate of point relative to the screen in pixels. |
| | attribute | clientX | The horizontal coordinate of point relative to the viewport in pixels, excluding any scroll offset. |
| | attribute | clientY | The vertical coordinate of point relative to the viewport in pixels, excluding any scroll offset. |
| | attribute | pageX | The horizontal coordinate of point relative to the viewport in pixels, including any scroll offset. |
| | attribute | pageY | The vertical coordinate of point relative to the viewport in pixels, including any scroll offset. |
| [TouchInit](https://w3c.github.io/touch-events/#idl-def-touchinit) | dictionary | TouchInit | Dictionary that is used to create TouchInit. |
| | attribute | target | Initializes the target attribute of the Touch object |
| | attribute | screenX | Initializes the screenX attribute of the Touch object |
| | attribute | screenY | Initializes the screenY attribute of the Touch object |
| | attribute | clientX | Initializes the clientX attribute of the Touch object |
| | attribute | clientY | Initializes the clientY attribute of the Touch object |
| | attribute | pageX | Initializes the pageX attribute of the Touch object |
| | attribute | pageY | Initializes the pageY attribute of the Touch object |
| [TouchList](https://w3c.github.io/touch-events/#idl-def-touchlist) | interface | TouchList | Defines a list of individual points of contact for a touch event. |
| | attribute | length | Returns the number of Touch objects in the list |
| [Window](https://html.spec.whatwg.org/#the-window-object) | interface | Window | The Window has an associated Document, which is a Document object. |
|  | attribute | window | Returns window. |
|  | attribute | top | Returns window for the top-level browsing context. |
|  | attribute | parent | Returns parent window. |
|  | attribute | frameElement | Returns the Element for the browsing context container. Returns null if there isn’t one, and in cross-origin situations. |
|  | attribute | document | Returns the document associated with window. |
|  | attribute | name | Gets/sets the name of the window. |
|  | attribute | location | Return this Window object's Location object. |
|  | attribute | history | Return the object implementing the History interface for this Window object's associated Document. |
|  | attribute | localStorage | Returns the `Storage` object for the origin's persistent storage area. |
|  | attribute | sessionStorage | Returns the `Storage` object for the origin's session storage area (cleared when the browsing context is destroyed). |
|  | attribute | navigator | Return an instance of the Navigator interface, which represents the identity and state of the user agent (the client), and allows Web pages to register themselves as potential protocol and content handlers |
|  | attribute | frames | Return Window object's browsing context's WindowProxy object. |
|  | attribute | length | Return the number of document-tree child browsing contexts of this Window object. |
|  | attribute | self | Returns window. (Per HTML spec equivalent to `window` and `frames`.) |
|  | attribute | customElements | Returns the [CustomElementRegistry](https://html.spec.whatwg.org/multipage/custom-elements.html#customelementregistry) for this Window. `define()`, `get()`, `getName()`, `whenDefined()`, and `upgrade()` are implemented, including `[CEReactions]` and the `extends` definition option. |
|  | method | void alert(optional DOMString message = "") | Displays a modal dialog with the given message. LWE prints the message via TTS instead of opening a real dialog. |
|  | method | void focus() | Moves the focus to the window's document, within the page: it does not raise the embedder's window. |
|  | method | void blur() | Callable but a no-op (logs `Unsupported Window function: blur`). |
|  | method | postMessage(message, targetOrigin, transfer) / postMessage(message, options) | Delivers a message to a window. `WindowPostMessageOptions` accepts `transfer` and defaults `targetOrigin` to `/` (same origin). |
|  | attribute | locationbar / menubar / personalbar / scrollbars / statusbar / toolbar | Return six distinct [BarProp](https://html.spec.whatwg.org/multipage/nav-history-apis.html#barprop) objects. `visible` is always `true` because the engine never opens popup windows. |
|  | attribute | isSecureContext | Returns whether the top-level document's URL is potentially trustworthy (always `true` when the embedder disables web security). Exposed on `Window` only; workers do not have it. |
|  | misc | **Unsupported in LWE** (`[Unimplemented]` in `Window.idl`) | `close`, `closed`, `stop`, `open(url, target, features)`, `opener`, `confirm`, `prompt`, `print`, `status`, `applicationCache`, `external`, `captureEvents`/`releaseEvents`, `moveTo`/`moveBy`/`resizeTo`/`resizeBy`, `screenX`/`screenY`. `requestIdleCallback`/`cancelIdleCallback`, `screenLeft`/`screenTop` are not in IDL at all. |
| [Window](https://www.w3.org/TR/cssom-view-1/#extensions-to-the-window-interface) | enum | ScrollBehavior | "auto", "instant", "smooth" |
|  | attribute | innerWidth | Return the viewport width including the size of a rendered scroll bar (if any), or zero if there is no viewport.  |
|  | attribute | innerHeight | Return the viewport height including the size of a rendered scroll bar (if any), or zero if there is no viewport. |
|  | attribute | outerWidth / outerHeight | The engine draws no window frame, so these equal `innerWidth` / `innerHeight`. |
|  | attribute | scrollX | property of the Window interface returns the number of pixels that the document is currently scrolled horizontally |
|  | attribute | scrollY | property of the Window interface returns the number of pixels that the document is currently scrolled vertically |
|  | attribute | pageXOffset | property of the Window interface returns the number of pixels that the document is currently scrolled horizontally |
|  | attribute | pageYOffset | property of the Window interface returns the number of pixels that the document is currently scrolled vertically |
|  | method | scroll(optional ScrollToOptions) | Scrolls the window to a particular place in the document. |
|  | method | scroll(x, y) | Scrolls the window to a particular place in the document. |
|  | method | scrollTo(optional ScrollToOptions) | Scrolls the window to a particular place in the document. |
|  | method | scrollTo(x, y) | Scrolls the window to a particular place in the document. |
|  | method | scrollBy(optional ScrollToOptions) | Scrolls the window by the given delta. |
|  | method | scrollBy(x, y) | Scrolls the window by the given delta. |
| [Window](https://www.w3.org/TR/animation-timing/#Window-interface-extensions) | method | unsigned long requestAnimationFrame(FrameRequestCallback callback) | Used to signal to the user agent that a script-based animation needs to be resampled. |
| | method | void cancelAnimationFrame(unsigned long handle) | Used to cancel a previously made request to schedule an animation frame update. |
| | callback | FrameRequestCallback | `void (DOMHighResTimeStamp time)` — invoked once before the next repaint with the current high-resolution timestamp. |
| [Window](https://drafts.csswg.org/cssom/#extensions-to-the-window-interface) | method | CSSStyleDeclaration getComputedStyle(Element elt, optional CSSOMString? pseudoElt) | Gives the values of all the CSS properties of an element after applying the active stylesheets and resolving any basic computation those values may contain. |
| [Window](https://drafts.csswg.org/cssom-view/#extensions-to-the-window-interface) | method | MediaQueryList matchMedia(CSSOMString query) | Returns a new MediaQueryList object representing the parsed results of the specified media query string. |
| | attribute | screen | Returns a reference to the screen object associated with the window. |
| | attribute | devicePixelRatio | Returns the ratio between physical pixels and device independent pixels in the current display. |
| [WindowOrWorkerGlobalScope](https://html.spec.whatwg.org/multipage/webappapis.html#windoworworkerglobalscope) | interface mixin | WindowOrWorkerGlobalScope | Mixin shared between `Window` and worker globals. Exposes the read-only boolean `isSecureContext`. `[NoInterfaceObject]`. |
|  | method | DOMString btoa(DOMString data) | Returns the base64 encoding of `data`. |
|  | method | DOMString atob(DOMString data) | Decodes a base64 string. Throws `InvalidCharacterError` on invalid input. |
|  | method | undefined queueMicrotask(VoidFunction callback) | Queues `callback` to run as a microtask. |
|  | method | any structuredClone(any value, optional StructuredSerializeOptions options) | Deep-clones `value` and transfers eligible resources across realms. Supports `File`, `FileList`, `ImageData`, `DOMMatrix`, `DOMMatrixReadOnly`, and `ImageBitmap`. |
|  | attribute | boolean crossOriginIsolated | Exposed on Window and worker globals. Returns false. |
|  | misc | `origin` serializes the global object's security origin. Timers (`setTimeout`/`setInterval`/`clearTimeout`/`clearInterval`) are listed under `WindowTimers` and reach through this mixin. |  |
|  | method | Promise<ImageBitmap> createImageBitmap(ImageBitmapSource image, optional ImageBitmapOptions options) | Creates a bitmap from a given source, optionally cropped to contain only a portion of that source |
|  | method | Promise<ImageBitmap> createImageBitmap(ImageBitmapSource image, long sx, long sy, long sw, long sh, optional ImageBitmapOptions options) | Creates a bitmap from a given source, optionally cropped to contain only a portion of that source |
| [Named Access on the Window Object](https://html.spec.whatwg.org/multipage/browsers.html#named-access-on-the-window-object) | misc | window[id] | Named access on the Window object returns the indicated element, where id is a non-empty ID of an HTML element in the current document. |
| [Screen](https://drafts.csswg.org/cssom-view/#the-screen-interface) | interface | Screen | Returned by `window.screen`. |
|  | attribute | width / height | Output device dimensions in CSS pixels. |
|  | attribute | availWidth / availHeight | Available output dimensions. On LWE these equal `width`/`height`. |
|  | attribute | colorDepth / pixelDepth | Color/pixel depth in bits. LWE returns 24. |
|  | misc | Not exposed: `orientation`, `availLeft`, `availTop`, `onchange`. The Screen Orientation API is unavailable. | |
|  [ScrollOptions](https://www.w3.org/TR/cssom-view-1/#dictdef-scrolloptions) | dictionary | ScrollOptions |  |
|    | attribute | behavior | Initializes the behavior attribute of the ScrollOptions object |
|  [ScrollToOptions](https://www.w3.org/TR/cssom-view-1/#dictdef-scrolltooptions) | dictionary | ScrollToOptions |  |
|    | attribute | left | Initializes the left attribute of the ScrollToOptions object |
|    | attribute | top | Initializes the top attribute of the ScrollToOptions object |
| [URL](https://url.spec.whatwg.org/#url) | interface | URL | The URLinterface represent an object providing static methods used for creating object URLs. |
| | constructor | URL(DOMString url, optional DOMString base) | Create a new URL |
|  | attribute | href | A DOMString containing the whole URL. |
|  | attribute | origin | A DOMString containing the origin of the URL, that is its scheme, its domain and its port. |
|  | attribute | protocol | A DOMString containing the protocol scheme of the URL, including the final ':'. |
|  | attribute | username | A DOMString containing the username specified before the domain name. |
|  | attribute | password | A DOMString containing the password specified before the domain name. |
|  | attribute | host | A DOMString containing the host, that is the hostname, a ':', and the port of the URL. |
|  | attribute | hostname | A DOMString containing the domain of the URL. |
|  | attribute | port | A DOMString containing the port number of the URL. |
|  | attribute | pathname | A DOMString containing an initial '/' followed by the path of the URL. |
|  | attribute | search | A DOMString containing a '?' followed by the parameters of the URL. |
|  | attribute | hash | A DOMString containing a '#' followed by the fragment identifier of the URL. |
|  | method | static DOMString createObjectURL(Blob blob) | Returns a DOMString containing a unique blob URL, that is a URL with blob: as its scheme, followed by an opaque string uniquely identifying the object in the browser. |
|  | method | static DOMString createObjectURL(MediaSource mediaSource) | Returns a DOMString containing a unique blob URL, that is a URL with media source: as its scheme, followed by an opaque string uniquely identifying the object in the browser. |
|  | method | static void revokeObjectURL(DOMString url) | Revokes an object URL previously created using URL.createObjectURL() |
| [WindowTimers](https://www.w3.org/TR/html5/webappapis.html#timers) | method | long setTimeout(TimerHandler handler, optional long timeout = 0, any... arguments) | Calls a function or evaluates an expression after a specified number of milliseconds. |
|  | method | void clearTimeout(optional long handle = 0) | Clears a timer set with setTimeout(). |
|  | method | long setInterval(TimerHandler handler, optional long timeout = 0, any... arguments) | Calls a function or evaluates an expression at specified intervals (in milliseconds). |
|  | method | void clearInterval(optional long handle = 0) | Clears a timer set with setInterval(). |
|  | typedef | (DOMString or Function) TimerHandler | |
| [ElementContentEditable](https://html.spec.whatwg.org/multipage/interaction.html#elementcontenteditable) | interface |  |  |
|  | attribute | contentEditable | contentEditable property is used to indicate whether or not the element is editable. |
|  | attribute | isContentEditable | returns a Boolean that is true if the contents of the element are editable; otherwise it returns false.|

## Events

This section describes the complete list of supported events by LWE. Please note
that only the attributes and methods mentioned explicitly in this section are
supported.

| Interface | Type | Name | Description |
|-----------|------|------|-------------|
| [Event](https://dom.spec.whatwg.org/#interface-event) | interface | Event | Includes the legacy `returnValue` attribute for cancellation. |
| | constructor | Event(DOMString type, optional EventInit eventInitDict) | Creates a new Event object. |
| | constant | NONE = 0 | Events not currently dispatched are in this phase. |
| | constant | CAPTURING_PHASE = 1 | When an event is dispatched to an object that participates in a tree it will be in this phase before it reaches its target attribute value. |
| | constant | AT_TARGET = 2 | When an event is dispatched it will be in this phase on its target attribute value. |
| | constant | BUBBLING_PHASE = 3 | When an event is dispatched to an object that participates in a tree it will be in this phase after it reaches its target attribute value. |
| | attribute | bubbles | Returns true or false depending on how event was initialized. True if event goes through its target attribute value’s ancestors in reverse tree order, and false otherwise. |
| | attribute | cancelable | Returns true or false depending on how event was initialized. Its return value does not always carry meaning, but true can indicate that part of the operation during which event was dispatched, can be canceled by invoking the preventDefault() method. |
| | attribute | currentTarget | Returns the object whose event listener’s callback is currently being invoked. |
| | attribute | defaultPrevented | Returns true if preventDefault() was invoked successfully to indicate cancellation, and false otherwise. |
| | attribute | eventPhase | Returns the event’s phase, which is one of NONE, CAPTURING_PHASE, AT_TARGET, and BUBBLING_PHASE. |
| | attribute | target | Returns the object to which event is dispatched. |
| | attribute | isTrusted | Returns true when the event was generated by a user action, and false when the event was created or modified by a script or dispatched via dispatchEvent. |
| | attribute | timeStamp | Returns the creation time of event as the number of milliseconds that passed since 00:00:00 UTC on 1 January 1970. |
| | attribute | type | Returns the type of event, e.g. "click, "hashchange", or "submit" |
| | method | void stopPropagation() | When dispatched in a tree, invoking this method prevents event from reaching any objects other than the current object. |
| | method | void stopImmediatePropagation() | Invoking this method prevents event from reaching any registered event listeners after the current one finishes running and, when dispatched in a tree, also prevents event from reaching any other objects. |
| | method | void preventDefault() | If invoked when the cancelable attribute value is true, and while executing a listener for the event with passive set to false, signals to the operation that caused event to be dispatched that it needs to be canceled. |
| | dictionary | EventInit::bubbles = false | Initializes an Event object with bubbles. |
| | dictionary | EventInit::cancelable = false | Initializes an Event object with cancelable. |
| [CustomEvent](https://www.w3.org/TR/dom/#interface-customevent) | interface | CustomEvent | Events using the CustomEvent interface can be used to carry custom data. |
| | constructor | CustomEvent(DOMString type, optional CustomEventInit eventInitDict) | Create a new CustomEvent. |
| | attribute | detail | Returns any custom data event was created with. Typically used for synthetic events. |
| [FocusEvent](https://w3c.github.io/uievents/#interface-focusevent) | interface | FocusEvent | The FocusEvent interface represents focus-related events like focus, blur, focusin, or focusout. |
| | constructor | FocusEvent(DOMString type, optional FocusEventInit eventInitDict) | Create a new FocusEvent |
| | attribute | relatedTarget | Used to identify a secondary EventTarget related to a Focus event, depending on the type of event. |
| [GlobalEventHandlers](https://html.spec.whatwg.org/multipage/webappapis.html#globaleventhandlers) | partial<br>interface | GlobalEventHandlers | The GlobalEventHandlers are the event handlers common to several interfaces like HTMLElement, Document, or Window. |
| | attribute | onabort | Fired at the Window when the download was aborted by the user |
| | attribute | onblur | Fired at nodes when they stop being focused |
| | attribute | oncanplay | Fired when the user agent can resume playback of the media data, but estimates that if playback were to be started now, the media resource could not be rendered at the current playback rate up to its end without having to stop for further buffering of content. |
| | attribute | oncanplaythrough | Fired when the user agent estimates that if playback were to be started now, the media resource could be rendered at the current playback rate all the way to its end without having to stop for further buffering. |
| | attribute | onchange | Fired at controls when the user commits a value change. |
| | attribute | onclick | Fired when the click event is raised. |
| | attribute | ondurationchange | Fired when the duration attribute has just been updated. |
| | attribute | onemptied | Fired when a media element whose networkState was previously not in the NETWORK_EMPTY state has just switched to that state. |
| | attribute | onended | Fired when playback has stopped because the end of the media resource was reached. |
| | attribute | onerror | Fired when the error event is raised. |
| | attribute | onfocus | Fired when the focus event is raised. |
| | attribute | oninput | Fired at controls when the user changes the value, before the change is committed. |
| | attribute | onkeydown | Fired when the keydown event is raised. |
| | attribute | onkeypress | Fired when the keypress event is raised. |
| | attribute | onkeyup | Fired when the keyup event is raised. |
| | attribute | onload | Fired when the load event is raised. |
| | attribute | onloadeddata | Fired when the user agent can render the media data at the current playback position for the first time. |
| | attribute | onloadedmetadata | Fired when the user agent has just determined the duration and dimensions of the media resource and the text tracks are ready. |
| | attribute | onloadstart | Fired when the user agent begins looking for media data, as part of the resource selection algorithm. |
| | attribute | onmousedown | Fired when a mouse button is pressed over the element. |
| | attribute | onmousemove | Fired when the pointer moves over the element. |
| | attribute | onmouseup | Fired when a mouse button is released over the element. |
| | attribute | onmouseenter | Fired when the pointer enters the element (does not bubble). |
| | attribute | onmouseleave | Fired when the pointer leaves the element (does not bubble). |
| | attribute | onmouseout | Fired when the pointer exits the element. |
| | attribute | onmouseover | Fired when the mouseover event is raised. |
| | attribute | onpointerdown | Fired when a pointer becomes active over the element. (Other `onpointer*` handlers are listed in the **Unsupported** row below.) |
| | attribute | onpointermove | Fired when a pointer changes coordinates. |
| | attribute | onpointerup | Fired when a pointer is no longer active. |
| | attribute | onscroll | Fired when the document view or an element has scrolled. |
| | attribute | ontouchstart | Fired when a touch point is placed on the touch surface. **Build flag:** `STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS` (`ENABLE_LEGACY_TOUCH_EVENT_APIS=1`, default off). |
| | attribute | ontouchend | Fired when a touch point is removed from the touch surface. **Build flag:** `STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS` (`ENABLE_LEGACY_TOUCH_EVENT_APIS=1`, default off). |
| | attribute | ontouchmove | Fired when a touch point is moved along the touch surface. **Build flag:** `STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS` (`ENABLE_LEGACY_TOUCH_EVENT_APIS=1`, default off). |
| | attribute | ontouchcancel | Fired when a touch point has been disrupted. **Build flag:** `STARFISH_ENABLE_LEGACY_TOUCH_EVENT_APIS` (`ENABLE_LEGACY_TOUCH_EVENT_APIS=1`, default off). |
| | attribute | onsubmit | Fired at a `<form>` when it is submitted. |
| | attribute | onselect | Fired at an `<input>`/`<textarea>` when its selection changes. |
| | attribute | onpause | Fired when the element has been paused. |
| | attribute | onplay | Fired when the element is no longer paused. Fired after the play() method has returned, or when the autoplay attribute has caused playback to begin. |
| | attribute | onplaying | Fired when playback is ready to start after having been paused or delayed due to lack of media data. |
| | attribute | onprogress | Fired when the user agent is fetching media data. |
| | attribute | onratechange | Fired when either the defaultPlaybackRate or the playbackRate attribute has just been updated. |
| | attribute | onwheel | Receives a bubbling, cancelable wheel event before platform wheel scrolling. |
| | attribute | onresize | Fired at the Window when the viewport is resized. |
| | misc | **Multimedia-gated handlers** (only fire when `STARFISH_ENABLE_MULTIMEDIA` is on) | `oncanplay`, `oncanplaythrough`, `ondurationchange`, `onemptied`, `onended`, `onloadeddata`, `onloadedmetadata`, `onpause`, `onplay`, `onplaying`, `onratechange`, `onseeked`, `onseeking`, `onstalled`, `onsuspend`, `ontimeupdate`, `onvolumechange`, `onwaiting`. Without the flag, the handler attribute still parses but the event never fires. |
| | misc | **Unsupported in LWE** (IDL `[Unimplemented]` — assigning to the handler succeeds, but the `on*` handler is not invoked) | `onauxclick`, `oncancel`, `onclose`, `oncontextmenu`, `oncuechange`, `ondblclick`, `ondrag`/`ondragend`/`ondragenter`/`ondragexit`/`ondragleave`/`ondragover`/`ondragstart`/`ondrop`, `oninvalid`, `onloadend`, `onreset`, `onshow`, `onpointerover`/`onpointerenter`/`onpointercancel`/`onpointerout`/`onpointerleave`/`ongotpointercapture`/`onlostpointercapture`/`onpointerrawupdate`. **Drag-and-drop is unsupported on LWE.** (`gotpointercapture` and `lostpointercapture` events do fire via `addEventListener`, even though the `ongotpointercapture`/`onlostpointercapture` IDL attributes remain `[Unimplemented]`.) |
| [SubmitEvent](https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#the-submitevent-interface) | interface | SubmitEvent | Window-exposed constructor and readonly `submitter`. Form submission events identify the submit button when present. |
| [ToggleEvent](https://html.spec.whatwg.org/multipage/interaction.html#the-toggleevent-interface) | interface | ToggleEvent | Window-exposed constructor; readonly `oldState`, `newState`, and shadow-retargeted `source`. Details fires trusted, non-bubbling, non-cancelable toggle events. |
| | handler | ontoggle | Supported on GlobalEventHandlers; includes the HTML `ontoggle` content attribute. |
| [InputEvent](https://w3c.github.io/input-events/#interface-InputEvent) | interface | InputEvent | The InputEvent interface represents an event notifying of editable content change. |
| | attribute | data | Returns a DOMString with the inserted characters. |
| [MouseEvent](https://w3c.github.io/uievents/#idl-mouseevent) | interface | MouseEvent |  |
| | attribute | screenX | The horizontal coordinate at which the event occurred relative to the origin of the screen |
| | attribute | screenY | The vertical coordinate at which the event occurred relative to the origin of the screen |
| | attribute | clientX | The horizontal coordinate at which the event occurred relative to the viewport |
| | attribute | clientY | The vertical coordinate at which the event occurred relative to the viewport |
| | attribute | button | Indicates which button was pressed on the mouse to trigger the event |
| | attribute | buttons | Indicates which buttons are pressed on the mouse when the event is triggered. |
| | attribute | relatedTarget | Used to identify a secondary EventTarget related to a UI event, depending on the type of event |
| | method | initMouseEvent | Initializes attributes of a MouseEvent object. |
| [MouseEventInit](https://w3c.github.io/uievents/#idl-mouseeventinit) | dictionary | MouseEventInit |  |
| | attribute | screenX | Initializes the screenX attribute of the MouseEvent object |
| | attribute | screenY | Initializes the screenY attribute of the MouseEvent object |
| | attribute | clientX | Initializes the clientX attribute of the MouseEvent object |
| | attribute | clientY | Initializes the clientY attribute of the MouseEvent object |
| | attribute | button | Initializes the button attribute of the MouseEvent object |
| | attribute | buttons | Initializes the buttons attribute of the MouseEvent object |
| | attribute | relatedTarget | Initializes the relatedTarget attribute of the MouseEvent object |
| [KeyboardEvent](https://w3c.github.io/uievents/#interface-keyboardevent) | interface | KeyboardEvent | KeyboardEvent objects describe a user interaction with the keyboard. Each event describes a key; the event type (keydown, keypress, or keyup) identifies what kind of activity was performed. |
|  | constant | DOM_KEY_LOCATION_STANDARD = 0x00 |  |
|  | constant | DOM_KEY_LOCATION_LEFT = 0x01 |  |
|  | constant | DOM_KEY_LOCATION_RIGHT = 0x02 |  |
|  | constant | DOM_KEY_LOCATION_NUMPAD = 0x03 |  |
|  | attribute | key | Returns the key value of the key pressed. |
|  | attribute | code | Returns a string that identifies the physical key being pressed. |
|  | attribute | ctrlKey | Returns a Boolean that is true if the Ctrl key was active when the key event was generated. |
|  | attribute | shiftKey | Returns a Boolean that is true if the Shift key was active when the key event was generated. |
|  | attribute | altKey | Returns a Boolean that is true if the Alt key was active when the key event was generated. |
|  | attribute | metaKey | Returns a Boolean that is true if the Meta key was active when the key event was generated. |
|  | attribute | repeat | Returns a Boolean that is true if the key has been pressed in a sustained manner. |
|  | attribute | keyCode | Returns a Number representing a system and implementation dependent numerical code identifying the unmodified value of the pressed key. |
| [KeyboardEventInit](https://w3c.github.io/uievents/#idl-keyboardeventinit) | dictionary | KeyboardEventInit |  |
|  | attribute | key | Initializes the key attribute of the KeyboardEvent object to the unicode character string representing the meaning of a key after taking into account all keyboard modifiers (such as shift-state). This value is the final effective value of the key. |
|  | attribute | code | Initializes the code attribute of the KeyboardEvent object to the unicode character string representing the key that was pressed, ignoring any keyboard modifications such as keyboard layout. |
|  | attribute | repeat | Initializes the repeat attribute of the KeyboardEvent object. |
| [ProgressEvent](https://www.w3.org/TR/progress-events/#interface-progressevent) | interface | ProgressEvent | The ProgressEvent interface represents events measuring progress of an underlying process, like an HTTP request (for an XMLHttpRequest, or the loading of the underlying resource of an \<img\>, \<audio\>, \<video\>, \<style\> or \<link\>). |
| | constructor | ProgressEvent(DOMString type, optional FocusEventInit eventInitDict) | Create a new ProgressEvent |
| | attribute | lengthComputable | Is a Boolean flag indicating if the total work to be done, and the amount of work already done, by the underlying process is calculable. In other words, it tells if the progress is measurable or not. |
| | attribute | loaded | Is an unsigned long long representing the amount of work already performed by the underlying process. The ratio of work done can be calculated with the property and ProgressEvent.total. When downloading a resource using HTTP, this only represent the part of the content itself, not headers and other overhead. |
| | attribute | total | Is an unsigned long long representing the total amount of work that the underlying process is in the progress of performing. When downloading a resource using HTTP, this only represent the content itself, not headers and other overhead. |
| [UIEvent](https://w3c.github.io/uievents/#interface-UIEvent) | interface | UIEvent | The UIEvent interface provides specific contextual information associated with User Interface events. |
| | attribute | view | The view attribute identifies the Window from which the event was generated |
| | attribute | detail | Specifies some detail information about the Event, depending on the type of event. |
| [UIEventInit](https://w3c.github.io/uievents/#dictdef-uieventinit) | dictionary | UIEventInit | Dictionary that is used to create UIEvent. |
| | attribute | view | Should be initialized to the Window object of the global environment in which this event will be dispatched |
| | attribute | detail | This value is initialized to a number that is application-specific. |
| [CompositionEvent](https://w3c.github.io/uievents/#events-compositionevents) | interface | CompositionEvent | Composition Events provide a means for inputing text in a supplementary or alternate manner than by Keyboard Events, in order to allow the use of characters that might not be commonly available on keyboard. |
| | attribute | data | data holds the value of the characters generated by an input method.  |
| [CompositionEventInit](https://w3c.github.io/uievents/#idl-compositioneventinit) | dictionary | CompositionEventInit | Dictionary that is used to create CompositionEvent. |
| | attribute | data | Initializes the data attribute of the CompositionEvent object to the characters generated by the IME composition. |
| [EventModifierInit](https://w3c.github.io/uievents/#dictdef-eventmodifierinit) | dictionary | EventModifierInit | The MouseEvent and KeyboardEvent interfaces share a set of keyboard modifier attributes. EventModifierInit enables authors to initialize keyboard modifier attributes of the MouseEvent and KeyboardEvent interfaces. |
| | attribute | ctrlKey | true if the Control key modifier is to be considered active, false otherwise |
| | attribute | shiftKey | true if the Shift key modifier is to be considered active, false otherwise. |
| | attribute | altKey | true if the Alt (alternative) (or Option) key modifier is to be considered active, false otherwise. |
| | attribute | metaKey | true if the Meta key modifier is to be considered active, false otherwise. |
| [TouchEvent](https://w3c.github.io/touch-events/#touchevent-interface) | interface | TouchEvent | Defines the touchstart, touchend, touchmove, and touchcancel event types. |
| | attribute | touches | A list of Touch objects for every point of contact currently touching the surface. |
| [StorageEvent](https://html.spec.whatwg.org/multipage/webstorage.html#the-storageevent-interface) | interface | StorageEvent | Represents changes in a shared storage area. |
|  | constructor | StorageEvent | Creates a storage event with optional key, values, URL, and storage area. |
|  | attributes | key, oldValue, newValue, url, storageArea | Describe the mutation and the recipient's storage area. |
|  | method | initStorageEvent() | Initializes a legacy storage event. |
| [MessageEvent](https://html.spec.whatwg.org/multipage/comms.html#messageevent) | interface | MessageEvent |Messages in server-sent events, Web sockets, cross-document messaging, channel messaging, and broadcast channels use the MessageEvent interface for their message events. |
| | attribute | data | Returns the data of the message. |
| | attribute | origin | Returns the origin of the message, for server-sent events and cross-document messaging. |
| | attribute | lastEventId | Returns the last event ID string, for server-sent events. |
| | attribute | source | Returns the WindowProxy of the source window, for cross-document messaging, and the MessagePort being attached, in the connect event fired at SharedWorkerGlobalScope objects. |
| | attribute | ports | Returns the MessagePort array sent with the message, for cross-document messaging and channel messaging. |
| [MediaQueryListEvent](https://drafts.csswg.org/cssom-view/#mediaquerylistevent) | interface | MediaQueryListEvent | The MediaQueryListEvent object stores information on the changes that have happened to a MediaQueryList object. |
| | attribute | media | A DOMString representing a serialized media query. |
| | attribute | matches | A Boolean that returns true if the document currently matches the media query list, or false if not. |
| [MediaQueryListEventInit](https://drafts.csswg.org/cssom-view/#dictdef-mediaquerylisteventinit) | dictionary | MediaQueryListEventInit | Dictionary that is used to create MediaQueryListEvent. |
| | attribute | media | Returns the value it was initialized to. |
| | attribute | matches | Returns the value it was initialized to. |
| [PromiseRejectionEvent](https://html.spec.whatwg.org/multipage/webappapis.html#the-promiserejectionevent-interface) | interface | PromiseRejectionEvent | Represents events that are dispatched when a JavaScript Promise is rejected. |
| | constructor | PromiseRejectionEvent(DOMString type, PromiseRejectionEventInit eventInitDict) | Creates a new PromiseRejectionEvent object. |
| | attribute | promise | The Promise that was rejected. |
| | attribute | reason | The reason the Promise was rejected. |
| [PageTransitionEvent](https://html.spec.whatwg.org/multipage/nav-history-apis.html#the-pagetransitionevent-interface) | interface | PageTransitionEvent | The event class of `pageshow` and `pagehide`; constructible with a `PageTransitionEventInit`. |
| | attribute | persisted | Always false for events the engine fires (no back/forward cache). |
| [PromiseRejectionEventInit](https://html.spec.whatwg.org/multipage/webappapis.html#the-promiserejectionevent-interface) | dictionary | PromiseRejectionEventInit | Dictionary that is used to create PromiseRejectionEvent. |
| | attribute | promise | Required. The Promise that was rejected. |
| | attribute | reason | The reason the Promise was rejected. |
| [WindowEventHandlers](https://html.spec.whatwg.org/multipage/webappapis.html#windoweventhandlers) | partial<br>interface | WindowEventHandlers | WindowEventHandlers are the event handlers common to several interfaces like Window, or HTMLBodyElement and  HTMLFrameSetElement. Each of these interfaces can implement additional specific event handlers. |
| | attribute | onmessage | Fired at an object when it receives a message. |
| | attribute | onmessageerror | Fired at an object when it receives a message that cannot be deserialized. |
| | attribute | onhashchange | Fired at the `Window` when the fragment identifier of the URL changes. (Gated by `STARFISH_WEBWORKER_NOT_HOST` — only on the host page, not in workers.) |
| | attribute | onrejectionhandled | Fired when a rejected JavaScript Promise is handled. |
| | attribute | onunhandledrejection | Fired when a JavaScript Promise is rejected without a handler. |
| | attribute | onunload | Fired at the Window object when the page is going away. |
| | attribute | onpageshow | Fired at the `Window` as a `PageTransitionEvent` (`persisted` false) right after `load`. Its target is the `Window`, not the `Document` (the legacy target override is not applied). |
| | attribute | onpagehide | Fired at the `Window` as a `PageTransitionEvent` (`persisted` false) when a shown page is unloaded, before `unload`. |
| | misc | **Unsupported in LWE** (`[Unimplemented]` — never fire) | `onafterprint`, `onbeforeprint`, `onbeforeunload`, `onlanguagechange`, `onoffline`, `ononline`, `onpopstate`, `onstorage`. |
| [SecurityPolicyViolationEventInit](https://www.w3.org/TR/CSP2/#securitypolicyviolationeventinit-interface) | dictionary | SecurityPolicyViolationEventInit | Dictionary that is used to create SecurityPolicyViolationEvent. |
| | attribute | blockedURI | Returns the requested URL of the resource that was prevented from loading. |
| | attribute | violatedDirective | Returns the policy directive that was violated. |
| [AnimationEvent](https://drafts.csswg.org/css-animations/#events) | interface | AnimationEvent | Provides specific contextual information associated with Animation events. |
| | attribute | animationName | Returns the value of the animation-name property of the animation that fired the event. |
| | attribute | elapsedTime | Returns the amount of time the animation has been running, in seconds, when this event fired, excluding any time the animation was paused. |
| | attribute | onanimationstart | Occurs at the start of the animation. If there is an animation-delay then this event will fire once the delay period has expired. |
| | attribute | onanimationend | occurs when the animation finishes. In this case the value of the elapsedTime member of the event is equal to the active duration. |
| [AnimationEventInit](https://drafts.csswg.org/css-animations/#events) | dictionary  | AnimationEventInit | Dictionary that is used to create AnimationEvent. |
| | attribute | animationName | Returns the value it was initialized to. |
| | attribute | elapsedTime | Returns the value it was initialized to. |
| [TransitionEvent](https://drafts.csswg.org/css-transitions/#interface-transitionevent) | interface | TransitionEvent | Fired when a CSS transition completes (`transitionend`) or is cancelled (`transitioncancel`). Constructor `new TransitionEvent(type, init)` is supported. |
| | attribute | propertyName | The name of the CSS property the transition is associated with. |
| | attribute | elapsedTime | Time, in seconds, the transition had been running at the time the event fired (`transition-delay` is not counted). |
| | attribute | pseudoElement | The pseudo-element on which the transition ran (e.g. `"::before"`); empty string if not on a pseudo-element. **`[Unimplemented]` in `TransitionEventInit`** — read as the default empty string. |
| [ErrorEvent](https://html.spec.whatwg.org/multipage/webappapis.html#the-errorevent-interface) | interface | ErrorEvent | Fired at the global object when an uncaught script error or rejected promise occurs. Constructor `new ErrorEvent(type, init)` is supported. See also the audit row in the Events appendix below for `document.createEvent('ErrorEvent')` caveat. |
| | attribute | message, filename, lineno, colno, error | The error description, source URL, line/column, and the optional `Error` instance, all round-tripped through the constructor. |
| [CloseEvent](https://html.spec.whatwg.org/multipage/web-sockets.html#the-closeevent-interface) | interface | CloseEvent | Fired at a `WebSocket` when the connection closes. Constructor `new CloseEvent(type, init)` is supported. |
| | attribute | wasClean | Whether the connection was cleanly closed. |
| | attribute | code | The WebSocket connection close code. |
| | attribute | reason | The WebSocket connection close reason string. |

## Obsolete

This section describes the list of Obsolete interfaces.
To use these features, you need to define STARFISH_ENABLE_OBSOLETE_SPEC.

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| Document  | attribute | width | Returns the width of the &lt;body&gt; element of the current document in pixels. |
|  | attribute | height | Returns the height of the &lt;body&gt; element of the current document in pixels.  |
| Window  | attribute | event | Returns current dispatching event. |


## CSS

This section describes the complete list of supported CSS properties by LWE.
Please note that only the properties and values mentioned explicitly in this
section are supported.


| Type | Property | Allowed Value | Description | Note |
|------|----------|---------------|-------------|------|
| [Margin](https://www.w3.org/TR/CSS2/box.html#margin-properties) | margin | &lt;margin-width&gt;{1,4} | The margin shorthand property sets all the margin properties in one declaration | The margin properties specify the width of the margin area of a box. &lt;margin-width&gt; may take one of the following values: &lt;length&gt;, &lt;percentage&gt;, auto. (Also check [Length](https://www.w3.org/TR/CSS2/syndata.html#length-units)) |
| | margin-bottom | &lt;margin-width&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the bottom margin of an element | |
| | margin-left | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the left margin of an element | |
| | margin-right | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the right margin of an element | |
| | margin-top | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the top margin of an element | |
| [Padding](https://www.w3.org/TR/CSS2/box.html#padding-properties) | padding | &lt;padding-width&gt;{1,4} | The padding shorthand property sets all the padding properties in one declaration | &lt;padding-width&gt; may take one of the following values: &lt;length&gt;, &lt;percentage&gt; |
| | padding-bottom | &lt;length&gt; &#124; &lt;percentage&gt;	| Sets the bottom padding for an element | |
| | padding-left | &lt;length&gt; &#124; &lt;percentage&gt;	| Sets the left padding for an element | |
| | padding-right | &lt;length&gt; &#124; &lt;percentage&gt; | Sets the right padding for an element | |
| | padding-top | &lt;length&gt; &#124; &lt;percentage&gt; | Sets the top padding for an element | |
| [Border](https://www.w3.org/TR/css3-border/) | border | &lt;border-width&gt; &lt;border-style&gt; &lt;border-color&gt; | Sets all the border properties (shorthand). | The border can either be a predefined style (solid line) or it can be an image. In the former case, various properties define the style (&lt;border-style&gt;), color (&lt;border-color&gt;), and thickness (&lt;border-width&gt;) of the border. &lt;border-width&gt; may take one of the following values: thin, medium, thick, and &lt;length&gt;. &lt;border-color&gt; may take one of the following values: &lt;color&gt;, and transparent. &lt;border-style&gt; may take one of the following values: none, solid, dashed, inset, and outset. (Also check Border Properties) |
| | border-bottom | &lt;border-width&gt;   &lt;border-style&gt;   &lt;border-color&gt; | Sets all the bottom border properties (shorthand). | |
| | border-bottom-color | &lt;color&gt; &#124; transparent | Sets the color of the bottom border. | |
| | border-bottom-style | none &#124; hidden &#124; solid &#124; dashed &#124; dotted &#124; double &#124; inset &#124; outset &#124; groove &#124; ridge | Sets the style of the bottom border. | |
| | border-bottom-width | medium &#124; thin &#124; thick &#124; &lt;length&gt; | Sets the width of the bottom border. | |
| | border-color | &lt;border-color&gt;{1,4} | Sets the color of the four borders (shorthand). | |
| | border-left | &lt;border-width&gt;   &lt;border-style&gt;   &lt;border-color&gt; | Sets all the left border properties (shorthand). | |
| | border-left-color | &lt;color&gt; &#124; transparent | Sets the color of the left border. | |
| | border-left-style | none &#124; hidden &#124; solid &#124; dashed &#124; dotted &#124; double &#124; inset &#124; outset &#124; groove &#124; ridge | Sets the style of the left border. | |
| | border-left-width | medium &#124; thin &#124; thick &#124; &lt;length&gt; | Sets the width of the left border. | |
| | border-right | &lt;border-width&gt;   &lt;border-style&gt;   &lt;border-color&gt;	| Sets all the right border properties (shorthand). | |
| | border-right-color | &lt;color&gt; &#124; transparent | Sets the color of the right border. | |
| | border-right-style | none &#124; hidden &#124; solid &#124; dashed &#124; dotted &#124; double &#124; inset &#124; outset &#124; groove &#124; ridge | Sets the style of the right border. | |
| | border-right-width | medium &#124; thin &#124; thick &#124; &lt;length&gt;	| Sets the width of the right border. | |
| | border-style | &lt;border-style&gt;{1,4} | Sets the style of the four borders (shorthand). | |
| | border-top | &lt;border-width&gt; &lt;border-style&gt; &lt;border-color&gt;	| Sets all the top border properties (shorthand). | |
| | border-top-color | &lt;color&gt; &#124; transparent | Sets the color of the top border. | |
| | border-top-style | none &#124; hidden &#124; solid &#124; dashed &#124; dotted &#124; double &#124; inset &#124; outset &#124; groove &#124; ridge | Sets the style of the top border. | |
| | border-top-width | medium &#124; thin &#124; thick &#124; &lt;length&gt;	| Sets the width of the top border. | The length accepts `calc()`, here and in every other border and outline width; a negative result computes to 0. |
| | border-width | &lt;border-width&gt; | Sets the width of the four borders (shorthand). | |
| | border-image | &lt;border-image-source&gt; &#124;&#124; &lt;border-image-slice&gt; [/ &lt;border-image-width&gt; &#124; / &lt;border-image-width&gt;? / &lt;border-image-outset&gt;]? &#124;&#124; &lt;border-image-repeat&gt; | Lets you draw an image in place of an element's border-style. | |
| | border-image-source | &lt;image&gt; &#124; none | Specifies the source image used to create an element's border image. | |
| | border-image-slice | [&lt;number&gt; &#124; &lt;percentage&gt;]{1,4} && fill? | Divides the image specified by border-image-source into regions. These regions are used to form the components of an element's border image.| |
| | border-image-width | [&lt;length-percentage&gt; &#124; &lt;number&gt; &#124; auto]{1,4}	| Specifies the width of an element's border image. | |
| | border-image-outset | [&lt;length&gt; &#124; &lt;number&gt;]{1,4}	| Specifies the distance by which an element's border image is set out from its border box. | |
| | border-image-repeat | [ stretch &#124; repeat &#124; round &#124; space ]	| Defines how the edge regions of a source image are adjusted to fit the dimensions of an element's border image. | |
| | border-radius | &lt;length-percentage&gt;{1,4} [ / &lt;length-percentage&gt;{1,4} ]?	| define the radii of a quarter ellipse that defines the shape of the corner of the outer border edge | |
| | border-top-left-radius, border-top-right-radius, border-bottom-right-radius, border-bottom-left-radius | &lt;length-percentage&gt;{1,2} | define the radii of a quarter ellipse that defines the shape of the corner of the outer border edge | |
| [Logical Borders](https://drafts.csswg.org/css-logical-1/#border-properties) | border-block-start, border-block-end, border-inline-start, border-inline-end | &lt;border-width&gt; &lt;border-style&gt; &lt;border-color&gt; | Logical-direction shorthands; the block axis is always vertical and the inline sides follow `direction`. (Style.h FOR_EACH_STYLE_ATTRIBUTE_SHORTHAND.) | |
| | border-block, border-inline | &lt;border-width&gt; &#124;&#124; &lt;border-style&gt; &#124;&#124; &lt;border-color&gt; | Set both sides of the block or inline axis to the same border (shorthand). | |
| | border-block-width, border-inline-width | &lt;border-width&gt;{1,2} | Set the start and end border widths of an axis (shorthand). | |
| | border-block-style, border-inline-style | &lt;border-style&gt;{1,2} | Set the start and end border styles of an axis (shorthand). | |
| | border-block-color, border-inline-color | &lt;color&gt;{1,2} | Set the start and end border colors of an axis (shorthand). | |
| | border-block-start-color, border-block-end-color, border-inline-start-color, border-inline-end-color | &lt;color&gt; &#124; transparent | Logical-direction border colors. | |
| | border-block-start-style, border-block-end-style, border-inline-start-style, border-inline-end-style | none &#124; hidden &#124; solid &#124; dashed &#124; dotted &#124; double &#124; inset &#124; outset &#124; groove &#124; ridge | Logical-direction border styles. | |
| | border-block-start-width, border-block-end-width, border-inline-start-width, border-inline-end-width | medium &#124; thin &#124; thick &#124; &lt;length&gt; | Logical-direction border widths. | |
| [Outline](https://www.w3.org/TR/css-ui-3/) | outline | &lt;border-width&gt; &lt;border-style&gt; &lt;border-color&gt; | Sets all the border properties (shorthand). | In the former case, various properties define the style (&lt;border-style&gt;), color (&lt;border-color&gt;), and thickness (&lt;border-width&gt;) of the border. &lt;border-width&gt; may take one of the following values: thin, medium, thick, and &lt;length&gt;. &lt;border-color&gt; may take one of the following values: &lt;color&gt;, and transparent. &lt;border-style&gt; may take one of the following values: none, solid, inset, and outset. (Also check Border Properties) |
| | outline-color | &lt;border-color&gt; | Sets the color of the outline |
| | outline-style | auto &#124; &lt;outline-line-style&gt; | Sets the style of the outline. Accepts the `border-style` keywords except `hidden` ([css-ui-4](https://drafts.csswg.org/css-ui-4/#outline-style)). `auto` computes to `auto` and is painted as `solid` (the engine has no UA-specific focus-outline style). | |
| | outline-width | &lt;border-width&gt; | Sets the width of the outline | The length accepts `calc()`. |
| | outline-offset | &lt;length&gt; | Sets the offset of the outline | |
| | resize | none | Specifies whether or not an element is resizable by the user, and if so, along which axis/axes. | Development status: experimental |
| [Display](https://www.w3.org/TR/CSS2/visuren.html#display-prop) | display | inline &#124; block &#124; inline-block &#124; table &#124; inline-table &#124; table-row-group &#124; table-header-group &#124; table-footer-group &#124; table-row &#124; table-column-group &#124; table-column &#124; table-cell &#124; table-caption &#124; flex &#124; inline-flex &#124; grid &#124; inline-grid &#124; list-item &#124; inline-list-item &#124; contents &#124; flow-root &#124; none | The display property specifies the type of box used for an HTML element (also check [Visibility](#visibility) and the runtime caveats appendix below). `-webkit-box`/`-webkit-inline-box` are also accepted under `STARFISH_ENABLE_CSS_WEBKIT_BOX_PREFIX`. **`run-in`, `ruby*`, and multi-token L3 syntax (`block flex`) are silently dropped** — see the audit-additions table below. |  |
| [Position](https://www.w3.org/TR/CSS2/visuren.html#positioning-scheme) | position | static &#124; absolute &#124; relative &#124; fixed | The position property specifies the type of positioning method used for an element. | Each element in the document tree generates zero or more boxes according to the box model. The layout of these boxes is governed by box dimensions, type, positioning scheme, relationships between in the document tree and external information. \*CSS direction property only accepts "ltr" as a value. To support right-to-left text, the dir attribute in an HTML element should be used, e.g., &lt;html dir="rtl"&gt; (Also check Layers, Direction, Visual Formatting Model, and Visual Effects) |
| | top | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the top edge of an element to a unit above/below the top edge of its nearest positioned ancestor. | |
| | right | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the right edge of an element to a unit above/below the right edge of its nearest positioned ancestor. | |
| | bottom | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the bottom edge of an element to a unit above/below the bottom edge of its nearest positioned ancestor. | |
| | left | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto | Sets the left edge of an element to a unit above/below the left edge of its nearest positioned ancestor. | |
| [Floats](https://www.w3.org/TR/2011/REC-CSS2-20110607/visuren.html#floats) | float | left &#124; right &#124; inline-start &#124; inline-end &#124; none | Specifies whether a box should float to the left, right, or not at all. | |
| | clear | none &#124; left &#124; right &#124; both &#124; inline-start &#124; inline-end | Indicates which sides of an element's box(es) may not be adjacent to an earlier floating box. | |
| [Flex](https://www.w3.org/TR/css-flexbox-1/) | flex-direction | row &#124; row-reverse &#124; column &#124; column-reverse | Specifies how flex items are placed in the flex container, by setting the direction of the flex container’s main axis. | All four values implemented. |
| | flex-wrap | nowrap &#124; wrap &#124; wrap-reverse | Controls whether the flex container is single-line or multi-line, and the direction of the cross-axis. | All three values implemented. |
| | flex-flow | &lt;flex-direction&gt; &#124;&#124; &lt;flex-wrap&gt; | Shorthand for `flex-direction` and `flex-wrap`. | Single-component (e.g. `flex-flow: wrap`) and two-component forms accepted, in either order. Serialized without a component at its initial value. |
| | order | &lt;integer&gt; | Controls visual order of flex items via ordinal groups. | Negative integers accepted. |
| | flex | none &#124; [ &lt;flex-grow&gt; &lt;flex-shrink&gt;? &#124;&#124; &lt;flex-basis&gt; ] | Shorthand for `flex-grow` / `flex-shrink` / `flex-basis`. | Keywords `auto`, `none`, `initial` accepted; the basis may come before or after the flex factors (`flex: 6px 4 5`); an omitted factor is `1`; numeric flex-basis without unit (e.g. `flex: 1`) becomes `0%` per spec. |
| | flex-grow | &lt;number&gt; | Flex grow factor. | Non-negative numbers honored; negative values clamped to `0`; non-numeric tokens (`abc`) parse as `0`. |
| | flex-shrink | &lt;number&gt; | Flex shrink factor. | Non-negative numbers honored; negative values rejected (computed value falls back to `1`). |
| | flex-basis | content &#124; &lt;'width'&gt; | Flex basis (`auto`, `content`, `<length>`, `<percentage>`). | All listed values accepted; negative lengths rejected. |
| | justify-content | normal &#124; flex-start &#124; flex-end &#124; start &#124; end &#124; center &#124; space-between &#124; space-around &#124; stretch | Aligns flex items along the main axis. | Unsupported values (`space-evenly`, `left`, `right`) cause the declaration to be **dropped** — the property falls back to its initial value (`normal`). `start`/`end`/`stretch` are experimentally supported (layout may not match spec). |
| | align-items | flex-start &#124; flex-end &#124; start &#124; end &#124; center &#124; baseline &#124; stretch | Aligns flex items along the cross axis. | Unsupported values (`first baseline`, `last baseline`, `self-start`, `self-end`, `normal`) cause the declaration to be **dropped** — the property falls back to its initial value (`stretch`). `start`/`end` are experimentally supported (layout may not match spec). |
| | align-self | auto &#124; flex-start &#124; flex-end &#124; start &#124; end &#124; center &#124; baseline &#124; stretch | Per-item override of `align-items`. | Same value subset as `align-items`; `auto` resolves to the parent’s `align-items` value. `start`/`end` are experimentally supported (layout may not match spec). |
| | align-content | flex-start &#124; flex-end &#124; center &#124; space-between &#124; space-around &#124; stretch | Aligns flex container’s lines along the cross axis. | Unsupported values (`space-evenly`, `start`, `end`, `normal`, `baseline`/`first baseline`/`last baseline`) cause the declaration to be **dropped** — the property falls back to its initial value (`stretch`). |
| | row-gap | normal &#124; &lt;length-percentage&gt; | Cross-axis (row-flex) / main-axis (column-flex) line gap. | Applied in both flex and grid containers. In flex, `row-gap`/`column-gap` are mapped to the main/cross gap according to `flex-direction`, and a percentage `row-gap` resolves against the block size. In grid, only fixed lengths are honored — a percentage gap computes to 0. |
| | column-gap | normal &#124; &lt;length-percentage&gt; | Inline-axis gap. | Applied in flex, grid and multi-column containers; in a column-direction flex container the inline axis is the cross axis, so it becomes the cross gap there. In flex, percentages resolve against the available inline size; in grid, only fixed lengths are honored. `normal` computes to `normal` (0 in flex and grid, `1em` between columns). |
| | gap | &lt;'row-gap'&gt; &lt;'column-gap'&gt;? | Shorthand for `row-gap` and `column-gap`. | Expands to both longhands: one value sets `row-gap` and `column-gap` alike, two values set them in that order. `calc()` is accepted; a negative result clamps to `0`. |
| [Multi-column](https://www.w3.org/TR/css-multicol-1/) | column-count | auto &#124; &lt;integer [1,∞]&gt; | Number of columns of a multi-column container. | Layout: see "Multi-column — runtime caveats". |
| | column-width | auto &#124; &lt;length [0,∞]&gt; | Ideal column width. | `calc()` is accepted. |
| | columns | &lt;'column-width'&gt; &#124;&#124; &lt;'column-count'&gt; | Shorthand for `column-width` and `column-count`. | |
| | column-rule-style / column-rule-width / column-rule-color | &lt;line-style&gt; / &lt;line-width&gt; / &lt;color&gt; | Rule drawn in the gaps between columns. | `groove`, `ridge`, `inset` and `outset` rules paint as `solid`. |
| | column-rule | &lt;'column-rule-width'&gt; &#124;&#124; &lt;'column-rule-style'&gt; &#124;&#124; &lt;'column-rule-color'&gt; | Shorthand for the column rule longhands. | |
| | column-span | none &#124; all | Whether an element spans all columns. | Parsed and computed; a container with a spanner lays out as a single column. |
| | column-fill | auto &#124; balance &#124; balance-all | Whether column contents are balanced. | `balance-all` behaves as `balance` (no paged media). |
| [Fragmentation](https://www.w3.org/TR/css-break-3/) | break-before / break-after | auto &#124; avoid &#124; avoid-page &#124; page &#124; left &#124; right &#124; recto &#124; verso &#124; avoid-column &#124; column &#124; avoid-region &#124; region | Forced or avoided breaks around a box. | Only `column` forces a break (between in-flow siblings in a multi-column container). css-break-4 `always` and `all` are not accepted. |
| | break-inside | auto &#124; avoid &#124; avoid-page &#124; avoid-column &#124; avoid-region | Whether a box may be broken. | `avoid` and `avoid-column` keep a box in one column. |
| | page-break-before / page-break-after / page-break-inside | auto &#124; always &#124; avoid &#124; left &#124; right (`-inside`: auto &#124; avoid) | Legacy aliases of the `break-*` properties. | Mapped per css-break-3 §3.4 (`always` ↔ `page`). |
| | justify-items / justify-self | normal &#124; stretch &#124; start &#124; end &#124; center &#124; flex-start &#124; flex-end | CSS Box Alignment longhands for the inline axis. | Supported. |
| | place-items / place-content / place-self | — | CSS Box Alignment shorthands. | **NOT supported** — the shorthands are unknown to the property trie, so the declaration is dropped. Use the `align-*` / `justify-*` longhands. |
| [Grid](https://www.w3.org/TR/css-grid-1/) | grid-template-columns | &lt;length-percentage&gt; &#124; &lt;fr&gt; &#124; auto &#124; min-content &#124; max-content &#124; minmax() &#124; fit-content() &#124; repeat() | This property defines the track sizing of the grid columns. | `minmax()`, `fit-content()`, `repeat()` (including `auto-fill`/`auto-fit`) and line names `[name]` are supported, except line names inside `repeat(auto-fill/auto-fit, …)`. `subgrid` is not — the whole declaration is dropped. The computed value lists the resolved track sizes without line names. |
| | grid-template-rows | &lt;length-percentage&gt; &#124; &lt;fr&gt; &#124; auto &#124; min-content &#124; max-content &#124; minmax() &#124; fit-content() &#124; repeat() | This property defines the track sizing of the grid rows. | Same support and same exclusions as `grid-template-columns`. A `fit-content()` row sizes to its content. |
| | grid-auto-flow | [ row &#124; column ] &#124;&#124; dense | Controls how auto-placed items flow into the grid. | Sparse and dense packing in both directions. |
| | grid-auto-columns | &lt;track-size&gt;+ | Sizes the implicit grid columns. | The list repeats from the first implicit track after the explicit grid; implicit tracks before it (negative lines) are not supported. |
| | grid-auto-rows | &lt;track-size&gt;+ | Sizes the implicit grid rows. | Same support as `grid-auto-columns`. |
| | grid-column-gap | &lt;length&gt; | Legacy alias for `column-gap`. | Mapped to `column-gap`; percentage values are not supported in grid (compute to 0). |
| | grid-row-gap | &lt;length&gt; | Legacy alias for `row-gap`. | Mapped to `row-gap`; percentage values are not supported in grid (compute to 0). |
| | grid-gap | &lt;'row-gap'&gt; &lt;'column-gap'&gt;? | Legacy name alias of `gap`. | Parsed and serialized as `gap`; percentage values are not supported in grid (compute to 0). |
| | grid-column-start | auto &#124; &lt;integer&gt; &#124; &lt;custom-ident&gt; &#124; span &lt;integer&gt; &#124; span &lt;custom-ident&gt; | Specifies a grid item's start position within the grid column. | A `<custom-ident>` (optionally with an `<integer>`) picks a line named in `grid-template-*` or an area's `<name>-start`/`<name>-end` line; an unknown name resolves to an implicit line. `span <custom-ident>` spans one track. Negative integers parse but layout effect (counting from end) is not guaranteed. |
| | grid-column-end | auto &#124; &lt;integer&gt; &#124; &lt;custom-ident&gt; &#124; span &lt;integer&gt; &#124; span &lt;custom-ident&gt; | Specifies a grid item's end position within the grid column. | Same support and exclusions as `grid-column-start`. |
| | grid-row-start | auto &#124; &lt;integer&gt; &#124; &lt;custom-ident&gt; &#124; span &lt;integer&gt; &#124; span &lt;custom-ident&gt; | Specifies a grid item's start position within the grid row. | Same support and exclusions as `grid-column-start`. |
| | grid-row-end | auto &#124; &lt;integer&gt; &#124; &lt;custom-ident&gt; &#124; span &lt;integer&gt; &#124; span &lt;custom-ident&gt; | Specifies a grid item's end position within the grid row. | Same support and exclusions as `grid-column-start`. |
| | grid-row | &lt;grid-row-start&gt; / &lt;grid-row-end&gt; | Shorthand for `grid-row-start` and `grid-row-end`. | Same value support as the longhands. |
| | grid-column | &lt;grid-column-start&gt; / &lt;grid-column-end&gt; | Shorthand for `grid-column-start` and `grid-column-end`. | Same value support as the longhands. |
| | grid-template-areas | &lt;string&gt;+ | Specifies named grid areas. | |
| | grid-template | &lt;grid-template-rows&gt; / &lt;grid-template-columns&gt; &#124; [ &lt;string&gt; &lt;track-size&gt;? ]+ / &lt;grid-template-columns&gt; | Shorthand for `grid-template-rows`, `grid-template-columns`, and `grid-template-areas`. | Expands to all three sub-properties. The getter serializes only the `<rows> / <columns>` form (or `none`); with named areas it returns an empty string. |
| | grid-area | &lt;grid-row-start&gt; / &lt;grid-column-start&gt; / &lt;grid-row-end&gt; / &lt;grid-column-end&gt; &#124; &lt;custom-ident&gt; | Shorthand for `grid-row-start`/`grid-column-start`/`grid-row-end`/`grid-column-end`, or a named area. | |
| [Layered presentation](https://www.w3.org/TR/2011/REC-CSS2-20110607/visuren.html#layers) | z-index | auto &#124; &lt;integer&gt; | Specifies the stack order of an element. | |
| [Text direction](https://www.w3.org/TR/2011/REC-CSS2-20110607/visuren.html#direction) | direction | ltr &#124; rtl | Specifies the text direction. The `:dir()` selector follows HTML directionality independently of the CSS `direction` property. | Development status: experimental |
| | unicode-bidi | normal &#124; embed &#124; isolate | Together with `direction`, controls handling of bidirectional text. **`bidi-override`, `isolate-override`, `plaintext` are NOT recognized.** | Development status: experimental |
| [Width, height](https://www.w3.org/TR/2011/REC-CSS2-20110607/visudet.html#q10.0) | width | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the width of an element. The intrinsic-sizing keywords (`available`/`min-content`/`max-content`/`fit-content`) parse and are honored by layout. **Standard CSS3 `fit-content(<length>)` function form is NOT recognized** — only the bare keyword. **Quirks-mode unitless lengths** (`width: 100`) are accepted only when the document has no DOCTYPE (`document.compatMode === "BackCompat"`). | |
| | min-width | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the minimum width of an element. | |
| | max-width | &lt;length&gt; &#124; &lt;percentage&gt; &#124; none &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the maximum width of an element. | |
| | height | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the height of an element. | |
| | min-height | &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the minimum height of an element. | `min-content`, `max-content` and `fit-content` resolve to the `auto` height, except on flex items and flex containers, where they act as `auto`. |
| | max-height | &lt;length&gt; &#124; &lt;percentage&gt; &#124; none &#124; available &#124; min-content &#124; max-content &#124; fit-content | Sets the maximum height of an element. | `min-content`, `max-content` and `fit-content` resolve to the `auto` height, except on flex items and flex containers, where they act as `none`. |
| [Aspect ratio](https://drafts.csswg.org/css-sizing-4/#aspect-ratio) | aspect-ratio | auto &#124;&#124; &lt;ratio&gt; | Sets the preferred aspect ratio of a box: an `auto` width or height follows from the other side. Applies to block, flex and grid containers and items, absolutely positioned boxes, tables and replaced elements; see "Aspect-ratio + intrinsic sizing" below for the limits. Not animatable. | |
| [Box Model](https://www.w3.org/TR/css-ui-3/#box-model) | box-sizing | content-box &#124; border-box | Tells the padding and border is included to actual width&#124;height of an element's box. | |
| [Line height](https://www.w3.org/TR/2011/REC-CSS2-20110607/visudet.html#line-height) | line-height | normal &#124; &lt;number&gt; &#124; &lt;length&gt; &#124; &lt;percentage&gt; | Sets the line height. | |
| | vertical-align | baseline &#124; sub &#124; super &#124; top &#124; text-top &#124; middle &#124; bottom &#124; text-bottom &#124; &lt;length&gt; &#124; &lt;percentage&gt; | Sets the vertical alignment of an element. | |
| [Overflow](https://www.w3.org/TR/css-overflow-3/#propdef-overflow) | overflow | [ visible &#124; hidden &#124; clip &#124; auto &#124; scroll ]{1,2} | Specifies what happens if content overflows an element's box. With two keywords the first is `overflow-x` and the second `overflow-y`. `clip` clips the content at the padding box like `hidden`, but the box is not a scroll container: it does not scroll, even programmatically, and does not establish a block formatting context. Paired with `visible` only the `clip` axis is clipped (without the border-radius curves); paired with a scrolling value it is used as `hidden`. | |
| [Overflow clip margin](https://www.w3.org/TR/css-overflow-3/#propdef-overflow-clip-margin) | overflow-clip-margin | &lt;visual-box&gt; &#124;&#124; &lt;length [0,∞]&gt; | Moves the overflow clip edge of an `overflow: clip` box from the padding box to the given box (`content-box`, `padding-box`, `border-box`) outset by the length. No effect on other overflow values. | The border-radius curves do not follow an edge other than the padding box: such an edge clips square. Replaced elements and paint containment ignore it. |
| [Scroll markers](https://drafts.csswg.org/css-overflow-5/#scroll-marker-group-property) | scroll-marker-group | none &#124; before &#124; after | Names the element's scroll-marker group position. Parsing and `getComputedStyle` round-trip only; `::scroll-marker-group`/`::scroll-marker` boxes, the implicit `tablist`/`tab`/`tabpanel` roles, and scroll tracking are not implemented yet. The newer `after tabs` syntax (tentative tests) is not accepted. | |
| [Visibility](https://www.w3.org/TR/2011/REC-CSS2-20110607/visufx.html#visibility) | visibility | visible &#124; hidden &#124; collapse | Specifies whether or not an element should be visible | |
| [Content visibility](https://drafts.csswg.org/css-contain-2/#content-visibility) | content-visibility | visible &#124; auto &#124; hidden | Controls whether the contents of an element are rendered. | See the containment runtime caveats below. |
| [Query containers](https://drafts.csswg.org/css-conditional-5/#container-type) | container-type | normal &#124; size &#124; inline-size | Makes the element a query container. Its box is sized as if it was empty, in both axes or in the inline axis, and establishes a formatting context. | `scroll-state` is not accepted. See the containment runtime caveats below. |
| | container-name | none &#124; &lt;custom-ident&gt;+ | Names the query container. | |
| | container | &lt;'container-name'&gt; [ / &lt;'container-type'&gt; ]? | Shorthand for the two properties above. | |
| [Generated content](https://www.w3.org/TR/2011/REC-CSS2-20110607/generate.html#content) | content | normal &#124; none &#124; [ &lt;string&gt; &#124; counter(&lt;name&gt; [, &lt;style&gt;]) &#124; counters(&lt;name&gt;, &lt;sep&gt; [, &lt;style&gt;]) &#124; attr(&lt;identifier&gt;) &#124; url(...) &#124; open-quote &#124; close-quote &#124; no-open-quote &#124; no-close-quote ]+ | Used with `::before`/`::after` to generate content. **Both `counter()` and `counters()` are parsed**; quote tokens (`open-quote`/`close-quote`/`no-open-quote`/`no-close-quote`) parse but are typically rendered as no-op since the engine has no built-in quote-pair table for `quotes` property (which itself is unsupported). The `<image>` form is `url()` only — `image-set()`, gradients, `linear-gradient()` as content are NOT parsed. | |
| [Color](https://www.w3.org/TR/css3-color/) | color | &lt;color&gt; | Sets the color of text. Supported color formats: hex (`#rgb`, `#rrggbb`, with optional alpha), `rgb()`/`rgba()`, `hsl()`/`hsla()`, `hwb()`, `lab()`/`lch()`, `oklab()`/`oklch()`, `color()`, `color-mix()`, `light-dark()`, named colors, `transparent`, `currentColor` (see the css-color-4/5 tables below for the accepted forms). | CSS uses color-related properties and values to color the text, backgrounds, borders, and other parts of elements in a document. |
| | opacity | alpha value (0.0 ~ 1.0) | Sets the opacity level for an element | |
| [Background](https://www.w3.org/TR/css3-background) | background | [&lt;bg-layer&gt;]* &lt;final-bg-layer&gt; | Shorthand for the longhands listed below. Multiple comma-separated layers ARE accepted (e.g. `background: red url(a.png) no-repeat, linear-gradient(red,blue)`). The `background-blend-mode` longhand is NOT part of this shorthand and is unsupported (see below). | |
| | background-color | &lt;color&gt; &#124; transparent | Specifies the background color. Same color formats as `color` (hex, named, `rgb()`/`rgba()`, `hsl()`/`hsla()`, `transparent`, `currentColor`). | |
| | background-image | [ &lt;url&gt; &#124; &lt;gradient&gt; &#124; none ]# | Comma-separated list of background-image layers IS supported (`backgroundLayerSize()` reflects layer count). Accepted gradient functions are `linear-gradient(...)`, `radial-gradient(...)`, `conic-gradient(...)` and `repeating-conic-gradient(...)`. **`repeating-linear-gradient`, `repeating-radial-gradient` are silently parsed as `none`** with no warning. | All other longhands (`background-position-{x,y}`, `background-size`, `background-repeat-{x,y}`, `background-attachment`, `background-clip`, `background-origin`) only return non-initial values from `getComputedStyle()` when at least one image layer is set. |
| | background-position | &lt;bg-position&gt; [, &lt;bg-position&gt;]* where &lt;bg-position&gt; = [ &lt;percentage&gt; &#124; &lt;length&gt; &#124; left &#124; center &#124; right ] [ &lt;percentage&gt; &#124; &lt;length&gt; &#124; top &#124; center &#124; bottom ]? | 1- and 2-value forms supported. **The CSS-3 4-value form `left 10px top 20px` is parsed without error but the side keywords are dropped — only the two length/percentage components survive (computed: `10px 20px`).** | |
| | background-position-x | [ center &#124; left &#124; right &#124; &lt;length-percentage&gt; ] | Single token only. | |
| | background-position-y | [ center &#124; top &#124; bottom &#124; &lt;length-percentage&gt; ] | Single token only. | |
| | background-repeat | `repeat` &#124; `no-repeat` &#124; `repeat-x` &#124; `repeat-y` | Shorthand expands to `background-repeat-x`/`-y`. The shorthand accepts the `repeat-x`/`repeat-y` keywords (mapped to asymmetric pairs); the longhands accept only `repeat`/`no-repeat`. Two-value form (`repeat no-repeat`) supported. **`space` and `round` are NOT recognized** — `updateValueUnitRepeatStyle` rejects them and the entire declaration is dropped. (The `RepeatStyleValue` enum has a `// TODO: space, round` comment.) | |
| | background-size | [ &lt;length-percentage&gt; &#124; auto ]{1,2} &#124; cover &#124; contain | 1- and 2-value forms supported; comma-separated layer list supported. | |
| | background-attachment | scroll &#124; fixed &#124; local [, ... ]* | All three keywords parse and round-trip through `getComputedStyle`. Layout/paint behavior of `fixed`/`local` (e.g. viewport-fixed painting) is **not** verified by this audit; treat as best-effort. | |
| | background-origin | &lt;box&gt; [, &lt;box&gt;]* where &lt;box&gt; = border-box &#124; padding-box &#124; content-box | All three values supported. | |
| | background-clip | [ &lt;box&gt; &#124; text ]# where &lt;box&gt; = border-box &#124; padding-box &#124; content-box | `border-box`, `padding-box`, `content-box`, and `text` supported (also `-webkit-background-clip`). `text` clips the background layers to the text glyphs via Cairo group masking. `-webkit-text-fill-color` is also supported as an alias of `color`. | |
| | background-blend-mode | — | **Not supported.** Logged at parse time as `Unsupported css property: background-blend-mode`. Use `mix-blend-mode` on the element if a single blend is acceptable. | |
| [Font](https://www.w3.org/TR/CSS2/fonts.html) | font-style | normal &#124; italic &#124; oblique | Specifies the font style for text. | A font provides a resource containing the visual representation of characters. |
| | font-family | &lt;family-name&gt;# &#124; &lt;generic-family&gt; | Comma-separated prioritized list of font family names and/or generic family keywords (`serif`, `sans-serif`, `monospace`, `cursive`, `fantasy`). Quoted family names with spaces are accepted. | |
| | font-weight | normal &#124; bold &#124; bolder &#124; lighter &#124; 100 &#124; 200 &#124; 300 &#124; 400 &#124; 500 &#124; 600 &#124; 700 &#124; 800 &#124; 900 | Specifies the weight of a font. **Variable-font numeric values like `font-weight: 350` are not supported** — only the listed multiples of 100. | |
| | font-kerning | auto &#124; normal &#124; none | Specifies kerning mode of a font. | |
| | font-size | &lt;absolute-size&gt; &#124; &lt;relative-size&gt; &#124; &lt;length&gt; &#124; &lt;percentage&gt; | Specifies the font size of text. | Possible values of an &lt;absolute-size&gt; keyword: [ xx-small &#124; x-small &#124; small &#124; medium &#124; large &#124; x-large &#124; xx-large &#124; xxx-large ] — the legacy WebKit alias `-webkit-xxx-large` is also accepted. <br> Possible values of an &lt;relative-size&gt; keyword: [ larger &#124; smaller] |
| | font | [&lt;font-style&gt;? &lt;font-weight&gt;?] &lt;font-size&gt; [/ &lt;line-height&gt;]? &lt;font-family&gt; | Shorthand. **`font-stretch`, `font-variant` are NOT consumed by the shorthand parser.** System fonts (`caption`/`icon`/`menu`/...) are NOT recognized. | |
| [Text](https://www.w3.org/TR/CSS2/text.html) | text-indent | &lt;length&gt; &#124; &lt;percentage&gt; | Specifies the indentation of the first line of text in a block container.  |
| | text-align | left &#124; right &#124; center &#124; start &#124; end &#124; justify &#124; justify-all &#124; match-parent &#124; -webkit-center &#124; -moz-center | Specifies the horizontal alignment of text in an element. `justify` widens the word separators (spaces and no-break spaces) of every line but the last one and those ending in a forced break; separators trailing the line are no opportunities. `justify-all` also justifies those lines (unless `text-align-last` says otherwise). `match-parent` computes to the parent's value with `start`/`end` resolved against the parent's direction. `text-align-all` is not a property of its own. | |
| | text-align-last | auto &#124; start &#124; end &#124; left &#124; right &#124; center &#124; justify &#124; match-parent | Alignment of the last line of a block and of lines ending in a forced break (`<br>` or a preserved newline). Inherited. `match-parent` is kept as the computed value but lays out as `auto`. | |
| | text-justify | auto &#124; none &#124; inter-word &#124; inter-character | Justification method for `text-align: justify`. Inherited. `none` turns justification off (start alignment); `distribute` is accepted and computes to `inter-character`, which lays out as `inter-word`. | |
| | text-decoration | none &#124; [ underline &#124;&#124; line-through ] | Specifies the decoration added to the text | |
| | text-decoration-line | none &#124; [ underline &#124;&#124; line-through ] | Specifies the decoration added to the text | |
| | text-decoration-style | solid | Sets the style of the lines specified by text-decoration-line. **Only `solid` actually applies at runtime** — `double`, `dotted`, `dashed`, `wavy` are parsed but `updateValueTextDecorationStyle` returns `false` for each (the declaration is rejected and the value is dropped). | |
| | text-decoration-color | &lt;color&gt; |  The text-decoration-color CSS property sets the color of the decorative additions to text that are specified by text-decoration-line.  | |
| | text-shadow | none &#124; [ &lt;length&gt;{2,3} && &lt;color&gt;? ]# | Adds shadows to text. Lengths accept `calc()`. It accepts a comma-separated list of shadows to be applied to the text and any of its decorations. Each shadow is described by some combination of X and Y offsets from the element, blur radius, and color. | |
| | text-transform | none &#124; capitalize &#124; uppercase &#124; lowercase | Appears in all-uppercase or all-lowercase, or with each word capitalized. (CSS-wide keywords like `initial`, `inherit`, `unset` work via the cascade — they are not specific to this property.) **`full-width`, `full-size-kana`, `math-auto` are NOT supported.** | |
| | white-space | normal &#124; pre &#124; nowrap &#124; pre-wrap &#124; pre-line &#124; [ &lt;'white-space-collapse'&gt; &#124;&#124; &lt;'text-wrap-mode'&gt; ] | Shorthand for `white-space-collapse` and `text-wrap-mode` (CSS Text 4). The legacy keywords name the predefined longhand pairs; `preserve-breaks nowrap` is the one pair without a keyword and serializes as its longhands. `break-spaces` and `white-space-trim` are not accepted. | |
| | white-space-collapse | collapse &#124; preserve &#124; preserve-breaks | Whether and how white space is collapsed. `preserve-spaces` and `break-spaces` are rejected. | |
| | text-wrap-mode | wrap &#124; nowrap | Whether text wraps at soft wrap opportunities. | |
| | text-wrap-style | auto &#124; balance &#124; stable &#124; pretty &#124; avoid-orphans | Parsed, inherited and reported by `getComputedStyle`, but every value lays out as `auto` (no balancing or last-line adjustment). | |
| | text-wrap | &lt;'text-wrap-mode'&gt; &#124;&#124; &lt;'text-wrap-style'&gt; | Shorthand for `text-wrap-mode` and `text-wrap-style`. | |
| | word-spacing | normal &#124; length &#124; percentage &#124; initial &#124; inherit | Specifies the spacing behavior between tags and words. | |
| | line-break | auto &#124; normal &#124; loose &#124; strict &#124; anywhere | Specifies how (or if) to break lines when working with punctuation and symbols. `anywhere` breaks around every character, including in the min-content size. | Inherited. `loose` adds the CSS Text 3 loose breaks (before postfixes, iteration marks, small kana and the prolonged sound mark, CJK hyphens and centered punctuation, after prefixes) whatever the content language; `auto` (the initial value, kept as the computed value) and `strict` lay out as `normal`; `anywhere` keeps a character with its combining marks but may split other grapheme clusters. |
| | hyphens | none &#124; auto | This property controls whether hyphenation is allowed to create more soft wrap opportunities within a line of text. | At present, only none is supported. auto behaves the same as none. |
| [Text](https://www.w3.org/TR/css-text-3/) | overflow-wrap &#124; word-wrap | normal &#124; break-word &#124; anywhere | Specifies whether the UA may break at otherwise disallowed points within a line to prevent overflow, when an otherwise-unbreakable string is too long to fit within the line box, or when sequences of preserved white space would hang. | It only has an effect when white-space allows wrapping. `anywhere` also lets the min-content size shrink to the widest grapheme cluster. `word-wrap` is a legacy name alias: it is stored and serialized as `overflow-wrap`. |
| | word-break | normal &#124; break-all &#124; keep-all | sets whether line breaks appear wherever the text would otherwise overflow its content box. |
| [Table](https://www.w3.org/TR/2011/REC-CSS2-20110607/tables.html#q17.0) | table-layout | fixed &#124; auto | Defines the algorithm to be used to lay out table cells, rows, and columns. | |
| | border-collapse | separate &#124; collapse | Resolves shared borders between cells, rows, columns, groups and the table. | RTL affects border conflict precedence. Grid placement is not mirrored. |
| | caption-side | 	top &#124; bottom | Positions the content of a table's &lt;caption&gt; on the specified side. | |
| | border-spacing | 	&lt;length&gt; &lt;length&gt;? | Specifies the distance between the borders of adjacent table cells (only for the separated borders model). | |
| | empty-cells | show &#124; hide | Hide border and background on empty cells in a table. | |
| [Transform](https://www.w3.org/TR/css-transforms-1/) | transform | none &#124; &lt;transform-function&gt;+ | Applies a transformation to an element. **Recognized 2D functions:** `matrix(a,b,c,d,e,f)`, `translate(tx [, ty])`, `translateX(tx)`, `translateY(ty)`, `scale(sx [, sy])`, `scaleX(sx)`, `scaleY(sy)`, `rotate(<angle>)`, `skew(<angle> [, <angle>])`, `skewX(<angle>)`, `skewY(<angle>)`. **Recognized 3D functions:** `matrix3d(<16 numbers>)`, `translate3d(tx, ty, tz)`, `translateZ(tz)`, `scale3d(sx, sy, sz)`, `scaleZ(sz)`, `rotate3d(x, y, z, <angle>)`, `perspective(<length>)`. `rotateZ(θ)` and rotations about the Z axis in `rotate3d(x,y,z,θ)` render as planar rotations. `rotateX()` and `rotateY()` are unsupported. `scale()`, `scaleX()`, and `scaleY()` accept number-valued `calc()`, `min()`, `max()`, and `clamp()` arguments. |
| [Individual transforms](https://drafts.csswg.org/css-transforms-2/#individual-transforms) | translate | none &#124; &lt;length-percentage&gt; [ &lt;length-percentage&gt; &lt;length&gt;? ]? | Moves an element. Applies before `rotate`, `scale`, and `transform`, in this order. | The z offset has no effect. |
| | rotate | none &#124; &lt;angle&gt; &#124; [ x &#124; y &#124; z &#124; &lt;number&gt;{3} ] && &lt;angle&gt; | Rotates an element | A rotation about another axis than z has no effect. |
| | scale | none &#124; [ &lt;number&gt; &#124; &lt;percentage&gt; ]{1,3} | Scales an element | The z factor has no effect. |
| | transform-origin | &lt;percentage&gt; &#124; &lt;length&gt; &#124; top &#124; right &#124; bottom &#124; left &#124; center | Changes the position of transformed elements | `getComputedStyle()` reports the used value in px, resolved against the border box; a non-zero z offset is appended. |
| [User Interface](https://www.w3.org/TR/css-ui-4/) | user-select | none &#124; auto  | The user-select property enables authors to specify which elements in the document can be selected by the user and how. |  |
| | caret-color | auto &#124; transparent &#124; currentColor &#124; &lt;color&gt; | The caret-color CSS property sets the color of the insertion caret. | |
| [Functional Notations](https://www.w3.org/TR/css3-values/#functional-notations) | calc / min / max / clamp | refer to spec | Mathematical expressions with `+`, `-`, `*`, `/`, plus `min()`, `max()`, `clamp()`. | Supported on length, time, and angle (and inside `var()` substitution). See "CSS units & functional notations" section below. |
| | var(--name, fallback) | `var(--x [, fallback])` | CSS Custom Properties + `var()` substitution. Nested fallbacks (`var(--a, var(--b, 19px))`) are honored. | Implemented in `src/core/style/CSSVariableSyntaxTreeBuilder.cpp`; combines with `calc()` (e.g. `calc(var(--w) * 2 + 3px)`). |
| | env(name [, fallback]) | — | **NOT supported.** The whole declaration containing `env(...)` is dropped at parse time — even when a literal fallback is supplied. There is no implementation of env() / safe-area-inset-* / titlebar-area-* in `src/core/style/`. | Use a static value or feed the inset via `--my-safe-area: 20px;` at runtime instead of `env(safe-area-inset-top)`. |
| [Media Queries - Media Types](https://www.w3.org/TR/css3-mediaqueries/) | all &#124; screen | all &#124; screen | Describes media types supported by lightweight web engine. | ‘all’ means suitable for all supported devices. |
| [Media Queries - Media Features](https://www.w3.org/TR/css3-mediaqueries/#media1) | width | &lt;length&gt; | Describes the width of the targeted display area of the output device. | |
| | height | &lt;length&gt; | Describes the height of the targeted display area of the output device. | |
| | device-width | &lt;length&gt; | Describes the width of the rendering surface of the output device. | |
| | device-heigth | &lt;length&gt; | Describes the height of the rendering surface of the output device. | |
| | orientation | portrait &#124; landscape| ‘portrait’ when the value of the ‘height’ media feature is greater than or equal to the value of the ‘width’ media feature. Otherwise ‘orientation’ is ‘landscape’. | |
| | aspect-ratio | &lt;ratio&gt; | The ratio of the value of the ‘width’ media feature to the value of the ‘height’ media feature. | |
| | device-aspect-ratio | &lt;ratio&gt; | The ratio of the value of the ‘device-width’ media feature to the value of the ‘device-height’ media feature. | |
| | color | &lt;integer&gt; | Describes the number of bits per color component of the output device. If the device is not a color device, the value is zero. | |
| | color-index | &lt;integer&gt; | Describes the number of entries in the color lookup table of the output device. If the device does not use a color lookup table, the value is zero. | |
| | monochrome | &lt;integer&gt; | Describes the number of bits per pixel in a monochrome frame buffer. If the device is not a monochrome device, the output device value will be 0. | |
| | resolution | &lt;resolution&gt; | Describes the resolution of the output device, i.e. the density of the pixels.  | |
| | scan | progressive &#124; interlace | Describes the scanning process of "tv" output devices. | The lightweight web engine doesn't support this feature. |
| | grid | &lt;integer&gt; | This is used to query whether the output device is grid or bitmap. If the output device is grid-based (e.g., a "tty" terminal, or a phone display with only one fixed font), the value will be 1. Otherwise, the value will be 0. | The lightweight web engine supports only bitmap device. |
| [Media Queries - Media Features](https://drafts.csswg.org/mediaqueries-4/) | hover | none &#124; hover | The 'hover' media feature is used to query the user’s ability to hover over elements on the page with the primary pointing device. | |
| | any-hover | none &#124; hover | The 'any-hover' media feature is identical to the 'hover' media feature, but this corresponds to the union of capabilities of all the pointing devices available to the user. | |
| | pointer | none &#124; fine | The 'pointer' media feature is used to query the presence and accuracy of a pointing device such as a mouse. | |
| | any-pointer | none &#124; fine | The 'any-pointer' media feature is identical to the 'pointer' media feature, but this corresponds to the union of capabilities of all the pointing devices available to the user. | |
| | update | none &#124; fast | The 'update' media feature is used to query the ability of the output device to modify the apearance of content once it has been rendered. | |
| | overflow-block | none &#124; scroll | The 'overflow-block' media feature describes the behavior of the device when content overflows the initial containing block in the block axis. | |
| | overflow-inline | none &#124; scroll | The 'overflow-inline' media feature describes the behavior of the device when content overflows the initial containing block in the inline axis. | |
| [Media Queries - Media Features](https://drafts.csswg.org/mediaqueries-5/) | scripting | none &#124; enabled | The 'scripting' media feature is used to query whether scripting languages, such as JavaScript, are supported on the current document. | |
| [Media Queries - Media Features](https://w3c.github.io/manifest/#the-display-mode-media-feature) | display-mode | browser | The 'display-mode' media feature represents the display mode of the web application. |  |
| [List](https://www.w3.org/TR/CSS2/generate.html#lists) | list-style | &lt;list-style-type&gt; &#124; &lt;list-style-position&gt; &#124; &lt;list-style-image&gt; | Shorthand | |
| | list-style-type | &lt;counter-style&gt; &#124; &lt;string&gt; &#124; none | Specifies the appearance of a list item marker. `<counter-style>` is a `<counter-style-name>`: an author `@counter-style` name or one of the [css-counter-styles-3](https://www.w3.org/TR/css-counter-styles-3/) predefined styles (`decimal`, `decimal-leading-zero`, `arabic-indic`, `armenian`, `upper-armenian`, `lower-armenian`, `bengali`, `cambodian`, `khmer`, `cjk-decimal`, `devanagari`, `georgian`, `gujarati`, `gurmukhi`, `hebrew`, `kannada`, `lao`, `malayalam`, `mongolian`, `myanmar`, `oriya`, `persian`, `lower-roman`, `upper-roman`, `tamil`, `telugu`, `thai`, `tibetan`, `lower-alpha`, `lower-latin`, `upper-alpha`, `upper-latin`, `lower-greek`, `hiragana`, `hiragana-iroha`, `katakana`, `katakana-iroha`, `disc`, `circle`, `square`, `disclosure-open`, `disclosure-closed`, `cjk-earthly-branch`, `cjk-heavenly-stem`, `japanese`/`japanese-informal`, `japanese-formal`, `korean-hangul`/`korean-hangul-formal`, `korean-hanja`/`korean-hanja-informal`, `korean-hanja-formal`, `simp-chinese-informal`, `simp-chinese-formal`, `trad-chinese-informal`, `trad-chinese-formal`, `cjk-ideographic`). Predefined names match ASCII case-insensitively; an unknown name renders as `decimal`. The longhand CJK styles implement the limited range (-9999 to 9999) and fall back to `cjk-decimal` outside it; `ethiopic-numeric` is **NOT supported**. The `symbols()` function is supported with `<string>` symbols. The same names apply to the style argument of `counter()`/`counters()`. | |
| | list-style-position | inside  &#124; outside | Specifies the position of the marker box in the principal block box. | |
| | list-style-image | &lt;url&gt; &#124; none | Specifies an image to be used as the list item marker. | Development status: experimental |
| | counter-increment | [ &lt;custom-ident&gt; &lt;integer&gt;? ]+ &#124; none | Increases or decreases the value of a CSS counter by a given value. |
| | counter-reset | [ &lt;custom-ident&gt; &lt;integer&gt;? ]+ &#124; none | Resets a CSS counter to a given value. |
| [Box-shadow](https://www.w3.org/TR/css-backgrounds-3/#the-box-shadow) | box-shadow | none &#124; &lt;shadow&gt;# | Attaches one or more drop-shadows to the box. The property accepts either the none value, which indicates no shadows, or a comma-separated list of shadows, ordered front to back. | &lt;shadow&gt; = inset? && &lt;length&gt;{2,4} && &lt;color&gt;?; lengths accept `calc()`, including negative offsets and spread. |
| [Will Change](https://drafts.csswg.org/css-will-change/#will-change) | will-change | scroll-position &#124; contents &#124; &lt;custom-ident&gt; | Provide a way for authors to hint browsers about the kind of changes to be expected on an element, so that the browser can set up appropriate optimizations ahead of time before the element is actually changed. | |
| [Animation](https://drafts.csswg.org/css-animations/) | animation-name | none &#124; &lt;keyframes-name&gt;# | Defines a list of animations that apply. Each name is used to select the keyframe at-rule that provides the property values for the animation. | |
| | animation-duration | &lt;time&gt;# | Specifies the length of time that an animation takes to complete one cycle. | |
| | animation-timing-function | &lt;easing-function&gt;# | Describes how the animation will progress between each pair of keyframes. | |
| | animation-iteration-count | &lt;single-animation-iteration-count&gt;# | Specifies the number of times an animation cycle is played. | |
| | animation-direction | &lt;single-animation-direction&gt;# | Defines whether or not the animation should play in reverse on some or all cycles. | |
| | animation-play-state | &lt;single-animation-play-state&gt;# | Defines whether the animation is running or paused. | |
| | animation-delay | &lt;time&gt;# | Defines when the animation will start. | |
| | animation-fill-mode | none &#124; forwards &#124; backwards &#124; both | Defines what styles apply to the animation outside its execution time (before it starts and after it ends). | |
| | animation | &lt;single-animation&gt;# | This shorthand property defines a comma-separated list of animation definitions. | |
| [Transition](https://drafts.csswg.org/css-transitions/) | transition | &lt;single-transition&gt;# | Shorthand for `transition-property` / `transition-duration` / `transition-timing-function` / `transition-delay`. | |
| | transition-property | none &#124; &lt;single-transition-property&gt;# | The CSS properties to which a transition is applied. | |
| | transition-duration | &lt;time&gt;# | Length of time a transition takes to complete. | |
| | transition-timing-function | &lt;easing-function&gt;# | The easing function used during the transition. | |
| | transition-delay | &lt;time&gt;# | Delay before the transition starts. | |

The following properties are also implemented but were missing from earlier revisions of this spec; they are confirmed by the runtime CSS audit (no `Unsupported css property:` warning):

| Category | Property | Allowed Value | Description | Note |
|----------|----------|---------------|-------------|------|
| Box Model     | gap, row-gap, column-gap | &lt;length-percentage&gt; | Gaps between rows and columns of a grid or flex container; `grid-gap` / `grid-row-gap` / `grid-column-gap` are their legacy name aliases. | |
| Box Model     | inset | [ &lt;length&gt; &#124; &lt;percentage&gt; &#124; auto ]{1,4} | Logical shorthand for top / right / bottom / left. | |
| Box Model     | margin-block, margin-block-start, margin-block-end, margin-inline, margin-inline-start, margin-inline-end | &lt;length-percentage&gt; &#124; auto | Logical-property forms of `margin-*` (parser-recognized; resolved against `direction`/`writing-mode`). | |
| Box Model     | padding-block, padding-inline, padding-block-start, padding-block-end, padding-inline-start, padding-inline-end | &lt;length-percentage&gt; | Logical-property forms of `padding-*`. | |
| Background    | background-repeat-y | repeat &#124; no-repeat | Y-axis longhand of `background-repeat`. (`background-repeat-x` is the X-axis longhand.) **`space`/`round` not recognized; `repeat-x`/`repeat-y` keywords are valid for the shorthand only.** | |
| Text          | text-underline-position | auto &#124; under | Sets the position of the underline created by `text-decoration-line: underline`. `from-font`, `left`, `right` not recognized. | |
| Layout        | grid-area | &lt;grid-line&gt;{1,4} | Shorthand for `grid-row-start` / `grid-column-start` / `grid-row-end` / `grid-column-end`. | |
| Layout        | grid-template | &lt;grid-template-rows&gt; / &lt;grid-template-columns&gt; | Shorthand combining `grid-template-rows`, `grid-template-columns`, and `grid-template-areas`. | |
| Overflow      | overflow-x, overflow-y | visible &#124; hidden &#124; clip &#124; auto &#124; scroll | Single-axis variants of `overflow`. | |
| Text          | letter-spacing | normal &#124; &lt;length-percentage&gt; | Specifies the spacing between adjacent text characters. | |
| Text          | text-overflow | clip &#124; ellipsis | Specifies how overflowed inline-axis text is signalled. Applies to a box whose `overflow-x` is not `visible` (`hidden`, `clip`, `scroll` or `auto`) when its text overflows on a line, as with `white-space:nowrap`. The ellipsis follows the scroll position and goes away once the end of the content is scrolled into view. | |
| UI            | pointer-events | auto &#124; none &#124; visible &#124; visiblepainted &#124; visiblefill &#124; visiblestroke &#124; painted &#124; fill &#124; stroke &#124; all | Whether the element can be the target of pointer events. **All 10 SVG-style values parse and round-trip via `getComputedStyle`, but hit-testing currently does NOT consult the computed value** — see the runtime caveat below. | |
| UI            | appearance | auto &#124; none | Reset native form-control rendering. | |
| UI            | image-rendering | auto &#124; crisp-edges &#124; pixelated | Hint for image scaling algorithm. | |
| Replaced Content | object-fit | fill &#124; contain &#124; cover &#124; none &#124; scale-down | How a replaced element's content is fitted to its box. | |
| Replaced Content | object-position | &lt;position&gt; | Position of replaced content within its box. | |
| Filter        | filter | none &#124; &lt;filter-function-list&gt; | Applies a graphical filter (Filter Effects 1). `blur()`, `brightness()`, `contrast()`, `drop-shadow()`, `grayscale()`, `hue-rotate()`, `invert()`, `opacity()`, `saturate()` and `sepia()` render in sRGB, in list order, on the element and its descendants as one image; `url(#filter-id)` references an SVG `<filter>` and renders on SVG content. Computed values give percentages as numbers and the `drop-shadow()` color first. An animation interpolates a single function with the same function or with `none`; a list of several functions does not animate. Known limits: a `drop-shadow()` more than 2048px away is not drawn while the element itself is off screen, nor, when other functions follow it, the shadow of a part of the element off screen by more than the blurs' reach; a descendant composited on its own (a filter of its own, a running transform animation, a video, a fixed box) goes through an ancestor's color functions and `blur()` but casts none of its `drop-shadow()`; the canvas background under the root element's filter, and a scroller's background under an ancestor's, are filtered apart from the content over them, which a function that changes alpha or clamps (`opacity()`; `brightness()`, `contrast()` or `saturate()` above 1, `sepia()`, `hue-rotate()`) lets show through; a function that changes alpha (`opacity()`) on the root element leaves the canvas background translucent rather than over the default background; a filter on an iframe document's root element drops that document's canvas background; the part of the filtered image a frame shows is made in at most a screen and a half of pixels, at a lower resolution when the blurs reach further (or a large element is under a perspective); where the compositor cannot filter the layer (the software renderer; with GL a device whose textures need their color channels swapped, or a layer larger than the largest texture) the filter applies to the background, the content and each descendant stacking context separately, what it draws more than 2048px outside the element is cut off, and the element's overflow clip and `clip-path` cut it as they would the unfiltered element. | |
| Compositing   | mix-blend-mode | &lt;blend-mode&gt; | Defines blending of the element with its backdrop. | |
| Clipping (legacy) | clip | auto &#124; rect(&lt;top&gt;, &lt;right&gt;, &lt;bottom&gt;, &lt;left&gt;) | The deprecated CSS 2.1 `clip` property is parsed (`updateValueClip` accepts `auto` or `rect(...)` with comma- or space-separated values; each edge is a length or `auto`, which stands for the matching border-box edge). Modern code should use `clip-path` (see below). | |
| Clipping      | clip-path | none &#124; url(#id) &#124; [ inset() &#124; circle() &#124; ellipse() &#124; polygon() ] &#124;&#124; &lt;geometry-box&gt; | Basic shapes and `<geometry-box>` clip HTML boxes and their descendants, and establish a stacking context. `path()`, `shape()`, `xywh()`, `rect()`, `polygon(round …)` and `calc()` arguments are rejected. See the runtime caveats below. | |
| Mask          | mask, mask-image, mask-size, mask-position, mask-repeat, mask-type, mask-clip, mask-composite | see CSS Masking 1 | Apply a mask to the element. **`mask-image` accepts only `url(...)` and gradient values**; the `none` keyword is parsed but logged as `Unsupported css property: mask-image with 6` and has no effect. The `mask` shorthand accepts comma-separated layers, and a `<geometry-box>`, `no-clip` or `<compositing-operator>` in a layer sets its `mask-clip`/`mask-composite`. **`mask-clip`** (also `-webkit-mask-clip`) accepts `border-box`, `padding-box`, `content-box` and `no-clip`; `no-clip` and the SVG boxes `fill-box`/`stroke-box`/`view-box` compute to `border-box`, and the clip follows the border radius reduced to that box. **`mask-composite`** accepts `add`, `subtract`, `intersect` and `exclude`; the prefixed `-webkit-mask-composite` and its legacy keywords (`xor`, `source-over`, ...) are NOT supported. **Per-axis longhands `mask-position-x`/`-y` and `mask-repeat-x`/`-y` are NOT in the parser trie** even though `Style.h` declares them — only the shorthand forms parse. **`mask-mode`, `mask-origin`, `mask-border` and its longhands are NOT in the parser trie** — in the shorthand the masking mode is ignored and the mask is always positioned against the padding box. | |
| Decoration    | box-decoration-break | slice &#124; clone | Slice/clone box decorations across line/page breaks. | |
| List / Text   | line-clamp / -webkit-line-clamp | none &#124; &lt;integer&gt; | Limits text content of a block container to the specified number of lines. Behaves like `-webkit-line-clamp`; requires `display:-webkit-box; -webkit-box-orient:vertical; overflow:hidden`. **Unprefixed `line-clamp` and unprefixed `box-orient` are NOT in the parser trie** — only `-webkit-line-clamp` and `-webkit-box-orient` (gated by `STARFISH_ENABLE_CSS_WEBKIT_LINE_PREFIX` / `…_BOX_PREFIX` respectively) work. | |

> **Note on `cursor`:** The `cursor` property is parsed into an inherited computed-style value (keyword form only — `url()` image cursors are not supported, the engine draws no cursor). The tracked keywords are `auto`, `default`, `pointer`, `none`, and all other CSS cursor keywords (collapsed to a single `CursorOtherValue` that serializes back to `auto` via `getComputedStyle`, since the concrete keyword is not retained). The `pointer` value drives the tap-sound (link effect) feedback on Tizen; an author setting any non-`pointer` keyword cleanly overrides an inherited `pointer`. No actual cursor is rendered.

> **Note on `color-scheme`:** Parsed per css-color-adjust-1 (`normal | [ light | dark | <custom-ident> ]+ && only?`) into an inherited computed value that keeps the ident list verbatim (`only` moved last), so unknown idents such as `light purple` round-trip through `getComputedStyle`. The value only records which schemes the element supports; the *used* color scheme (`ComputedStyle::usedColorSchemeIsDark`) is `dark` when the list names `dark` and either omits `light` or `prefers-color-scheme: dark` holds. `light-dark()` resolves against it (see the css-color-5 table below); form controls, scrollbars and the canvas background are not re-themed, and system colors are not implemented.

### CSS Scrolling / Overflow

Verified against `src/core/style/CSSStyleLookupTrie.cpp`, `src/core/style/Style.cpp::updateValueOverflowX/Y`, `src/core/dom/Element.cpp` (programmatic scroll APIs), and runtime probes (`getComputedStyle` + `scrollTo`/`scrollIntoView` round-trip).

**Supported overflow keywords.** `overflow`, `overflow-x`, `overflow-y` accept `visible`, `hidden`, `clip`, `auto`, `scroll`. Per-axis values round-trip through inline style and `getComputedStyle`. When one axis is `visible` and the other scrolls (`hidden`, `auto` or `scroll`), the `visible` axis computes to `auto` (per CSS Overflow 3 §3); `visible` paired with `clip` stays as it is.

**`overflow: clip`.** Clips painting and hit testing like `hidden`, at the overflow clip edge set by `overflow-clip-margin`, but the box is not a scroll container: `scrollTop`/`scrollLeft` stay 0, it shows no scrollbar and it does not establish a block formatting context. See the `overflow` and `overflow-clip-margin` rows above for the remaining limits.

**Two-value `overflow` shorthand.** `overflow: hidden auto` sets `overflow-x` to the first keyword and `overflow-y` to the second; the shorthand serializes both keywords when they differ. More than two keywords make the declaration invalid.

**Scroll module CSS properties are entirely unsupported.** Each of the following parses-fail at `CSSStyleDeclaration::operator()(129)` with `Unsupported css property: <name>`; the inline-style string is empty after assignment and `getComputedStyle` returns the empty string:

- `overflow-anchor` (`auto`/`none`)
- `scroll-behavior` (`auto`/`smooth`)
- `scroll-snap-type`, `scroll-snap-align`, `scroll-snap-stop`
- `scroll-padding`, `scroll-padding-{top,right,bottom,left,block,inline}`
- `scroll-margin`, `scroll-margin-{top,right,bottom,left,block,inline}`
- `scrollbar-width` (`auto`/`thin`/`none`), `scrollbar-color`, `scrollbar-gutter`
- `overscroll-behavior`, `overscroll-behavior-x`, `overscroll-behavior-y`

**Programmatic scrolling — APIs work, `behavior:'smooth'` is instant.** `Element.scrollTop`, `scrollLeft`, `scrollWidth`, `scrollHeight` are reflected. `Element.scroll(...)`, `scrollTo(...)`, `scrollBy(...)`, `scrollIntoView(...)` accept both numeric and `ScrollOptions`/`ScrollIntoViewOptions` dictionary forms (`behavior`, `block`, `inline`, `top`, `left`). The `Window` equivalents (`scroll`, `scrollTo`, `scrollBy`) likewise work. **However** `behavior: 'smooth'` is treated as `'instant'` — the scroll position jumps to the target on the same tick (verified by reading `scrollTop` immediately after the call). The `ScrollBehavior::Smooth` enum exists in `src/core/page/ScrollOptions.h` but no animator is wired up in `Element.cpp` / `Window.cpp`. Web apps that require visible easing must implement their own `requestAnimationFrame` loop on `scrollTop`.

**`scroll` event fires.** Both `addEventListener('scroll', ...)` on the scrolling element and on `window` are dispatched after `scrollTo`/`scrollBy`/`scrollIntoView`/manual user scroll — one `scroll` event per programmatic scroll call.

### CSS units & functional notations

Verified against `src/core/style/CSSStyleLookupTrie.cpp::lookupUnitType`, `src/core/style/CSSParser.h::parseNonNamedColor`, and runtime probes (`getComputedStyle` + style-rule round-trip).

**Length / size units.** Supported: `px`, `em`, `rem`, `ex`, `ch`, `pt`, `pc`, `cm`, `mm`, `q`, `in`, `vw`, `vh`, `dvh`, `vmin`, `vmax`, `%`, `fr` (grid tracks only). Each `q` is one quarter of a millimeter, and both `q` and `Q` are accepted. Each `dvh` is 1% of the document's viewport height. Starfish has no retractable browser UI, so it resolves to the same length as `vh`. The other small, large, and dynamic viewport units and container units are unsupported.

**Angles.** Parsing accepts `deg`, `rad`, `turn`, and `grad`. A planar rotation is exposed as a matrix by `getComputedStyle(el).transform`.

**Times.** `s` and `ms` are supported on `transition-duration`/`animation-duration` and round-trip correctly; `calc(<time>)` works.

**Resolution.** `dpi`, `dpcm`, `dppx` are all recognized inside `@media (min-resolution: …)`. Confirmed: `96dpi`, `37dpcm`, `1dppx` each match an `@media` branch on a 1× display.

**`calc()` / `min()` / `max()` / `clamp()`.** All four function names are accepted (`Style.cpp::updateValueUnitCalc`). Mixed-unit `calc(50% - 10px)` resolves correctly; nested `calc(calc(10px+5px)*2)` resolves to 30px; `calc(var(--len) * 2 + 3px)` resolves correctly through `var()` substitution.

**`var()`.** Custom properties + fallback work, including nested fallback (`var(--a, var(--b, 19px))`). Combination with `calc()` works. The primary substitution path is reliable; see "CSS Custom Properties (`--*` / `var()`) — runtime caveats" below for the cascade edge cases that aren't (indirect-cycle hangs, dropped `!important`, empty `cssText`).

**`env()`.** **Completely unimplemented.** `env(safe-area-inset-top)` is stripped during parsing — the rule body is left empty (`#x { }`). The literal fallback (`env(safe-area-inset-top, 11px)`) is also discarded; the engine does *not* fall back to it. There is no `env()` token consumer anywhere in `src/core/style/`. Webapps must avoid `env()` entirely and inline the safe-area inset (e.g. via a CSS Custom Property the host app injects).

**Color formats.** `parseNonNamedColor` dispatches on the function name and recognizes `rgb()`/`rgba()` and `hsl()`/`hsla()` (each pair is an alias; both the legacy comma form and the modern space form with an optional `/ <alpha>` are accepted, e.g. `rgb(1 2 3)` and `rgb(1 2 3 / 0.5)`) and hex literals `#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`. Named colors (incl. `rebeccapurple`), `transparent`, and `currentcolor` work, as do `hwb()`, `lab()`, `lch()`, `oklab()`, `oklch()` and `color()` (see the css-color-5 table). Modern syntax accepts `none` components and mixed `<number>`/`<percentage>` channels; `calc()` inside a color function and relative color syntax parse-fail and the property falls back to its initial value (`rgb(0,0,0)`); the rule body retains the unparsable text but the value is unused. Legacy sRGB colors (hex, named, `rgb()`, `hsl()`, `hwb()`) are stored as 8-bit and serialize as `rgb()`/`rgba()` (alpha with the fewest decimals that round-trip); `lab()`/`lch()`/`oklab()`/`oklch()`/`color()` and `color-mix()` results keep float components and serialize in their own form per css-color-4 (`lab(50 10 10)`, `color(srgb 0.5 0 0.5)`, `oklch(0.3 0.4 none)`), for `getComputedStyle` as well.

## Obsolete CSS

This section describes the list of obsolete CSS properties.
To use these features, you need to define specific string when compile. the string is described below.

| String you need to define to use property | Property | Note |
|-------------------------------------------|----------|------|
| STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX | display | -webkit-flex &#124; -webkit-inline-flex are supported |
| | -webkit-flex | alias of flex |
| | -webkit-flex-direction | alias of flex-direction |
| | -webkit-flex-wrap | alias of flex-wrap |
| | -webkit-flex-flow | alias of flex-flow |
| | -webkit-flex-grow | alias of flex-grow |
| | -webkit-flex-shrink | alias of flex-shrink |
| | -webkit-flex-basis | alias of flex-basis |
| | -webkit-align-items | alias of align-items |
| | -webkit-align-content | alias of align-content |
| | -webkit-align-self | alias of align-self |
| | -webkit-order | alias of order |
| | -webkit-justify-content | alias of justify-content |
| STARFISH_ENABLE_CSS_WEBKIT_TRANSFORM_PREFIX | -webkit-transform | alias of transform |
| | -webkit-transform-origin | alias of transform-origin |
| STARFISH_ENABLE_CSS_WEBKIT_TRANSITION_PREFIX | -webkit-transition | alias of transition |
| | -webkit-background-clip | alias of background-clip |
| | -webkit-text-fill-color | alias of color |

## Selectors

This section describes the complete list of supported selectors by LWE.

| Selectors | Type | Pattern | Usage | Description |
|-----------|------|---------|-------|-------------|
| [Logical combinators](https://www.w3.org/TR/selectors/#logical-combination) | The negation pseudo-class | :not() | :not(p) | Selects elements that do not match a list of selectors |
| [Elemental selectors](https://www.w3.org/TR/selectors/#elemental-selectors) | Type (tag name) selector | element | p | Selects all \<p\> elements. The 'OR' condition is allowed (e.g., element, element) |
| | Universal selector | * | * | Selects all elements |
| [Attribute selectors](https://www.w3.org/TR/selectors/#attribute-selectors) | Attribute presence and value selectors | [att] | [target] | Selects all elements with a target attribute |
| | | [att=val] | [lang=en] | Selects all elements with lang="en" |
| | | [att~=val] | [title~=flower] | Selects all elements with a title attribute containing the word "flower" |
| | | [att&#124;=val] | [lang&#124;=en] | Selects all elements with a lang attribute value starting with "en" |
| | Case-insensitive attribute flag | [att=val i] | input[type="email" i] | The `i` flag forces case-insensitive matching (CSS Selectors Level 4). Supported by `getAttributeFlags`. **`s` flag (force case-sensitive in HTML)** is NOT supported. |
| | Substring matching attribute selectors | [att^=val] | a[href^="https"] | Selects every \<a\> element whose href attribute value begins with "https" |
| | | [att$=val] | a[href$=".pdf"] | Selects every \<a\> element whose href attribute value ends with ".pdf" |
| | | [att*=val] | a[href*="w3schools"] | Selects every \<a\> element whose href attribute value contains the substring "w3schools" |
| | Class selector | element.class | div.intro | Selects all \<div\> elements with class="intro". A subset matching of "class" values is not allowed (for example, div.class1.class2) |
| | ID selector | element#id | div#firstname | Selects an \<div\> element with id="firstname" |
| [Linguistic pseudo-classes](https://www.w3.org/TR/selectors/#linguistic-pseudos) | The directionality pseudo-class | :dir() | :dir(ltr) | Selects any element with left-to-right text <br> NOTE: 'rtl' value is not supported yet |
| | The language pseudo-class | :lang() | p:lang(it) | Selects every \<p\> element with a lang attribute equal to "it" (Italian) |
| [Location pseudo-classes](https://www.w3.org/TR/selectors/#location) | The link pseudo-classes | :any-link, :link | a:any-link | Match HTML anchors and areas with href, and SVG anchors with href or XLink href. Starfish treats all links as unvisited for privacy. |
| | The target pseudo-class | :target | #news:target | Selects the current active #news element (clicked on a URL containing that anchor name) |
| [User action pseudo-classes](https://www.w3.org/TR/selectors/#useraction-pseudos) | The pointer hover pseudo-class | :hover | a:hover | Selects links on mouse over |
| | The activation pseudo-class | :active | a:active | Selects the active link |
| | The input focus pseudo-class | :focus | input:focus | Selects the input element which has focus |
| | The focus-indicated pseudo-class | :focus-visible | button:focus-visible | Selects the focused element when focus should be indicated: always for text fields and editing hosts, otherwise unless the latest input was a mouse press or touch start |
| | The focus container pseudo-class | :focus-within | form:focus-within | Selects the focused element and its shadow-including ancestors |
| [Element display state pseudo-classes](https://drafts.csswg.org/selectors-4/#display-state-pseudos) | The modal pseudo-class | :modal | dialog:modal | Selects a \<dialog\> opened with `showModal()` and the fullscreen element |
| [The input pseudo-classes](https://www.w3.org/TR/selectors/#input-pseudos) |  The ':enabled' pseudo-classes | :enabled | input:enabled | Selects every enabled \<input\> element |
| | The ':disabled' pseudo-classes | :disabled | input:disabled | Selects every disabled \<input\> element |
| | The placeholder-shown pseudo-class | :placeholder-shown | :placeholder-shown | Selects any \<input\> or \<textarea\> element that is currently displaying placeholder text. |
| | The selected-option pseudo-class | :checked | input:checked | Selects any radio(\<input type="radio"\>), checkbox (\<input type="checkbox"\>), or option(\<option\> in a \<select\>) element that is checked or toggled to an on state |
| [Tree-structural pseudo-classes](https://www.w3.org/TR/selectors/#structural-pseudos) | ':root' pseudo-class | :root | :root | Selects the document's root element |
| | ':empty' pseudo-class | :empty | p:empty | Selects any element that has no children |
| | 'nth-child()' pseudo-class  | :nth-child() | p:nth-child(2) | Selects every \<p\> element that is the second child of its parent. `:nth-child(An+B of S)` and `:nth-last-child(An+B of S)` count only the siblings matching S; a change to a later sibling does not restyle `:nth-last-child(... of S)` matches |
| | ':nth-last-child()' pseudo-class | :nth-last-child() | p:nth-last-child(2) | Selects every \<p\> element that is the second child of its parent, counting from the last child |
| | ':first-child' pseudo-class | :first-child | p:first-child | Selects every \<p\> element that is the first child of its parent |
| | ':last-child' pseudo-class | :last-child | p:last-child | Selects every \<p\> element that is the last child of its parent |
| | ':only-child' pseudo-class | :only-child | p:only-child | Selects every \<p\> element that is the only child of its parent |
| | ':nth-of-type()' pseudo-class | :nth-of-type() | p:nth-of-type(2) | Selects every \<p\> element that is the second \<p\> element of its parent |
| | ':nth-last-of-type()' pseudo-class | :nth-last-of-type() | p:nth-last-of-type(2) | 	Selects every \<p\> element that is the second \<p\> element of its parent, counting from the last child |
| | ':first-of-type' pseudo-class | :first-of-type | p:first-of-type | Selects every \<p\> element that is the first \<p\> element of its parent |
| | ':last-of-type' pseudo-class | :last-of-type | p:last-of-type | Selects every \<p\> element that is the last \<p\> element of its parent |
| | ':only-of-type' pseudo-class | :only-of-type | p:only-of-type | Selects every \<p\> element that is the only \<p\> element of its parent |
| [Reference selectors](https://www.w3.org/TR/selectors-4/#scoping) | ':scope' pseudo-class | :scope | :scope > .child | Matches the scoping root (`Element.querySelector(...)` call site, otherwise `documentElement`). |
| [Custom-element pseudo-classes](https://drafts.csswg.org/selectors-4/#custom-pseudo) | ':defined' pseudo-class | :defined | a:defined | Matches any element the parser maps to a known `HTMLxxxElement` (everything except `HTMLUnknownElement`). LWE has no Custom Elements registry, so this is effectively "is the tag in the parser's known list?". |
| [Shadow DOM pseudo-classes](https://drafts.csswg.org/css-scoping/#host-selector) | ':host' / ':host()' pseudo-classes | :host, :host(...) | :host(.themed) | Matches the shadow host from within a shadow tree, including via `adoptedStyleSheets` on the `ShadowRoot`. |
| [Combinators](https://www.w3.org/TR/selectors/#combinators) | Descendant combinator ( ) | selector1 selector2 | div p | Selects all \<p\> elements inside \<div\> elements |
| | Child combinator (>) | selector1 > selector2 | div > p | Selects all \<p\> elements that are immediate children of a \<div\> element |
| | Next-sibling combinator (+) | selector1 + selector2 | div + p | Selects all \<p\> elements that are placed immediately after \<div\> elements |
| | Subsequent-sibling combinator (~) | selector1 ~ selector2 | div ~ p | Selects all \<p\> elements that are siblings of \<div\> elements |
| [Typographic Pseudo-elements](https://www.w3.org/TR/css-pseudo-4/#typographic-pseudos) | The ::first-line pseudo-element | ::first-line | p::first-line | Selects the first line of every \<p\> element|
| | The ::first-letter pseudo-element | ::first-letter | p::first-letter | Selects the first letter of every \<p\> element |
| [Tree-Abiding Pseudo-elements](https://www.w3.org/TR/css-pseudo-4/#treelike) | Generated Content Pseudo-elements: '::before' | ::before | p::before | Insert something before the content of each \<p\> element |
| | Generated Content Pseudo-elements: '::after' | ::after | p::after | Insert something after the content of each \<p\> element |

### Selector caveats

The following selectors are **parsed without error but do not actually match anything** at style time (the runtime emits `Style.cpp: checkPseudoClass: Unsupported css pseudo-element: <N>`). They should NOT be relied on:

`:in-range`, `:out-of-range`, `:indeterminate`, `:invalid`, `:valid`, `:optional`, `:required`, `:read-only`, `:read-write`, `:target-within`. For form-validation states, query the underlying state in JS.

The `::marker` pseudo-element is likewise parsed without error but never styles the list marker; only the pseudo-elements listed in the table above (`::before`, `::after`, `::first-line`, `::first-letter`) actually generate or style boxes.

`:is(...)` and `:where(...)` are implemented, and `:not(...)` accepts a full selector list. `:has(...)` accepts a non-forgiving list of relative selectors and matches when any branch matches relative to the subject.

`:scope` is supported and matches `:root` in document context.
Both `:dir(ltr)` and `:dir(rtl)` match the element’s HTML directionality. The calculation uses the enumerated `dir` state, parent directionality, and the first strong character for automatic direction.
Shadow-DOM-related selectors (`:host`, `:host(...)`, `::slotted(...)`, `:defined`) are implemented and match inside shadow trees.

### @-rules

The CSS section above does not enumerate at-rules. Implementation status:

| @-rule | Status |
|--------|--------|
| `@import` | Supported. Forms: `@import url("a.css");`, `@import url("a.css") <media-query>;`, both also with `layer` or `layer(<layer-name>)` after the URL. **The CSS Cascade 5 `supports(<condition>)` clause** (`@import url(...) supports(<cond>) <media-query>;`) is **NOT specifically parsed** — the `supports(...)` function tokens are consumed as media query text and the import is loaded unconditionally. |
| `@media` | Supported. |
| `@font-face` | Supported (descriptor `font-display` is NOT). On FreeType backends, downloadable font formats depend on the platform FreeType build. The current Tizen TV platform FreeType build lacks WOFF2 decoding. Use WOFF or TrueType (TTF) on that platform. `unicode-range` limits a face to its code points: the best-matching faces of a family form a composite font tried in reverse declaration order, and a ranged face is downloaded only once a character in its range is laid out. The descriptor is not exposed through CSSOM (`CSSFontFaceRule.style.getPropertyValue("unicode-range")` returns an empty string). A variable font takes the weight of its rule, or of the text when the rule gives none, on its `wght` axis and keeps the defaults of its other axes. A range of weights (`font-weight: 100 900`) does not parse and counts as none. |
| `@keyframes` | Supported. **`@-webkit-keyframes` is NOT recognized** — only the unprefixed `@keyframes` token is in `CSSParser::parseAtRule`. (Earlier docs claiming the prefixed form worked were incorrect.) |
| `@supports` | Parsed via `parseSupportsRule`. Condition evaluation works for the basic `<feature> := (prop: value)` form (a declaration is "supported" iff `parseDeclaration` produces non-empty `cssText`), and the boolean operators `and` / `or` / `not` plus parenthesized groups are honored (`m_supportOperand`/`m_supportOperator` stacks). The JS-side `CSS.supports(prop, value)` wraps its arguments into the same `(prop: value)` declaration condition, so it agrees with `@supports`. `selector(...)` tests a single complex selector, including branches inside forgiving lists. `font-tech(...)` and `font-format(...)` are unsupported. |
| `@namespace` | Implemented. Prefixes declared here are resolved by the parser and drive namespace-aware type selector matching (`ns\|E`, `*\|E`, `\|E`, `ns\|*`), including the default-namespace rule. Placement validity (after `@charset`/`@import`, before style rules) is enforced, and the rule is exposed as a `CSSNamespaceRule`. |
| `@charset` | Parsed at the top of a stylesheet only; affects byte-level decoding (must be the very first rule, no whitespace before). |
| `@counter-style` | Supported for `list-style-type` and `counter()`/`counters()`. Descriptors: `system` (`cyclic`, `numeric`, `alphabetic`, `symbolic`, `additive`, `fixed [<integer>]`, `extends <name>`), `symbols`, `additive-symbols`, `negative`, `prefix`, `suffix`, `range`, `pad`, `fallback`; `speak-as` is ignored. Symbols are strings or identifiers (`<image>` symbols are **NOT supported**), and integer descriptors accept integers or `calc()`/`sign()` over numbers and lengths (font-relative units resolve against a 16px font). Rules are document-wide; a shadow tree sees its own rules first, then the document's. `decimal` and the symbolic predefined styles cannot be redefined. **CSSOM**: the rule is exposed in `cssRules` but `CSSCounterStyleRule` has no descriptor attributes. |
| `@page` | **Not parsed** — falls through `addUnknownAtRule()`. No rendering effect (LWE has no print pipeline). |
| `@property` | Supported. A rule needs `syntax` and `inherits`, and `initial-value` unless the syntax is `*`; an invalid rule is dropped. A registered property that does not inherit takes its own value or its initial value, never its parent's, and an unset one resolves to its initial value in `var()` and `getComputedStyle()`. The syntax string is not validated and values are not checked against it, so a value of the wrong type is not replaced by the initial value. The rule is exposed as a `CSSPropertyRule`. An `@property` inside a shadow tree does not register. `CSS.registerProperty()` is not exposed. |
| `@layer` | Supported: named, nested (`a.b`), and anonymous layers, in blocks, statements, and `@import`. The layers of each shadow tree are its own. A block nested inside a style rule is **NOT supported**. |
| `@container` | Supported for size queries: `width`, `height`, `inline-size`, `block-size`, `aspect-ratio`, and `orientation`, with `min-`, `max-`, and comparison operators, combined with `not`, `and`, and `or`, and in lists of conditions. A condition with `style()` or `scroll-state()` is never true. A block nested inside a style rule is **NOT supported**. |
| `@scope`, `@viewport`, `@document`, `@font-feature-values`, `@color-profile`, `@view-transition`, `@position-try`, `@starting-style`, `@nest` | **Not supported.** Silently skipped by the parser (`addUnknownAtRule()`). |

### @media query features

`window.matchMedia(query)` and `<style>@media (...) { ... }</style>` use the same evaluator. Recognized features (parser table at `src/core/style/CSSParser.h:1598`):

`width`, `height`, `aspect-ratio`, `orientation`, `resolution`, `device-width`, `device-height`, `device-aspect-ratio`, `color`, `color-index`, `monochrome`, `grid`, `hover`, `any-hover`, `pointer`, `any-pointer`, `update`, `display-mode`, `overflow-block`, `overflow-inline`, `scan`, `scripting` (all support the `min-`/`max-` form where applicable).

| Feature | Status |
|---------|--------|
| `(min-width: ...)` / `(max-width: ...)`, similarly for height/resolution/aspect-ratio | **Implemented**, viewport-driven. |
| `(orientation: landscape\|portrait)` | Implemented. |
| `(resolution: ...dppx\|dpi\|dpcm)`, `(min-resolution: 96dpi)` | Implemented (uses `devicePixelRatio`). |
| `(scripting: enabled)` | Implemented (returns `enabled`/`none` based on script-engine presence; `initial-only` not modelled). |
| `(grid: 0)` | Implemented (always `0` — bitmap UA). |
| `(hover: hover)`, `(any-hover: hover)` | **Hard-coded** to `hover` regardless of device. `(hover: none)` always false. |
| `(pointer: fine)`, `(any-pointer: fine)` | **Hard-coded** to `fine`. `(pointer: coarse)`/`(pointer: none)` always false — touch-only TVs cannot be detected. |
| `(update: fast)` | **Hard-coded** to `fast`. |
| `(overflow-block: scroll)`, `(overflow-inline: scroll)` | **Hard-coded** to `scroll`. |
| `(display-mode: browser)` | **Hard-coded** to `browser`. PWA modes (`fullscreen`/`standalone`/`minimal-ui`) not detectable. |
| **NOT recognized** (parser drops the entire `@media` block; `matchMedia` returns `false` for every value): | `prefers-color-scheme`, `prefers-reduced-motion`, `prefers-reduced-data`, `prefers-reduced-transparency`, `prefers-contrast`, `forced-colors`, `device-pixel-ratio`, `-webkit-device-pixel-ratio`, `dynamic-range`, `video-dynamic-range`, `inverted-colors`, `nav-controls`, `color-gamut`, `environment-blending`. |

> **Footgun:** since the missing `prefers-*` features are silently dropped, `if (matchMedia('(prefers-reduced-motion: no-preference)').matches)` returns `false` on LWE — feature-detection patterns that gate behavior on the spec-default sentinel will silently disable themselves. Either (a) treat `matches === false` as "no preference / proceed" instead of "user opted out," or (b) feature-detect via something else.

### CSS units & functional notations (quick reference)

| Category | Supported | Not supported |
|----------|-----------|---------------|
| Length | `px`, `em`, `rem`, `ex`, `ch`, `pt`, `pc`, `cm`, `mm`, `in`, `vw`, `vh`, `dvh`, `vmin`, `vmax`, `%`, `fr` (grid only) | `q`/`Q`, container-relative units (`cqw`/`cqi`/`cqb`/...), the other small/large/dynamic viewport units (`svw`/`lvw`/`dvw`/`svh`/...) |
| Angle | `deg`, `rad`, `turn`, `grad`. Planar rotations serialize to a matrix in computed style. | — |
| Time | `s`, `ms` | — |
| Resolution | `dpi`, `dpcm`, `dppx` (work in `@media`) | — |
| Functional | `calc()`, `min()`, `max()`, `clamp()` (mixed units, nested, with `var()`); `var(--x, fallback)` including nested fallback | **`env(...)` is parser-rejected** — the entire declaration is dropped at parse time; the fallback value is **NOT** honored. |
| Color | hex 3/4/6/8, `rgb()`/`rgba()` and `hsl()`/`hsla()` in legacy comma or modern space syntax (`rgb(R G B)`, `rgb(R G B / A)`), named colors (incl. `rebeccapurple`), `transparent`, `currentcolor`, `hwb()`, `lab()`, `lch()`, `oklab()`, `oklch()`, `color()` in every predefined space, `light-dark()`, `color-mix()` (see the css-color-5 table) | relative color syntax, `calc()` inside color functions — all silently fall back to `rgb(0,0,0)`. |

## Cross-origin script API accessSection

JavaScript APIs like iframe.contentWindow, window.parent, window.open, and window.opener allow documents to directly reference each other. When two documents do not have the same origin, these references provide very limited access to Window and Location objects, as described in the next two sections.
To communicate between documents from different origins, use window.postMessage.

The following cross-origin access to these properties is allowed:

| Interface | Type | Name | Description |
|-----------|------|------|-------------|
| Window | method | focus | |
| | method | blur | |
| | method | postMessage | |
| | attribute | frames | read only |
| | attribute | length | read only |
| | attribute | top | read only |
| | attribute | location | read/write |
| Location | method | replace ||
| | attribute | href | write only |

## HTTP

### Cross-Origin Resource Sharing

#### The HTTP response headers

This section describes the HTTP response headers that the server responds to for access control, as defined by the [Cross-Origin Resource Sharing](https://www.w3.org/TR/cors/) specification.

#### Supported HTTP response headers
| Name      | Description | Note |
|-----------|-------------|------|
| [Access-Control-Allow-Origin](https://fetch.spec.whatwg.org/#http-access-control-allow-origin) | Indicates whether the response can be shared, via returning the literal value of the `Origin` request header (which can be `null`) or `*` in a response. | |
| [Access-Control-Allow-Credentials](https://fetch.spec.whatwg.org/#http-access-control-allow-credentials) | Indicates whether the response can be shared when request’s credentials mode is "include". | |
| [Access-Control-Allow-Methods](https://fetch.spec.whatwg.org/#http-access-control-allow-methods) | Indicates which methods are supported by the response’s URL for the purposes of the CORS protocol. | |
| [Access-Control-Expose-Headers](https://fetch.spec.whatwg.org/#http-access-control-expose-headers) | Indicates which headers can be exposed as part of the response by listing their names. | |

#### The HTTP request headers
This section describes the HTTP request headers that the user-agent request to make use of the cross-origin sharing feature, as defined by the [Cross-Origin Resource Sharing](https://www.w3.org/TR/cors/) specification.

| Name      | Description | Note |
|-----------|-------------|------|
| [Access-Control-Request-Method](https://fetch.spec.whatwg.org/#http-access-control-request-method) | Indicates which method a future CORS request to the same resource might use. | |
| [Access-Control-Request-Headers`](https://fetch.spec.whatwg.org/#http-access-control-request-headers) | Indicates which method a future CORS request to the same resource might use. | |

#### Preflighted requests
[Preflighted requests](https://fetch.spec.whatwg.org/#cors-preflight-fetch) is a CORS request that checks to see if the CORS protocol is understood. It uses `OPTIONS` as method and includes above request headers

#### X-Frame-Options
The [X-Frame-Options](https://tools.ietf.org/html/rfc7034) HTTP response header can be used to indicate whether or not a browser should be allowed to render a page in a \<frame\>, \<iframe\>, \<embed\> or \<object\> .

| Directive      | Description | Note |
|----------------|-------------|------|
| [deny]() | The page cannot be displayed in a frame, regardless of the site attempting to do so. | |
| [sameorigin]() | The page cannot be displayed in a frame, regardless of the site attempting to do so. | |
| [allow-from uri]() | The page cannot be displayed in a frame, regardless of the site attempting to do so. | |

#### X-Content-Type-Options
The [X-Content-Type-Options](https://fetch.spec.whatwg.org/#x-content-type-options-header) response header with the value `nosniff` blocks a classic or module script, a worker script or an `importScripts()` script whose response has no JavaScript MIME type, and a style sheet (`<link>`, `@import`) that is not `text/css`, quirks mode included. Images and other destinations are unaffected. Document JavaScript modules require a successful HTTP status and a JavaScript MIME type, even without `nosniff`. Without `nosniff`, worker scripts still load whatever their MIME type.

Note: CORS handling is wired through the network stack and runs for `XMLHttpRequest`, the (partial) `fetch()` implementation and `<img crossorigin>` loads: an image that fails the check fires `error`, one that passes stays readable from a 2D canvas or a WebGL texture. `<script>` module requests, including static dependencies and dynamic imports, use CORS. Classic `<script crossorigin>` requests use CORS. Without `crossorigin`, classic scripts use a non-CORS fetch and resolve dynamic imports from CORS-cross-origin responses against `about:blank`. Stylesheet `<link>` requests still fetch without CORS. Media elements fetch through their player, which sends no CORS headers and whatever credentials the platform player sends; with the FFmpeg player a `crossorigin` element first sends a CORS-mode HEAD request of the engine's own (with the attribute's credentials mode) to judge the response (see Video texture sources). `@font-face` fonts are fetched the same way: a cross-origin font loads without the CORS check CSS Fonts requires, and its request carries cookies. The `fetch()` global is exposed but parts of the Fetch spec (streaming response bodies, `Request.body.getReader()`) remain incomplete; for production paths prefer `XMLHttpRequest`.

### Content Security Policy

This section describes the list of supported `Directives` and their corresponding `Sources` of Content Security Policies. To enable CSP, configuring a policy via [Content-Security-Policy HTTP header](https://www.w3.org/TR/CSP2/#content-security-policy-header-field) or [HTML meta Element](https://www.w3.org/TR/CSP2/#delivery-html-meta-element) is required.

#### Supported Directives

| Directive      | Description | Note |
|----------------|-------------|------|
| [base-uri](https://www.w3.org/TR/CSP2/#directive-base-uri) | The base-uri directive restricts the URLs that can be used to specify the document base URL. | |
| [child-src](https://www.w3.org/TR/CSP3/#directive-child-src) | Provides the frame navigation policy when frame-src is absent. | |
| [connect-src](https://www.w3.org/TR/CSP2/#directive-connect-src) | The connect-src directive restricts which URLs the protected resource can load using script interfaces. | |
| [default-src](https://www.w3.org/TR/CSP2/#directive-default-src) | The default-src directive sets a default source list for a number of directives. | |
| [form-action](https://www.w3.org/TR/CSP2/#directive-form-action) | The form-action restricts which URLs can be used as the action of HTML form elements. | |
| [frame-src](https://www.w3.org/TR/CSP3/#directive-frame-src) | The frame-src directive restricts from where the protected resource can embed frames. | |
| [img-src](https://www.w3.org/TR/CSP2/#directive-img-src) | The img-src directive restricts from where the protected resource can load images. | |
| [media-src](https://www.w3.org/TR/CSP2/#directive-media-src) | The media-src directive restricts from where the protected resource can load video, audio, and associated text tracks. | |
| [script-src](https://www.w3.org/TR/CSP2/#directive-script-src) | The script-src directive restricts which scripts the protected resource can execute. | |
| [script-src-attr](https://www.w3.org/TR/CSP3/#directive-script-src-attr) | Restricts inline event handler attributes. Falls back to `script-src` and then `default-src`. | |
| [style-src](https://www.w3.org/TR/CSP2/#directive-style-src) | The style-src directive restricts which styles the user may applies to the protected resource. | |

#### Supported Sources

| Source      | Description | Note |
|----------------|-------------|------|
| [\<host-source\>](https://www.w3.org/TR/CSP2/#source-list-syntax) | Internet hosts by name or IP address, as well as an optional URL scheme and/or port number. The site's address may include an optional leading wildcard (the asterisk character, '\*'), and you may use a wildcard (again, '\*') as the port number, indicating that all legal ports are valid for the source. | |
| [\<scheme-source\>](https://www.w3.org/TR/CSP2/#source-list-syntax) | A schema such as 'http:' or 'https:'. *The colon is required, single quotes shouldn't be used.* You can also specify data schemas (not recommended). | |
| ['self'](https://www.w3.org/TR/CSP2/#source-list-syntax) | Refers to the origin from which the protected document is being served, including the same URL scheme and port number. You must include the single quotes. | |
| ['unsafe-hashes'](https://www.w3.org/TR/CSP3/#unsafe-hashes-usage) | Enables hash matching for inline JavaScript event handler attributes. | |
| ['unsafe-inline'](https://www.w3.org/TR/CSP2/#source-list-syntax) | Allows the use of inline resources, such as inline \<script\> elements, javascript: URLs, inline event handlers, and inline \<style\> elements. You must include the single quotes. | |
| ['unsafe-eval'](https://www.w3.org/TR/CSP2/#source-list-syntax) | Allows the use of `eval()` and similar methods for creating code from strings. You must include the single quotes. | |
| ['none'](https://www.w3.org/TR/CSP2/#source-list-syntax) | Refers to the empty set; that is, no URLs match. The single quotes are required. | |
| ['nonce-\<base64-value\>'](https://www.w3.org/TR/CSP2/#source-list-syntax) | A whitelist for specific inline scripts using a cryptographic nonce. Specifying nonce will ignore 'unsafe-inline'. | |
| ['\<hash-algorithm\>-\<base64-value\>'](https://www.w3.org/TR/CSP2/#source-list-syntax) | A sha256, sha384 or sha512 hash of scripts or styles. The use of this source consists of two portions separated by a dash: the encryption algorithm used to create the hash and the base64-encoded hash of the script or style. | |

## SVG
This section describes SVG support in LWE. Inline `<svg>...</svg>` in
HTML, standalone `.svg` documents (`image/svg+xml`), and SVG-as-image
(`<img src="*.svg">`, CSS `background-image: url(*.svg)`) are all
rendered. 44 element subclasses are registered in
`SVGDocument::createSVGElement`, each with a dedicated `SVG*Element`
C++ class and a corresponding `FrameSVG*Box` layout box. Please see
[SVG 2 Spec](https://www.w3.org/TR/SVG2/) for more information.

### Supported elements

| Element | Note |
|---------|------|
| [svg](https://www.w3.org/TR/SVG2/struct.html#NewDocument) | Root element. Supports `width`, `height`, `viewBox`, `preserveAspectRatio`. Nested `<svg>` creates a new viewport context. |
| [g](https://www.w3.org/TR/SVG2/struct.html#Groups) | Grouping element. |
| [defs](https://www.w3.org/TR/SVG2/struct.html#Head) | Non-rendered container for reusable definitions. |
| [use](https://www.w3.org/TR/SVG2/struct.html#UseElement) | Clones a referenced element via `href`/`xlink:href`. Resolved through an internal shadow root. Implements `SVGURIReference` (`href` `SVGAnimatedString`). |
| [symbol](https://www.w3.org/TR/SVG2/struct.html#SymbolElement) | Defines a reusable graphic, instantiated by `<use>`. |
| [switch](https://www.w3.org/TR/SVG2/struct.html#SwitchElement) | Conditional rendering of child elements. |
| [rect](https://www.w3.org/TR/SVG2/shapes.html#RectElement) | Supports `x`, `y`, `width`, `height`, `rx`, `ry`. |
| [circle](https://www.w3.org/TR/SVG2/shapes.html#CircleElement) | Supports `cx`, `cy`, `r`. |
| [ellipse](https://www.w3.org/TR/SVG2/shapes.html#EllipseElement) | Supports `cx`, `cy`, `rx`, `ry`. |
| [line](https://www.w3.org/TR/SVG2/shapes.html#LineElement) | Supports `x1`, `y1`, `x2`, `y2`. |
| [polyline](https://www.w3.org/TR/SVG2/shapes.html#PolylineElement) | Supports `points`. |
| [polygon](https://www.w3.org/TR/SVG2/shapes.html#PolygonElement) | Supports `points`. |
| [path](https://www.w3.org/TR/SVG2/shapes.html#PathElement) | Full path data (`M`, `L`, `C`, `Q`, `A`, `Z`, etc.). |
| [image](https://www.w3.org/TR/SVG2/embedded.html#ImageElement) | Embeds raster image via `href`/`xlink:href`. Implements `SVGURIReference` (`href` `SVGAnimatedString`). |
| [text](https://www.w3.org/TR/SVG2/text.html#TextElement) | Supports `x`, `y`, `dx`, `dy`, `fill`, `font-*`. |
| [tspan](https://www.w3.org/TR/SVG2/text.html#TextElement) | Sub-text within `<text>`. |
| [linearGradient](https://www.w3.org/TR/SVG2/pservers.html#LinearGradients) | Supports `x1`, `y1`, `x2`, `y2`, `gradientUnits`, `gradientTransform`, `spreadMethod`. |
| [radialGradient](https://www.w3.org/TR/SVG2/pservers.html#RadialGradients) | Supports `cx`, `cy`, `r`, `fx`, `fy`, `fr`, `gradientUnits`. |
| [stop](https://www.w3.org/TR/SVG2/pservers.html#GradientStops) | Gradient stop with `offset`, `stop-color`, `stop-opacity`. |
| [clipPath](https://www.w3.org/TR/SVG2/paths.html#ClippingPaths) | Clipping path. Supports `clipPathUnits`. |
| [mask](https://www.w3.org/TR/SVG2/masking.html#MaskElement) | Supports `maskUnits`, `maskContentUnits`, `x`, `y`, `width`, `height`. |
| [marker](https://www.w3.org/TR/SVG2/painting.html#MarkerElement) | Supports `markerWidth`, `markerHeight`, `refX`, `refY`, `orient`, `markerUnits`. |
| [script](https://www.w3.org/TR/SVG2/interact.html#ScriptElement) | Executes script within SVG context. |
| [style](https://www.w3.org/TR/SVG2/styling.html#StyleElement) | Embedded CSS within SVG. |

### Filter primitives

SVG filter elements are registered with dedicated IDL interfaces and
rendered. The `<filter>` container supports `filterUnits`,
`primitiveUnits`, `x`, `y`, `width`, `height`.

| Element | Note |
|---------|------|
| [feGaussianBlur](https://drafts.csswg.org/filter-effects-1/#feGaussianBlurElement) | `stdDeviation`, `edgeMode` (`duplicate`/`wrap`/`none`). |
| [feColorMatrix](https://drafts.csswg.org/filter-effects-1/#feColorMatrixElement) | `type` (`matrix`/`saturate`/`hueRotate`/`luminanceToAlpha`), `values`. |
| [feComponentTransfer](https://drafts.csswg.org/filter-effects-1/#feComponentTransferElement) | With `<feFuncR>`, `<feFuncG>`, `<feFuncB>`, `<feFuncA>` children. |
| [feComposite](https://drafts.csswg.org/filter-effects-1/#feCompositeElement) | `operator` (`over`/`in`/`out`/`atop`/`xor`/`arithmetic`), `k1`–`k4`. |
| [feFlood](https://drafts.csswg.org/filter-effects-1/#feFloodElement) | `flood-color`, `flood-opacity`. |
| [feMerge](https://drafts.csswg.org/filter-effects-1/#feMergeElement) | With `<feMergeNode>` children referencing filter results. |
| [feMorphology](https://drafts.csswg.org/filter-effects-1/#feMorphologyElement) | `operator` (`erode`/`dilate`), `radius`. |
| [feOffset](https://drafts.csswg.org/filter-effects-1/#feOffsetElement) | `dx`, `dy`. |
| [feTurbulence](https://drafts.csswg.org/filter-effects-1/#feTurbulenceElement) | `baseFrequency`, `numOctaves`, `seed`, `stitchTiles`, `type` (`fractalNoise`/`turbulence`). |
| [feDisplacementMap](https://drafts.csswg.org/filter-effects-1/#feDisplacementMapElement) | `in`, `in2`, `scale`, `xChannelSelector`, `yChannelSelector`. |

### SMIL animation

SVG SMIL animation is implemented via `SVGAnimationApplier`
(`src/core/animation/SVGAnimationApplier.cpp`), which bridges SMIL
timing onto the engine's CSS animation pipeline.

| Element | Supported attributes | Note |
|---------|---------------------|------|
| [animate](https://www.w3.org/TR/SVG2/animate.html#AnimateElement) | `attributeName`, `begin`, `dur`, `end`, `repeatCount`, `fill`, `calcMode`, `values`, `keyTimes`, `keySplines`, `from`, `to`, `by` | Animates SVG presentation attributes and geometry properties. |
| [animateTransform](https://www.w3.org/TR/SVG2/animate.html#AnimateTransformElement) | Same timing attrs + `type` (`translate`/`scale`/`rotate`/`skewX`/`skewY`) | Supports `transform-origin`. |
| [animateMotion](https://www.w3.org/TR/SVG2/animate.html#AnimateMotionElement) | Same timing attrs + `path`, `keyPoints`, `rotate`, `mpath` | Moves an element along a path. |
| [mpath](https://www.w3.org/TR/SVG2/animate.html#MPathElement) | `href`/`xlink:href` | References a `<path>` for `<animateMotion>`. |

Animation events `beginEvent`, `endEvent`, and `repeatEvent` are
dispatched. Programmatic control via `beginElement()` is supported
(`endElement()` is `[Unimplemented]`). `pauseAnimations()` and
`unpauseAnimations()` on the `<svg>` root element are supported;
`setCurrentTime()` and `getCurrentTime()` are `[Unimplemented]`.

### CSS presentation properties

SVG presentation attributes (`fill`, `stroke`, `opacity`, etc.) are
mapped to CSS and participate in the cascade. Both attribute form
(`<rect fill="red">`) and CSS form (`rect { fill: red; }`) are
supported. See the [SVG presentation properties](#svg-presentation-properties)
subsection under CSS for the property list.

### Known limitations

| Surface | Status |
|---------|--------|
| `getBBox()`, `getCTM()`, `getScreenCTM()`, `getTotalLength()`, `getPointAtLength()`, `pathLength` | Not on the prototype — calling throws `TypeError`. |
| `SVGPoint`, `SVGRect`, `SVGMatrix` | Not exposed as constructable globals. |
| `SVGGraphicsElement`, `SVGGeometryElement` | Not exposed — elements inherit directly from `SVGElement` without the SVG2 graphics-element layer. |
| `SVGSVGElement.createSVGRect/Point/Matrix()` | Throw `TypeError` (`[Unimplemented]`). `createSVGLength/Number/Angle/Transform()` work. |
| `<foreignObject>` | No dedicated `SVGForeignObjectElement` class — falls through to generic `SVGElement`. |
| `<pattern>` | IDL registered but no dedicated layout box — not rendered. |
| SVG fonts | Not supported. |

## Additional Supported APIs

### XMLHttpRequest
XMLHttpRequest is a constructor object. It is created by a `new` command, e.g., `var xhr = new XMLHttpRequest();` In addition, two XHR objects are created and executed concurrently by the threadpool by default. A response sent with a `Content-Encoding` whose decoded body grows past 64 MiB fails as a network error, as does such a `fetch()` or `EventSource` response.

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| [XMLHttpRequestResponseType](https://xhr.spec.whatwg.org/#enumdef-xmlhttprequestresponsetype) | enum | XMLHttpRequestResponseType | "", "arraybuffer", "blob", "document", "json", "text" |
| [XMLHttpRequestEventTarget](https://xhr.spec.whatwg.org/#xmlhttprequesteventtarget) | interface mixin | XMLHttpRequestEventTarget | The event-target mixin shared by `XMLHttpRequest` and `XMLHttpRequestUpload`. |
| | attribute	| onloadstart	| Function called when the request starts. Usage: onloadstart: function() {} |
| | attribute	| onprogress	| Function called when transmitting data. Usage: onprogress: function() {} |
| | attribute	| onabort	| Function called when the request has been aborted. For instance, by invoking the abort() method. Usage: onabort: function() {} |
| | attribute	| onerror	| Function called when the request has failed. Usage: onerror: function() {} |
| | attribute	| onload	| Function called when the request has successfully completed. Usage: onload: function() {} |
| | attribute	| ontimeout	| Function called when the author specified timeout has passed before the request completed. Usage: ontimeout: function() {} |
| | attribute	| onloadend	| Function called when the request has completed (either in success or failure). Usage: onloadend: function() {} |
| [XMLHttpRequest](https://xhr.spec.whatwg.org/#xmlhttprequest) | constructor | XMLHttpRequest() |  |
| | attribute    | onreadystatechange | The readyState attribute changes value, except when it changes to UNSENT. Usage: onreadystatechange: function() {} |
| | attribute	| timeout	| Can be set to a time in milliseconds.Terminates fetching after the given time (in milliseconds) has passed. If the fetching has not completed after the time passed and the synchronous flag is unset, a timeout event will be dispatched. |
| | attribute	| status	| Returns 0 if the state is UNSENT or OPENED, or error flag is set. Otherwise returns the HTTP status code.|
| | attribute	| statusText	| Returns empty string if the state is UNSENT or OPENED, or error flag is set. Otherwise returns the HTTP status text.|
| | attribute	| responseType	| Sets or returns the response type, which is either "", "blob", "json", or "text".|
| | attribute	| response	| Returns the response entity body, which is either string, Blob object, object, or string when responseType is "", "blob", "json", or "text", respectively.|
| | attribute	| responseText	| Returns an empty string if the state is not LOADING or DONE, or error flag is set. Returns the text response entity body when responseType is either "" or "text". The allowed character set for response text is UTF-8. Otherwise returns an invalidStateError exception with either "Permission denied", "Position unavailable", or "Timeout expired".|
| | attribute	| readyState*	| Returns the current state, which is one of the readyState code shown below.|
| | method    | void open(ByteString method, DOMString url, boolean async = true, optional DOMString? username = null, optional DOMString? password = null)    | Sets the request method, request URL, and synchronous flag. Supported request method : GET, POST |
| | method    | void setRequestHeader(ByteString name, ByteString value)    | Combines a header in author request headers. |
| | attribute | upload | Returns an XMLHttpRequestUpload object that can be observed to monitor the progress of an upload. |
| | method    | void send(optional XMLHttpRequestBodyInit? body = null) | Sends strings, buffers, Blob, FormData, or URLSearchParams. GET and HEAD ignore the body. |
| | method    | void abort()    | Cancels any network activity. |
| | method    | ByteString getAllResponseHeaders()    | Returns a string that contains all response headers. |
| | method    | ByteString? getResponseHeader(ByteString name)    | Return the combined value given name and response’s header list. |
| | method    | overrideMimeType()    | overrideMimeType(mime) specifies a MIME type other than the one provided by the server to be used instead when interpreting the data being transferred in a request.|
| | attribute | withCredentials | If `true`, cross-origin requests carry credentials (cookies, HTTP auth). Defaults to `false`. |
| | attribute | responseXML | Returns the response as a `Document` when `responseType` is `""` or `"document"`. |
| | attribute | responseURL | **Not implemented** — always returns the empty string. |


\* The readyState code are as follows.

| readyStateCode | Description | Numeric Value |
|----------------|-------------|---------------|
| UNSENT         | The object has been constructed. | 0 |
| OPENED         | The open() method has been successfully invoked. | 1 |
| HEADERS_RECEIVED | All redirects (if any) have been followed and all HTTP headers of the final response have been received. | 2 |
| LOADING        | 	The response entity body is being received. | 3 |
| DONE           | The data transfer has been completed or something went wrong during the transfer (for example, infinite redirects). | 4 |

### EventSource
The EventSource interface is used to receive server-sent events. It connects to a server over HTTP and receives events in text/event-stream format without closing the connection.

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| [EventSource](https://html.spec.whatwg.org/multipage/comms.html#the-eventsource-interface) | constructor | EventSource() |  |
| | attribute | url | A DOMString representing the URL of the source. |
| | attribute | withCredentials | Boolean indicating whether the EventSource was instantiated with CORS credentials set. Pass `{withCredentials: true}` in the constructor's `EventSourceInit` to enable. |
| | attribute	| readyState	| A number representing the state of the connection. Possible values are CONNECTING (0), OPEN (1), or CLOSED (2). |
| | attribute | onopen    | An EventHandler called when an open event is received, that is when the connection was just opened. |
| | attribute | onmessage | An EventHandler called when a message event is received, that is when a message is coming from the source. |
| | attribute | onerror   | An EventHandler called when an error occurs and the error event is dispatched on an EventSource object. |
| | method    | void close() | Closes the connection, if any, and sets the readyState attribute to CLOSED. If the connection is already closed, the method does nothing. |


\* The readyState code are as follows.

| readyStateCode | Description | Numeric Value |
|----------------|-------------|---------------|
| CONNECTING     | The connection has not yet been established, or it was closed and the user agent is reconnecting. | 0 |
| OPEN           | The user agent has an open connection and is dispatching events as it receives them. | 1 |
| CLOSED         | The connection is not open, and the user agent is not trying to reconnect. Either there was a fatal error or the close() method was invoked. | 2 |

### Blob
Blob object is used by an XMLHTTPRequest object to retrieve binary data. Supported binary data are the resources supported by the lightweight web engine. When blob is used for other types of binary data, it is likely that the binary data is not recognized by the lightweight web engine.

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| [Blob](https://w3c.github.io/FileAPI/#blob) | interface | Blob | A Blob object refers to a byte sequence |
| | constructor | Blob(optional sequence\<BlobPart\> blobParts = []) | |
| |	attribute |	size    | Returns the size of the byte sequence in number of bytes |
| |	attribute |	type	| The ASCII-encoded string in lower case representing the media type of the Blob |
| |	method	| Blob slice([Clamp] optional long long start = 0, [Clamp] optional long long end = size, optional DOMString contentType = "")	| Returns a new Blob object with bytes ranging from the optional start parameter up to but not including the optional end parameter, and with a type attribute that is the value of the optional contentType parameter. It must act as follows: |
| |	method	| Promise<USVString> text() | Returns a promise resolving with the blob's contents decoded as UTF-8. |
| |	method	| Promise<ArrayBuffer> arrayBuffer() | Returns a promise resolving with the blob's contents as an `ArrayBuffer`. |
| |	typedef | (BufferSource or Blob or DOMString) BlobPart | |
| [File](https://w3c.github.io/FileAPI/#dfn-file)            | interface | File           | `File` extends `Blob` with `name` and `lastModified` attributes. Exposed as a constructable global (`new File(parts, name, options)`). |
| [FileList](https://w3c.github.io/FileAPI/#filelist-section) | interface | FileList | Exposed in Window and Worker. Provides indexed access, `item(index)`, and `length`. Can be structured-cloned. |
| [FileReader](https://w3c.github.io/FileAPI/#APIASynch)     | interface | FileReader     | Asynchronous reader over `Blob`/`File`. Standard `readAsText`/`readAsArrayBuffer`/`readAsDataURL` plus `result`/`onload`/`onerror` are exposed. |
| [FormData](https://xhr.spec.whatwg.org/#interface-formdata) | interface | FormData       | Constructable; supports `append`/`delete`/`get`/`getAll`/`has`/`set`. Accepted as the body of `XMLHttpRequest.send()` and `fetch()`. |

### Geolocation
Extensions to the Navigator Object: The navigator is extended by the following attributes and methods.

| Interface            | Type   | Name                      | Description |
|----------------------|--------|---------------------------|-------------|
| [Navigator](https://html.spec.whatwg.org/#the-navigator-object)	| interface	| Navigator	| The navigator attribute of the Window interface must return an instance of the Navigator interface, which represents the identity and state of the user agent (the client), and allows Web pages to register themselves as potential protocol and content handlers |
| |	attribute	| geolocation	| Return geolocation interface. |
| |	attribute	| maxTouchPoints	| Maximum number of simultaneous touch contacts. Reports a non-zero count on touchscreen device kinds and `0` otherwise, so it doubles as the touch-input feature test. |
| |	attribute	| cookieEnabled	| Return true if the user agent attempts to handle cookies according to the cookie specification. |
| |	attribute	| language	| Return a string representing the language version as defined in BCP 47 (e.g. `ko_KR`). |
| |	attribute	| languages	| A frozen array holding `language` alone, since the embedder supplies one locale. Each read returns a new array. Also on `WorkerNavigator`. |
| |	attribute	| hardwareConcurrency	| Number of logical processors reported by the host, at least 1. Also on `WorkerNavigator`. |
| |	attribute	| webdriver	| Always `false`; the engine has no WebDriver automation mode. |
| |	attribute	| plugins / mimeTypes / pdfViewerEnabled	| No built-in PDF viewer, so `plugins` (`PluginArray`) and `mimeTypes` (`MimeTypeArray`) are empty and `pdfViewerEnabled` is `false`. `Plugin` and `MimeType` exist as interfaces but have no instances. |
| |	attribute	| permissions	| Returns a `Permissions` object. `query()` supports `geolocation` only, resolving to a `PermissionStatus` whose `state` is `"prompt"` (the embedder is asked each time) and rejecting with `TypeError` for other names. Not exposed on `WorkerNavigator`. |
| |	attribute	| onLine	| Returns `true` unless CDP `Network.emulateNetworkConditions` sets the page offline. URL-specific rules do not change this value. |
| |	method	| boolean javaEnabled() | Always returns `false` (Java applets are not supported). |
| |	misc	| **Unsupported in LWE** (`[Unimplemented]`) | `productSub`. |
| |	misc	| **Not exposed at all** | `clipboard`, `share`, `bluetooth`, `usb`, `xr`, `deviceMemory`, `connection`, `userAgentData`, `serviceWorker` (build-conditional under `STARFISH_ENABLE_SERVICE_WORKER`), `getBattery`/`battery`. |
| |	attribute	| mediaCapabilities | Returns a `MediaCapabilities` object (gated by `STARFISH_ENABLE_MULTIMEDIA`). `decodingInfo()` is implemented; `encodingInfo()` is `[Unimplemented]`. |
| |	attribute	| mediaDevices | Returns a `MediaDevices` object (gated by `STARFISH_ENABLE_WEBAUDIO`). `enumerateDevices()` lists one `audiooutput` device, `default`, with empty `label` and `groupId` (`MediaDeviceInfo`); the host's other outputs are not enumerated. `getUserMedia()` rejects with `NotAllowedError` unless the document is a secure context and every frame from it up to the top level is same origin with its parent (the `'self'` default of Permissions Policy; `iframe allow=` is not implemented), as for Geolocation; `WebSecurityMode::Disable` lifts both. A width or height `exact` value of 0 or above 8192 rejects with a `DOMException` named `OverconstrainedError`; other sizes are clamped to that range. It captures only with `WEBRTC=1`; without it the promise rejects with `NotFoundError`. Test builds (`ENABLE_TEST=1`) add a second output and a silent microphone so WPT can run. `devicechange` and `getSupportedConstraints()` are not implemented. |
| [NavigatorID](https://html.spec.whatwg.org/multipage/#navigatorid) | interface | | NavigatorID is used for identifying Navigator. |
| | attribute | appCodeName | Returns the string "Mozilla". |
| | attribute | appName | Returns the string "Netscape". |
| | attribute | appVersion | Returns a string like "Mozilla/5.0 (like Gecko/54.0 Firefox/54.0) Starfish/<engine version>". |
| | attribute | platform | Returns either the empty string or a string representing the platform on which the MWE is executing. |
| | attribute | product | Returns the string "Gecko". |
| | attribute | userAgent | Returns a string like "Mozilla/5.0 (like Gecko/54.0 Firefox/54.0) Starfish/<engine version>". |
| | attribute | vendor | Returns the string "Samsung Electronics Co., Ltd.". |
| | attribute | vendorSub | Returns the empty string. |
| [Geolocation](https://dev.w3.org/geo/api/spec-source.html#geolocation) | interface	| Geolocation | The interface itself is `[NoInterfaceObject]` — `Geolocation`/`Coordinates`/`Geoposition`/`PositionError` are NOT exposed as constructable globals; they are reachable only via `navigator.geolocation` and the callback parameters. |
| | method   | void getCurrentPosition(PositionCallback successCallback, optional PositionErrorCallback errorCallback, optional PositionOptions options)	| Parameters are in following formats:<br>`successCallback`: `function(position) {}`<br>`errorCallback`: `function (positionError) {}`<br>`options`: `PositionOptions` |
| | method   | long watchPosition(PositionCallback successCallback, optional PositionErrorCallback errorCallback, optional PositionOptions options) | Returns a watch id that can be passed to `clearWatch()` to stop receiving position updates. |
| | method   | void clearWatch(long watchId) | Cancels an ongoing `watchPosition()` call. |
| | callback | PositionCallback = void (Position position) | |
| | callback | PositionErrorCallback = void (PositionError positionError) | |
| [Coordinates](https://dev.w3.org/geo/api/spec-source.html#coordinates_interface) | attribute | latitude | The latitude attribute is a geographic coordinate specified in decimal degrees. |
| | attribute | longitude | The longitude attribute is a geographic coordinate specified in decimal degrees. |
| | attribute |	altitude | The altitude attribute denotes the height of the position, specified in meters above the WGS84 ellipsoid.|
| | attribute | accuracy | The accuracy attribute denotes the accuracy level of the latitude and longitude coordinates. It is specified in meters, and is a non-negative real number.|
| | attribute |  altitudeAccuracy |	 Not supported by the lightweight web engine. Always returns null.|
| | attribute |	 heading | The heading attribute denotes the direction of travel of the hosting device and is specified in degrees, where 0° ≤ heading < 360°, counting clockwise relative to the true north.|
| | attribute |	 speed | The speed attribute denotes the magnitude of the horizontal component of the hosting device's current velocity and is specified in meters per second. The value of the speed attribute is a non-negative real number.|
| Geoposition	| interface	| Geoposition	| The Geoposition interface represents the position of the concerned device at a given time |
| | attribute	| coords | Returns a Coordinates object defining the current location. |
| |	attribute	| timestamp | Returns a DOMTimeStamp representing the time at which the location was retrieved. |
| [PositionError](https://dev.w3.org/geo/api/spec-source.html#position_error_interface) | attribute | code* |	 Returns the appropriate position error code |
| | message |	Returns an error message describing the details of the error encountered. | |
| |	constant |	PERMISSION_DENIED = 1 | |
| | constant |	POSITION_UNAVAILABLE = 2 | |
| | constant | TIMEOUT = 3 | | |


\* PositionError codes are as follows:

| Error Code | Description | Numeric Value |
|------------|-------------|---------------|
| PERMISSION_DENIED | The location acquisition process failed because the lightweight web engine does not have permission to use the Geolocation API. Also reported when the top-level document's URL is not potentially trustworthy (not a secure context) or the calling document is cross-origin with an ancestor, unless the embedder sets `WebSecurityMode::Disable` (`--disable-web-security` in the shells). | 1 |
| POSITION_UNAVAILABLE | The position of the device could not be determined. | 2 |
| TIMEOUT | The length of time specified by the timeout property has elapsed before successfully acquiring a new Position object. | 3 |

### AbortController & AbortSignal

Basic DOM cancellation signals are exposed in Window and, when Worker support
is built, Worker globals. Sources: `src/core/dom/AbortController.idl` and
`src/core/dom/AbortSignal.idl`.

| Interface | Supported surface |
|-----------|-------------------|
| `AbortController` | Constructor, same-object `signal`, `abort(optional reason)`. |
| `AbortSignal` | Extends `EventTarget`; not directly constructible. Static `abort(optional reason)`, readonly `aborted` and `reason`, `throwIfAborted()`, `onabort`. |
| Cancellation semantics | Synchronous trusted `abort` event, first reason wins, omitted/undefined reason creates an `AbortError` DOMException in the signal's realm. Arbitrary JS reasons retain identity. Static `abort()` does not dispatch an event. |
| Listener removal | `addEventListener(type, callback, {signal})` removes the listener when the signal aborts, before the `abort` event; an already aborted signal adds nothing. |
| Not yet implemented | Static `AbortSignal.timeout()` / `any()`, and stream cancellation integration. |

Window coverage is registered in `tool/wpt/testharness_lists/dom_abort.res`:
`event.any.html`, `AbortSignal.any.html`, and `reason-constructor.html`.
Worker exposure is not a claim that the Worker test variants were verified.

### Fetch API

`fetch`, `Headers`, `Request`, `Response`, and the `Body` mixin are exposed. Verified by IDL `src/core/fetch/*.idl` and runtime probes.

| Interface | Status |
|-----------|--------|
| `fetch(input, optional RequestInit)` | Returns `Promise<Response>`. |
| `Headers` | Full WHATWG surface: constructor (seq-of-seq or string-record), `get`/`set`/`append`/`delete`/`has`/`forEach`/`entries`/`keys`/`values`/`for..of`. |
| `Request` | Constructor + `clone()`; properties `method`, `url`, `headers`, `mode`, `credentials`, `cache`, `redirect`, `referrer`, `referrerPolicy`, `destination`, `integrity`, `body`, `signal`. A `ReadableStream` as the body needs `duplex: "half"`, and `fetch()` rejects such a request, as it cannot send it. |
| `Response` | Constructor; instance methods `text()`, `json()`, `arrayBuffer()`, `blob()`, `formData()`, `clone()`. Static `Response.error()`, `Response.redirect(url, status)`. **`Response.json` static is NOT exposed.** |
| `Body` mixin | `body` (`ReadableStream`), `bodyUsed`, plus the consumers above. **`BodyInit` does not accept `FormData` or `URLSearchParams`** — only `Blob`/`BufferSource`/`USVString`/`ReadableStream`. |
| Cancellation | Aborting `RequestInit.signal` rejects a `fetch()` in flight with the abort reason. The promise is fulfilled only once the whole body is there, so aborting after that does not error the body. A `null` signal does not replace the signal of an input `Request`. |

Local-file policy is independent of `ENABLE_TEST`: a `file:` origin,
including an inherited `about:blank` or `srcdoc` origin, may read local
resources. Other origins cannot fetch local files or navigate to them
through Location, links/forms, or iframes, or play them as media with the
FFmpeg player. Native embedding calls can still
load local apps. File checks run before native file I/O callbacks.
Blocked access reports `Not allowed to load local resource: <URL>` through
the requesting context's console.
This preserves existing local app access; it is not a per-app directory
sandbox. The embedder and OS remain responsible for restricting which
files an installed app can read.

### URL & URLSearchParams

| Interface | Status |
|-----------|--------|
| `URL` | Full WHATWG getter/setter surface (`href`, `protocol`, `host`, `hostname`, `port`, `pathname`, `search`, `hash`, `origin`, `username`, `password`, `searchParams`). `URL.createObjectURL`/`URL.revokeObjectURL` exposed. |
|  | **`new URL("invalid")` does NOT throw** — silently returns `about:blank`. WHATWG-compliant browsers throw `TypeError`. |
|  | **Not exposed:** `URL.canParse`, `URL.parse` (static), `URL.toJSON` (instance — `[Unimplemented]`, calling throws). |
| `URLSearchParams` | `append`/`delete`/`get`/`getAll`/`has`/`set`/`sort`/`toString`/iterable/`entries`/`keys`/`values`. |
|  | **Constructor accepts only `string` or `sequence<sequence<USVString>>`.** `new URLSearchParams({a:1, b:2})` (record/object form) silently produces an empty params object. |
|  | **`size` attribute is NOT exposed.** Use `Array.from(usp).length`. |

### Encoding (TextEncoder / TextDecoder)

| Interface | Status |
|-----------|--------|
| `TextEncoder` | Constructor + `encode(string)` → `Uint8Array`. |
|  | **`encodeInto` is `[Unimplemented]`** — `undefined`. |
|  | Does NOT throw on non-`utf-8` constructor labels; output is always UTF-8 regardless. |
| `TextDecoder` | Constructor accepts label + `{fatal, ignoreBOM}`. `decode(buffer, {stream})` works. |
|  | Accepts the labels of the Encoding Standard; `encoding` is the lowercase name of the encoding. An unknown label or one of the `replacement` encoding throws a `RangeError`. |
| `TextDecoderStream` | Constructor accepts label + `{fatal, ignoreBOM}`. `encoding`, `fatal`, `ignoreBOM`, `readable`, `writable`. |
| `TextEncoderStream` | Constructor, `encoding`, `readable`, `writable`. |

### Streams

| Interface | Status |
|-----------|--------|
| `ReadableStream` | Accepts an underlying source with `start`, `pull`, and `cancel` callbacks plus a queuing strategy. Exposes `cancel`, `getReader`, `pipeTo`, `pipeThrough`, and `locked`. Unlocked streams can be transferred. |
|  | `pipeTo(destination, options)` and `pipeThrough({readable, writable}, options)` take the `preventClose`, `preventAbort`, `preventCancel`, and `signal` options, and also pipe the body of a fetched `Response`. |
|  | **`ReadableStream.tee` and `ReadableStream.from` are `[Unimplemented]` / not exposed.** |
| `ReadableStreamDefaultReader` | `read()`, `cancel()`, `releaseLock()`, `closed` exposed. Reads queued chunks and propagates source errors. |
| `ReadableStreamDefaultController` | Exposes `enqueue`, `close`, `error`, and `desiredSize` on controller objects passed to an underlying source. |
| `ByteLengthQueuingStrategy`, `CountQueuingStrategy` | Accept a `highWaterMark` and provide a size function that measures bytes or counts chunks. |
| `WritableStream` | Accepts an underlying sink with `start`, `write`, `close`, and `abort` callbacks plus a queuing strategy. Exposes `abort`, `close`, `getWriter`, and `locked`. **Not transferable.** |
| `WritableStreamDefaultWriter` | `write()`, `close()`, `abort()`, `releaseLock()`, `closed`, `ready`, `desiredSize` exposed. |
| `WritableStreamDefaultController` | Exposes `error` and `signal` on controller objects passed to an underlying sink. |
| `TransformStream` | Accepts a transformer with `start`, `transform`, `flush`, and `cancel` callbacks plus writable and readable queuing strategies. Exposes `readable` and `writable`. **Not transferable.** |
| `TransformStreamDefaultController` | Exposes `enqueue`, `error`, `terminate`, and `desiredSize` on controller objects passed to a transformer. |
| **Not exposed** | `ReadableStreamBYOBReader`. Global is `undefined`. |
| **Blob** | `Blob.stream()` is NOT exposed. Use `await blob.text()` / `.arrayBuffer()`. |

### CSP (Content Security Policy)

CSP is enforced by `src/core/csp/`. The directive parser in `ContentSecurityPolicyDirectiveList.cpp` recognizes only this set:

| Recognized & enforced | Silently ignored |
|-----------------------|------------------|
| `base-uri`, `child-src`, `connect-src`, `default-src`, `form-action`, `frame-ancestors`, `frame-src`, `img-src`, `media-src`, `script-src`, `style-src` | `font-src`, `object-src`, `worker-src`, `manifest-src`, `prefetch-src`, `report-uri`, `report-to`, `require-trusted-types-for`, `trusted-types`, `upgrade-insecure-requests`, `block-all-mixed-content`, `sandbox` |

`frame-ancestors` is checked against every ancestor URL, has no `default-src` fallback, and is enforced only from a policy delivered with the framed response — where it applies, it overrides `X-Frame-Options`.

Apps relying on the right-hand list get **no protection** — the directive is parsed but no enforcement code path looks at it. The `securitypolicyviolation` event fires correctly on `document` for the recognized set, but the dispatched `SecurityPolicyViolationEvent` only populates `blockedURI` and `violatedDirective`; the other 8 attributes (`documentURI`, `referrer`, `effectiveDirective`, `originalPolicy`, `sourceFile`, `statusCode`, `lineNumber`, `columnNumber`) are `[Unimplemented]` and read back as `undefined`.

### WebGL

> **Build flag:** WebGL is gated by `-DWEBGL=1` (also requires `BACKEND=*_cairo_gl`) and is **off by default** — pass `-DWEBGL=1` at configure time. Headless backends without GL, and any build started headless at run time, return `null` from `canvas.getContext('webgl')`.

| Interface | Notes |
|-----------|-------|
| `WebGLRenderingContext` | Full WebGL 1.0 surface (~190 methods) per [Khronos WebGL 1.0 spec](https://registry.khronos.org/webgl/specs/latest/1.0/). Obtain via `canvas.getContext('webgl')` or `'experimental-webgl'`. WebGL 1 rejects WebGL 2 / OpenGL ES 3.0 tokens with `INVALID_ENUM`: `bindTexture` takes only `TEXTURE_2D`/`TEXTURE_CUBE_MAP`, `bindFramebuffer` only `FRAMEBUFFER`, the attachment calls only `COLOR_ATTACHMENT0` color attachments (with `WEBGL_draw_buffers` enabled, those below `MAX_COLOR_ATTACHMENTS_WEBGL`; and `framebufferTexture2D` only level 0, else `INVALID_VALUE`), `blendEquation*` `MIN`/`MAX` only once `EXT_blend_minmax` is enabled, and `bufferData` only the three `*_DRAW` usages. In both versions `bindAttribLocation`/`getAttribLocation`/`getUniformLocation` generate `INVALID_VALUE` for a name with a character outside the GLSL ES source character set. WebGL 1 also applies the OpenGL ES 2.0 texture and renderbuffer rules on an OpenGL ES 3 driver: `texImage2D` takes only the `UNSIGNED_BYTE`/`UNSIGNED_SHORT_5_6_5`/`4_4_4_4`/`5_5_5_1` types (and `FLOAT`/`HALF_FLOAT_OES` once their extension is enabled) and rejects any other with `INVALID_ENUM` before matching format and type; a mipmap level above 0 of a non-power-of-two size (`texImage2D`, `copyTexImage2D`) is `INVALID_VALUE` and `generateMipmap` of a non-power-of-two level 0 `INVALID_OPERATION`; `texSubImage2D` with a type other than the one that defined the level is `INVALID_OPERATION`; `texParameterf` checks its name and value as `texParameteri` does; `renderbufferStorage` takes `RGBA4`, `RGB565`, `RGB5_A1`, `DEPTH_COMPONENT16`, `STENCIL_INDEX8` and `DEPTH_STENCIL` only (and `RGBA16F` and `RGB16F` once `EXT_color_buffer_half_float` is enabled; an `RGB16F` image leaves the framebuffer incomplete); `copyTexImage2D` takes internalformat `ALPHA`, `LUMINANCE`, `LUMINANCE_ALPHA`, `RGB` and `RGBA` only (else `INVALID_ENUM`); `hint`/`getParameter` take `FRAGMENT_SHADER_DERIVATIVE_HINT_OES` once `OES_standard_derivatives` is enabled; once `WEBGL_draw_buffers` is enabled `getParameter` takes `MAX_DRAW_BUFFERS_WEBGL`, `MAX_COLOR_ATTACHMENTS_WEBGL` and `DRAW_BUFFER0_WEBGL`–`DRAW_BUFFER15_WEBGL`, `drawBuffersWEBGL` checks as WebGL 2 `drawBuffers` does except that every value it rejects is `INVALID_OPERATION` (`EXT_draw_buffers`), the default framebuffer keeps its draw buffer across resizing, and a draw whose program's fragment shader writes `gl_FragColor` without `#extension GL_EXT_draw_buffers` generates `INVALID_OPERATION` while a draw buffer other than `DRAW_BUFFER0` is not `NONE`, unless all four `colorMask` channels are false (with the directive `gl_FragColor` goes to every draw buffer; a program draws as its last successful link made it; the source is scanned without evaluating `#if`, so `gl_FragColor` and the directive count wherever they appear, inside `#if` groups too); `texImage2D`/`texSubImage2D` take `FLOAT` data only in a `Float32Array` and `HALF_FLOAT_OES` data only in a `Uint16Array` (else `INVALID_OPERATION`); a draw samples (0,0,0,1) from a texture OpenGL ES 2.0 §3.8.2 makes incomplete although the ES 3 driver would not — a non-power-of-two level 0 with a mipmap minification filter or a wrap mode other than `CLAMP_TO_EDGE`, and a `FLOAT` (without `OES_texture_float_linear` enabled) or `HALF_FLOAT_OES` texture filtered other than `NEAREST`/`NEAREST_MIPMAP_NEAREST` — and every texture binding is left as it was. WebGL 1 `clearColor` and `blendColor` clamp their arguments to [0, 1] unless `EXT_color_buffer_half_float` is enabled (OpenGL ES 2.0 §4.2.3, WebGL 1.0 §5.14.3), which an OpenGL ES 3 driver keeps as given. WebGL 1 `readPixels` takes `RGBA`/`UNSIGNED_BYTE` and the pair `IMPLEMENTATION_COLOR_READ_FORMAT`/`TYPE` report for the read buffer (WebGL 1.0 §5.14.12); they report `RGBA`/`UNSIGNED_BYTE` in place of a pair the driver reports that WebGL 1 `readPixels` does not take. With a half-float read buffer (a `HALF_FLOAT_OES` texture image, or an `RGBA16F` or `RGB16F` renderbuffer), WebGL 1 `readPixels` takes `RGBA`/`FLOAT` in place of `RGBA`/`UNSIGNED_BYTE`, `IMPLEMENTATION_COLOR_READ_FORMAT`/`TYPE` report that pair, and `copyTexImage2D` makes a `HALF_FLOAT_OES` level; `getFramebufferAttachmentParameter` takes `FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE_EXT` once `EXT_color_buffer_half_float` is enabled. WebGL 1 `DEPTH_STENCIL_ATTACHMENT` is an attachment point of its own (WebGL 1.0 §6.8): an image at `DEPTH_ATTACHMENT`, `STENCIL_ATTACHMENT` or `DEPTH_STENCIL_ATTACHMENT` of a format other than the one the point takes (`DEPTH_COMPONENT16`, `STENCIL_INDEX8`, `DEPTH_STENCIL`; a texture `DEPTH_COMPONENT` or `DEPTH_STENCIL`) makes the framebuffer `FRAMEBUFFER_INCOMPLETE_ATTACHMENT` (the specification says `FRAMEBUFFER_UNSUPPORTED`; the conformance tests and other implementations report the OpenGL ES 2.0 attachment completeness), images at more than one of the three points make it `FRAMEBUFFER_UNSUPPORTED`, and `getRenderbufferParameter(RENDERBUFFER_INTERNAL_FORMAT)` of a `DEPTH_STENCIL` renderbuffer is `DEPTH_STENCIL`. With `WEBGL_depth_texture` enabled, `texImage2D` takes `DEPTH_COMPONENT` with `UNSIGNED_SHORT`/`UNSIGNED_INT` and `DEPTH_STENCIL` with `UNSIGNED_INT_24_8_WEBGL` (other pairings with these formats or types are `INVALID_OPERATION`), for level 0 of a `TEXTURE_2D` with no data only (else `INVALID_OPERATION`), and the texture reads depth 1.0 and stencil 0; `texSubImage2D`, `copyTexImage2D`, `copyTexSubImage2D` and `generateMipmap` on a depth texture are `INVALID_OPERATION`. In both versions `clear`, the draw calls, `readPixels`, `copyTexImage2D`/`copyTexSubImage*` and, in WebGL 2, `clearBuffer*` and `blitFramebuffer` generate `INVALID_FRAMEBUFFER_OPERATION` on a framebuffer that is not complete for WebGL (`checkFramebufferStatus`), which includes one with a cube map face attached whose cube map is not cube complete (`FRAMEBUFFER_INCOMPLETE_ATTACHMENT`, WebGL 1.0 §6.36; the engine checks that the six base images are defined, square and of one size, and leaves their formats to the driver); a draw with no current program is `INVALID_OPERATION` even when it draws nothing; `getParameter(IMPLEMENTATION_COLOR_READ_FORMAT)` and `getParameter(IMPLEMENTATION_COLOR_READ_TYPE)` generate `INVALID_OPERATION` and return null on a framebuffer that is not complete (WebGL 1.0 §5.14.3); `clear` with a bit other than the three buffer bits is `INVALID_VALUE`; and a new renderbuffer image reads as color 0, depth 1.0 and stencil 0. In both versions a draw that samples a texture image attached to the draw framebuffer (when every level the filter samples is defined, the levels `generateMipmap` makes included; an incomplete texture samples no image), and a `copyTex(Sub)Image*` into the image the read buffer reads, generate `INVALID_OPERATION` (feedback loop); a sampler uniform outside `[0, MAX_COMBINED_TEXTURE_IMAGE_UNITS)` is `INVALID_VALUE`. In both versions `getParameter(VIEWPORT)` reports `x` and `y` as given, and `ELEMENT_ARRAY_BUFFER_BINDING` (in WebGL 1 with `OES_vertex_array_object`) reports a buffer deleted while its vertex array object was not bound. |
| `WebGL2RenderingContext` | WebGL 2.0 surface per [Khronos WebGL 2.0 spec](https://registry.khronos.org/webgl/specs/latest/2.0/); obtain via `canvas.getContext('webgl2')`. See implementation status below. A context created with `antialias: true` (the default) gets a 4× multisampled drawing buffer (fewer samples when the driver's `MAX_SAMPLES` is lower; through `EXT_multisampled_render_to_texture` when the driver has it, else a multisampled renderbuffer resolved before compositing and reads); `readPixels`, `copyTex(Sub)Image*` and canvas readbacks read the resolved image whatever the scissor test, while `blitFramebuffer` reads the multisampled buffer under the OpenGL ES 3.0 rules, and a blit into it is `INVALID_OPERATION`. Deviation: through `EXT_multisampled_render_to_texture` the depth/stencil contents (and the per-sample color) need not survive a flush, a framebuffer switch or a read, as that extension makes them undefined after its implicit resolve; a driver that discards them does not keep them until the page clears them. If the driver cannot make it, the drawing buffer is single-sampled and `getContextAttributes().antialias` is `false`. WebGL 1 contexts are never antialiased and report `antialias: false`. |
| Object handles | `WebGLBuffer`, `WebGLFramebuffer`, `WebGLRenderbuffer`, `WebGLTexture`, `WebGLProgram`, `WebGLShader`, `WebGLVertexArrayObject`, `WebGLSync`, `WebGLQuery`, `WebGLSampler`, `WebGLTransformFeedback`. |
| Value types | `WebGLActiveInfo`, `WebGLShaderPrecisionFormat`, `WebGLUniformLocation`, `WebGLContextAttributes`. |
| **Not exposed** | `WebGLContextEvent` typed event (use a generic `Event` listener for `webglcontextlost`/`webglcontextrestored`). |

**Union arguments:** a `Float32List`, `Int32List`, `Uint32List`, `AllowSharedBufferSource` or `TexImageSource` argument that matches none of its types (a number, a string, a plain object, `null`, `undefined`) throws `TypeError` before anything else happens (Web IDL), and leaves no GL error: `uniform*v`, `uniformMatrix*v`, `vertexAttrib*fv`, `vertexAttribI4*v`, `clearBuffer*v`, the three-argument `bufferSubData`, and the six- and seven-argument `texImage2D`/`texSubImage2D`.

**OffscreenCanvas contexts:** `getContext('webgl')` and `getContext('webgl2')` of an `OffscreenCanvas` return a `WebGLRenderingContext` and a `WebGL2RenderingContext` that take the same context attributes as those of a canvas element; `gl.canvas` is the `OffscreenCanvas`. A canvas has one context: asking for it again returns it, and asking for another type returns `null` (as does every WebGL type when headless). Setting `width` or `height` to a new value makes a new, cleared drawing buffer and leaves the viewport as it is; setting the value it has changes nothing. Nothing presents the drawing buffer, since `transferControlToOffscreen()`, `transferToImageBitmap()` and `commit()` are not implemented, so it is never cleared between frames, whatever `preserveDrawingBuffer` is. It is read by `readPixels`, as a `TexImageSource`, as a 2D canvas image source (`drawImage`), and by `createImageBitmap`. Window only: `OffscreenCanvas` is not exposed in workers. The `webglcontextlost`, `webglcontextrestored` and `webglcontextcreationerror` events are not fired, as for a canvas element.

**Video texture sources** (multimedia builds): every `texImage2D`/`texSubImage2D`/`texImage3D`/`texSubImage3D` overload that takes a `TexImageSource` takes an `HTMLVideoElement` and uploads its current frame at the frame's size (the explicit-size overloads upload the given sub-rectangle of the frame). With the FFmpeg player the frame is copied from the decoder's memory and converted like any other source (every format/type pair of the table below, `UNPACK_FLIP_Y_WEBGL`, `UNPACK_PREMULTIPLY_ALPHA_WEBGL`, `unpackColorSpace`, the WebGL 2 sub-rectangle and image parameters). A player that keeps no frame in memory (Tizen's zero-copy decoders) has it copied on the GPU, by the WebGL 1 overloads only and only for `RGB`/`RGBA` with `UNSIGNED_BYTE` (other combinations fail with `INVALID_OPERATION`), keeping the frame's colors whatever `unpackColorSpace` says; its explicit-size and 3D uploads upload nothing. A video is uploaded only when its media data is CORS-same-origin: `data:` and `blob:` (e.g. MSE) sources are, and with the FFmpeg player so is network media requested from a URL same-origin with the document and never redirected (the player reports only the final URL, not the hops Fetch judges, so any redirect taints, including a same-origin one and one on a later request for the same media). With the FFmpeg player both hold only for a container read from that one resource — AAC, FLAC, Matroska/WebM, MP4/MOV, MP3, MPEG-TS, Ogg, or WAVE (MSE always qualifies) — and only once the player has identified it; anything else its demuxer may play (HLS playlists, and for `file:` media DASH playlists, concat lists, ...) fetches other resources itself and stays tainted, whatever its URL. With the FFmpeg player, `crossorigin` media is CORS-same-origin when a CORS-mode HEAD request the engine sends first (with the attribute's credentials mode) passes the CORS check and the player's own request, and every later one for the same media, ends at the same final URL; redirects are judged as the engine's loader judges `fetch()` (only the final response's CORS headers are checked). The approval comes from that HEAD response for the final URL, while the player plays what its own GET requests receive, which nothing checks: a server that answers HEAD and GET differently there has what it serves on GET read as approved. If the check fails, the media still plays but stays tainted, where Fetch would fail the load; a server that rejects HEAD, or does not complete it within 10 s, redirects included, keeps cross-origin media tainted. Other players fetch without CORS, so a cross-origin video stays tainted even with `crossorigin` set. The Tizen player cannot report where its data came from, so the engine first sends a HEAD request of its own to the media URL and vouches for it only when that response came back unredirected with a success status (a server that rejects HEAD, or does not complete it within 10 s, redirects included, leaves the media tainted) and is not a playlist (HLS and DASH sources stay tainted, since their segments are fetched separately); the player's own request is separate, so a server that answers the two differently is not caught (the same trade-off Chromium makes for platform players). A tainted source throws `SecurityError`, unless the embedder sets `WebSecurityMode::Disable` (`--disable-web-security` in the shells). Nothing is uploaded while the video has no frame, or while it is shown on the HW overlay plane (`videoOverlayEnabled`). With the FFmpeg player a video played from a URL (not through MSE) is decoded once it plays; the frame of its start position is decoded earlier, when a page first reads the video (a texture upload or `createImageBitmap()`) and when `play()` is called, so that the frame is there from `loadeddata` on and when the promise of `play()` settles. A video that is only loaded decodes nothing and is not painted. Only a video whose first frame lies more than 128 packets into its input (audio stored far ahead of it) gets its first frame after playback starts.

#### WebGL 2.0 Implementation Status

**Implemented core features:**
- **Buffer & UBO:** `copyBufferSubData`, `getBufferSubData`, `bindBufferBase`, `bindBufferRange`, `getIndexedParameter` (queries for `UNIFORM_BUFFER` and `TRANSFORM_FEEDBACK_BUFFER` binding/start/size), `bufferData`/`bufferSubData` with sub-source view offsets/lengths, automatic unbind on `deleteBuffer`.
  During active transform feedback, `getBufferSubData` can read an independent buffer. It rejects reads through `TRANSFORM_FEEDBACK_BUFFER` while the bound object is active, and rejects reads of an indexed output through a second target. A paused, unbound object's output stays protected on `TRANSFORM_FEEDBACK_BUFFER`. The Khronos SDK's `switching-objects` case expects another object's completed buffer to remain readable through that target while the first object is paused, although WebGL 2.0 specifies a target-wide restriction.
- **Query Objects:** `createQuery`, `deleteQuery`, `isQuery`, `beginQuery`, `endQuery`, `getQuery`, `getQueryParameter` (asynchronous `QUERY_RESULT_AVAILABLE` and `QUERY_RESULT` for occlusion and primitives-written queries).
- **Sampler Objects:** `createSampler`, `deleteSampler`, `isSampler`, `bindSampler`, `samplerParameteri`, `samplerParameterf`, `getSamplerParameter`, `SAMPLER_BINDING` query via `getParameter`.
  Draw calls validate the shader sampler type against the sampled texture's base image. Depth textures use shadow samplers when depth comparison is enabled. A bound sampler object supplies the comparison mode.
- **Transform Feedback Execution:** `createTransformFeedback`, `deleteTransformFeedback`, `isTransformFeedback`, `bindTransformFeedback`, `beginTransformFeedback`, `endTransformFeedback`, `pauseTransformFeedback`, `resumeTransformFeedback`, `getTransformFeedbackVarying`, `TRANSFORM_FEEDBACK_BINDING` query via `getParameter`. Indexed `TRANSFORM_FEEDBACK_BUFFER` bindings belong to the bound transform feedback object (the default one included), and a buffer deleted while its transform feedback object is not bound stays bound to it (`getIndexedParameter` returns it).
  An indexed output of the bound feedback object can also be bound elsewhere. Using that buffer for drawing, buffer transfers or pixel transfers generates `INVALID_OPERATION` until the conflict is removed. The generic `TRANSFORM_FEEDBACK_BUFFER` binding is exempt.
- **Renderbuffers & Framebuffers:** `renderbufferStorage` format and dimension validation, `renderbufferStorageMultisample` (`RENDERBUFFER_SAMPLES` query), multi-attachment renderbuffer/texture tracking, WebGL2 `DEPTH_STENCIL_ATTACHMENT` dual-attachment alias, attachment bit size queries (`DEPTH_BITS`, `STENCIL_BITS`), completeness verification (`FRAMEBUFFER_INCOMPLETE_DIMENSIONS`, `FRAMEBUFFER_INCOMPLETE_ATTACHMENT`), automatic detachment on `deleteTexture`/`deleteRenderbuffer`, `EXT_color_buffer_float` enforcement (floating-point render targets require the extension, while `RGB16F`/`RGB32F` are always disallowed), and framebuffer color buffer attachment rendering for 2D, 3D, 2D array, and cube map textures. `renderbufferStorage`/`renderbufferStorageMultisample` take only the OpenGL ES 3.0 color-, depth- and stencil-renderable sized formats and `DEPTH_STENCIL` (else `INVALID_ENUM`), and `samples` above `MAX_SAMPLES` is `INVALID_OPERATION`.
  For a color attachment created with `framebufferTextureLayer`, the attached mip level's format determines whether `clearBufferiv` or `clearBufferuiv` can clear an integer layer of a 3D or 2D array texture.
  When depth and stencil are both attached, `checkFramebufferStatus` returns `FRAMEBUFFER_UNSUPPORTED` for different images, including different mip levels, cube faces, or array layers of the same texture.
  A blit from a missing color, depth, or stencil image generates `INVALID_OPERATION` if the corresponding destination has an image. Missing destinations are skipped.
- **Uniform Blocks:** `getUniformBlockIndex`, `uniformBlockBinding`, `getActiveUniformBlockParameter`, `getActiveUniformBlockName`, `getActiveUniforms`, `getUniformIndices`, active uniform block count query via `getProgramParameter`.
  GLSL ES 3.00 vertex and fragment shaders access named block members as `instance.member` or `instances[index].member`. The compiler rejects a whole block instance used as a value. When preprocessing obscures the binding or member selector, the GL driver validates the expression.
- **Transform Feedback Setup:** `transformFeedbackVaryings`, `GL_TRANSFORM_FEEDBACK_BUFFER_MODE` and `GL_TRANSFORM_FEEDBACK_VARYINGS` queries via `getProgramParameter`, and default zero initialization of unwritten transform feedback output variables.
- **Vertex Array Objects (VAO):** `createVertexArray`, `deleteVertexArray`, `isVertexArray`, `bindVertexArray`.
- **Sync Objects:** `fenceSync`, `isSync`, `deleteSync`, `clientWaitSync`, `waitSync`, `getSyncParameter`. A `clientWaitSync` `flags` bit other than `SYNC_FLUSH_COMMANDS_BIT` generates `INVALID_VALUE` (OpenGL ES 3.0.6 §5.2.1, as the conformance suite expects; the WebGL 2.0 prose says `INVALID_OPERATION`).
- **Framebuffers & Rendering:** `blitFramebuffer` (with identical attachment feedback loop detection and multisampled format matching), `invalidateFramebuffer`, `invalidateSubFramebuffer`, `readBuffer`, `drawBuffers`, `getFramebufferAttachmentParameter` (supporting WebGL2 targets, default framebuffer `BACK`/`DEPTH`/`STENCIL` attachments, texture layer queries, component types, color encoding), duplicate image detection (`FRAMEBUFFER_UNSUPPORTED`), `readPixels` with pack storage mode tracking (`PACK_ROW_LENGTH`, `PACK_SKIP_PIXELS`, `PACK_SKIP_ROWS`, alignment padding) and buffer/ArrayBufferView bounds validation (a format or type outside the OpenGL ES 3.0 read set, such as a depth/stencil format, a sized internal format like `R8`/`RGBA4` or `UNSIGNED_INT_24_8`, generates `INVALID_ENUM` before any combination check), canvas surface resizing isolation under bound pixel unpack buffers, and draw-time feedback loop detection (a sampled level — by the texture or sampler object filter and `TEXTURE_BASE_LEVEL`/`TEXTURE_MAX_LEVEL`, counted only when all of those levels are defined — attached at any color, depth or stencil attachment point). `blitFramebuffer` leaves untouched every destination pixel whose center maps outside the read framebuffer and generates `INVALID_VALUE` for a rectangle width or height beyond a `GLint`; `drawBuffers` generates `INVALID_ENUM` for a value other than `NONE`, `BACK` or a `COLOR_ATTACHMENTi` below `MAX_COLOR_ATTACHMENTS`, and the default framebuffer keeps its draw buffer (`BACK` or `NONE`, `DRAW_BUFFER0`) across rebinding and resizing; `invalidateFramebuffer`/`invalidateSubFramebuffer` with a `COLOR_ATTACHMENTm`, m ≥ `MAX_COLOR_ATTACHMENTS`, generate `INVALID_OPERATION` while a framebuffer object is bound (the default framebuffer takes only `COLOR`, `DEPTH` and `STENCIL`, and any other value there is `INVALID_ENUM`); and `readPixels` with a supported format and type that do not go together generates `INVALID_OPERATION`.
- **Multiple Render Targets Clear:** `clearBufferfv`, `clearBufferiv`, `clearBufferuiv` with buffer format type matching (float/signed-int/unsigned-int), `clearBufferfi` (depth/stencil buffer clear), and `clear(COLOR_BUFFER_BIT)` integer buffer validation.
- **State and Parameter Queries:** `getInternalformatParameter` (supporting WebGL2 renderbuffer internal formats, returning empty `SAMPLES` array for integer formats, rejecting invalid formats with `INVALID_ENUM`), buffer object parameter queries, sampler state queries, FBO state queries, indexed buffer binding queries, string queries (`SHADING_LANGUAGE_VERSION`, `VERSION`), boolean/float state queries, texture state queries, uniform block introspection (`getActiveUniformBlockParameter`, `getActiveUniformBlockName` with link status validation), 1024-character maximum uniform and attribute location length limit in WebGL2, `MIN_PROGRAM_TEXEL_OFFSET` (-8) and `MAX_PROGRAM_TEXEL_OFFSET` (7) normalization, and active uniform introspection queries (`getUniformIndices`, `getActiveUniforms`).
- **GLSL Shader Validation:** Enforce ESSL 3.00 `#version 300 es` first line requirement, accept only `#version 100` (and, in WebGL 2, `#version 300 es`): every `#version` directive, read as the preprocessor reads it (a comment as one space, a backslash-newline joining lines, any white space), must name one of these, and any other version, such as `300 es` in WebGL 1 or `310 es`, fails to compile, 1024-character maximum token length (256 in a WebGL 1 context, WebGL 1.0 "Maximum GLSL Token Size"; tokens are counted the same way, so comments do not count), a 256-level maximum expression nesting depth (deeper expressions, such as thousands of chained operators, fail to compile with `Expression too complex` instead of reaching the driver), a shader sees only the shader extensions its context enabled — in WebGL 1 `GL_OES_standard_derivatives`, `GL_EXT_frag_depth`, `GL_EXT_draw_buffers` and `GL_EXT_shader_texture_lod` once `OES_standard_derivatives`, `EXT_frag_depth`, `WEBGL_draw_buffers` and `EXT_shader_texture_lod` respectively are enabled, in WebGL 2 none (the WebGL 1 ones are core): any other extension macro the driver predefines is undefined, `#extension` of such an extension with `require` fails to compile and with `enable`/`warn`/`disable` compiles without enabling it (`#extension all : warn` enables none either), an `#extension` after code fails to compile where the compiler surely sees both (the directive outside every `#if` group, after a token outside every `#if` group that is not a name an earlier `#define` defines, read before any function-like macro is defined) in a GLSL ES 3.00 shader (WebGL 2.0 "GLSL ES 3.00 #extension directive location") and, with behavior `disable`, in a GLSL ES 1.00 one, which may otherwise put it after code (WebGL 1.0 "GLSL ES #extension directive location"): there the directives of an enabled extension one of which follows code reach the driver as one at the top with the behavior of the last (line numbers kept) when none of them is malformed, in an `#if` group or a `disable` after code, and the shader has no `#extension all`, and a WebGL 1 shader compiled while `WEBGL_draw_buffers` is not enabled has `gl_MaxDrawBuffers` 1, rejection of reserved identifier prefixes (`webgl_`, `_webgl_`) and of `gl_` names (such as the driver's desktop `gl_Color`) other than the GLSL ES 1.00/3.00 built-ins and, once `EXT_frag_depth` is enabled, `gl_FragDepthEXT` anywhere in the source as the preprocessor reads it, and of names with consecutive underscores (`__`) in code and `#define` bodies (a macro may have such a name, GLSL ES 3.00 §3.5, and code may use it while it is surely defined: by a `#define` outside every `#if` group and not `#undef`'d since, and for a function-like macro only where a `(` follows its name on the same line); token pasting (`##`) fails to compile; a call stack deeper than 256 function frames fails with `Call stack too deep` (calls through macros included), and a shader whose function-body braces cannot be bounded soundly without evaluating `#if` or expanding macros — a brace-emitting macro, braces or parentheses left unbalanced by a dead `#if` branch, or a macro that could reshape a function header — fails the same way once it holds more than 256 braces, even if its real call depth is shallow (macro-body function definitions and exponential inlining of a shallow diamond are not bounded); an unterminated comment fails to compile, and `textureOffset` constant range [-8, 7] validation in WebGL shaders. Language rules a driver may not enforce fail to compile where the compiler surely sees the token (outside every `#if` group, on a line that is not a directive, not a name an earlier `#define` defines, and before any function-like macro is defined, as its arguments may be dropped): in GLSL ES 1.00, `while` and `do`-`while` loops (WebGL 1.0 "Supported GLSL Constructs"), a `for` header that initializes, compares or steps its index with a name surely not constant — every declaration of it read before declares a variable, parameter or loop index without `const` (GLSL ES 1.00 Appendix A §4) —, an index holding such a name that is not a loop index (Appendix A §5; in a vertex shader only for a variable named right before the index and surely not a uniform), uniforms and, in a fragment shader, varyings (and `gl_FragCoord`, `gl_FrontFacing`, `gl_PointCoord`) the shader reads beyond what the Appendix A §7 packing fits into the rows `getParameter` reports for `MAX_VERTEX_UNIFORM_VECTORS`/`MAX_FRAGMENT_UNIFORM_VECTORS`/`MAX_VARYING_VECTORS` (WebGL 1.0 "Packing Restrictions"; only a variable taller than the grid, 3- and 4-column variables needing more rows, and more registers than the grid has are checked; literal constants, samplers and structures are not counted, and varyings count as the fragment shader reads them, as other browsers do) and, without draw buffers, a `gl_FragData` index that is a nonzero expression of integer literals (WebGL 2.0 "GLSL ES 1.00 Fragment Shader Output", GLSL ES 1.00 §7.4 in WebGL 1), and `==`, `!=` or an assignment (not an initializer) next to a name surely declared as an array or a structure containing arrays (GLSL ES 1.00 §5.7–§5.9); in GLSL ES 3.00, the words `image1DShadow`, `image2DShadow`, `image1DArrayShadow` and `image2DArrayShadow`, which the WebGL conformance suite reserves (GLSL ES 3.00.6 §3.8 no longer lists them), and such a name, or a call of a function every declaration of which returns `void`, as a whole operand of `,` in parentheses that group an expression, or a void call as the second operand of `?:` (WebGL 2.0 "Disallowed variants of GLSL ES 3.00 operators"), and in a fragment shader with no `#define`, `#if`, `#ifdef` or `#ifndef`, more than one output declared at file scope when any of them has no `location` layout qualifier (GLSL ES 3.00 §4.3.8.2); and in both, a structure nested more than 4 levels deep (WebGL 1.0 "Maximum Nesting of Structures"), a `?:` whose second operand is just such a name and a top-level `#if` that uses an object-like macro whose body has `defined` and that was defined outside every `#if` group (KhronosGroup/WebGL#1523). `#line` takes constant integer expressions of literals and operators (GLSL ES 3.00 §3.5) whose values are non-negative 32-bit integers, passed to the driver as their values (any other form goes to the driver as written), and in GLSL ES 3.00 `gl_MinProgramTexelOffset`/`gl_MaxProgramTexelOffset` are -8/7, as `getParameter` reports. A GLSL ES 1.00 global initialized with non-`const` globals or uniforms compiles (WebGL 1.0 "GLSL ES Global Variable Initialization"): the driver gets the initializer as an assignment at the start of `main`, on the line of its `{`, for a global declared before `main` — alone or as any declarator of a declaration of several, a structure's definition included — of a basic type or of a structure of basic-type fields whose initializer reads only literals, earlier globals and uniforms of such types or arrays of them, fields, swizzles, indexing, constructors and the built-in functions other than texture lookups, with no assignment, increment or decrement, and no `?:` in an initializer that uses a whole structure; with an `#if`, `#ifdef`, `#ifndef`, `#elif`, `#else`, `#endif`, `#define` or `#undef` before `main`'s body, or a global name that is also a built-in function's, initializers stay as written for the driver to reject. The names `dmat2`–`dmat4` and `dmat2x2`–`dmat4x4`, which GLSL ES does not reserve but a driver may, and `num_views`, a layout qualifier of `OVR_multiview` that Mesa takes without the extension, reach the driver with a `webgl_` prefix, and `bindAttribLocation`, `getAttribLocation`, `getUniformLocation`, `getActiveAttrib`, `getActiveUniform` and, in WebGL 2, `getFragDataLocation`, `transformFeedbackVaryings`, `getTransformFeedbackVarying`, `getUniformBlockIndex`, `getActiveUniformBlockName` and `getUniformIndices` take and report them as written; a name holding a `webgl_`/`_webgl_` identifier names nothing. The identifier, extension, call-depth, token-length, expression-depth and `textureOffset` checks read the source as the preprocessor does (comments removed, line continuations joined, line numbers kept), the driver compiles that same text, and `getShaderSource` returns the source as given; the `#version 300 es` first-line check reads the raw source.
- **Uniform Location Validation:** Track program link generation on `WebGLUniformLocation`; relinking a program invalidates existing locations generating `INVALID_OPERATION` in `uniform*()` and `getUniform()` per specification.
- **Instanced Drawing & Draw Call Validation:** `drawArraysInstanced`, `drawElementsInstanced`, `drawRangeElements` (only `end < start` is an error; the range is otherwise ignored and the call drawn as `drawElements`), `vertexAttribDivisor`, active vertex attribute buffer bounds and element array buffer bounds validation generating `INVALID_OPERATION` on draw operations, index offset alignment enforcement, and `INVALID_OPERATION` for `drawElements`, `drawRangeElements` and `drawElementsInstanced` while the bound transform feedback object is active and not paused.
- **Integer Attributes & Type Matching:** `vertexAttribIPointer`, `vertexAttribI4i`/`vertexAttribI4ui`/`vertexAttribI4iv`/`vertexAttribI4uiv`, `getVertexAttribIiv`/`getVertexAttribIuiv`, and component type matching validation between shader active vertex attributes (float, signed int, unsigned int) and bound vertex buffers/generic attributes generating `INVALID_OPERATION` on draw calls per WebGL 2.0 specification, and `vertexAttribPointer` takes the OpenGL ES 3.0 types `INT`, `UNSIGNED_INT`, `HALF_FLOAT`, `INT_2_10_10_10_REV`, `UNSIGNED_INT_2_10_10_10_REV` (offset and stride multiples of the type size; `FIXED` is `INVALID_ENUM`).
- **Textures (3D & 2D Array):** `texImage3D`, `texSubImage3D`, `texStorage2D`, `texStorage3D`, `copyTexSubImage3D` (feedback loop detection against the read buffer), sized internal format uploads, unpack pixel store mode tracking (`UNPACK_ROW_LENGTH`, `UNPACK_IMAGE_HEIGHT`, `UNPACK_SKIP_PIXELS`, `UNPACK_SKIP_ROWS`, `UNPACK_SKIP_IMAGES`, alignment padding) with buffer bounds and parameter combination validation, `border == 0` validation, SNORM format rejection for `copyTexImage2D` (`INVALID_ENUM`), alpha channel compatibility enforcement for `copyTexImage2D`/`copyTexSubImage2D`, and, in WebGL 1.0 only (see `WebGLRenderingContext` above), non-power-of-two level > 0 validation (`INVALID_VALUE`) and `texSubImage2D` type matching validation against original texture level (`INVALID_OPERATION`). `texImage2D`/`texImage3D` generate `INVALID_VALUE` for an unknown internal format (after `INVALID_ENUM` for an unknown format or type), and an `ArrayBufferView` upload checks the format and type tokens before the view's type. In both versions `getParameter(MAX_TEXTURE_SIZE)` and `getParameter(MAX_CUBE_MAP_TEXTURE_SIZE)` report the driver's limit capped at 8192, and `texImage2D`/`texImage3D` (every overload; a `TexImageSource` at the source's size), `texStorage2D`/`texStorage3D`, `copyTexImage2D` and `compressedTexImage2D`/`3D` generate `INVALID_VALUE` for a level above log2 of that limit or a width or height above the limit shifted right by the level (a `TEXTURE_2D_ARRAY` follows `MAX_TEXTURE_SIZE`; `TEXTURE_3D` and the layer count are the driver's), as do `framebufferTexture2D` and, for a `TEXTURE_2D_ARRAY`, `framebufferTextureLayer` for such a level. `MAX_RENDERBUFFER_SIZE`, `MAX_VIEWPORT_DIMS`, `MAX_3D_TEXTURE_SIZE` and `MAX_ARRAY_TEXTURE_LAYERS` are the driver's.
- **TexImageSource Conversion:** uploads from `ImageData`, `HTMLImageElement` (SVG included, rasterized at the element's `width`/`height` as WebGL 1.0 "Texture Upload Width and Height" requires; a size above `MAX_TEXTURE_SIZE` generates `INVALID_VALUE`), a 2D, WebGL or context-less `HTMLCanvasElement` (a WebGL canvas uploads its drawing buffer, taken back to straight alpha when it is `premultipliedAlpha` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` is not set), a 2D, WebGL or context-less `OffscreenCanvas` (a WebGL one uploads its drawing buffer as a canvas element does; of the others a width or height above `MAX_TEXTURE_SIZE` generates `INVALID_VALUE`), `ImageBitmap` (uploaded as created: `UNPACK_FLIP_Y_WEBGL` and `UNPACK_PREMULTIPLY_ALPHA_WEBGL` do not apply; a closed bitmap is `INVALID_VALUE`), and `HTMLVideoElement` (its current frame, see Video texture sources) are converted to every format/type pair of the WebGL 2.0 §3.7.6 table: `RED`/`RG`/`RGB`/`RGBA` and their `*_INTEGER` forms with `UNSIGNED_BYTE`, `HALF_FLOAT` and `FLOAT`, the packed 16-bit types, `UNSIGNED_INT_10F_11F_11F_REV` and `UNSIGNED_INT_2_10_10_10_REV` (WebGL 1 adds `ALPHA`/`LUMINANCE`/`LUMINANCE_ALPHA` and the `OES_texture_float`/`OES_texture_half_float` types). A token outside these generates `INVALID_ENUM`, a known pair outside the table `INVALID_OPERATION`. A source's colors are first converted from its color space to `unpackColorSpace` (the css-color-4 conversion between sRGB and display-p3, on straight colors: a premultiplied source is un-multiplied for it and multiplied again when the upload premultiplies; display-p3 colors outside sRGB are clipped), unless `UNPACK_COLORSPACE_CONVERSION_WEBGL` is `NONE`, which an `ImageBitmap` ignores. A WebGL canvas holds colors of its `drawingBufferColorSpace`; every other source is taken as sRGB (`ImageData` and 2D contexts have no color space). `drawingBufferColorSpace` changes nothing else: setting it keeps the drawing buffer, and the canvas is displayed and drawn to a 2D canvas with its colors taken as sRGB. Every `TexImageSource` and `ArrayBufferView` `texImage*`/`texSubImage*`, video included, generates `INVALID_OPERATION` while a `PIXEL_UNPACK_BUFFER` is bound, and a `texImage*`/`texSubImage*` from that buffer does while `UNPACK_FLIP_Y_WEBGL` or `UNPACK_PREMULTIPLY_ALPHA_WEBGL` is set (the compressed-texture entry points are unaffected). A `null` source initializes the level to 0 (a depth format to depth 1.0 and stencil 0), as does the part of a `copyTexImage2D` rectangle outside the read framebuffer; `copyTexSubImage2D`/`copyTexSubImage3D` leave the texels of that part as they were. New `texStorage2D`/`texStorage3D` storage reads as 0 too (zero blocks for a compressed format), and as depth 1.0 and stencil 0 for a depth or stencil format.
- **Primitive Restart:** `PRIMITIVE_RESTART_FIXED_INDEX` is always enabled, so the maximum index of the index type restarts the primitive in `drawElements`, `drawElementsInstanced` and `drawRangeElements`.
- **Compressed Textures:** `compressedTexImage2D`/`3D` and `compressedTexSubImage2D`/`3D` (all overloads), and `texStorage2D`/`3D` with a compressed internal format, accept the formats of the `WEBGL_compressed_texture_astc` / `WEBGL_compressed_texture_etc` / `WEBGL_compressed_texture_etc1` / `WEBGL_compressed_texture_s3tc` extensions once enabled on the context; any other format generates `INVALID_ENUM`, the same as WebGL 1. The data size must match the format's block layout exactly (`INVALID_VALUE`). An S3TC image whose `width << level` or `height << level` is not a multiple of 4 (`compressedTexImage2D`/`3D`, and level 0 of `texStorage2D`/`3D`) and an S3TC `TEXTURE_3D` (`compressedTexImage3D`, `compressedTexSubImage3D`, `texStorage3D`) generate `INVALID_OPERATION`; sub-image block alignment, including the S3TC one, and the other format/target pairings are checked by the GL driver. `texStorage2D`/`3D` take no ETC1 (`INVALID_ENUM`; `WEBGL_compressed_texture_etc1` offers it to `compressedTexImage2D` only, and no upload could fill or clear such storage), an ETC1 image takes no `compressedTexSubImage2D`/`3D` (`INVALID_OPERATION`, as in `OES_compressed_ETC1_RGB8_texture`), and a driver without `GL_OES_compressed_ETC1_RGB8_texture` gets ETC1 data from `compressedTexImage2D` as `COMPRESSED_RGB8_ETC2`, whose decoder reads it (OpenGL ES 3.0.6 §C.1).

**Unimplemented WebGL 2.0 features (`[Unimplemented]` in IDL / methods not exposed on instance):** None. All WebGL2 core methods are exposed and implemented on `WebGL2RenderingContext`.

**Extensions exposed via `getExtension(name)`** (subject to the underlying GL driver advertising the matching `GL_*` token; on Mesa llvmpipe / SwiftShader none may be advertised):

`EXT_texture_filter_anisotropic`, `OES_texture_float_linear`.

Compressed textures: `WEBGL_compressed_texture_astc` (driver advertises `GL_KHR_texture_compression_astc_ldr`; `getSupportedProfiles()` adds `"hdr"` with `GL_KHR_texture_compression_astc_hdr`), `WEBGL_compressed_texture_etc` (OpenGL ES 3.0 context, where ETC2/EAC is core, or `GL_ARB_ES3_compatibility`), `WEBGL_compressed_texture_etc1` (wherever `WEBGL_compressed_texture_etc` is, or the driver advertises `GL_OES_compressed_ETC1_RGB8_texture`) and `WEBGL_compressed_texture_s3tc` (driver advertises `GL_EXT_texture_compression_s3tc`).

Version-specific: Promoted extensions (`EXT_blend_minmax`, `OES_standard_derivatives`, `OES_texture_float`, `OES_texture_half_float`, `OES_vertex_array_object`, `WEBGL_depth_texture`, `OES_element_index_uint`, `ANGLE_instanced_arrays`, `EXT_frag_depth`, `EXT_shader_texture_lod`, `WEBGL_draw_buffers`) are exposed to WebGL 1 contexts only (all are core in WebGL 2), and `EXT_color_buffer_float`, `EXT_float_blend` and `EXT_disjoint_timer_query_webgl2` to WebGL 2 contexts only. `EXT_color_buffer_half_float` is offered to WebGL 1 contexts only (WebGL 2 has `EXT_color_buffer_float`), when the driver advertises `GL_EXT_color_buffer_half_float` and `GL_OES_texture_half_float`; enabling `OES_texture_half_float` enables it too. `OES_element_index_uint`, `ANGLE_instanced_arrays`, `EXT_color_buffer_float` and `EXT_float_blend` are also reported when the driver makes the feature core (ES 3.0 / desktop GL 3.x) without advertising the `GL_*` token. `WEBGL_draw_buffers` needs an OpenGL ES 3 context whose driver advertises `GL_EXT_draw_buffers`, and `EXT_frag_depth` / `EXT_shader_texture_lod` need `GL_EXT_frag_depth` / `GL_EXT_shader_texture_lod` (Mesa's OpenGL ES driver has no `GL_EXT_shader_texture_lod`).

**Common extensions NOT implemented** (will return `null`): `WEBGL_lose_context`, `WEBGL_debug_renderer_info`, `WEBGL_compressed_texture_*` other than astc/etc/etc1/s3tc (s3tc_srgb/pvrtc), `EXT_texture_compression_bptc`/`rgtc`, `OES_texture_half_float_linear`, `EXT_sRGB`, `KHR_parallel_shader_compile`.

### Performance

| Member | Status |
|--------|--------|
| `performance.now()`, `performance.timeOrigin` | Implemented. |
| `performance.mark(name)`, `performance.measure(name, start, end)`, `performance.clearMarks()`, `performance.clearMeasures()`, `performance.clearResourceTimings()`, `performance.toJSON()` | Implemented. |
| `performance.getEntries()`, `getEntriesByType()`, `getEntriesByName()` | Implemented. |
| `performance.timing` | **Quirk: typed as `PerformanceResourceTiming` in IDL (not the spec's `PerformanceTiming`).** 11 timestamp attributes work; `connectStart/End`, `domLoading`, `domInteractive`, `domComplete`, `redirectStart/End`, `unloadEventStart/End` are `[Unimplemented]` — read back as `undefined`. |
| `performance.navigation` | **Not exposed** (`undefined`). |
| `performance.memory` | **Not exposed** (Chrome-specific). |
| **Not exposed**: `PerformanceMark`, `PerformanceMeasure`, `PerformanceObserver`, `PerformanceNavigationTiming`, `PerformancePaintTiming`, `PerformanceLongTaskTiming`, `PerformanceServerTiming`, `PerformanceEventTiming` | Constructors are `undefined`. |

### Crypto

WebCrypto needs `WEBCRYPTO=1`. Without it, only `crypto.getRandomValues()` is available.

| Member | Status |
|--------|--------|
| `crypto.getRandomValues(typedArray)` | Implemented. Uses the OpenSSL random generator. |
| `crypto.randomUUID()` | Implemented. Returns a version 4 UUID. |
| `crypto.subtle` | Implemented. Every method returns a Promise. |
| `SubtleCrypto` | Exposed in Window and workers. Not constructible. Use `crypto.subtle`. |
| `CryptoKey` | Exposed in Window and workers. Not constructible. `type`, `extractable`, `algorithm` and `usages` are implemented. A key pair is a plain `{ publicKey, privateKey }` object. |

`crypto.subtle` supports every algorithm and operation of [Web Cryptography Level 2 (W3C Working Draft, 22 April 2025)](https://www.w3.org/TR/2025/WD-webcrypto-2-20250422/). Differences from the specification:

- A `CryptoKey` cannot be serialized. `structuredClone()` and `postMessage()` do not accept it.
- `[SecureContext]` is not enforced. WebCrypto is also exposed in non-secure contexts such as `http://` pages.

Algorithms from drafts outside Level 2 are not supported. Examples are ML-KEM, ML-DSA, SHA-3, ChaCha20-Poly1305, Ed448 and X448.

### Forms — runtime caveats

The HTML form-control IDLs in `src/core/dom/HTMLFormElement.idl`, `HTMLInputElement.idl`, etc. expose far less than the spec implies. Listing the **unimplemented surface** so authors don't reach for it:

| Surface | Status |
|---------|--------|
| Constraint validation API on every form control (`validity`, `validationMessage`, `willValidate`, `checkValidity()`, `reportValidity()`, `setCustomValidity()`) | **All `[Unimplemented]`.** Reading returns `undefined`; calling the methods raises `TypeError: Callee is not a function object`. There is no working `:invalid` runtime state or `ValidityState` constructor. |
| `HTMLInputElement` `setRangeText()` and `valueAsDate` | `[Unimplemented]`. Calling throws. `stepUp()`, `stepDown()` and `valueAsNumber` work for `type=range` only (see the HTMLInputElement member table). |
| `HTMLInputElement` other attrs (`accept`, `alt`, `autocomplete`, `dirName`, `formNoValidate`, `pattern`, `readOnly` (works on textarea, NOT input), `inputMode`, `height`, `width`, `src`, `useMap`, `align`, `indeterminate`, `files`, `list`) | `[Unimplemented]` — `undefined`. |
| `HTMLTextAreaElement` `wrap`, `setRangeText()`, `inputMode` | `[Unimplemented]`. |
| `HTMLOptGroupElement.label` | `[Unimplemented]` — `<optgroup label="X">` does not surface `label` via JS. |
| `HTMLOutputElement.type` | Returns `""` (spec says `"output"`). |
| **Interfaces not exposed at all** | `HTMLDataListElement`, `HTMLProgressElement`, `HTMLMeterElement` — the corresponding `<datalist>`/`<progress>`/`<meter>` tags fall through to `HTMLUnknownElement`. `<input list>` autocomplete UI does not work. |
| `FormData` iteration | Exposes `entries`, `keys`, `values`, `forEach`, and `[Symbol.iterator]`. |
| `FormData` Blob/File overloads | `append(name, Blob, filename)` and `set(name, Blob, filename)` accept Blob values. Entries are `File` or `USVString`. |

### Selection API and editing

`Selection` and the text control selection APIs are implemented (see the DOM tables above); the editing pipeline is not. No selection is painted and user gestures do not select text.

| Surface | Status |
|---------|--------|
| `Selection` interface, `window.getSelection()` / `document.getSelection()` | Implemented, except `getComposedRanges` and `modify` (`[Unimplemented]`). |
| `document.execCommand` and `queryCommand{Enabled,Indeterm,State,Supported,Value}` | **`[Unimplemented]`** in `Document.idl` — `undefined` at runtime (also noted in the Document table above). No editing-host pipeline exists; setting `contenteditable=true` and `document.designMode = "on"` produces no effect. |
| `selectionchange` event | Fired at the document when the `Selection` changes, and at an `<input>`/`<textarea>` (bubbling) when its selection changes. `onselectionchange` / `onselectstart` handler attributes are not in IDL; use `addEventListener`. `selectstart` is never dispatched. |
| `<input>` / `<textarea>` selection API (`select()`, `setSelectionRange()`, `selectionStart/End/Direction`) | Implemented; `setRangeText()` is `[Unimplemented]`. |
| Caret/IME hooks (`getComposition`, `caretPositionFromPoint`) | `caretPositionFromPoint` is `[Unimplemented]`. There is no public caret-position API. |

**Recommended pattern.** For text-search-and-highlight or "click-to-mark" UIs, build on `Range` directly:

```js
function highlight(range, cls) {
  // surroundContents only works when the range does not split a non-Text node.
  // For a robust implementation walk the range with a TreeWalker and wrap each
  // contained Text node individually.
  const span = document.createElement('span');
  span.className = cls;
  range.surroundContents(span);
}
```

### Range edge cases

The Range table above (rows around line 1137) is correct at the interface level, but the runtime has these caveats authors should know:

| Edge case | Observed behavior |
|-----------|-------------------|
| `range.toString()` when start and end live in **different Text nodes** with intermediate descendant Text nodes | **Buggy: trailing endNode text is appended twice.** Example: with `<p>Hello <b>brave</b> world of <span>LWE</span></p>` and a Range from `(p.firstChild, 0)` to `(span.firstChild, 3)`, `toString()` returns `"Hello brave world of LWELWE"` instead of `"Hello brave world of LWE"`. Source: `src/core/dom/Range.cpp` `Range::toString()` — the descendant-walk loop already visits the end text node before the explicit "endNode prefix" append at the bottom of the function. Workaround: extract text by walking nodes manually with a `TreeWalker`. |
| `range.surroundContents(newParent)` whose endpoints span a non-Text node boundary | Throws `InvalidNodeTypeError` (the spec's "Invalid State" condition). The exception name LWE uses is **`InvalidNodeTypeError`** rather than the spec's `InvalidStateError`; check `e.name` against both if you must distinguish. |
| `range.surroundContents(newParent)` on a **collapsed** range | Succeeds and produces an empty wrapper element at the collapse point (e.g. `<mark></mark>`). This matches the spec's "wrap nothing" semantics but is rarely useful. |
| `range.collapse()` (no argument) | Collapses to **end** (`toStart` defaults to `false` per IDL). Matches the spec. `collapse(true)` collapses to start, `collapse(false)` to end. Both leave `collapsed === true` and equal start/end offsets. |
| `range.cloneContents()` | **`[Unimplemented]`** — `undefined`; calling throws `TypeError`. Use `extractContents()` and re-insert the original content if you need a copy. |
| `range.createContextualFragment(html)` | Implemented — parses `html` in the context of the range's start container (falling back to `<body>` for document/fragment/HTML-`<html>` contexts) and unmarks `<script>` elements so they run when inserted. |
| `range.expand(unit)` | **`[Unimplemented]`** (non-standard WebKit-ism). Not available. |
| `range.getClientRects()` / `getBoundingClientRect()` | Implemented and return per-fragment rects. Verified across multi-line text. |

### Canvas 2D — additional details

The existing canvas mixin tables are incomplete. Adding the missing pieces:

| Mixin / Interface | Members |
|-------------------|---------|
| `CanvasCompositing` | `globalAlpha` (0.0–1.0, default 1.0), `globalCompositeOperation` (default `"source-over"`; accepts the full Porter-Duff set **and** the CSS blend-mode names). |
| `CanvasFilters` | **`filter` is `[Unimplemented]`** — `undefined` at runtime. CSS filter strings on the 2D context have no effect; use the CSS `filter` property on the parent. |
| `CanvasUserInterface` | All four members `[Unimplemented]`: `drawFocusIfNeeded(Element)`, `drawFocusIfNeeded(Path2D, Element)`, `scrollPathIntoView()`, `scrollPathIntoView(Path2D)`. |
| `CanvasTransform` | Adds `getTransform()` (returns a fresh `DOMMatrix`) and the `setTransform(DOMMatrix2DInit)` overload. |
| `Path2D` | Constructible: `new Path2D()` and `new Path2D(Path2D)`. Includes the full `CanvasPath` mixin. **`new Path2D(DOMString)` (SVG path-string overload) is not implemented** — engine logs a warning and returns an empty path. **`Path2D.addPath` is `[Unimplemented]`.** |
| `ImageBitmapRenderingContext` | Obtained via `canvas.getContext("bitmaprenderer")`. The context object exists but `transferFromImageBitmap` is `[Unimplemented]`, so the context cannot display anything. |
| `HTMLCanvasElement` extras | `toDataURL(type='image/png', quality)` works (PNG verified). **`toBlob(callback)` and `transferControlToOffscreen()` are `[Unimplemented]`.** `captureStream(frameRequestRate)` (`STARFISH_ENABLE_WEBAUDIO`) returns a `MediaStream` with one `CanvasCaptureMediaStreamTrack` that captures no frames. |
| `OffscreenCanvas` | Window and Worker expose the constructor, mutable bitmap dimensions, and a stable `OffscreenCanvasRenderingContext2D` from `getContext("2d")`. Reuses the Canvas 2D drawing and pixel APIs, including `drawImage` with an offscreen canvas as source. `createImageBitmap` also accepts it as a source, and WebGL as a `TexImageSource`. Context settings use the default 2D configuration. On Window, `getContext("webgl")` and `getContext("webgl2")` return WebGL contexts (see WebGL, "OffscreenCanvas contexts"). A canvas without a rendering context supports structured transfer. `transferToImageBitmap()`, `convertToBlob()`, and the `bitmaprenderer` and `webgpu` context types are not supported. |
| `TextMetrics` | All 12 attributes are implemented. The hanging baseline (0.8 of the ascent) and the ideographic one (the descent) come from the font's ascent and descent: its `BASE` table is not read. **Text clusters and ranges** (`getTextClusters()`, `getActualBoundingBox()`, `getSelectionRects()`, `getIndexFromOffset()`) **are not supported.** |
| `ImageData` | Constructor overloads `new ImageData(sw, sh)` and `new ImageData(Uint8ClampedArray, sw, optional sh)` are exposed. **`colorSpace` is not exposed**; pixel data is always sRGB. |
| `CanvasImageSource` sources | A WebGL or WebGL 2 `<canvas>` is drawn, patterned and turned into an `ImageBitmap` through a copy of its drawing buffer (premultiplied; with `preserveDrawingBuffer: false` a buffer already presented reads cleared); a `bitmaprenderer` canvas yields nothing. **`drawImage(video)` draws nothing and `createPattern(video)` returns `null`** even when the video has a frame (HTML uses its current frame); only `createImageBitmap()` and WebGL take video frames. |
| `ImageBitmap` | `close()` is implemented (releases the bitmap). `createImageBitmap()` honors `premultiplyAlpha` (`"default"` keeps premultiplied pixels). `createImageBitmap(video)` copies the current frame at its size when the video has frame data (`HAVE_CURRENT_DATA` or later) and its player keeps frames in memory (FFmpeg); otherwise it rejects with `InvalidStateError`. A video whose media data is not CORS-same-origin gives a bitmap that is not origin-clean. `createImageBitmap()` rejects with `InvalidStateError` when the source or the bitmap would be wider or taller than 32767 pixels, the bitmap larger than 2 GiB, or it cannot be allocated. |
| Additional enum values | `CanvasTextBaseline` accepts `"ideographic"` (in addition to the values listed earlier). `ImageSmoothingQuality` enum: `"low"|"medium"|"high"`. `CanvasFillRule`: `"nonzero"|"evenodd"`. |

### CSS Layout — Flexbox / Grid / Position runtime caveats

#### Flexbox

| Property | Supported | Not supported / silent fallback |
|----------|-----------|---------------------------------|
| `flex-direction` | `row`, `row-reverse`, `column`, `column-reverse` | invalid → `row` |
| `flex-wrap` | `nowrap`, `wrap`, `wrap-reverse` | — |
| `flex-flow` | `<dir>`, `<wrap>`, `<dir> <wrap>`, `<wrap> <dir>`, `<wrap>` alone | comma-separated forms |
| `flex` shorthand | `auto`/`none`/`initial`/`<n>`/`<g> <s> <b>`/`<b> <g> <s>` | — |
| `flex-grow`/`shrink`/`basis` | non-negative numbers / lengths / % / `auto` / `content` | negative values silently coerced to initial |
| `justify-content` | `flex-start`, `flex-end`, `start`, `end`, `center`, `space-between`, `space-around`, `stretch`, `normal` | **`space-evenly`, `left`, `right`** cause the declaration to be **dropped** (property falls back to `normal`). `start`/`end`/`stretch` are experimentally supported (layout may not match spec). |
| `align-items` / `align-self` | `flex-start`, `flex-end`, `start`, `end`, `center`, `baseline`, `stretch` | **`first baseline`, `last baseline`, `self-start`, `self-end`, `normal`** cause the declaration to be **dropped** (property falls back to `stretch`). `start`/`end` are experimentally supported (layout may not match spec). `align-self: auto` resolves to the parent’s `align-items` value. |
| `align-content` | `flex-start`, `flex-end`, `center`, `space-between`, `space-around`, `stretch` | **`space-evenly`, `start`, `end`, `normal`, baseline variants** cause the declaration to be **dropped** (property falls back to `stretch`). |
| `gap` / `row-gap` / `column-gap` | `<length-percentage>` | Applied. `FlexFormattingContext` maps `row-gap`/`column-gap` onto the main and cross gaps by `flex-direction`, so a wrapped flex container gets its cross-axis line gap. A percentage `row-gap` resolves against the block size. `gap` expands to both longhands. `calc()` is accepted; a negative result clamps to `0`. |
| `order` | integer (incl. negative) | — |
| `justify-items` / `justify-self` | — | Recognized (`Style.h`) and applied. |
| `place-items` / `place-content` / `place-self` | — | **NOT recognized** by the trie — declarations dropped with `Unsupported css property`. |

#### Grid

| Property | Supported | Not supported / partial |
|----------|-----------|--------------------------|
| `display: grid` / `inline-grid` | both | — |
| `grid-template-rows` / `grid-template-columns` | `<length>` (px/em/%/vw/...), `<fr>`, `auto`, `min-content`, `max-content`, `minmax(min, max)`, `fit-content(<length-percentage>)`, `repeat(<int>, …)`, `repeat(auto-fill, …)`, `repeat(auto-fit, …)`, line names `[name]` | **`subgrid`** and line names inside `repeat(auto-fill/auto-fit, …)` are not recognized — entire declaration is dropped. |
| `grid-template-areas` | string syntax | — |
| `grid-template` (shorthand) | Expands to `grid-template-rows`, `grid-template-columns`, and `grid-template-areas`. Supports `[ <string> <track-size>? ]+ / <track-list>` and `<track-list> / <track-list>` forms. | — |
| `grid-auto-flow` / `grid-auto-rows` / `grid-auto-columns` | `row`, `column`, `dense` / `<track-size>+` | Implicit tracks before the explicit grid (negative line numbers) are not created. |
| `grid-row-start/end`, `grid-column-start/end` | `auto`, `<integer>`, `<custom-ident>` (named lines), `span <integer>`, `span <custom-ident>` | `span <custom-ident>` spans a single track. Negative integers parse but layout effect (counting from end) is not guaranteed — prefer positive. The serialized `*-end` may come back empty in some shorthand expansions (cosmetic bug). |
| `grid-row` / `grid-column` (shorthand) | `<start> / <end>` | — |
| `grid-area` | `<name>` or `<line>{1,4}` | — |
| `gap` / `grid-gap` (single value) | layout uses the value | Both longhands are set. Grid honors only fixed-length gaps — a percentage gap computes to 0 (flex resolves it). |
| `justify-content` (grid) | `normal`, `start`, `center`, `end`, `stretch` | Other values (`space-between`/`space-around`/`space-evenly`/`flex-start`/`flex-end`/`left`/`right`) parse but log `unsupported justify-content value in grid` at layout — **no visual effect**. |
| `align-content` (grid) | parsed, **never applied** (`GridFormattingContext` has no `applyAlignContent`). | Use `align-items`/`align-self` per-item to position rows. |
| `align-items` / `align-self` (grid) | `start`, `center`, `end`, `stretch` | Other values emit `STARFISH_UNSUPPORTED` at layout. |
| `justify-items` / `justify-self` | — | Recognized and applied to grid items. |
| `place-items` / `place-content` / `place-self` | — | **NOT recognized.** |

#### Position / Float / Inset

| Property | Supported | Not supported / fallback |
|----------|-----------|---------------------------|
| `position` | `static`, `relative`, `absolute`, `fixed`, `sticky` (also spelled `-webkit-sticky`) | A block box inside a `sticky` inline box does not move with it. |
| `top` / `right` / `bottom` / `left` | `<length>`, `<percentage>`, `auto` | — |
| `inset` (shorthand) | 1–4 values (CSS-standard) | — |
| `inset-block-start/end`, `inset-inline-start/end` | `<length>`, `<percentage>`, `auto` | Uses horizontal writing mode and the element’s computed `direction`. |
| `inset-block` / `inset-inline` (shorthands) | 1–2 logical inset values | Same mapping as the logical longhands. |
| `float` | `none`, `left`, `right`, `inline-start`, `inline-end` | The flow-relative values resolve against the `direction` of the containing block. |
| `clear` | `none`, `left`, `right`, `both`, `inline-start`, `inline-end` | The flow-relative values resolve against the `direction` of the containing block. |
| `z-index` | `auto`, `<integer>` (incl. negative, or a number-typed math function rounded to the nearest integer) | — |

> **Containing block & stacking context rules (audit-confirmed):** only an ancestor with `position != static` **OR** with `transform`, `translate`, `rotate`, or `scale` other than `none` establishes a containing block for absolutely-positioned descendants. **`will-change`, `filter`, `contain`, `perspective` do NOT establish a containing block in LWE.** Stacking contexts are created only by `position` + `z-index` (other than `auto`); `opacity < 1`, `transform`, `will-change`, `filter`, `mix-blend-mode`, and `isolation` do NOT create stacking contexts.

### CSS `display` and `visibility` — runtime caveats

| `display` value | Status |
|-----------------|--------|
| `block`, `inline`, `inline-block`, `none`, `flex`, `inline-flex`, `grid`, `inline-grid`, `table`, `inline-table`, `table-row`, `table-row-group`, `table-header-group`, `table-footer-group`, `table-cell`, `table-column`, `table-column-group`, `table-caption`, `list-item`, **`inline-list-item`** | Supported. (`list-item` and `inline-list-item` were missing from Spec.md.) |
| `-webkit-box`, `-webkit-inline-box` | Supported when `STARFISH_ENABLE_CSS_WEBKIT_BOX_PREFIX` is set (default for Linux/Android/Windows hosts). Primary use case is `-webkit-line-clamp`. |
| `-webkit-flex`, `-webkit-inline-flex` | Aliases under `STARFISH_ENABLE_CSS_WEBKIT_FLEX_PREFIX` (already documented in Obsolete CSS). |
| `contents` | Supported ([css-display-3](https://drafts.csswg.org/css-display-3/#valdef-display-contents)). The element generates no box; its children and `::before`/`::after` render in its place and still inherit from it. Blockified to `block` on the root; on replaced elements and form controls (`img`, `iframe`, `br`, `object`, `input`, `textarea`, `select`, `video`/`audio`, `canvas`) and on every `svg` element it behaves as `none` per Appendix B; the rest of Appendix B.2 (hoisting inner `svg`/`g`/`use`/`tspan`, hiding other SVG elements) is not implemented. The UA sheet applies it to HTML `slot`. |
| `flow-root` | Supported ([css-display-3](https://drafts.csswg.org/css-display-3/#valdef-display-flow-root)). A block-level box that establishes a block formatting context: it contains its floats, keeps its children's margins inside and does not overlap floats beside it. |
| `run-in` | **NOT supported** — silently dropped. |
| `ruby`, `ruby-base`, `ruby-text`, `ruby-base-container`, `ruby-text-container` | **NOT supported** — silently dropped. |
| Multi-token CSS Display L3 syntax (`block flex`, `inline flow-root`, `flow-root list-item`, …) | **NOT supported.** The parser's `tokens.size() != 1` guard rejects all multi-token forms — declaration silently dropped (no `Unsupported css property` warning). |

> **Footgun:** rejected `display` values produce **no console warning**. Authors that try `display: run-in` and rely on `getComputedStyle.display` for feature detection will see the property fall back silently to its initial value (`inline`/`block`). Verify visually or by checking layout (e.g., `offsetWidth` on a child).

| `visibility` value | Status |
|--------------------|--------|
| `visible`, `hidden` | Supported. |
| `collapse` | Parses and computes to `collapse`; on non-table elements it is **used as `hidden`** (per spec). On `<tr>`/`<tbody>` it parses but **does NOT actually collapse the row** — the row is hidden in place, height unchanged. Use `display: none` to actually remove rows. |

### CSS @keyframes / animations — runtime caveats

| Construct | Status |
|-----------|--------|
| `@keyframes` selectors (`from`, `to`, `0%`, `25%`, `50%`, `75%`, `100%`, comma list `0%, 100%`) | OK. |
| `animation-name` / `-duration` / `-timing-function` / `-delay` / `-iteration-count` / `-play-state: paused` | OK. (`paused` correctly halts progression.) |
| `animation-direction: alternate` / `alternate-reverse` | **Buggy:** end-of-cycle value is incorrect (animations end stuck near a middle frame instead of returning to the cycle endpoint). |
| `animation-iteration-count: 3` (or any finite > 1) | Cycles run, but intermediate samples may be skipped — not all iterations are observable. |
| `animation-fill-mode: forwards` | OK. |
| `animation-fill-mode: backwards` / `both` | **Bug:** the `backwards` phase (during `delay`) renders the *current* value instead of the keyframe-`from` value. |
| `animation-duration: 0s` | **Buggy:** the `to` value is NOT applied; animation stays at `from`. |
| `addEventListener('animationstart' / 'animationend' / 'animationcancel')` | Fire correctly. `animationName` and `elapsedTime` populated. |
| `addEventListener('animationiteration')` | **Never fires.** The `KeyFramesAnimationEventType` enum has no `AnimationIteration` value, and `m_animationiteration` static string does not exist. The dispatch site (`AnimationExecutor.cpp:589`) is gated on `isSVGAnimation`, so non-SVG keyframe animations cannot fire iteration events. |
| Multi-name `animation-name: a, b` with `animation-duration: 100ms, 100ms` | **Broken** — start events do not fire. |
| `getComputedStyle(el).animationName` | Includes literal quotes around the name. Non-standard. |

**Timing-function value parsing** (`Style.cpp::updateValueUnitTransitionTimingFunction` / `updateValueUnitAnimationTimingFunction`):

| Token | Status |
|-------|--------|
| `ease`, `linear`, `ease-in`, `ease-out`, `ease-in-out`, `step-start`, `step-end` | All seven keywords supported. |
| `cubic-bezier(x1, y1, x2, y2)` | Supported. **`x1` and `x2` must be in `[0, 1]`** (`y1`/`y2` may be any number); out-of-range x rejects the whole declaration. |
| `steps(<integer>, start \| end)` | Supported. `<integer>` must be > 0; the second argument defaults to `end`. |
| `steps(<n>, jump-start \| jump-end)` | Supported as aliases for `start` and `end`. |
| `steps(<n>, jump-none \| jump-both)` | Unsupported. |
| `linear(<linear-stop-list>)` (CSS Easing 2) | **NOT recognized.** |

**`animation-direction`**: `normal`, `reverse`, `alternate`, `alternate-reverse` all parse. (At runtime, `alternate`/`alternate-reverse` end-of-cycle is buggy — see the table above.)

**`animation-fill-mode`**: `none`, `forwards`, `backwards`, `both` all parse.

**`animation-play-state`**: `running`, `paused`. Both work.

**`animation-iteration-count`**: any positive `<number>` or `infinite`.

> 🔥 **Critical crashes:**
> - **`@keyframes empty {}`** (empty body) → SIGSEGV when an animation referencing it starts.
> - **Animating an unsupported property** (e.g. `background` shorthand, `box-shadow`, `filter`, `font-weight`, `letter-spacing`, `clip-path`) crashes the engine in debug builds (`AnimatedValue.cpp:328` `STARFISH_UNIMPLEMENTED` → abort).
>
> **Safe-to-animate property whitelist** (verified via `AnimatedValue::create` switch): `color`, `background-color`, `border-*-color`, `caret-color`, `outline-color`, `text-decoration-color`, `width` / `min-width` / `max-width`, `height` / `min-height` / `max-height`, `margin-*`, `padding-*`, `border-*-width`, `left` / `right` / `top` / `bottom`, `font-size`, `background-position-x/y`, `background-size`, `opacity`, `transform`, `translate`, `rotate`, `scale`, `transform-origin`. **Anything else may abort the engine.**

### CSS pseudo-classes — runtime caveats

The pseudo-class enum lives in `src/StaticStrings.h:244-308`; the matcher is `StyleResolver::checkPseudoClass` (`Style.cpp:8504-8778`). Anything that hits `default:` logs `Unsupported css pseudo-element: <id>` and returns `false`.

| Pseudo | Status |
|--------|--------|
| `:hover`, `:active`, `:focus`, `:target`, `:link`, `:any-link`, `:checked`, `:disabled`, `:enabled`, `:placeholder-shown`, `:root`, `:empty`, `:first-child`, `:last-child`, `:only-child`, `:nth-child(...)`, `:nth-last-child(...)`, `:first-of-type`, `:last-of-type`, `:only-of-type`, `:nth-of-type(...)`, `:nth-last-of-type(...)`, `:scope`, `:lang(...)`, `:dir(ltr|rtl)`, `:defined`, `:host`, `:host(...)`, `:fullscreen`, `:focus-visible`, `:focus-within`, `:modal` | Implemented. `:visited` is accepted and never matches, which selectors-4 allows for privacy. |
| `:not(...)`, `:is(...)`, `:where(...)` | Implemented over a full complex-selector-list. `:not()` matches when no branch matches and is non-forgiving (an invalid branch drops the whole rule); `:is()`/`:where()` match when any branch does and are forgiving. |
| `:default` | Matches `option` elements with the `selected` content attribute. |
| **Parses but never matches** (silent — always returns `false`; entry exists in the `STARFISH_ENUM_PSEUDO_SELECTORS` list at `src/StaticStrings.h:244` but no `case` in `checkPseudoClass`) | `:required`, `:optional`, `:valid`, `:invalid`, `:in-range`, `:out-of-range`, `:read-only`, `:read-write`, `:indeterminate`, `:local-link`, `:target-current`, `:target-within`, `:blank`, `:current`, `:drop`, `:future`, `:past`, `:paused`, `:playing`, `:user-invalid`. |
| `:has(...)` | Matches descendants, children and following siblings through relative selectors. Nested `:has()` and pseudo-elements are invalid as direct arguments. |
| **Hard `SyntaxError`** (entire selector dropped at parse) | `:popover-open`. Forgiving-selector-list rules don't apply — these break the whole stylesheet rule. |
| `:scope` | Matches `documentElement` even outside `querySelector(...)` calling context (non-spec). |

### CSS pseudo-elements — runtime caveats

LWE supports exactly **4** pseudo-elements for *style application*: `::before`, `::after`, `::first-line`, `::first-letter`. The `PseudoElementType` enum (`Style.h:3285-3297`) only has slots for those four (plus internal `FirstLineInherited`).

| Pseudo | Status |
|--------|--------|
| `::before`, `::after` | OK. `content: "string"`, `content: counter()`, `content: attr(x)`, `content: url()`, `content: ""` all work. |
| `::first-line`, `::first-letter` | OK at render time. |
| `::placeholder` | **NOT implemented** — logs `Unsupported css pseudo-element: 60`. |
| `::selection` | **NOT implemented** — logs `Unsupported css pseudo-element: 52`. |
| `::marker` | **NOT implemented**. |
| `::backdrop` | **NOT implemented** (and `<dialog>.showModal()` is also out of scope). |
| `::slotted(...)` | **Implemented** — matches a slot's assigned nodes from within the shadow tree that contains the slot. |
| `::file-selector-button`, `::target-text`, `::part(...)`, `::-webkit-*` | **Token not even in the parser enum** — silently dropped at parse time (no warning). |
| `::cue`, `::spelling-error`, `::grammar-error` | **NOT implemented** (logged warning). |
| `getComputedStyle(el, '::pseudo')` | **🐛 Always returns the host's computed style, even for the 4 implemented pseudos.** The Window binding ignores the second argument. Authors that probe pseudo support via CSSOM will get false negatives. |

### CSS Custom Properties (`--*` / `var()`) — runtime caveats

| Construct | Status |
|-----------|--------|
| `--name: value` declarations + cascade override + inheritance | OK. |
| `var(--name)` and `var(--name, fallback)` (incl. nested fallback) | OK. |
| `calc(var(--n) * 1px)` and other type coercion through `calc()` | OK. |
| `var()` inside shorthand declarations (`background: var(--bg)`, `font: var(--fs) sans-serif`, `transition: opacity var(--dur)`) | OK. |
| `var()` resolving to a `linear-gradient(...)` for `background-image` | OK. |
| `el.style.setProperty('--x', v)` / `getPropertyValue('--x')` / `removeProperty('--x')` | OK. |
| `getComputedStyle(child).getPropertyValue('--x')` (inheritance) | OK. |
| Direct self-cycle `--self: var(--self)` | Guarded — falls back to initial. |
| **Indirect cycle `--a: var(--b); --b: var(--a)`** | **🔥 Hangs / SIGSEGV** during `getComputedStyle`. The cycle guard at `CSSVariableSyntaxTreeBuilder.cpp:354-365` only checks one-step self-reference, not multi-step cycles. |
| `el.style.cssText` for declarations containing only custom properties | **Returns empty string** (`generateCSSText` does not iterate `m_cssCustomValues`). |
| `setProperty('--x', v, 'important')` + `getPropertyPriority('--x')` | **`!important` is silently dropped** — `setCustomProperty` has no priority parameter. `getPropertyPriority('--x')` always returns `""`. |
| `@property { ... }` at-rule | Supported; see the @-rules table. |
| Custom properties in `@keyframes` | Animated, and `var()` sees the animated value. A property registered with `<number>`, `<integer>`, `<length>`, `<percentage>`, `<length-percentage>`, `<angle>` or `<time>` interpolates when both ends use the same unit; any other value flips at the midpoint. A 0% or 100% keyframe that leaves the property out starts or ends at the element's own value or the registered initial value, not an inherited one. An animation already past its end when it starts (a negative `animation-delay` at least its duration, no fill) keeps its last value until the next frame. Transitions of custom properties are not run. |
| `CSS.registerProperty(...)` | **Not exposed** — `undefined`. |

### Tables — runtime caveats

| Property/Construct | Status |
|--------------------|--------|
| `<table>` with `border-collapse`, `border-spacing` (single length), `table-layout`, `caption-side: top|bottom`, `empty-cells`, `vertical-align` on `<td>` | All work. `display: table | table-row | table-cell | table-row-group | table-caption` on non-table elements works (anonymous box wrapping). |
| `border-spacing: <h> <v>` (two-value form) | **🔥 SIGSEGV** — `getComputedStyle().borderSpacing` reads uninitialized `m_multiValue` (`ComputedStyleCSSStyleDeclaration.cpp:1750`). Use a single length only. |
| `caption-side: left | right` | **NOT supported** — silently dropped (the value list at parser-side has only `top`/`bottom`). |
| `<caption>` without an explicit CSS `width` | Hits `STARFISH_UNIMPLEMENTED` (`FrameTableBox.cpp:1336`); in debug this floods logs every layout pass and may abort. **Always set `width` on `<caption>`.** |
| `table-layout: fixed` with inline `<td width=>` | Does NOT actually constrain column widths — falls back to `auto` layout. If you need fixed table layout, use `<col>` with explicit widths. |

### Multi-column — runtime caveats

A block container with `column-count` or `column-width` other than `auto` lays out its content in columns (`FrameBlockBox::layoutColumns`): the used count and width follow the css-multicol-1 pseudo-algorithm, columns are balanced unless `column-fill: auto` meets a definite `height`/`max-height`, `column-gap: normal` is `1em`, rules are painted between used columns, and `direction: rtl` orders columns right to left. The content is laid out once at the column width and whole line boxes and blocks are moved into columns, so:

- a container with a `column-span: all` descendant lays out as one column;
- lines are not split, `orphans`/`widows` are not honored, and blocks that establish a formatting context (including flex, grid, tables and nested multicols), have a fixed or maximum height, paint a background or border, or have `break-inside: avoid` stay in one column;
- only `break-before`/`break-after: column` force breaks;
- the container's min-/max-content widths ignore the columns;
- `::column` is not supported.

### Page / Print / Break — runtime caveats

LWE has **zero** support for CSS Paged Media:

| Construct | Status |
|-----------|--------|
| `@page` at-rule (incl. `:first`/`:left`/`:right`) | **Not parsed** — entire rule silently dropped from `cssRules`. No `CSSPageRule` IDL. |
| `page-break-before` / `page-break-after` / `page-break-inside` | Parsed as legacy aliases of `break-*`; no effect without paged media. |
| `break-before` / `break-after` / `break-inside` (modern) | Parsed and computed; only column breaks apply (see Multi-column). |
| `orphans`, `widows` | **Unsupported.** |
| `page` (shorthand) | **Unsupported.** |
| `@media print` | The engine's `MediaQueryEvaluator` is permanently `"screen"` (`Style.cpp:10271-10277`). `matchMedia('print').matches === false` always. **Rules inside `@media print` are statically unreachable.** |
| `window.print()` | **Not exposed** (`undefined`). No print pipeline of any kind. |

### Containment / will-change / @container — runtime caveats

| Construct | Status |
|-----------|--------|
| `will-change` | Parses. **Tokens `transform`, `translate`, `rotate`, `scale`, and `opacity` DO create a stacking context AND set `m_needsGraphicsBuffer`** (`Frame.cpp:1598-1610`) — earlier docs that called this a no-op were wrong. Other tokens (`scroll-position`, `contents`, custom-ident) are stored but inert. **Bug:** `getPropertyValue('will-change')` returns empty string for `auto` (should be `"auto"`). |
| `contain` (any value: `none`/`layout`/`paint`/`size`/`style`/`content`/`strict`/`inline-size`/`block-size`) | **NOT recognized** — declaration silently dropped. No layout/paint isolation available. |
| `content-visibility: visible / hidden / auto` | Parsed and reported by `getComputedStyle`. Not inherited. `hidden` keeps the element box but builds no frames for its contents, so they are not painted or hit tested. The element does not get paint containment, because `contain` is not supported. `auto` renders the contents like `visible`; it only marks the contents as display locked in the CDP accessibility tree when the element is outside the viewport. No effect on inline boxes, internal table boxes other than cells and captions, and elements without a box. `contentvisibilityautostatechange` is not fired. |
| `contain-intrinsic-size` | **NOT recognized.** Cannot reserve space for skipped subtrees. |
| `container-type` / `container-name` / `container` (shorthand) | Supported. The size containment of `container-type` applies to block, flex, and grid containers, but not to replaced elements. Its style containment (counters and quotes) is not implemented. |
| `@container` at-rule | Supported for size queries (see the at-rules table). They are evaluated after layout: when a result changes, the elements that depend on it are restyled and laid out again in the same frame, once for each level of nested containers at worst. |
| `@starting-style` at-rule | **Not parsed** — silently discarded. Workaround: set the starting value, force layout (`offsetHeight`), then change to the end value, OR use double `requestAnimationFrame`. |

### CSS-wide keywords / `all` shorthand — runtime caveats

| Construct | Status |
|-----------|--------|
| `all` shorthand | `all: revert` rolls back author declarations for all properties except `direction`, `unicode-bidi`, and custom properties. |
| Per-property `<prop>: initial` | Works at the cascade level — the property reverts to its initial value. |
| Per-property `<prop>: inherit` | Works for inheritable properties (and at the cascade level for non-inheritable). |
| Per-property `<prop>: unset` / `revert` / `revert-layer` | `unset` resolves to the inherited or initial value. In style rules and inline styles, a winning `revert` (including `all: revert`) rolls back the author origin to the UA declaration, inheritance, or the initial value. Rollback in custom properties, animation keyframes, and `revert-layer` are not supported. |

### CSS Houdini — runtime caveats

CSS Houdini support is **essentially absent**. Only a cosmetic Typed-OM façade is exposed.

| Surface | Status |
|---------|--------|
| `CSS.registerProperty(...)`, `CSS.paintWorklet`, `CSS.layoutWorklet`, `CSS.animationWorklet`, `Worklet`, `PaintWorkletGlobalScope`, `CSSPaintCallback` | **All `undefined`**, except `Worklet` with `AUDIO_WORKLET=1` (AudioWorklet is the only worklet type; see WebAudio). No CSS worklets, no Properties & Values API. |
| `paint(<name>)` CSS function | Silently dropped — `background-image: paint(...)` resolves to `none`. |
| `el.attributeStyleMap`, `el.computedStyleMap()`, `StylePropertyMap`, `StylePropertyMapReadOnly` | **All absent** — use `el.style.*` and `getComputedStyle(el).*`. |
| `CSSStyleValue`, `CSSKeywordValue`, `CSSUnitValue`, `CSSNumericValue` constructors | Exposed as cosmetic stubs. `value`/`unit` round-trip; **arithmetic methods (`add`/`sub`/`mul`/`div`/`min`/`max`/`equals`/`to`/`toSum`/`type`) are commented out** in IDL — `undefined` at runtime. |
| `CSSImageValue`, `CSSTransformValue`, `CSSMathValue`, `CSSURLImageValue` | **NOT exposed.** |
| `CSSStyleValue.parse(prop, cssText)` | **🔥 Crashes the engine** — generated binding asserts `result != nullptr` and the C++ stub returns `nullptr` (`CSSStyleValue.cpp:53`); SIGABRT on call. **Do NOT call.** |
| `CSSStyleValue.parseAll(...)` | Returns empty array (safe). |
| `CSS.escape(ident)` | **`undefined`** (declared `[Unimplemented]`). Use a polyfill or manual `\` escaping. |
| `CSS.supports(prop, value)` / `CSS.supports(condition)` | Both forms evaluate the declaration through the `@supports` parser (`CSSParser::parseSupportCondition`): a declaration is supported iff it parses to a non-empty `cssText`. The two-argument form used to return `false` for every valid declaration because it handed a bare `prop:value` (no parentheses) to the condition parser; it now wraps it as `(prop: value)`. Condition text that does not hold as given is tried once more in parentheses, so a bare declaration works (`CSS.supports("display: grid")`). Values the engine drops at parse time (unsupported color functions, `revert-layer`, ...) still report `false`, which is the correct answer. |

### CSS Image functions — runtime caveats

Of the function set in CSS Images L4, only `linear-gradient(...)`, `radial-gradient(...)`, `conic-gradient(...)` and `repeating-conic-gradient(...)` work. Everything else silently resolves the entire declaration to `none` (no warning, no comma-list fallback).

| Function | Status |
|----------|--------|
| `linear-gradient`, `radial-gradient`, `conic-gradient`, `repeating-conic-gradient` | OK. |
| `repeating-linear-gradient`, `repeating-radial-gradient` | **Silently → `none`.** |
| `image-set(...)` (CSS3 url-quoted form, CSS4 bare-string form, with `type(...)`) | **Silently → `none`.** No DPR-based image picker — use a single `url()` (typically @2x) or branch via `@media (min-resolution: 2dppx)`. |
| `cross-fade(...)` | **Silently → `none`.** Use a layered overlay with separate `<img>` + opacity transitions. |
| `element(#id)` | **Silently → `none`.** No live source painter. |
| `image(...)` (with directional / fallback color) | **Silently → `none`.** |
| `paint(<name>)` | **Silently → `none`** (Paint Worklet absent). |
| `border-image-source` | **Only `url(...)` works** — even gradients are rejected at apply-time (`STARFISH_UNSUPPORTED("css property: gradient")`). |

> **Trap:** an unsupported function in a comma-list of background-images fails the **entire** declaration. `background-image: image-set(...), url('fallback.png')` produces `none`, not the fallback. Put fallbacks in a separate earlier rule (cascade) instead.

### Gradient syntax detail — runtime caveats

`linear-gradient(...)`, `radial-gradient(...)`, `conic-gradient(...)` and `repeating-conic-gradient(...)` are the only gradient functions parsed. Within them:

| Syntax | Status |
|--------|--------|
| `linear-gradient(<angle>, c1, c2, ...)` (e.g. `45deg`, `0.25turn`) | OK. Negative angles allowed. |
| `linear-gradient(to <side-or-corner>, ...)` (`to top`, `to bottom right`, …) | OK. The four sides + four corner combinations parse. |
| `linear-gradient(c1, c2)` (no angle/side ⇒ default `to bottom`) | OK. |
| `radial-gradient(<shape> <size> at <position>, ...)` | OK. Shapes: `circle`, `ellipse`. Sizes: `closest-side`, `closest-corner`, `farthest-side`, `farthest-corner` (default), explicit length(s). |
| `radial-gradient(at <position>, ...)` (no shape/size) | OK. |
| `conic-gradient([from <angle>] [at <position>], ...)`, `repeating-conic-gradient(...)` | OK. Stop positions are angles (incl. `calc()` of angles), percentages or `0`. A repeating gradient whose stops span less than 1/1024 turn paints as its last color instead of the average color. |
| Color-stop position (`red 50%`, `blue 200px`) | OK. |
| **Color hint** between two stops (`red, 30%, blue`) — single bare percentage between two color stops | Parser accepts the syntax but the **interpolation hint behavior is approximate**; treat as a smoothing nudge only. |
| **Multi-position color stop** (`red 0% 25%`, two positions on one stop) | OK. Parsed as two stops of the same color. |
| Modern color spaces in stops (`linear-gradient(in oklch, ...)`) | **NOT supported** — `in <colorspace>` clause is not recognized; the `in` token aborts gradient parsing. |
| `repeating-linear-gradient(...)`, `repeating-radial-gradient(...)` | **Silently → `none`** (already documented). |

### Writing-mode + isolation — runtime caveats

| Property | Status |
|----------|--------|
| `writing-mode` (`horizontal-tb`/`vertical-rl`/`vertical-lr`/`sideways-rl`/`sideways-lr`) | **NOT recognized** by the parser — only the legacy `direction: ltr/rtl` controls bidi. Vertical text layout is unavailable. |
| `text-orientation` | **NOT recognized** (already documented under text properties). |
| `isolation` (`auto`/`isolate`) | **NOT recognized** — no CSS-driven stacking-context isolation. Use `position` + `z-index` instead. |
| `image-orientation` | **NOT recognized** (already documented). |
| `background-blend-mode` | **NOT recognized** (already documented in main background row). |

### 3D transform context — runtime caveats

3D transform functions (`matrix3d`, `translate3d`, `translateZ`, `scale3d`, `scaleZ`, `rotate3d`, `perspective`) parse via the `transform` property (already documented in the main table). However, the CSS properties that establish or control the 3D rendering context are **not** in the parser trie:

| Property | Status |
|----------|--------|
| `perspective` (as a CSS property, e.g. `perspective: 800px`) | NOT recognized as a property — only as a `transform: perspective(...)` function. Without the property, an ancestor cannot establish a 3D viewing distance for descendants. |
| `perspective-origin` | NOT recognized. |
| `backface-visibility` (`visible`/`hidden`) | NOT recognized — back faces of `rotate3d`-flipped elements cannot be hidden by CSS; manage via JS or pre-rendered alternatives. |
| `transform-style` (`flat`/`preserve-3d`) | NOT recognized — children of 3D-transformed elements flatten by default and there is no way to opt into a single 3D rendering context. |
| `transform-box` (`view-box`/`fill-box`/`stroke-box`/`border-box`) | NOT recognized — uses the spec-default reference box only. |

> **Practical guidance:** treat all 3D transforms as best-effort 2D-projection cosmetic effects. Cards that flip/spin in 3D will work for simple single-element rotations but cascading 3D layouts (parent perspective, preserved-3d nested children, hidden back faces) are not available.

### Logical sizing properties — runtime caveats

| Property | Status |
|----------|--------|
| `inline-size`, `block-size`, `min-inline-size`, `min-block-size`, `max-inline-size`, `max-block-size` | **Recognized.** The `writing-mode` property is unsupported. Logical sizing uses fixed `horizontal-tb` axes, mapping inline sizes to `width` and block sizes to `height`, including their min/max forms. |
| `inset-block`, `inset-inline`, `inset-block-start`, `inset-block-end`, `inset-inline-start`, `inset-inline-end` | **Recognized.** Block start/end map to top/bottom. Inline start/end map to left/right in LTR and right/left in RTL. Mapping uses fixed `horizontal-tb` axes. |
| `padding-block-start`/`-end`, `padding-inline-start`/`-end`, `padding-block`, `padding-inline` | **Recognized** (already in main + add-on tables). |
| `margin-block-start`/`-end`, `margin-inline-start`/`-end`, `margin-block`, `margin-inline` | **Recognized**. |
| `border-block-start`/`-end`, `border-inline-start`/`-end` (incl. `-color`/`-style`/`-width`), `border-block`, `border-inline`, `border-block-width`/`-style`/`-color`, `border-inline-width`/`-style`/`-color` | **Recognized.** Block start/end map to top/bottom. Inline start/end map to left/right in LTR and right/left in RTL. |
| `border-start-start-radius`, `border-start-end-radius`, `border-end-start-radius`, `border-end-end-radius` | NOT recognized. Use the four physical radius properties. |

> **Practical guidance:** physical longhands cover the typical needs. The logical sizing properties map to their physical counterparts while `writing-mode` is unsupported; the four logical border radii are still unsupported.

### CSS Text 4 wrapping — partial surface

`white-space` is the CSS Text 4 shorthand over `white-space-collapse` and `text-wrap-mode`, and `text-wrap` the shorthand over `text-wrap-mode` and `text-wrap-style` (see the Text table above). The rest of the Level 4 surface is absent.

| Construct | Status |
|-----------|--------|
| `white-space-collapse: preserve-spaces`, `break-spaces` (also via `white-space`) | NOT recognized — `collapse`/`preserve`/`preserve-breaks` parse. |
| `white-space-trim` | NOT recognized. |
| `text-wrap-style` values other than `auto` | Parsed and inherited, but have no layout effect (`balance`/`stable`/`pretty`/`avoid-orphans` lay out as `auto`). |
| `wrap-before`, `wrap-after`, `wrap-inside` | NOT recognized. |
| `line-clamp` (unprefixed) | NOT recognized — use `-webkit-line-clamp` (already documented). |
| `text-spacing` | NOT recognized. |

### Text properties — modern surface gaps

| Property | Status |
|----------|--------|
| `quotes` | NOT recognized — `<q>`/`<blockquote>` use UA defaults; cannot customize quote characters. |
| `text-emphasis`, `text-emphasis-color`, `text-emphasis-position`, `text-emphasis-style` | NOT recognized. East-Asian emphasis marks unsupported. |
| `text-orientation` (`mixed`/`upright`/`sideways`) | NOT recognized. |
| `text-combine-upright`, `text-spacing-trim`, `text-autospace` | NOT recognized. |
| `hanging-punctuation` | NOT recognized. |
| `text-decoration-thickness`, `text-underline-offset` | NOT recognized — only `text-decoration-line/style/color` and `text-underline-position` parse. |
| `text-emphasis-skip`, `text-skip-ink` | NOT recognized. |

### Aspect-ratio + intrinsic sizing — runtime caveats

| Construct | Status |
|-----------|--------|
| `aspect-ratio: <ratio>` (CSS Sizing 4 box property, e.g. `aspect-ratio: 16 / 9`) | **Supported.** An `auto` height follows from the width and an `auto` width from a definite height; the ratio relates the sides of the `box-sizing` box. Content still grows the box (automatic minimum size) unless it scrolls or has its own `min-height`/`min-width`; definite `min-height`/`max-height` carry over to an `auto` width. Percentage heights of children resolve against the ratio height. Flex and grid items with a ratio are not stretched by `normal` alignment. A ratio with a zero or infinite side behaves as `auto`. |
| `aspect-ratio: auto <ratio>` (the two-value form preserving intrinsic ratio fallback) | **Supported.** A replaced element with a natural aspect ratio keeps it; otherwise the `<ratio>` applies, to the content box regardless of `box-sizing`. |
| `aspect-ratio` limits | Math functions (`calc()`, `sign()`) are not accepted as ratio numbers — the declaration is dropped. The property does not animate or transition (a change applies at once). `writing-mode` is unsupported, so the ratio always relates the physical width and height. Max-height does not lower the min-content/max-content contribution of a box to its container. |
| `<canvas width=W height=H>` | The attributes give the natural size (the bitmap size) and map to `aspect-ratio: auto W / H`, not to the CSS `width`/`height` properties: a `<canvas>` with only one side set in CSS keeps its ratio, and an author `aspect-ratio` applies. |
| Implicit aspect ratio from `<img width=H height=W>` | Honored by layout (intrinsic ratio used during image load placeholder phase), but only via the HTML attributes, not mapped to the `aspect-ratio` property. |
| `width: min-content`/`max-content`/`fit-content`/`available` | Parsed (already documented in main width/height table); honored by layout. **`fit-content(<length>)` function form is NOT recognized** — only the bare keyword. |
| `contain-intrinsic-size` | NOT recognized (already documented under containment). |

### Object-fit / Object-position / Image rendering — runtime caveats

| Property | Status |
|----------|--------|
| `object-fit` (`fill`/`contain`/`cover`/`none`/`scale-down`) | **Apply to `<img>` ONLY.** `<video>`, `<canvas>`, `<object>`, `<iframe>`, SVG-as-replaced ignore the property — `computeObjectFit()` is invoked only from `FrameReplacedImage.cpp`. Workaround: wrap the element in `overflow:hidden` and size the inner element manually. |
| `object-position` (1/2/4-token forms, keywords/`%`/length) | Same constraint — `<img>` only. |
| `image-rendering` | Only **`auto`**, **`crisp-edges`**, **`pixelated`** parse. **`smooth`, `high-quality`, `optimizeSpeed`, `optimizeQuality`, `-webkit-optimize-contrast`** are silently rejected at value parse. |
| `image-orientation` | **NOT in the CSS trie at all** — every value silently dropped (incl. `from-image`, `none`, angles, `<angle> flip`). EXIF auto-rotation is NOT honored on `<img>`. (`ImageBitmapOptions.imageOrientation` for `createImageBitmap()` is a separate API: it accepts `from-image` (the default; EXIF orientation is not applied), its former name `none`, and `flipY`.) |

### Line clamp — runtime caveats

| Construct | Status |
|-----------|--------|
| `display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: <n>; overflow: hidden` | **Works** (gated by `STARFISH_ENABLE_CSS_WEBKIT_LINE_PREFIX`). |
| `-webkit-line-clamp: none` | Disables clamp. |
| Unprefixed `line-clamp: <n>` (CSS Overflow 4) | **NOT in the parser trie** — entire declaration dropped with `Unsupported css property: line-clamp` warning. Use `-webkit-line-clamp` only. |
| `-webkit-line-clamp` on a non-`-webkit-box` ancestor / inline / replaced / fixed-height items | Silently no-op (no clamp, no warning). |
| `-webkit-line-clamp` with `direction: rtl` | **Silently skipped** — `FrameFlexibleBox.cpp:1643` excludes RTL. |
| `getComputedStyle(el).webkitLineClamp` | **Always `undefined`** (bug — `ComputedStyleCSSStyleDeclaration.cpp:918-922` builds the value but never calls `addValuePair`). JS introspection unreliable until fixed. |

### SVG presentation properties

The following CSS properties are recognized by the parser (entries exist in `CSSStyleLookupTrie` and `Style.h:FOR_EACH_STYLE_ATTRIBUTE_BASIC`) and have full `updateValue*` implementations. They are **valid CSS** at the cascade and computed-style level, round-trip through `getComputedStyle`, and **are painted** on SVG elements. See the [SVG](#svg) section for the full SVG rendering surface.

| Property | Parsed values | Note |
|----------|--------------|------|
| `fill` | `<color>` &#124; `none` &#124; `url(#id)` | Already listed for `<canvas>`, but as a CSS property targets SVG `<path>`/`<circle>`/etc. |
| `fill-opacity`, `fill-rule` | `<number>` (0–1); `nonzero` &#124; `evenodd` | |
| `stroke`, `stroke-opacity`, `stroke-width` | `<color>`/`url(#id)`; `<number>`; `<length>` | |
| `stroke-linecap`, `stroke-linejoin`, `stroke-miterlimit` | `butt`/`round`/`square`; `miter`/`round`/`bevel`; `<number>` | |
| `stroke-dasharray`, `stroke-dashoffset` | `<dasharray>`; `<length>` | |
| `stop-color`, `stop-opacity` | `<color>`; `<number>` | For SVG `<stop>`. |

### CSS Shapes — runtime caveats

| Construct | Status |
|-----------|--------|
| `shape-outside`, `shape-margin`, `shape-image-threshold` | **NOT in the trie at all** — silently dropped. No layout integration; floats wrap with rectangular margin boxes only. Computed-style getters return `undefined`. |
| `clip-path: url(#id)` | Parses, **but applied only on SVG elements** (`SVGElement::clipPathElement` is the sole consumer). On HTML boxes the value is parsed but never used during paint. |
| `clip-path: inset() / circle() / ellipse() / polygon()` with an optional `<geometry-box>` | Applied on HTML boxes (`FrameBox::clipToClipPathShape`). Only the 1- and 2-value `at <position>` forms are accepted. Not applied on SVG elements; an inline box broken across lines does not use the spec's per-fragment reference box; not interpolated by transitions or animations; does not affect hit-testing. A clipped context's descendants that get their own compositing layer are not clipped. |
| `clip-path: path() / shape() / xywh() / rect()`, `polygon(round …)`, `calc()` arguments | Rejected by `updateValueClipPath`. |

### CSS Anchor Positioning + View Transitions — runtime caveats

**Both feature sets are ENTIRELY unsupported.**

| Surface | Status |
|---------|--------|
| `anchor-name`, `position-anchor`, `inset-area`, `position-try-options`, `position-try-fallbacks`, `position-visibility` | All NOT recognized — `Unsupported css property` warnings, declarations dropped. |
| `top: anchor(--name bottom)`, `left: anchor(--name right, fallback)` | Parser doesn't know `anchor()` function; the property may store a partial length and produce **meaningless layout** (target ends near anchor's wrong edge with no fallback applied). |
| `@position-try` at-rule | Not parsed. |
| `view-transition-name` | NOT recognized. |
| `@view-transition` at-rule | Silently dropped from `cssRules`. |
| `::view-transition`, `::view-transition-group`, `::view-transition-image-pair`, `::view-transition-old`, `::view-transition-new` | **Not in pseudo-element enum** — silently dropped. |
| `document.startViewTransition(callback)` | **`undefined`** — not even a stub. |

### Modern color functions — runtime caveats

The color parser (`CSSPropertyParser::parseNonNamedColor`) recognizes `#hex` (3/4/6/8), `rgb()`/`rgba()`, `hsl()`/`hsla()`, `hwb()`, `lab()`/`lch()`, `oklab()`/`oklch()`, `color()`, `color-mix()`, `light-dark()`, named colors, `transparent` and `currentColor`. Anything else (relative color syntax, `calc()` inside a color function) is **silently dropped at parse time** — the entire declaration is rejected and the property falls back to its *initial* value.

| Function | Status |
|----------|--------|
| `hwb(H W B [/A])` | **Supported** (css-color-4): hue as `<angle>`/`<number>`/`none`, whiteness/blackness as `<percentage>`/`<number>`/`none`; computes to an 8-bit sRGB color and serializes as `rgb()`. |
| `lab(...)`, `lch(...)`, `oklab(...)`, `oklch(...)` | **Supported** (css-color-4): `<number>`/`<percentage>`/`none` components with the spec's percentage references, L clamped to its range and chroma to ≥ 0, hue as `<angle>`/`<number>`; kept as float components in that space and serialized in the same form (`lab(20 0 10 / 0.5)`, `oklch(0.5 0.2 30)`), painted via conversion to 8-bit sRGB with per-channel clipping. `calc()` components are rejected. |
| `color(<colorspace> ...)` | **Supported for every css-color-4 predefined space**: `srgb`, `srgb-linear`, `display-p3`, `display-p3-linear`, `a98-rgb`, `prophoto-rgb`, `rec2020`, `xyz`, `xyz-d50`, `xyz-d65` (`xyz` computes to `xyz-d65`); components are unclamped and serialize as `color(<space> r g b [/ a])`. Conversions use the css-color-4 #predefined matrices (exact rationals of the sample code); transfer functions are sRGB's for `display-p3`, 563/256 for `a98-rgb`, the 1.8 curve with linear toe for `prophoto-rgb`, and the ITU-R BT.2020-2 OETF (α = 1.09929682680944, β = 0.018053968510807) for `rec2020`, which is what the pinned WPT corpus (`rec2020-00x`) encodes. Painting clips to the sRGB gamut per channel. |
| `color-mix(in <space> [<hue-method> hue]?, c1 p1?, c2 p2?)` | **Supported** for the same `<color>` properties as `light-dark()`, plus gradient stops, shadows and `stop-color` when both arguments are plain colors. Spaces: `srgb`, `srgb-linear`, `display-p3`, `display-p3-linear`, `a98-rgb`, `prophoto-rgb`, `rec2020`, `hsl`, `hwb`, `lab`, `oklab`, `lch`, `oklch`, `xyz`, `xyz-d50`, `xyz-d65`. Percentage normalization, alpha multiplier and premultiplied interpolation per css-color-5; hue methods `shorter`/`longer`/`increasing`/`decreasing`. Arguments may be `currentcolor`, `light-dark()` or nested `color-mix()`. A `background-color` whose value still depends on `currentcolor` is inherited unresolved and re-resolved against the child's own `color` (css-color-4 #currentcolor-color); `light-dark()` is decided on the element that declares it. The computed value keeps float components in the interpolation space and serializes there (`lab(30 40 50)`, `color(srgb 0.5 0 0.5)`; `hsl`/`hwb` mixes as `color(srgb …)`), with `none` components carried over per css-color-4 #interpolation-missing (a powerless hue becomes `none`); painting converts to 8-bit sRGB with per-channel clipping (no gamut mapping). `calc()`/`var()` percentages are not accepted. |
| `color-contrast(...)` | **NOT supported.** |
| Relative color syntax `rgb(from red r g b)` etc. | **NOT supported.** |
| `light-dark(c1, c2)` | **Supported for `<color>` properties** (`color`, `background-color`, `border-*-color` incl. logical sides, `outline-color`, `text-decoration-color`, `caret-color`, `fill`, `stroke`): picks the second color when the element's used color scheme is dark (see the `color-scheme` note), otherwise the first; nests, and `currentcolor` inside it resolves like `currentcolor` for that property. Rejected at parse time inside gradient stops, `text-shadow`/`box-shadow`, `stop-color`, and as an `<image>` (`background-image: light-dark(url(), url())`); nesting is capped at 16 levels; and a change of the system preference alone does not re-resolve already computed styles. |
| System colors (`AccentColor`, `Canvas`, `CanvasText`, `LinkText`, `VisitedText`, `ButtonFace`, `ButtonText`, etc.) | **NOT in the named-color table** — silently dropped. |

> No `Unsupported css ...` warning fires for unknown color *values* (the warning only fires for unknown *property names*). Authors get no diagnostic; the only signal is that the property reverts to its initial value.

### CSS Math functions — runtime caveats

| Function | Status |
|----------|--------|
| `calc(...)`, nested `calc()`, `calc(var(--x) * 2)` | OK. |
| `min(a, b)` / `max(a, b)` | **Hard-capped at exactly 2 arguments.** `min(a, b, c)` → declaration rejected (silent — falls back to initial). |
| `clamp(a, b, c)` | OK (exactly 3 args required). |
| `round()`, `mod()`, `rem()` | **NOT recognized** at top level — declarations rejected. |
| `abs()`, `sign()` at top level | **NOT recognized.** |
| `pow()`, `sqrt()`, `hypot()`, `log()`, `exp()`, `sin()`, `cos()`, `tan()`, `asin()`, `acos()`, `atan()`, `atan2()` at top level | **NOT recognized.** |
| **Inside `calc(...)` context** the parser silently swallows unknown function names, treating them as parenthesized sub-expressions. **This produces wrong numeric results without any error.** Examples observed: |
| `calc(sqrt(16) * 10px)` | Returns `160px` (treats `sqrt(16)` as `16` — no real sqrt). |
| `calc(sign(-5) * 50px)` | Returns `-250px` (treats as `-5*50` — no real sign). |
| `calc(log(2.718) * 10px)` | Returns `27.0312px` (treats as `2.718 * 10` — no real log). |
| `calc(sin(45deg) * 1deg)` | Treats `sin(...)` as the inner angle; produces garbage matrix. |
| Constants `pi`, `e`, `infinity`, `-infinity`, `NaN` | **NOT supported** anywhere — declaration rejected. |
| `calc()` inside `rgb()`/`hsl()` channels | **NOT supported** — `rgb(calc(255/2), 0, 0)` resolves to `rgba(0, 0, 0, 0)`. (Note: `var()` inside `rgb()` channels DOES work.) |

> ⚠️ **The silent-success failure mode is the worst trap.** The engine accepts `sqrt`/`pow`/`sin`/`abs` syntax inside `calc()` and returns numerically wrong values — no warning, no error. Static lint is the only practical guard.

### Font properties — modern surface absent

The following font-related CSS properties are **not in the parser trie** at all (`CSSStyleLookupTrie.cpp` has no entry; declarations log `Unsupported css property: <name>` and are dropped). All variable-font / OpenType / locale-extension surfaces are unavailable:

| Property / descriptor | Status |
|-----------------------|--------|
| `font-stretch` (`condensed`/`expanded`/`<percentage>`) | NOT recognized. |
| `font-variant` (and `font-variant-caps`/`-numeric`/`-ligatures`/`-east-asian`) | NOT recognized. |
| `font-feature-settings` (`"liga"`, `"dlig"`, …) | NOT recognized. |
| `font-variation-settings` (`"wght"`, `"wdth"`, …) | NOT recognized — only the `wght` axis of a web font moves, with the font weight (see `@font-face`). |
| `font-size-adjust` | NOT recognized. |
| `font-synthesis` (`weight`/`style`/`small-caps`/`none`) | NOT recognized — the engine cannot opt out of synthesizing missing weights/italics. |
| `font-optical-sizing` | NOT recognized. |
| `font-language-override` | NOT recognized. |
| `font-palette`, `@font-palette-values` | NOT recognized. |
| `@font-face` `font-display` descriptor | NOT recognized — there is no FOIT/FOUT control. |
| `@font-face` `font-stretch`/`font-variant`/`font-feature-settings`/`font-variation-settings` descriptors | NOT recognized. |
| Generic family keywords | `serif`, `sans-serif`, `monospace`, `cursive`, `fantasy` parse. **`system-ui`, `ui-serif`, `ui-sans-serif`, `ui-monospace`, `ui-rounded`, `emoji`, `math`, `fangsong`** are NOT recognized as keywords; they fall back to family-name lookup which usually fails. |

> **Practical guidance:** authors targeting LWE should not assume any modern OpenType feature/variation control is available. Pre-pick a fixed family + weight stack and ship a separate `@font-face` per weight/style if needed.

### Form-control styling — runtime caveats

| Property/Pseudo | Status |
|-----------------|--------|
| `appearance: auto`, `appearance: none` | Supported, only on `FrameInputBox` (text inputs/buttons) — suppresses background/border/content paint. On `input[type=range]` it drops only the native track, so the CSS background stands in for it; the thumb still paints and the control stays operable, as in Chromium and Firefox. |
| `appearance: button / checkbox / radio / menulist / textfield / slider-horizontal / progress-bar / scrollbar* / etc.` | **Silently rejected** — declaration dropped, computed falls back to `auto`. |
| `-webkit-appearance` / `-moz-appearance` | **NOT recognized** — full declaration dropped with `Unsupported css property` warning. |
| `color-scheme` | **Parsed and inherited** (`normal | [ light | dark | <custom-ident> ]+ && only?`); `getComputedStyle` serializes the ident list canonically (`only` last). It only records the opt-in — native widgets are not re-themed and no dark UA stylesheet is applied. See the note under the `cursor` note above. |
| `accent-color`, `forced-color-adjust` | **NOT recognized** — silently dropped. No way to tint native form widgets. |
| `:placeholder-shown` (pseudo-class) | **WORKS** — both `Element.matches()` and selector matching work (correction to earlier audit). |
| `::placeholder` (pseudo-element) | **NOT supported** — `checkPseudoElement` lacks the case (logs `Unsupported css pseudo-element: 60`). Style placeholder color via `:placeholder-shown { color: ... }` on the input itself. |
| Native `<input type=checkbox/radio>` chrome | LWE has no native checkbox/radio painter; `appearance: none` does NOT change the box dimensions. |
| Native `<input type=range>` chrome | Track and thumb are painted by the engine, with a 129×16 default size; the control is operable by pointer and key (see the `input` type row). `::-webkit-slider-thumb` / `::-moz-range-track` are not supported, and since `-webkit-appearance` is not recognized, the common `-webkit-appearance: none` + custom-thumb idiom leaves the native slider in place. |

### Scroll-driven animations — runtime caveats

**Entirely absent** in LWE — both CSS surface and JS surface.

| Surface | Status |
|---------|--------|
| `animation-timeline`, `scroll-timeline`, `scroll-timeline-name`, `scroll-timeline-axis`, `view-timeline`, `view-timeline-name`, `view-timeline-axis`, `view-timeline-inset`, `animation-range`, `animation-range-start`, `animation-range-end`, `timeline-scope` | **NOT recognized** — declarations rejected with `Unsupported css property`. |
| `ScrollTimeline`, `ViewTimeline`, `AnimationTimeline`, `DocumentTimeline` constructors | **All `undefined`.** `new ScrollTimeline(...)` throws `ReferenceError`. |
| `document.timeline` | **`undefined`.** |
| `CSS.supports(...)` for any timeline property | Returns `false`. |
| **Workaround** | Drive via `scroll` event + `requestAnimationFrame` + manual `transform` updates. |

### CSS Nesting (`&` selector) — runtime caveats

Supported since the CSS Nesting Level 1 desugaring: nested style rules are
flattened into plain selectors at parse time (`CSSParser::parseNestedStyleRule`
+ `combineNestedSelectorBranch`). The `&` selector, the implicit `&` (a bare
`.child` rule), merged compounds (`&.primary`, `&:hover`), descendant/child/
sibling combinators after `&`, and multi-level nesting all desugar; nested
rules cascade before their parent rule per the spec.

| Form | Status |
|------|--------|
| `.parent { & .child { … } }`, `.parent { .child { … } }` | Supported (desugared to `.parent .child`). |
| `.btn { &:hover { … } }`, `.btn { &.primary { … } }` | Supported. |
| Multi-level nesting (`.a { .b { .c { … } } }`) | Supported. |
| `&` inside `:is()` / `:not()` arguments | Parsed but the branch never matches (the desugar does not reach selector arguments). |
| `.box { @media (min-width:100px) { … } }` (nested `@media` with bare declarations) | Parsed, but the conditional's declarations do not apply yet (host-nesting-002 reftest). |
| `@nest .child & { … }` (legacy form) | `@nest` treated as unknown at-rule, swallowed. |
| `CSSStyleRule.cssRules` (nested-rule CSSOM) | Not implemented: nested rules are flattened into top-level rules, so the parent's `cssRules` is empty. |

### UI properties — runtime caveats

| Property | Status |
|----------|--------|
| `cursor` | Parsed into an inherited computed-style value (keyword form only — `url()` image cursors unsupported). Tracked keywords: `auto`, `default`, `pointer`, `none`; all other valid keywords collapse to `CursorOtherValue` (serializes to `auto` via `getComputedStyle` since the concrete keyword is not retained). The `pointer` value drives the tap-sound (link effect) feedback on Tizen. No cursor is rendered. (See dedicated note in earlier sections.) |
| `user-select` | Only **`auto`** and **`none`** parse. `text` / `all` / `contain` are rejected at parse time (the C++ assigns the enum then returns `false`, so the value is dropped). UA wildcard `* { user-select: none }` makes the practical default `none`. |
| `-webkit-user-select` | **NOT recognized.** |
| `user-modify` | **NOT recognized.** |
| `resize` | Only **`none`** parses. `both` / `horizontal` / `vertical` / `block` / `inline` are rejected. **No resize-grip painter exists** anyway — even if accepted, no widget would render. |
| `pointer-events` | All 10 values (`auto`/`none`/`visiblePainted`/`visibleFill`/`visibleStroke`/`visible`/`painted`/`fill`/`stroke`/`all`) parse and round-trip via `getComputedStyle`. **However:** the value is NOT consulted in hit-testing — `core/event/`, `core/page/` never read `pointerEventsValue()`. **`pointer-events: none` does NOT block click delivery** for arbitrary elements in this build. (Anchor disabled-state may behave differently via UA pseudo-class logic.) |
| `touch-action` | **NOT recognized.** |
| `caret-color: <color> / transparent` | Parses and stores. Visually relevant only when LWE paints a caret (limited). |
| `caret-color: currentcolor` | **🐛 Bug** — apply path copies the *parent*'s `caret-color` rather than the element's own resolved `color` (`Style.cpp:7634`). Use a literal color instead. |
| `caret-shape` | **NOT recognized.** |
| `accent-color` | **NOT recognized.** |

### Cascade & specificity — runtime caveats

| Construct | Status |
|-----------|--------|
| Standard 3-tuple specificity (ID × 0x10000 + class/attr/pseudo-class × 0x100 + tag/pseudo-element × 1) | Implemented per `Style.cpp::specificityForOneSelector`. |
| `:host` specificity | **Returns `0`** (not the spec-required pseudo-class weight). |
| `:where(...)` (zero-specificity wrapper) | Implemented — contributes zero specificity, per Selectors 4. |
| `:is(...)`, `:not(...)` | Implemented — contribute the specificity of their most specific branch, per Selectors 4. |
| `::slotted(...)` | Implemented — contributes its own pseudo-element unit plus its argument compound. |
| `:has(...)` | Contributes the specificity of its most specific argument. |
| Rules of different shadow trees (`:host`, `::slotted(...)`) | Compared by tree before specificity, per CSS Cascade 5: the outer tree wins for normal declarations, the inner one for `!important` declarations. |
| Cascade layers (`@layer`) | Compared before specificity, per CSS Cascade 5: the later layer wins for normal declarations, the earlier one for `!important` declarations. Unlayered rules form the last layer. The last `@keyframes`, `@property`, or `@counter-style` rule of a name in layer order wins; `@font-face` rules do not follow the layer order. |
| `<style>` element vs inline `style=""` | Inline declarations win against same-specificity rules per spec. **`!important` from `<style>` elements correctly overrides inline non-important.** |
| `!important` on a normal property | Honored (`setFlagImportant(true)` on the value pair). |
| `!important` on a CSS custom property (`--x: 1 !important;`) | **Silently dropped** — `setCustomProperty` has no priority parameter; `getPropertyPriority('--x')` always returns `""`. (Already noted under Custom Properties.) |
| Computed-style `unset` reduction | **Partial.** `unset` is applied as either `inherit` or `initial` per the property's inheritance attribute by `applyProperty`. |
| Computed-style `revert-layer` reduction | **Not implemented.** |
| `@import` cascade ordering | `@import` rules are parsed and inlined; resulting cascade is in source order. **Cyclic `@import` detection is partial** — a stylesheet that imports itself triggers an infinite-load attempt that is bounded by the network layer's redirect/depth limit. |

### CSSOM — additional details

| Interface | Detail |
|-----------|--------|
| `CSSStyleDeclaration` | Adds `removeProperty(name)`, `getPropertyPriority(name)`, indexed getter (`style[i]` returns property name), camelCase named getter/setter (`style.color = ...`). CSS custom properties (`--*`) are supported via `setProperty`/`getPropertyValue`. |
|  | **Quirk:** `getComputedStyle()` returns a writable `CSSStyleDeclaration` (not frozen), `length === 0`, mutations don't throw. Iterate via known property names with `getPropertyValue("…")` instead of indexed `length`. |
| `CSSRule` | The `cssText` setter is **silently ignored** despite being writable in IDL. |
| `CSSStyleSheet` | **Constructable** — `new CSSStyleSheet(options)` works, with `replace()` (returns a `Promise`) and `replaceSync()`. `adoptedStyleSheets` is exposed on both `Document` and `ShadowRoot` as an observable array. `rules === cssRules` (legacy alias is the same live list). `insertRule` throws `SyntaxError` on bad text and `IndexSizeError` on out-of-range index; `deleteRule` throws `IndexSizeError` on out-of-range. |
| `CSSFontFaceRule` | `style` returns the descriptor block as a plain `CSSStyleDeclaration` (not the `CSSFontFaceDescriptors` subclass of css-fonts-4); `parentRule` is the `@font-face` rule, and `style.cssText = ...` (or `style = ...`) re-parses the block as descriptors, keeping `src` and dropping declarations that are not descriptors. Descriptors the parser does not recognize (`unicode-range`, `font-display`, ...) are absent from it, and an `@font-face` without `font-family` keeps an empty block. |
| `CSSNamespaceRule`, `CSSCounterStyleRule` | Produced by the parser. `CSSNamespaceRule` exposes `prefix` and `namespaceURI`. |
| `CSSPageRule` | The CSSRule-type constant exists but the parser never produces a rule of this type. |
| `MediaList` | `mediaText` is also a stringifier (`String(ml)` serializes). Indexed getter `ml[i]` works. `deleteMedium(name)` throws `NotFoundError` if the medium isn't in the list. |
| `MediaQueryList` | Inherits `EventTarget` (`addEventListener('change', ...)` works). **The engine does NOT auto-dispatch `change` on viewport changes** — listeners only fire if app code calls `dispatchEvent` manually. `matchMedia(invalidQuery)` returns `MediaQueryList` with `media === "not all"`; does not throw. |
| `StyleSheet` | `href` returns empty string `""` for inline `<style>` sheets (IDL nullable; engine never returns `null`). |
| Loader | `<link rel=stylesheet href="data:text/css,...">` is **not loaded** — `link.sheet` is `null`. `@import url("data:text/css,...")` does not produce a `CSSImportRule`. |
| `CSS` namespace | `CSS.supports(...)` is implemented. **`CSS.escape` is NOT implemented** — `undefined`. |
| CSS Typed OM | `CSSStyleValue`, `CSSKeywordValue`, `CSSUnitValue`, `CSSNumericValue` constructors exposed but the API surface is essentially empty (most operations are commented out in IDL). Treat as experimental — do not use in webapps. |

### HTML head & embedded elements — runtime caveats

| Element | Detail |
|---------|--------|
| `HTMLLinkElement` | Adds `sheet` (via `LinkStyle` mixin — `null` until stylesheet load completes; only resolved for `rel="stylesheet"`). `rel="modulepreload"` fetches JavaScript modules into the document's module map before execution. The `integrity` attribute is applied to module preloads. **`[Unimplemented]` (read as `undefined`):** `as`, `sizes`, `disabled`, `imageSrcset`, `imageSizes`, `scope`, `workerType`, `useCache`. |
| `HTMLStyleElement` | Adds `nonce`, `sheet`. **`disabled` is reflected but does NOT detach the stylesheet from the cascade** — toggle by removing the element instead. |
| `HTMLScriptElement` | Adds `async`, `defer`, `nonce`, and `integrity`. External JavaScript modules enforce the `integrity` attribute when present and use import map integrity metadata otherwise. **Not in IDL at all:** `referrerPolicy`, lowercase `script.nomodule` alias (only camelCase `noModule` works). Inline and external `type="module"` scripts support static `import` and `export`. Inline `type="importmap"` supports `imports`, referrer-based `scopes`, and `integrity` metadata for module responses. Module requests use CORS. `import.meta.resolve()` resolves against the referring module URL and applies the document's import map without fetching the target. |
| `HTMLMetaElement` | Adds row to DOM table. Implemented: `name`, `content`, `httpEquiv`. **Not in IDL at all:** `charset`, `scheme`, `media` — read as `undefined`. The `<meta charset>` content attribute IS honored by the parser (read it via `meta.getAttribute('charset')`), and `<meta http-equiv="content-security-policy">` and `="content-type"` are honored; other pragmas (`refresh`, `default-style`, `x-ua-compatible`) are inert. |
| `HTMLAnchorElement` | Implements full `HTMLHyperlinkElementUtils` (URL accessors and setters). **`[Unimplemented]`:** `download`, `ping`. Default click handler ignores `download`, `ping`, and `rel="noopener\|noreferrer"` semantics. |
| `HTMLAreaElement` | Same hyperlink-utils surface plus `coords`, `shape`, `noHref`. **`[Unimplemented]`:** `alt`, `download`, `ping`. |
| `HTMLImageElement` | Adds `naturalWidth`, `naturalHeight`, `complete`, `referrerPolicy`, `useMap`, `name`. **`[Unimplemented]`:** `alt`, `srcset`, `sizes`, `isMap`, `currentSrc`, `lowsrc`. **Not in IDL at all:** `loading`, `decoding`, `fetchPriority`. `decode()` settles after the image's `load` or `error` event and does not decode ahead of time. **Bug:** setting `el.crossOrigin` to any value other than `"use-credentials"` rewrites the DOM attribute to `"anonymous"`. **Bug:** intrinsic-aspect width/height fallback uses integer division. |
| `<picture>` | **NOT supported by the parser.** `<picture>` is rejected with `HTMLDocument: invalid (or unsupported) element: picture`; element falls through to `HTMLUnknownElement`. Source-set selection unavailable. |
| `HTMLIFrameElement` | Reflects `src` as a `USVString` and loads inline `srcdoc` in an `about:srcdoc` document. **`[Unimplemented]`:** `sandbox`, `allow`, `allowFullscreen` (the `allowfullscreen` content attribute and the `fullscreen` directive of `allow` are still honored by the fullscreen policy, read at request time), `loading`, `csp`, `align`, `frameBorder`, `longDesc`, `marginHeight`, `marginWidth`, `getSVGDocument()`. **The `frameborder` HTML attribute IS honored by layout** but cannot be read/written via JS property. **Bugs:** `contentWindow` always throws `SecurityError` (even same-origin file:// → file://). `contentDocument` is `null` unless the child document is same origin-domain with the iframe's document (`srcdoc` children inherit the parent's origin; `data:` and `file:` children are opaque). |
| `HTMLObjectElement` | **Only legacy reflectors implemented**: `align`, `archive`, `code`, `declare`, `standby`, `codeBase`, `codeType`, `border`. **All modern surface `[Unimplemented]`:** `data`, `type`, `name`, `typeMustMatch`, `useMap`, `width`, `height`, `form`, `contentDocument`, `contentWindow`, validation API. `<object>` renders as a sized blank box; resource loading happens only on `STARFISH_ENABLE_AVPLAY` builds via `type="application/avplayer"`. |
| `<embed>`, `<frame>`, `<frameset>` | **NOT registered with `HTMLDocument::createHTMLElement`** — all three become `HTMLUnknownElement`. The constructors `HTMLFrameElement` / `HTMLFrameSetElement` exist but `new` throws `"Illegal constructor"`; no `HTMLEmbedElement` IDL exists at all. Treat the entire frame-family as unsupported. |

### Console & error handling — runtime caveats

The `console` global is hand-written (not an IDL interface). The `CONSOLE_APIS` X-macro at `src/core/extra/Console.h` fixes the method set:

| Status | Methods |
|--------|---------|
| **Supported** | `log`, `info`, `warn`, `error`, `debug`, `assert(cond, ...)` (warn-level on false; never throws), `group`, `groupCollapsed`, `groupEnd`, `time(label)`, `timeLog(label, ...)`, `timeEnd(label)`. |
| **Not supported (TypeError on call)** | `trace`, `dir`, `dirxml`, `table`, `count`, `countReset`, `clear`, `profile`, `profileEnd`, `timeStamp`. Feature-detect with `typeof console.X === 'function'` before calling. |

`console.log` does **NOT** support `%s`/`%d`/`%o` formatter substitution (the spec's "Formatter" algorithm is not implemented); arguments are stringified individually and joined with spaces.

| Surface | Detail |
|---------|--------|
| `ErrorEvent` constructor | Fully implemented. `new ErrorEvent('error', {message, filename, lineno, colno, error})` round-trips all five fields, including `error` as an `Error` instance. |
| `document.createEvent('ErrorEvent')` | **Broken** — returns a plain `Event` (logs `STARFISH_UNSUPPORTED`). Use `new ErrorEvent(...)` instead. |
| `window.onerror` (attribute-style) | Receives 5 args: `(message, source, lineno, colno, error)`. `error` is the original thrown value. Spec-compliant. |
| `addEventListener('error', fn)` | Receives a single `ErrorEvent` argument. Spec-compliant. |
| `unhandledrejection` / `rejectionhandled` events | Window only (`PromiseRejectionEvent` is `Exposed=Window`; workers never fire them). `unhandledrejection` fires from a task after the rejection, `rejectionhandled` from a task once a handler is attached to a promise already reported. Attaching a handler inside an `unhandledrejection` listener does not fire `rejectionhandled`. Uncanceled unhandled rejections are logged to console.error. |

### Pointer / Keyboard / Touch / Drag events — runtime caveats

| Event interface | Detail |
|-----------------|--------|
| `KeyboardEvent` | Implements `key`, `code`, `keyCode`, `charCode`, `which` (via UIEvent), `ctrlKey`, `shiftKey`, `altKey`, `metaKey`, `repeat`, plus `DOM_KEY_LOCATION_*` constants. **`[Unimplemented]`:** `location`, `isComposing`, `getModifierState(key)` — read as `undefined`. The C++ already stores `location`/`isComposing`; the IDL annotation is stale. |
| `MouseEvent` | Adds `pageX`/`pageY` (read 0 on synthetic events because `MouseEventInit` does not surface them). **`[Unimplemented]`:** `offsetX`, `offsetY`, `movementX`, `movementY`, `x`, `y`, `layerX`, `layerY`, `getModifierState(key)`. **Bug:** `new MouseEvent('click', {altKey:true})` does NOT copy modifier keys from the init dict. |
| `PointerEvent` | Exposed; inherits MouseEvent. Implements only `pointerId`, `pointerType` on the prototype. `pointerType` names the input that produced the event (`"touch"` for a finger, `"mouse"` for the pointing device). **`[Unimplemented]`:** `width`, `height`, `pressure`, `tangentialPressure`, `tiltX`, `tiltY`, `twist`, `altitudeAngle`, `azimuthAngle`, `isPrimary`, `getCoalescedEvents()`, `getPredictedEvents()`. **Bug:** `document.createEvent('PointerEvent')` throws "operation is not supported"; use `new PointerEvent(...)`. |
| `WheelEvent` | Constructible on Window. Extends MouseEvent with `deltaX`, `deltaY`, `deltaZ`, `deltaMode` and the three `DOM_DELTA_*` constants. Native wheel steps use line units. |
| `TouchEvent` / `Touch` / `TouchList` | All three constructors exposed (`typeof === 'function'`), but **`new TouchEvent(...)` throws `Illegal constructor`** — there is no JS-side way to construct/dispatch a TouchEvent. Real touch events fire only on touchscreen-capable shells (not on glfw/EFL desktop). `Touch` is constructible (`target`, `screenX/Y`, `clientX/Y`, `pageX/Y` only); `TouchEvent.touches` is on the prototype but `targetTouches`/`changedTouches`/modifier flags are not. |
| `DragEvent` / `DataTransfer` / `DataTransferItem` / `DataTransferItemList` | **All four are absent** — no IDL, no C++. Globals are `undefined`. `HTMLElement.draggable` is `[Unimplemented]` — reflector returns `undefined`. All `ondrag*` handler slots accept assignment but never fire. |
| `InputEvent` | Constructible. Implements `data`, **`inputType`** (Spec.md previously didn't list this). **`[Unimplemented]`:** `dataTransfer`, `isComposing`, `getTargetRanges()`. |
| `CompositionEvent` | Constructible. Implements `data` only. **Not in IDL:** `locale`. `initCompositionEvent()` is `[Unimplemented]`. |

### Animation / Transition events — runtime caveats

| Surface | Status |
|---------|--------|
| `AnimationEvent` constructor | Works; `animationName`, `elapsedTime` round-trip. **`pseudoElement` is `[Unimplemented]`** — read as `undefined`. |
| `TransitionEvent` constructor | Works; `propertyName`, `elapsedTime`, `pseudoElement` round-trip. (Spec.md previously had no TransitionEvent row.) |
| `document.createEvent('AnimationEvent')` / `createEvent('TransitionEvent')` | **Broken** — both silently return a plain `Event` (logs `STARFISH_UNSUPPORTED`). Use `new AnimationEvent(...)` / `new TransitionEvent(...)` instead. |
| `addEventListener('animationstart' / 'animationend')` | Fires correctly. `event.animationName` and `event.elapsedTime` are populated. |
| `addEventListener('animationiteration')` | **NEVER fires.** No dispatch site for iteration boundaries; even animations with `animation-iteration-count: 3` do not emit this event. |
| `addEventListener('animationcancel')` | Implemented. |
| `addEventListener('transitionstart' / 'transitionend')` | Fires correctly. `event.propertyName` and `event.elapsedTime` are populated (`transitioncancel` too). |
| `addEventListener('transitionrun')` | **NEVER fires.** LWE collapses `transitionrun` into `transitionstart` (fired immediately on creation, regardless of `transition-delay`). |
| `addEventListener('transitioncancel')` | Implemented. |
| On-handler attributes (`onanimationstart`/`end`/`iteration`/`cancel`, `ontransitionstart`/`end`/`run`/`cancel`) | **None exist** as IDL attributes. Use `addEventListener` for all animation/transition events. |
| `getComputedStyle(el).opacity` during a running keyframe animation | Returns the **declared** value, not the interpolated value. The render output animates correctly but `getComputedStyle` is not animation-aware. |

### Web Animations API — runtime caveats

| Surface | Status |
|---------|--------|
| `Element.animate(keyframes, options)` | Works fire-and-forget — drives a CSS-animation pipeline. Returns an `Animation` instance (a thin `EventTarget` wrapper, no live link to the running animation). |
| `Animation` instance members | **All `[Unimplemented]`** — `id`, `effect`, `timeline`, `startTime`, `currentTime`, `playbackRate`, `playState`, `pending`, `ready`, `finished`, `replaceState`, `play()`, `pause()`, `cancel()`, `finish()`, `reverse()`, `updatePlaybackRate()`, `commitStyles()`, `persist()`. Reads return `undefined`; writes are silently kept as JS expandos with **no effect on the running animation**. |
| `Animation` event handlers | No `finish`/`cancel`/`remove` events are ever dispatched. Listeners attached via `addEventListener` never fire. |
| `new Animation()` | Throws `TypeError: Illegal constructor`. |
| `Element.getAnimations()` / `Document.getAnimations()` | **`undefined`** on the receivers — calling **throws `TypeError`** (not just returns undefined). |
| `document.timeline` | `undefined`. |
| `KeyframeEffect`, `AnimationEffect`, `AnimationTimeline`, `DocumentTimeline`, `AnimationPlaybackEvent` | **All `undefined`** — no IDL, no constructor exposed. |
| **Recommended LWE pattern** | Use `el.animate(...)` for one-shot effects, or define CSS `@keyframes` and toggle the `animation` shorthand. For controllable animation, drive via `requestAnimationFrame` + inline-style writes. |

### SVG family — runtime caveats

65 `SVG*.idl` files exist under `src/core/dom/svg/`; 44 element subclasses are registered in `SVGDocument::createSVGElement`. Inline `<svg>...</svg>` and `createElementNS('http://www.w3.org/2000/svg', tag)` produce correctly namespaced `SVG*Element` instances (NOT `HTMLUnknownElement`). `SVGAnimatedLength.baseVal.value` reads parsed attribute values; `SVGImageElement` and `SVGUseElement` expose `SVGURIReference` (`href` `SVGAnimatedString` reflecting `href`/`xlink:href`); presentation attributes map to CSS (`getComputedStyle(rect).fill === 'rgb(255,0,0)'`); `<svg width/height>` allocates a real layout box (`getBoundingClientRect()` returns it). SVG elements are rendered — see the [SVG](#svg) section for the full supported surface.

**Known limitations** (methods authors typically expect but are missing):

| Surface | Status |
|---------|--------|
| `getBBox()`, `getCTM()`, `getScreenCTM()`, `getTotalLength()`, `getPointAtLength()`, `pathLength` | **Not on the prototype at all** — not even `[Unimplemented]`. Calling throws `TypeError`. |
| `SVGPoint`, `SVGRect`, `SVGMatrix` | **Not exposed** as constructable globals. |
| `SVGGraphicsElement`, `SVGGeometryElement` | **Not exposed** — every SVG element inherits directly from `SVGElement` without the SVG2 graphics-element layer. |
| `SVGSVGElement.createSVGRect()` / `createSVGPoint()` / `createSVGMatrix()` | Throw `TypeError` (`[Unimplemented]`). `createSVGLength()`, `createSVGNumber()`, `createSVGAngle()`, `createSVGTransform()` work. |
| `<foreignObject>` | Falls through to the generic `SVGElement` base (no `SVGForeignObjectElement` class). Crash-safety is covered by WPT crashtests, but no dedicated rendering. |

### ECMAScript engine (Escargot) — additional details

The JavaScript runtime is [Escargot](https://github.com/Samsung/escargot). Verified surface (against `./Starfish` glfw debug build):

**Language level — ES2024 + most ES2025 supported.** Operators (`?.`, `??`, `??=`/`||=`/`&&=`, `**`, `1_000_000`), classes (public/private fields, private methods, static initialization blocks, accessor pairs), async (`async`/`await`, `async function*`, `for await`), generators, regex flags (`g i m s u y d v` + named groups + lookbehind + `\p{…}`).

**Known gaps:**

| Feature | Status |
|---------|--------|
| Decorators | **Syntax error** (Stage-3 not landed in Escargot). |
| `Temporal` | **`undefined`** (Escargot built without `ESCARGOT_TEMPORAL`). |
| `ShadowRealm` | **`undefined`** (Escargot built without `ESCARGOT_SHADOWREALM`). |
| `Array.prototype.group` | **Not implemented** (replaced by `Object.groupBy`/`Map.groupBy` which both work). |

Document scripts support dynamic `import()` and modules support top-level `await`. The LWE document loader fetches dynamic imports asynchronously using the originating script's credentials and referrer policy. A standalone dynamic import does not delay the document's load event. Static module scripts with `async` run as their graphs become ready. Parser-inserted modules without `async` run in document order alongside classic `defer` scripts. A module response can update the referrer policy used by its descendants. Fetch failures in a static module graph fire an `error` event on the originating script element.

Window and dedicated Worker module loaders accept `blob:` JavaScript URLs. A same-origin dedicated Worker can import an object URL from its creator's storage partition. Dynamic `import()` in an AudioWorklet or Service Worker rejects with `TypeError`.

**Built-ins verified present:** `BigInt`, `BigInt64Array`, `BigUint64Array`, `WeakRef`, `FinalizationRegistry`, `Atomics`, `SharedArrayBuffer`, `Proxy`, `Reflect`, `Symbol` (incl. `iterator`/`asyncIterator`/`hasInstance`), `globalThis`, `structuredClone`, `queueMicrotask`, `Iterator` (with helpers). `Promise.allSettled`/`any`/`finally`/`try`/`withResolvers`. Array `at`/`flat`/`flatMap`/`findLast`/`findLastIndex`/`toSorted`/`toReversed`/`toSpliced`/`with`. `Object.groupBy`, `Map.groupBy`, `Object.fromEntries`/`hasOwn`. `Set.prototype.union`/`intersection`/`difference`/`isSubsetOf`. `Math.f16round`, `Math.sumPrecise`.

`WebAssembly` is **not** part of that list: it is gated by `ENABLE_WASM=1`, which is off by default and is what turns on Escargot's `ESCARGOT_WASM` (`build/third_party.cmake`). Check `typeof WebAssembly` against your own build before depending on it.

### Media — additional details

| Interface | Detail |
|-----------|--------|
| `HTMLMediaElement` | Adds: `error` (readonly `MediaError?`), `defaultPlaybackRate`, `playbackRate`. **`volume` setter throws `IndexSizeError` outside `[0, 1]`.** |
|  | Build-conditional: `srcObject` is `[STARFISH_ENABLE_WEBRTC]` — only exposed when `WEBRTC=1`. |
|  | **`[Unimplemented]`:** `fastSeek`, `getStartDate`, `defaultMuted`, `audioTracks`, `videoTracks`. |
|  | Note: `canPlayType` returns a static answer (`"probably"`/`"maybe"`/`""`); when built with `STARFISH_USE_MOCK_MEDIAPLAYER` (the default Linux non-ffmpeg path), it still returns `"probably"` for mp4 even though no real decoding occurs. |
|  | Resolution limit: the embedder setting `maxVideoDecodeSize` (default `1920x1080`) is the largest coded frame a media player decodes. A larger stream fails resource selection with `MEDIA_ERR_SRC_NOT_SUPPORTED`, and `MediaCapabilities.decodingInfo()` reports it `supported: false`, so pages can pick a smaller rendition. |
|  | Media URLs: a `blob:` URL created by another origin fails resource selection with `MEDIA_ERR_SRC_NOT_SUPPORTED` (opaque origins count as one; not checked when web security is disabled). The FFmpeg player fetches only `http:`, `https:`, `data:` and `blob:` URLs, and `file:` URLs from `file:` documents (see the local-file policy); other schemes fail the same way without a connection. A redirect of the media URL itself to a URL that is not `http:`/`https:` fails the load too, though libavformat has already requested that URL's host and path over HTTP; a playlist, segment or key request redirected that way is still followed over HTTP (the media stays tainted). Media other than `file:` media plays from AAC, FLAC, Matroska/WebM, MP4/MOV, MP3, MPEG-TS, Ogg and WAVE resources and HLS playlists of them (WebVTT subtitle renditions included), whose playlists, segments and keys are fetched over `http:`/`https:`/`data:` only; other containers (DASH, concat lists, image sequences, ...) fail the load. `file:` media keeps every container FFmpeg has, reading only `file:`/`data:` URLs. HTTPS media verifies certificates as the engine's own requests do (an FFmpeg built on OpenSSL before 8.0 checks the chain but not the host name). A read that receives nothing for 10 s fails: before metadata the load fails (several such reads can hold the page longer while it loads), during playback it ends with `MEDIA_ERR_NETWORK`. |
| `HTMLVideoElement` | Adds: `poster`. **`[Unimplemented]`:** `playsInline`, `getVideoPlaybackQuality()`. `VideoPlaybackQuality` interface not exposed. |
| `HTMLAudioElement` | Named constructor `new Audio(optional src)` exposed. |
| `HTMLSourceElement` | **`[Unimplemented]`:** `srcset`, `sizes`, `media` — `<picture>`-style source selection is not supported. |
| `MediaError` | Spec.md previously omitted this. Constants: `MEDIA_ERR_ABORTED`(1), `MEDIA_ERR_NETWORK`(2), `MEDIA_ERR_DECODE`(3), `MEDIA_ERR_SRC_NOT_SUPPORTED`(4). Attributes: `code`, `message`. **Direct construction (`new MediaError()`) is allowed but yields `code=0`/`message=""` (the C++ getters log `UNIMPLEMENTED`).** Only `videoEl.error` returns a meaningful instance. |
| `TextTrackCue` | **Cannot be constructed directly** — `new TextTrackCue(...)` throws `TypeError: Illegal constructor`. Use `new VTTCue(startTime, endTime, text)` instead. `pauseOnExit` is `[Unimplemented]`. |
| `TextTrackCueList.getCueById` | `[Unimplemented]`. |
| `TextTrackList` | `onchange`/`onaddtrack`/`onremovetrack` are `[Unimplemented]`. |
| `TimeRanges` | Cannot be constructed directly (no `Constructor` extended attribute — `new TimeRanges()` throws `Illegal constructor`). Obtain via `videoEl.buffered`/`played`/`seekable`. |
| `MediaSource` | Adds: static `MediaSource.isTypeSupported(type)`, `addSourceBuffer(type)`, `removeSourceBuffer(buffer)`. `onsourceopen`/`onsourceended`/`onsourceclose`, `setLiveSeekableRange`/`clearLiveSeekableRange` are `[Unimplemented]`. |
| `SourceBuffer` | Adds: `timestampOffset` (R/W, throws on bad input), `abort()`, `changeType(type)`. `audioTracks`/`videoTracks` are `[Unimplemented]`. |

### JavaScript engine — Intl & locale

The JS engine is **Escargot** built with `-DESCARGOT_LIBICU_SUPPORT=ON` (the LWE default). On the verified Linux/x64/EFL release build the full ES2020+ `Intl` namespace is present and locale-aware prototype methods on `String`/`Date`/`Number`/`Array`/`BigInt` work. None of this is gated by a Starfish IDL or a `STARFISH_*` macro — it is purely a property of how Escargot was compiled. Webapps may rely on it on stock LWE builds; if a downstream variant ships Escargot with `LIBICU_SUPPORT=OFF`, every API in the table below disappears or degrades to a "C" locale.

| `Intl` member | Status on stock LWE | Verified call |
|---------------|---------------------|-----------------------------------------------------------------|
| `Intl` (namespace object) | `typeof Intl === 'object'` | — |
| `Intl.Collator` | constructor exposed | `new Intl.Collator('ko').compare('가','나')` → `-1` |
| `Intl.DateTimeFormat` | constructor exposed | `new Intl.DateTimeFormat('ko-KR',{year:'numeric',month:'long',day:'numeric'}).format(new Date(0))` → `1970년 1월 1일` |
| `Intl.NumberFormat` | constructor exposed; `style:'currency'` works | `new Intl.NumberFormat('ko-KR').format(1234567)` → `1,234,567`; `... 'en-US',{style:'currency',currency:'USD'}` → `$1,234.56` |
| `Intl.PluralRules` | constructor exposed | `.select(1)` → `'one'`, `.select(2)` → `'other'` |
| `Intl.RelativeTimeFormat` | constructor exposed | `new Intl.RelativeTimeFormat('en').format(-1,'day')` → `'1 day ago'` |
| `Intl.ListFormat` | constructor exposed | `new Intl.ListFormat('en').format(['a','b','c'])` → `'a, b, and c'` |
| `Intl.Locale` | constructor exposed | `new Intl.Locale('ko-KR').toString()` → `'ko-KR'` |
| `Intl.Segmenter` | constructor exposed; iterator + `Symbol.iterator` works | first word of `'Hello world'` → `'Hello'` |
| `Intl.DisplayNames` | constructor exposed | `new Intl.DisplayNames(['en'],{type:'region'}).of('KR')` → `'South Korea'` |
| `Intl.DurationFormat` | **constructor exposed** (Stage-4 / ES2025; bonus on top of Spec.md's old Intl coverage) | — |
| `Intl.getCanonicalLocales` | function exposed | `Intl.getCanonicalLocales(['EN-us','Ko-kr'])` → `['en-US','ko-KR']` |
| `Intl.supportedValuesOf` | function exposed | `Intl.supportedValuesOf('calendar').slice(0,5)` → `['buddhist','chinese','coptic','dangi','ethioaa']` |

**Locale-aware prototype methods** — all `function`, all spec-conformant on the verified build:

| Method | Verified result |
|--------|------------------|
| `String.prototype.localeCompare(target [, locales [, options]])` | `'a'.localeCompare('b')` → `-1`; `'한'.localeCompare('가','ko')` → `1`; `'a'.localeCompare('A',undefined,{sensitivity:'base'})` → `0` |
| `Date.prototype.toLocaleString(locales, options)` | `(new Date(0)).toLocaleString('en-US')` → `1/1/1970, 9:00:00 AM` (TZ-dependent — the host TZ leaks through; tests should freeze TZ) |
| `Date.prototype.toLocaleDateString` / `toLocaleTimeString` | working |
| `Number.prototype.toLocaleString(locales, options)` | `(1234567).toLocaleString('ko-KR')` → `'1,234,567'`; `(1234.5).toLocaleString('en-US',{style:'currency',currency:'USD'})` → `'$1,234.50'` |
| `Array.prototype.toLocaleString` | working — but **note**: separator is the locale's number-group separator joined with `,`, not the locale list separator. `[1000,2000,3000].toLocaleString('en-US')` returns `'1,000,2,000,3,000'` (per ES spec — ES `Array.prototype.toLocaleString` does not use `Intl.ListFormat`). For human-friendly lists use `Intl.ListFormat` explicitly. |
| `BigInt.prototype.toLocaleString` | working: `(123456789012345678901234567890n).toLocaleString('en-US')` → `'123,456,789,012,345,678,901,234,567,890'` |

> **Caveat — TZ data:** `Date.prototype.toLocaleString` uses the host's IANA TZ via libICU; on a TV/STB without a configured TZ the output may differ from a desktop dev box.

> **Caveat — locale data weight:** the full ICU data file (`icudt*.dat`) is ~10 MB and is linked into Escargot. Wearable/`SMALL_CONFIG` Escargot builds may strip locale data; if you ship LWE with `-DESCARGOT_SMALL_CONFIG=ON` re-verify the table above before relying on it.

### Inspector / Debugger / Profiler / Memory APIs — runtime caveats

**Bottom line:** LWE has no DevTools-style introspection surface available to JavaScript. The C++ `Inspector` class (`src/core/inspector/Inspector.{h,cpp}`) is a build-conditional **out-of-process console-message bridge** (nanomsg pair socket on `ws://0.0.0.0:23888`) — *not* a Chrome DevTools Protocol implementation, *not* attached to a JS interface, and *not* a heap/CPU profiler. Web pages cannot detect it, drive it, or observe a debugger. JS-side memory introspection (`performance.memory`, `measureUserAgentSpecificMemory`, `console.profile`, etc.) is entirely absent.

| Surface | Status (verified) |
|---------|-------------------|
| `Inspector`, `Debugger`, `Profiler` JS globals | **All `undefined`.** No IDL exists; the C++ `Starfish::Inspector` class is not exposed to script. |
| `console.profile`, `console.profileEnd`, `console.timeStamp` | **`undefined`.** Not in the `CONSOLE_APIS` X-macro. |
| `console.count`, `countReset`, `trace`, `dir`, `dirxml`, `table`, `clear`, `context` | **`undefined`** — there is no profiler-flavored console method either. |
| `performance.memory` (Chrome `MemoryInfo`) | **`undefined`.** Already documented in §Performance; re-confirmed. |
| `performance.measureUserAgentSpecificMemory()` | **`undefined`.** No IDL, no C++. |
| `performance.navigation` | **`undefined`** (§Performance). |
| `PerformanceObserver`, `PerformanceObserverEntryList` | **`undefined`** — long-tasks / paint-timing observation impossible. |
| `ReportingObserver`, `Report`, `ReportBody`, `DeprecationReport`, `InterventionReport` | **`undefined`.** No Reporting API. |
| `navigator.sendBeacon(url, data)` | **`undefined`.** No CrashReporting/beaconing path; use `fetch(url, {keepalive:true})` instead — but note `keepalive` itself is not validated by LWE (see Fetch caveats). |
| `globalThis.gc()`, `Memory`, `MemoryInfo` constructors | **`undefined`.** Escargot is built without a `--expose-gc` style hook, and BDWGC is not surfaced to JS. |
| `__DevToolsHost`, `InspectorFrontendHost`, `InspectorBackend`, `CDP` | **`undefined`.** No DevTools/CDP runtime polyfills are exposed to page script. (The engine does ship a CDP *server* under `STARFISH_ENABLE_CDP`, off by default — it is driven out-of-process over a WebSocket, not from the page. See `docs/CDP.md`.) |
| `debugger;` statement | **No-op** when built with default `-DENABLE_DEBUGGER=0`. Does not throw, does not pause; control flow continues. With `-DENABLE_DEBUGGER=1`, the statement enters Escargot's debugger protocol — see below. |
| `performance.mark()` / `performance.measure()` / `getEntriesByType('measure')` | **Working** (§Performance). Verified: `mark a; mark b; measure m,a,b` returns one entry with non-zero `duration`. This is the only timing-instrumentation primitive available; build dashboards on top of `getEntries()`, not on a debugger. |

**Build-time debugger (Escargot, not Inspector):**

LWE exposes Escargot's JS debugger protocol via `cmake -DENABLE_DEBUGGER=1` (defines `STARFISH_ENABLE_DEBUGGER`; see `build/config.cmake:322`). When enabled:
- `LWEWebView::RegisterDebuggerShouldInitHandler(cb)` and `RegisterDebuggerShouldContinueWaitingHandler(cb)` (declared in `inc/LWEWebView.h:379`/`:866`) let the host decide per-URL whether to start the debug server and whether to keep waiting for a client to attach.
- The protocol is the one consumed by [escargot-vscode-extension](https://github.com/Samsung/escargot-vscode-extension).
- It is a **JS-source debugger** (breakpoints, step, eval), **not** a DOM/CSS/Network inspector. The separate CDP server (`STARFISH_ENABLE_CDP`, off by default) does implement `DOM.*`, `CSS.*`, `Network.*`, `Runtime.*`, `Page.*` and `Log.*` for out-of-process clients such as Puppeteer — see `docs/CDP.md` and the per-domain status table in `docs/CDP_DOMAINS.md`. Neither surface is reachable from page script, and `Profiler.*`/`HeapProfiler.*` are stubs there too, because Escargot exposes no CPU sampler or heap-snapshot serializer.
- The default LWE/Starfish builds ship with `ENABLE_DEBUGGER=0`. Webapps must not feature-detect a debugger from JS — the only observable signal is that `debugger;` is a no-op.

**Build-time `STARFISH_ENABLE_INSPECTOR` (not the same thing):**

`STARFISH_ENABLE_INSPECTOR` (auto-on for x64, see `build/config.cmake:97`) compiles in `Starfish::Inspector`, but the class is **only instantiated if a host calls `WebView::setupInspector(port=23888)`** — and no public `LWE*` API calls it. The shipped `LWEWebContainer` / `LWEWebView` never invoke `setupInspector`, so on every default build the class is dead code at runtime. When wired up (custom shell), it accepts JSON commands `{"command":"ping"|"eval", "content":"…"}` over a nanomsg `NN_PAIR` socket and replays `console.{log,info,warn,error,debug}` content as `{"command":"console-…"}` JSON frames; this is what `src/core/extra/Console.cpp` guards on `STARFISH_ENABLE_INSPECTOR`. Treat it as a remote-console feed, not an inspector.

**`StarfishGCMemoryLogger` log spam:**

`src/public/delegate/LWEDelegate.cpp:52` registers `StarfishGCMemoryLogger` as a `RECLAIM_END` listener on `Escargot::Memory`. This emits `LWEDelegate.cpp: StarfishGCMemoryLogger(54) > Done GC: HeapSize: [<used MB>, <heap MB>]` to stderr (via `STARFISH_LOG_INFO`) on **every** BDWGC sweep, regardless of build flags or `-DCMAKE_BUILD_TYPE`. There is no JS, public-API, or env-var off-switch in the engine source — the listener is unconditionally added in `LWE::Initialize` after a defensive `removeGCEventListener`. Embedders who want quiet stderr must filter the prefix downstream. The output is the only memory-usage signal a host can observe without a debugger, and matches BDWGC's `GC_get_memory_use()` (live) and `GC_get_heap_size()` (committed).

**Authoring guidance for LWE webapps:**

- Do not write code that reads `performance.memory.usedJSHeapSize` / `…jsHeapSizeLimit`. There is no fallback — guard with `if (performance && performance.memory) { … }`.
- For perf timing, stick to `performance.now()` + `performance.mark()` / `performance.measure()`. They are the only primitives that exist.
- For "is a debugger attached?" feature detection: there is no reliable signal. Apps that gate behavior on devtools presence should treat LWE as "always production".
- `console.profile()`, `console.timeStamp()`, `console.count()` calls **throw `TypeError: Callee is not a function object`** (§Console). Feature-detect with `typeof console.profile === 'function'`.

## Web Device API
The following describes Web device APIs supported by lightweight web engine. Supported interfaces and methods are generally the same as the interfaces and methods supported by Tizen API, respectively. If there are exceptions, they are explicitly mentioned below.

> **Build flag:** the Web Device API (`window.tizen`) is exposed only when `CMAKE_SYSTEM_NAME=Tizen` and the `TIZEN_DEVICE_API` macro is defined. On `CMAKE_SYSTEM_NAME=Linux`/`CMAKE_SYSTEM_NAME=Windows`/the Android build `window.tizen` is `undefined`. Even when built, `tizen`, `webapis` and `xwalk` are defined only for `file:` documents and workers (locally installed app content); remote (`http:`/`https:`) and other non-`file:` content sees them as `undefined`. The check uses each scope's own URL, so `about:blank`/`srcdoc` frames and `blob:` workers do not get them even inside a `file:` app (same-origin frames can still reach `parent.tizen`). This keeps remote pages from misdetecting the platform; it is not a security boundary.

| API            | Description | Note |
|----------------|-------------|------|
| [Application](https://developer.tizen.org/dev-guide/4.0.0/org.tizen.web.apireference/html/device_api/tv/tizen/application.html) | The Application API provides a way to launch other applications and access application management. | |
| [MessagePort](https://developer.tizen.org/dev-guide/4.0.0/org.tizen.web.apireference/html/device_api/tv/tizen/messageport.html) | The MessagePort API provides the functionality for communicating with other applications. | |

## Accessible Rich Internet Applications (WAI-ARIA)
The following describes WAI-ARIA supported by lightweight web engine. Please, see [here](https://www.w3.org/TR/wai-aria/) for more information about WAI-ARIA.

> **Audit note:** ARIA support is **parser-level only**. The four attributes below round-trip via `getAttribute`/`setAttribute` and feed the engine's TTS accessible-name algorithm (`src/core/modules/tts/TextAlternativeHelper.cpp`). LWE does **NOT** implement:
> - The `role` attribute as a semantic role — `<div role="button">` does not affect tab-focus, click-as-Enter, or any layout/event behavior.
> - The `ARIAMixin` IDL accessors (`Element.role`, `Element.ariaLabel`, `Element.ariaPressed`, …, ~45 properties). `el.role = 'checkbox'` is silently kept as a JS expando, not a reflected attribute. **Always use `setAttribute('role', ...)` / `setAttribute('aria-*', ...)`.**
> - `Element.attachInternals()` / `ElementInternals` (Custom Elements ARIA semantics).
> - Any accessibility tree exposure to JavaScript or DevTools.
>
> Other `aria-*` attributes (`aria-pressed`, `aria-expanded`, `aria-valuenow`, etc.) are stored as plain string attributes; author scripts must read them with `getAttribute` and act on them manually.

| Interface | Type | Name | Description | Note |
|-----------|------|------|-------------|------|
| [WAI-ARIA](https://www.w3.org/TR/wai-aria/) | property | [aria-label](https://www.w3.org/TR/wai-aria/#aria-label) | Defines a string value that labels the current element. See related aria-labelledby.| |
| | property | [aria-labelledby](https://www.w3.org/TR/wai-aria/#aria-labelledby) | Identifies the element (or elements) that labels the current element. See related aria-describedby. | |
| | property | [aria-describedby](https://www.w3.org/TR/wai-aria/#aria-describedby)| Identifies the element (or elements) that describes the object. See related aria-labelledby.| |
| | state | [aria-hidden](https://www.w3.org/TR/wai-aria/#aria-hidden) | Indicates whether the element is exposed to an accessibility API. See related aria-disabled. | |

## Web Speech APIs
The following describes Web Speech APIs supported by lightweight web engine. Please, see [here](https://w3c.github.io/speech-api/#tts-section) for more information.

| Interface | Type | Name | Description | Note |
|-----------|------|------|-------------|------|
| [SpeechSynthesis](https://w3c.github.io/speech-api/#speechsynthesis) | interface | SpeechSynthesis | The controller interface for the speech service. | |
| | attribute | pending | This attribute is true if the queue for the global SpeechSynthesis instance contains any utterances which have not started speaking.| |
| | attribute | speaking | This attribute is true if an utterance is being spoken. | |
| | attribute | paused| This attribute is true when the global SpeechSynthesis instance is in the paused state.| |
| | method | void speak(SpeechSynthesisUtterance utterance) | This method appends the SpeechSynthesisUtterance object utterance to the end of the queue for the global SpeechSynthesis instance. | |
| | method | void cancel() | This method removes all utterances from the queue. If an utterance is being spoken, speaking ceases immediately. | |
| | method | void pause() | This method puts the global SpeechSynthesis instance into the paused state. | |
| | method | void resume() | This method puts the global SpeechSynthesis instance into the non-paused state. | |
| | method | sequence<SpeechSynthesisVoice> getVoices() | This method returns the available voices. It is user agent dependent which voices are available. | |
| [SpeechSynthesisUtterance](https://w3c.github.io/speech-api/#speechsynthesisutterance) | interface | SpeechSynthesisUtterance | Represents a speech request. It contains the content the speech service should read and information about how to read it. | |
| | attribute | text  | This attribute specifies the text to be synthesized and spoken for this utterance.| |
| | attribute | lang  | This attribute specifies the language of the speech synthesis for the utterance | |
| | attribute | voice| This attribute specifies the speech synthesis voice that the web application wishes to use.| |
| | attribute | rate  | This attribute specifies the speaking rate for the utterance. It is relative to the default rate (1) for this voice. | |
| | attribute | onstart  | Fired when this utterance has begun to be spoken. | |
| | attribute | onend| Fired when this utterance has completed being spoken. | |
| | attribute | onerror  | Fired if there was an error that prevented successful speaking of this utterance. | |
| | attribute | onpause  | Fired when and if this utterance is paused mid-utterance. | |
| | attribute | onresume| Fired when and if this utterance is resumed after being paused mid-utterance. | |
| [SpeechSynthesisEvent](https://w3c.github.io/speech-api/#speechsynthesisevent) | interface | SpeechSynthesisEvent | Contains information about the current state of SpeechSynthesisUtterance objects that have been processed in the speech service. | |
| | attribute | utterance  | This attribute contains the SpeechSynthesisUtterance that triggered this event.| |
| | attribute | elapsedTime | This attribute indicates the time, in seconds, that this event triggered, relative to when this utterance has begun to be spoken.| |
| [SpeechSynthesisVoice](https://w3c.github.io/speech-api/#speechsynthesisvoice) | interface | SpeechSynthesisVoice | Represents a voice that the system supports. | |
| | attribute | voiceURI  | The voiceURI attribute specifies the speech synthesis voice and the location of the speech synthesis service for this voice.| |
| | attribute | name | This attribute is a human-readable name that represents the voice.| |
| | attribute | lang  | This attribute is a BCP 47 language tag indicating the language of the voice.| |
| | attribute | localService | This attribute is true for voices supplied by a local speech synthesizer, and is false for voices supplied by a remote speech synthesizer service.| |
| | attribute | default  | This attribute is true for at most one voice per language.| |

## WebRTC
The following describes WebRTC APIs supported by lightweight web engine. Please, see [WebRTC Spec](https://w3c.github.io/webrtc-pc/) for more information.
The WebRTC support is in an early stage.

> **Build flag:** WebRTC is gated by `-DWEBRTC=1` (which also turns on `STARFISH_ENABLE_WEBRTC`/`STARFISH_ENABLE_WEBAUDIO`/`STARFISH_ENABLE_WEBSOCKET`/`STARFISH_ENABLE_MULTIMEDIA`). The default Linux/EFL release build ships with `-DWEBRTC=0`, so `RTCPeerConnection` and the rest of the interfaces in this section are absent at runtime, except `MediaStream`, `MediaStreamTrack` and `navigator.mediaDevices`, which `STARFISH_ENABLE_WEBAUDIO` exposes. Verified by IDL inspection (`[STARFISH_ENABLE_WEBRTC]` extended attributes) — see [Build-Conditional Surface](#build-conditional-surface).

| Interface | Type | Name | Description | Note |
|-----------|------|------|-------------|------|
| [RTCPeerConnection](https://w3c.github.io/webrtc-pc/#rtcpeerconnection-interface) | interface | RTCPeerConnection | The main interface for WebRTC | |
| | constructor | constructor | Calling new RTCPeerConnection(configuration) creates an RTCPeerConnection object. | |
| | attribute | localDescription (of type RTCSessionDescription, readonly, and nullable) | This attribute returns PendingLocalDescription if it is not null and otherwise it returns CurrentLocalDescription. | |
| | attribute | currentLocalDescription (of type RTCSessionDescription, readonly, nullable) | This attribute returns CurrentLocalDescription. | |
| | attribute | pendingLocalDescription (of type RTCSessionDescription, readonly, nullable) | This attribute returns PendingLocalDescription. | |
| | attribute | remoteDescription (of type RTCSessionDescription, readonly, nullable) | This attribute returns PendingRemoteDescription if it is not null and otherwise it returns CurrentRemoteDescription. | |
| | attribute | currentRemoteDescription (of type RTCSessionDescription, readonly, nullable) | This attribute returns CurrentRemoteDescription. | |
| | attribute | pendingRemoteDescription (of type RTCSessionDescription, readonly, nullable) | This attribute returns PendingRemoteDescription. | |
| | attribute | signalingState (of type RTCSignalingState, readonly) | This attribute returns the RTCPeerConnection object's signaling state. | |
| | method |  Promise<RTCSessionDescriptionInit> createOffer(optional RTCOfferOptions options = {}) | The createOffer method generates a blob of SDP that contains an RFC 3264 offer with the supported configurations for the session, including descriptions of the local MediaStreamTracks attached to this RTCPeerConnection, the codec/RTP/RTCP capabilities supported by this implementation, and parameters of the ICE agent and the DTLS connection. The options parameter may be supplied to provide additional control over the offer generated: iceRestart, voiceActivityDetection and the legacy offerToReceiveAudio/offerToReceiveVideo are honored. | |
| | method |  Promise<RTCSessionDescriptionInit> createAnswer(optional RTCAnswerOptions options = {}) | The createAnswer method generates an [SDP] answer with the supported configuration for the session that is compatible with the parameters in the remote configuration. | |
| | method | Promise<void> setLocalDescription(RTCSessionDescriptionInit description) | The setLocalDescription method instructs the RTCPeerConnection to apply the supplied RTCSessionDescriptionInit as the local description. | |
| | method | Promise<void> setRemoteDescription(RTCSessionDescriptionInit description) | The setRemoteDescription method instructs the RTCPeerConnection to apply the supplied RTCSessionDescriptionInit as the remote offer or answer. This API changes the local media state. | |
| | method | Promise<void> addIceCandidate(optional RTCIceCandidateInit candidate = {}) | The addIceCandidate method provides a remote candidate to the ICE Agent. | |
| | method | void restartIce() | Tells the ICE agent to restart ICE with new credentials on the next offer and fires negotiationneeded. | |
| | method | RTCConfiguration getConfiguration() | Returns an RTCConfiguration object representing the current configuration of this RTCPeerConnection object. | |
| | method | void setConfiguration(RTCConfiguration configuration) | The setConfiguration method updates the configuration of this RTCPeerConnection object. | |
| | method | void close() | Closes the connection. | |
| | method | sequence<RTCRtpTransceiver> getTransceivers() | Returns a sequence of RTCRtpTransceiver objects representing the RTP transceivers that are currently attached to this RTCPeerConnection object. | | |
| | method | RTCRtpSender addTrack(MediaStreamTrack track, MediaStream... streams) | Adds a new track to the RTCPeerConnection, and indicates that it is contained in the specified MediaStreams. | Only tracks from `getUserMedia()` send media. A track from Web Audio (`MediaStreamAudioDestinationNode`) or `captureStream()` is accepted here and by `addTransceiver()`, but its sender sends nothing. |
| | method | void removeTrack(RTCRtpSender sender) | Stops sending media from sender. | |
| [RTCConfiguration](https://w3c.github.io/webrtc-pc/#rtcconfiguration-dictionary) | dictionary | RTCConfiguration | The RTCConfiguration defines a set of parameters to configure how the peer-to-peer communication established via RTCPeerConnection is established or re-established. | |
| | attribute | iceServers (of type sequence\<RTCIceServer\>)| An array of objects describing servers available to be used by ICE, such as STUN and TURN servers. | |
| | attribute | iceTransportPolicy (of type RTCIceTransportPolicy) | Indicates which candidates the ICE Agent is allowed to use. | |
| | attribute | bundlePolicy (of type RTCBundlePolicy. | Indicates which media-bundling policy to use when gathering ICE candidates. | |
| | attribute | rtcpMuxPolicy (of type RTCRtcpMuxPolicy) | Indicates which rtcp-mux policy to use when gathering ICE candidates. | |
| | attribute | peerIdentity (of type DOMString) | Sets the target peer identity for the RTCPeerConnection. | |
| | attribute | sequence\<RTCCertificate\> certificates | A set of certificates that the RTCPeerConnection uses to authenticate. |
| | attribute | iceCandidatePoolSize (of type octet, defaulting to 0) | Size of the prefetched ICE pool as defined in [JSEP] (section 3.5.4. and section 4.1.1.). | |
| [RTCDataChannelState](https://w3c.github.io/webrtc-pc/#dom-rtcdatachannelstate) | enum | | |
| | value | "connecting " | The user agent is attempting to establish the underlying data transport |
| | value | "open" | The underlying data transport is established and communication is possible. |
| | value | "closing" | The procedure to close down the underlying data transport has started. |
| | value | "closed" | The underlying data transport has been closed or could not be established. |
| [RTCDataChannelInit](https://w3c.github.io/webrtc-pc/#dom-rtcdatachannelinit) | dictionary | | |
| | value | boolean ordered = true | If set to false, data is allowed to be delivered out of order. |
| | value | unsigned short maxPacketLifeTime | Limits the time (in milliseconds) during which the channel will transmit or retransmit data if not acknowledged. |
| | value | unsigned short maxRetransmits | Limits the number of times a channel will retransmit data if not successfully delivered. |
| | value | USVString protocol = "" | Subprotocol name used for this channel. |
| | value | boolean negotiated = false; | The default value of false tells the user agent to announce the channel in-band and instruct the other peer to dispatch a corresponding RTCDataChannel object. |
| | value | unsigned short id | Sets the channel ID when negotiated is true. |
| [RTCDataChannel](https://w3c.github.io/webrtc-pc/#dom-rtcdatachannel) | interface | | |
| | readonly attribute | USVString label | The label attribute represents a label that can be used to distinguish this RTCDataChannel object from other RTCDataChannel objects. |
| | readonly attribute | boolean ordered | The ordered attribute returns true if the RTCDataChannel is ordered, and false if out of order delivery is allowed. |
| | readonly attribute | unsigned short? maxPacketLifeTime | The maxPacketLifeTime attribute returns the length of the time window (in milliseconds) during which transmissions and retransmissions may occur in unreliable mode |
| | readonly attribute | unsigned short? maxRetransmits | The maxRetransmits attribute returns the maximum number of retransmissions that are attempted in unreliable mode. |
| | readonly attribute | USVString protocol | The protocol attribute returns the name of the sub-protocol used with this RTCDataChannel. |
| | readonly attribute | boolean negotiated | The negotiated attribute returns true if this RTCDataChannel was negotiated by the application, or false otherwise. |
| | readonly attribute | unsigned short? id | The id attribute returns the ID for this RTCDataChannel. |
| | readonly attribute | RTCDataChannelState readyState | The readyState attribute represents the state of the RTCDataChannel object. |
| | attribute | EventHandler onopen | The event type of this event handler is open. |
| | attribute | EventHandler onbufferedamountlow | The event type of this event handler is bufferedamountlow. |
| | attribute | EventHandler onerror | The event type of this event handler is RTCErrorEvent. errorDetail contains "sctp-failure", sctpCauseCode contains the SCTP Cause Code value, and message contains the SCTP Cause-Specific-Information, possibly with additional text. |
| | attribute | EventHandler onclosing | The event type of this event handler is Event. |
| | attribute | EventHandler onclose | The event type of this event handler is Event. |
| | attribute | EventHandler onmessage | The event type of this event handler is message. |
| | attribute | DOMString binaryType | The binaryType attribute MUST, on getting, return the value to which it was last set. Starts as "arraybuffer"; values other than "blob" and "arraybuffer" are ignored. |
| | method | void close() | Closes the RTCDataChannel. It may be called regardless of whether the RTCDataChannel object was created by this peer or the remote peer. |
| | method | void send(USVString data) | Run the steps described by the send() algorithm with argument type string object. |
| | method | void send(Blob data) | Run the steps described by the send() algorithm with argument type Blob object. |
| | method | void send(ArrayBuffer data) | Run the steps described by the send() algorithm with argument type ArrayBuffer object. |
| | method | void send(ArrayBufferView data) | Run the steps described by the send() algorithm with argument type ArrayBufferView object. |
| [RTCDataChannelEvent](https://w3c.github.io/webrtc-pc/#dom-rtcdatachannelevent)| interface | | |
| | readonly attribute | RTCDataChannel channel | The channel attribute represents the RTCDataChannel object associated with the event. |
| [RTCIceTransportPolicy](https://w3c.github.io/webrtc-pc/#dom-rtcicetransportpolicy) | enum | RTCIceTransportPolicy | | |
| | value | relay | The ICE Agent uses only media relay candidates such as candidates passing through a TURN server. | |
| | value | all | The ICE Agent can use any type of candidate when this value is specified. | |
| [RTCBundlePolicy](https://w3c.github.io/webrtc-pc/#dom-rtcbundlepolicy) | enum | RTCBundlePolicy | | |
| | value | balanced | Gather ICE candidates for each media type in use (audio, video, and data). | |
| | value | max-compat | Gather ICE candidates for each track.  | |
| | value | max-bundle | Gather ICE candidates for only one track. | |
| [RTCRtcpMuxPolicy](https://w3c.github.io/webrtc-pc/#dom-rtcrtcpmuxpolicy) | enum | RTCRtcpMuxPolicy | |
| | value | negotiate | Gather ICE candidates for both RTP and RTCP candidates.  | |
| | value | require | Gather ICE candidates only for RTP and multiplex RTCP on the RTP candidates. | |
| [RTCSessionDescriptionInit](https://w3c.github.io/webrtc-pc/#dom-rtcsessiondescriptioninit) | dictionary | RTCSessionDescriptionInit | | |
| | value | type (of type RTCSdpType) | The type of this description. If not present, then setLocalDescription will infer the type based on the RTCPeerConnection's signaling state, whereas setRemoteDescription and the RTCSessionDescription constructor will throw a TypeError, because they require the argument. | |
| | value | sdp (of type DOMString) | The string representation of the SDP; if type is "rollback", this member is unused. | |
| [RTCSessionDescription](https://w3c.github.io/webrtc-pc/#dom-rtcsessiondescription) | interface | RTCSessionDescription | | |
| | constructor | constructor(RTCSessionDescriptionInit descriptionInitDict) | The RTCSessionDescription() constructor takes a dictionary argument, description, whose content is used to initialize the new RTCSessionDescription object. | |
| | attribute | type (of type RTCSdpType, readonly) | The type of this RTCSessionDescription. | |
| | attribute | sdp (of type DOMString, readonly) | The string representation of the SDP. | |
| | method | object toJSON() | Returns an object with the type and sdp of the description. | |
| [RTCSdpType](https://w3c.github.io/webrtc-pc/#dom-rtcsdptype) | enum | RTCSdpType | | |
| | value | offer | An RTCSdpType of offer indicates that a description MUST be treated as an SDPoffer. | |
| | value | pranswer | An RTCSdpType of pranswer indicates that a description MUST be treated as an SDP answer, but not a final answer.  | |
| | value | answer | An RTCSdpType of answer indicates that a description MUST be treated as an SDP final answer, and the offer-answer exchange MUST be considered complete.  | |
| [RTCIceCandidateInit](https://w3c.github.io/webrtc-pc/#dom-rtcicecandidateinit) | dictionary | RTCIceCandidateInit | | |
| | attribute | candidate of type DOMString, defaulting to "" | This carries the candidate-attribute as defined in section 15.1 of [ICE]. If this represents an end-of-candidates indication, candidate is an empty string. | |
| | attribute | sdpMid of type DOMString, nullable, defaulting to null | If not null, this contains the media stream "identification-tag" defined in [RFC5888] for the media component this candidate is associated with. | |
| | attribute | sdpMLineIndex of type unsigned short, nullable, defaulting to null | If not null, this indicates the index (starting at zero) of the media description in the SDP this candidate is associated with. | |
| | attribute | usernameFragment of type DOMString, nullable, defaulting to null | If not null, this carries the ufrag as defined in section 15.4 of [ICE]. | |
| [RTCIceCandidate](https://w3c.github.io/webrtc-pc/#rtcicecandidate-interface) | interface | RTCIceCandidate | | |
| | constructor |  constructor(optional RTCIceCandidateInit candidateInitDict = {}) | The RTCIceCandidate() constructor takes a dictionary argument, candidateInitDict, whose content is used to initialize the new RTCIceCandidate object. | |
| | attribute | candidate of type DOMString, readonly | This carries the candidate-attribute as defined in section 15.1 of [ICE]. | |
| | attribute | sdpMid of type DOMString, readonly, nullable | If not null, this contains the media stream "identification-tag" defined in [RFC5888] for the media component this candidate is associated with. | |
| | attribute | sdpMLineIndex of type unsigned short, readonly, nullable | If not null, this indicates the index (starting at zero) of the media description in the SDP this candidate is associated with. | |
| | method | RTCIceCandidateInit toJSON() | Returns the candidate, sdpMid, sdpMLineIndex and usernameFragment of the candidate. | |
| [RTCSignalingState](https://w3c.github.io/webrtc-pc/#dom-rtcsignalingstate) | enum | RTCSignalingState | | |
| | value | stable | There is no offer/answer exchange in progress. This is also the initial state, in which case the local and remote descriptions are empty. | |
| | value | have-local-offer| A local description, of type "offer", has been successfully applied. | |
| | value | have-remote-offer | A remote description, of type "offer", has been successfully applied. | |
| | value | have-local-pranswer | A remote description of type "offer" has been successfully applied and a local description of type "pranswer" has been successfully applied. | |
| | value | have-remote-pranswer | A local description of type "offer" has been successfully applied and a remote description of type "pranswer" has been successfully applied. | |
| | value | closed | The RTCPeerConnection has been closed; its [[IsClosed]] slot is true. | |
| [RTCRtpSender](https://w3c.github.io/webrtc-pc/#dom-rtcrtpsender) | interface | RTCRtpSender | | |
| | attribute | track (of type MediaStreamTrack, readonly, nullable) | The track attribute is the track that is associated with this RTCRtpSender object.  | |
| [RTCRtpTransceiver](https://w3c.github.io/webrtc-pc/#dom-rtcrtptransceiver) | interface | RTCRtpTransceiver | | |
| | attribute | mid (of type DOMString, readonly, nullable) | The mid attribute is the mid negotatiated and present in the local and remote descriptions as defined in [JSEP] (section 5.2.1. and section 5.3.1.). | |
| [MediaStream](https://w3c.github.io/mediacapture-main/#mediastream) | interface | MediaStream | | Gated by `STARFISH_ENABLE_WEBAUDIO`. `clone()`, `active` and the track events are not implemented. |
| | constructor | constructor (); constructor (MediaStream stream); constructor (sequence<MediaStreamTrack> tracks) | Creates a stream, optionally with the tracks of another stream or of a list. | |
| | attribute | id (of type DOMString, readonly) | A UUID generated for the stream. | |
| | method | sequence<MediaStreamTrack> getAudioTracks() | Returns the audio tracks in this stream. | |
| | method | sequence<MediaStreamTrack> getVideoTracks() | Returns a sequence of MediaStreamTrack objects representing the video tracks in this stream. | |
| | method | sequence<MediaStreamTrack> getTracks() | Returns a sequence of MediaStreamTrack objects representing all the tracks in this stream. | |
| | method | MediaStreamTrack? getTrackById(DOMString trackId) | Returns the track with the given id, or null. | |
| | method | void addTrack(MediaStreamTrack track) | Adds the given MediaStreamTrack to this MediaStream. | |
| | method | void removeTrack(MediaStreamTrack track) | Removes the given MediaStreamTrack from this MediaStream. | |
| [MediaStreamTrack](https://w3c.github.io/mediacapture-main/#mediastreamtrack) | interface | MediaStreamTrack | | Gated by `STARFISH_ENABLE_WEBAUDIO`. Tracks come from `MediaStreamAudioDestinationNode`, `HTMLCanvasElement.captureStream()` and, with `WEBRTC=1`, WebRTC. `muted`, `clone()`, constraints and the track events are not implemented. |
| | attribute | id, label (of type DOMString, readonly); enabled (of type boolean); readyState (of type MediaStreamTrackState, readonly) | `id` is a generated UUID and `label` is empty. A disabled or ended track renders silence. | |
| | method | void stop() | Ends the track. | |
| [CanvasCaptureMediaStreamTrack](https://w3c.github.io/mediacapture-fromelement/#the-canvascapturemediastreamtrack) | interface | CanvasCaptureMediaStreamTrack : MediaStreamTrack | `canvas`, `requestFrame()`. | Needs `STARFISH_ENABLE_WEBAUDIO` and `STARFISH_ENABLE_CANVAS`. Captures no frames: nothing in the engine consumes a canvas video track, so `requestFrame()` does nothing. |
| | attribute | kind of type DOMString, readonly | The kind attribute MUST return the string "audio" if this object represents an audio track or "video" if this object represents a video track. | |
| [RTCRtpReceiver](https://w3c.github.io/webrtc-pc/#dom-rtcrtpreceiver) | interface | RTCRtpReceiver | | |
| | attribute | track (of type MediaStreamTrack, readonly) | The track that is associated with this RTCRtpReceiver object. | |
| [RTCDtlsTransport](https://w3c.github.io/webrtc-pc/#dom-rtcdtlstransport) | interface | RTCDtlsTransport | | |
| | attribute | RTCSctpTransport? transport (readonly) | The SCTP transport using this DTLS transport, if any. | |
| [RTCSctpTransport](https://w3c.github.io/webrtc-pc/#dom-rtcsctptransport) | interface | RTCSctpTransport | | |
| | attribute | RTCDtlsTransport transport (readonly) | The underlying RTCDtlsTransport. | |
| | attribute | RTCSctpTransportState state (readonly) | The current state of the SCTP transport. | |
| | attribute | unrestricted double maxMessageSize (readonly) | The maximum message size this transport can send. | |
| [RTCStatsReport](https://w3c.github.io/webrtc-pc/#dom-rtcstatsreport) | interface | RTCStatsReport | A maplike report of RTCStats objects keyed by DOMString id. | |
| [RTCPeerConnectionIceEvent](https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnectioniceevent) | interface | RTCPeerConnectionIceEvent | | |
| | attribute | RTCIceCandidate? candidate (readonly) | The candidate associated with the event, or null. | |
| [RTCPeerConnectionIceErrorEvent](https://w3c.github.io/webrtc-pc/#dom-rtcpeerconnectioniceerrorevent) | interface | RTCPeerConnectionIceErrorEvent | | |
| | attribute | DOMString hostCandidate (readonly) | The local IP address and port used for the candidate. | |
| | attribute | DOMString url (readonly) | The URL of the STUN/TURN server. | |
| [RTCTrackEvent](https://w3c.github.io/webrtc-pc/#dom-rtctrackevent) | interface | RTCTrackEvent | Fired when a new RTCRtpReceiver is added. | |
| | attribute | RTCRtpReceiver receiver (readonly) | The receiver associated with the event. | |
| | attribute | MediaStreamTrack track (readonly) | The track associated with the event. | |
| | attribute | RTCRtpTransceiver transceiver (readonly) | The transceiver associated with the event. | |
| [RTCError](https://w3c.github.io/webrtc-pc/#dom-rtcerror) | interface | RTCError | A DOMException named "OperationError" that carries WebRTC error details. | |
| | constructor | constructor(RTCErrorInit init, optional DOMString message = "") | Creates an RTCError with init.errorDetail and message. | |
| | attribute | RTCErrorDetailType errorDetail (readonly) | The WebRTC-specific error code. | |

## WebAudio
The following describes WebAudio APIs supported by lightweight web engine. Please, see [WebAudio Spec](https://webaudio.github.io/web-audio-api/) for more information.
The WebAudio support is in an early stage.

`decodeAudioData()` accepts RIFF/WAVE PCM (8/16/24/32-bit), IEEE float
(32/64-bit), and WAVE_FORMAT_EXTENSIBLE variants of those formats on all
WebAudio builds. Linux builds with `USE_FFMPEG_MEDIA_PLAYER=1` additionally
decode compressed audio from memory with FFmpeg and resample it to the
context's sample rate. Only these codecs are accepted: AAC, ALAC, MP3, FLAC,
Vorbis, Opus, a set of `pcm_*` variants, `adpcm_ms`, and `adpcm_ima_wav`.
Non-audio tracks are skipped; MP4 and Matroska inputs with more than 16
tracks are rejected.
The compressed decoder accepts AAC, FLAC, Matroska/WebM, MP4/MOV, MP3,
Ogg, and WAVE containers. Playlists and secondary file or network access
from demuxers are rejected; decoding is confined to the supplied bytes.
Container parsing is native and confined to the supplied buffer, with no
libavformat fallback. MP3 handles MPEG-1/2/2.5 CBR/VBR frames, ID3/APE tags,
small encoder preambles, Xing/LAME gapless trimming and VBRI metadata frames.
Ogg selects an audio stream from multiplexed audio/video or multiple-audio
files; chained streams reset the codec at each boundary. Vorbis, Opus and
FLAC are supported, including large comment metadata scanned without copying.
MP4/MOV reads regular/compact sample sizes, 32/64-bit chunk offsets, multiple
sample descriptions and fragmented MP4 runs. Empty edits and ordered audio
edit ranges are supported. QuickTime v2 PCM and ALAC are also accepted.
WAVE parsing includes RF64/BW64, big-endian RIFX and MP3-in-WAVE.
Matroska/WebM reads audio blocks with Xiph, fixed and EBML lacing, CodecDelay
and positive discard padding. Ogg Vorbis/Opus also handle a nonzero initial
granule origin.
Codec decoding and codec-level frame parsing use FFmpeg's libavcodec and
libavutil. On Tizen, Starfish converts compressed PCM to planar float,
mixes channels and resamples with a windowed-sinc filter. FFmpeg media player
builds on Linux and Windows use libswresample for those steps.
The bounded native readers intentionally reject unsupported layouts instead
of invoking a general-purpose container backend: free-format MP3 (also
unsupported by the FFmpeg MP3 codec), backward/repeated MP4 edit ranges,
non-unit edit playback rates and encrypted tracks. Ogg audio packets and
codec headers are limited to 1 MiB (comments are skipped with bounded memory),
Ogg chains to 16, and fragmented MP4 runs to 4096 per fragment.
Codec packet copies and unframed codec-parser buffering are limited to 16 MiB.
The compressed codecs available on Tizen depend on the device's FFmpeg build.
Other Linux builds reject compressed formats.
WAV data uses linear interpolation when resampling. Compressed decoding writes its
output PCM in place, without a second copy, and shares the `AudioBuffer`
limit below (for example, about 5.8 minutes of 48 kHz stereo).
`decodeAudioData()` detaches the input `ArrayBuffer` and decodes directly
from its detached storage without copying it.
`AudioBuffer` allocation is limited to 128 MiB to preserve the low-memory
profile. Every node type listed below renders in both `OfflineAudioContext`
and real-time `AudioContext` graphs, including fan-in mixing, channel
up/down-mixing, scheduled start/stop, and `AudioParam` automation (all seven
scheduling methods, a-rate and k-rate, plus modulation from connected node
outputs). `OfflineAudioContext` additionally supports suspension at
render-quantum boundaries. It follows the Web Audio 1.0 constructor shape:
`OfflineAudioContextOptions.length` is required, and undefined-length
rendering through `startRendering(chunkSize)` is not implemented.
`suspend()`, `resume()` and `close()` settle their promises in a queued task
after the state change, then fire `statechange` in a separate task; offline
completion resolves `startRendering()` before firing `complete`.
Real-time `AudioContext` sends stereo PCM to PulseAudio on Linux when its
Simple API is available, and to `audio_out` (as a media stream) on Tizen;
otherwise it advances its clock with silent output.
Real-time rendering runs on a native per-context thread (on the main
thread, from a timer, once the context holds an AudioWorkletNode), with a separate
blocking writer thread. The audio server connection is opened on
that writer thread, so the main thread does not block on it. At most 8
output connections are open at once; further output devices fall back to
silent output. Rendered quanta pass through an 8-slot queue and are dropped
only when it is full. Node and AudioParam connections use a
bounded native command queue, applied before rendering or synchronous graph
controls. Connection validation remains synchronous. Other graph updates and
render quanta share a per-context mutex; expensive controls and queue
saturation can still delay rendering or the control thread.
This is not a lock-free real-time implementation. Completion events remain
on the main event loop, as does chunked offline rendering; a real-time
context polls for source completion only while a started source is pending.
Suspend, close, and document teardown join the render thread but not the
writer thread.
AudioBufferSourceNode acquires immutable PCM on `start()` (or when its buffer
is assigned after `start()`), detaching old channel views and copying only
when script next modifies the AudioBuffer.
`MediaElementAudioSourceNode` rejects a second source for the same media
element. On Tizen, `<audio>` keeps playing through the platform player and
its audio is not routed into the graph. On Linux builds without the FFmpeg
player, an `<audio src>` resource
is decoded off the main thread and its PCM is routed into the Web Audio
graph; the element's volume, mute, rate, seeking, and loop state continue to
apply. Creation of the source suppresses the element's direct audio output.
Encoded resources larger than 32 MiB are rejected early from `Content-Length`
(as a media error) and again after download; the response body is moved to
the decoder, not copied.
Decoded PCM is capped at 32 MiB (8M float samples) per element. The graph
receives silence for opaque cross-origin and redirected resources because the
media loader does not yet provide a trustworthy final CORS label. This also means
that, with that player, a CORS-approved cross-origin resource or a same-origin
redirect remains silent in the graph. With the Linux FFmpeg player, the decoded audio of
`<audio>` and `<video>` elements also feeds this node when the media data is
CORS-same-origin (the rule video texture uploads follow: a container that
opens no other resource, from `data:` or `blob:` sources, MediaSource
included, from network media requested same-origin and never redirected,
or `crossorigin` media that passes the engine's CORS check — see Video
texture sources — whose failure silences the graph while the element keeps
playing):
every decoded frame reaches the graph once and in order, resampled linearly
when the media and context rates differ; a graph that falls more than 0.15 s
behind the element skips ahead to catch up. File and URL media fire `ended`
once the graph has rendered the last frame, or, when the graph is not
rendering the node (a suspended context, a node feeding nothing, a silenced
cross-origin resource), when unrouted media would; a graph that stops
rendering the node during playback can delay `ended` by up to about 0.2 s.
The `<audio>` resource-selection path does not yet select the MSE player.
Streaming PCM storage is allocated only when a source is attached and holds
only the audio not yet rendered (about 0.25 s for file and URL media, 0.45 s
for MediaSource); past 0.75 s (for longer codec frames such as large FLAC
blocks, the decode lead — 0.15 s for file and URL media, 0.4 s for
MediaSource — plus twice the incoming frame), 1 MiB or 512 chunks per element
the oldest audio is dropped.
Volume, mute, pause and seeking apply to this path; FFmpeg player
playback-rate changes are not yet applied to this path.
Attaching during playback can initially produce silence until the existing
decode-lookahead window passes (400 ms by default); previously delivered
device samples are not copied back into the graph.
Tizen media-player PCM routes are not yet connected to this node.

`MediaStreamAudioDestinationNode` renders into the audio track of its
`stream`; `MediaStreamAudioSourceNode` and `MediaStreamTrackAudioSourceNode`
play such a track back, in the same or another `AudioContext` (resampled
linearly when the rates differ). The track buffers 4096 frames, so a
reader that falls further behind skips to the newest audio, and a render
quantum above 4096 frames (`renderSizeHint`) is not carried: the source node
renders silence. A source node that catches up with its track, as when the
producing context is suspended or closed, renders silence until audio
arrives again, then resumes where it stopped: the stall adds to the delay
between the two contexts, up to the 4096 frames before the skip (85 ms at
48 kHz). A WebRTC track (`WEBRTC=1`) or a
canvas track has no audio for these nodes; a source node made from one
renders silence.

> **Build flag:** WebAudio is gated by `STARFISH_ENABLE_WEBAUDIO` (default on for `CMAKE_SYSTEM_PROCESSOR=x86_64` except the Tizen flutter port and the Tizen x86_64 emulator, and for Windows with the FFmpeg multimedia backend; also implicitly enabled when `WEBRTC=1`). Without it, `AudioContext`/`BaseAudioContext`/`AudioBuffer*`/`AudioNode` globals are not exposed. See [Build-Conditional Surface](#build-conditional-surface).

| Interface | Type | Name | Description | Note |
|-----------|------|------|-------------|------|
| [BaseAudioContext](https://webaudio.github.io/web-audio-api/#BaseAudioContext) | interface | BaseAudioContext | | |
| | callback | DecodeErrorCallback = void (DOMException error); | | |
| | callback | DecodeSuccessCallback = void (AudioBuffer decodedData); | | |
| | attribute | readonly AudioDestinationNode destination | An AudioDestinationNode with a single input representing the final destination for all audio. | |
| | attribute | readonly float sampleRate | The context's sample rate in hertz. | |
| | attribute | readonly double currentTime | Time advanced by completed render quanta. | Real-time contexts use PulseAudio on Linux or a silent fallback. |
| | attribute | readonly AudioListener listener | The context's spatial-audio listener. | Same object for the lifetime of the context. |
| | attribute | readonly attribute AudioContextState state | Describes the current state of the AudioContext. | |
| | attribute | readonly unsigned long renderQuantumSize | The context's render quantum size in frames. | 128 unless the context was created with a numeric `renderSizeHint`. |
| | attribute | readonly AudioWorklet audioWorklet | The context's AudioWorklet. | Only with `AUDIO_WORKLET=1`. Created on first access; `[SecureContext]` is not enforced. |
| | attribute | attribute EventHandler onstatechange; | A property used to set the EventHandler for an event that is dispatched to BaseAudioContext when the state of the AudioContext has changed (i.e. when the corresponding promise would have resolved). | |
| | method | AudioBufferSourceNode createBufferSource(); | Factory method for a AudioBufferSourceNode. | |
| | method | ChannelMergerNode createChannelMerger(optional unsigned long numberOfInputs = 6); ChannelSplitterNode createChannelSplitter(optional unsigned long numberOfOutputs = 6); | Factory methods for channel routing. | |
| | method | ConstantSourceNode createConstantSource(); | Factory method for a ConstantSourceNode. | |
| | method | OscillatorNode createOscillator(); | Factory method for an oscillator source. | |
| | method | PeriodicWave createPeriodicWave(sequence&lt;float&gt; real, sequence&lt;float&gt; imag, optional PeriodicWaveConstraints constraints); | Factory method for a custom oscillator waveform. | |
| | method | DelayNode createDelay(optional double maxDelayTime = 1.0); | Factory method for a delay line. | |
| | method | IIRFilterNode createIIRFilter(sequence&lt;double&gt; feedforward, sequence&lt;double&gt; feedback); | Factory method for a fixed-coefficient IIR filter. | |
| | method | BiquadFilterNode createBiquadFilter(); | Factory method for a second-order filter. | |
| | method | WaveShaperNode createWaveShaper(); | Factory method for a nonlinear shaping node. | |
| | method | AnalyserNode createAnalyser(); | Factory method for time- and frequency-domain analysis. | |
| | method | ScriptProcessorNode createScriptProcessor(optional unsigned long bufferSize = 0, optional unsigned long numberOfInputChannels = 2, optional unsigned long numberOfOutputChannels = 2); | Factory method for a ScriptProcessorNode (deprecated in the spec). | bufferSize 0 selects 1024, or the next power of two at least the render quantum size (up to 16384). IndexSizeError for other sizes than 256–16384 powers of two, channel counts above 32, or both counts 0. |
| | method | DynamicsCompressorNode createDynamicsCompressor(); | Factory method for dynamics compression. | |
| | method | GainNode createGain(); | Factory method for a GainNode. | |
| | method | StereoPannerNode createStereoPanner(); | Factory method for a StereoPannerNode. | |
| | method | PannerNode createPanner(); | Factory method for a spatial panner. | |
| | method | ConvolverNode createConvolver(); | Factory method for an impulse-response convolver. | |
| | method | AudioBuffer createBuffer(unsigned long numberOfChannels, unsigned long length, float sampleRate); | Creates a zero-filled PCM buffer. | |
| | method | Promise<AudioBuffer> decodeAudioData (ArrayBuffer audioData, optional DecodeSuccessCallback? successCallback, optional DecodeErrorCallback? errorCallback); | Asynchronously decodes the audio file data contained in the ArrayBuffer. | |
| [AudioListener](https://webaudio.github.io/web-audio-api/#AudioListener) | interface | AudioListener | Nine position and orientation AudioParams, plus setPosition() and setOrientation(). | Allocated only on first access or PannerNode creation. |
| [AudioContext](https://webaudio.github.io/web-audio-api/#AudioContext) | interface | AudioContext | | |
| | constructor | constructor (optional AudioContextOptions contextOptions = {}); | | |
| | attribute | readonly double baseLatency; | Estimated graph-to-host processing latency in seconds. | 2 × renderQuantumSize / sampleRate: one quantum of rendering plus the bounded output handoff. |
| | attribute | readonly double outputLatency; | Estimated host-to-device output delay in seconds. | Measured from PulseAudio's queued latency on Linux; zero before measurement or with null output. |
| | attribute | attribute EventHandler onerror; | Event handler for the error event, fired when the audio output device fails. | Fired only for a constructor `sinkId` that names no output device. Without a working output device the context renders on a silent clock instead of failing, and device loss is not reported. |
| | attribute | readonly (DOMString or AudioSinkInfo) sinkId; attribute EventHandler onsinkchange; | The output device identifier (`""` for the default device), or an `AudioSinkInfo` (`type` `"none"`) for a context that renders without a device. | `[SecureContext]` is not enforced. |
| | method | Promise<void> setSinkId((DOMString or AudioSinkOptions) sinkId); | Changes the output device, or renders without one for `{type: "none"}`. | Accepts `""` and the identifiers `enumerateDevices()` lists; every identifier renders to the host's default device. A running context reports `suspended`, `sinkchange`, then `running`; `currentTime` and the output timestamp keep advancing. |
| | method | AudioTimestamp getOutputTimestamp(); | Returns the estimated device playback position in context and Performance time coordinates. | Zero until the first quantum is rendered. With a working output device the position is measured on Linux PulseAudio only (zero until its first measurement; always zero on Tizen, whose audio_io reports no latency). Without a working device (no audio server, or past the 8-connection limit) it reports the render clock: the last rendered quantum's first frame and when it was rendered. |
| | method | Promise<void> close (); | Closes the AudioContext, releasing the system resources being used. | |
| | method | Promise<void> suspend (); Promise<void> resume (); | Pauses and resumes real-time graph rendering. | PulseAudio on Linux or silent fallback. No autoplay policy: a new context is always allowed to start. |
| | method | MediaElementAudioSourceNode createMediaElementSource(HTMLMediaElement mediaElement); | Factory method for a MediaElementAudioSourceNode. | |
| | method | MediaStreamAudioSourceNode createMediaStreamSource(MediaStream mediaStream); MediaStreamTrackAudioSourceNode createMediaStreamTrackSource(MediaStreamTrack mediaStreamTrack); MediaStreamAudioDestinationNode createMediaStreamDestination(); | Factory methods for the MediaStream nodes. | |
| | attribute | [SameObject] readonly AudioPlaybackStats playbackStats; | Underrun and latency statistics of the context's playback. | Allocated on first access. |
| [AudioPlaybackStats](https://webaudio.github.io/web-audio-api/#AudioPlaybackStats) | interface | AudioPlaybackStats | `underrunDuration`, `underrunEvents`, `totalDuration`, `averageLatency`, `minimumLatency`, `maximumLatency`, `resetLatency()`, `toJSON()`. | Updated at most once per second, on access, while the context runs and the document is visible; a read keeps the values until the next microtask checkpoint. Underruns are the time rendering fell more than 16 quanta behind and skipped; device-level underruns are not reported. Latency is `baseLatency` + `outputLatency`. `[SecureContext]` is not enforced. |
| [AudioContextOptions](https://webaudio.github.io/web-audio-api/#dictdef-audiocontextoptions) | dictionary | AudioContextOptions | Constructor options. | |
| [AudioTimestamp](https://webaudio.github.io/web-audio-api/#dictdef-audiotimestamp) | dictionary | AudioTimestamp | `contextTime` and `performanceTime` for the estimated output position. | |
| | attribute | (AudioContextLatencyCategory or double) latencyHint = "interactive"; | Advisory latency category or seconds. | Output buffering does not vary with the hint. |
| | attribute | float sampleRate; | Requested context sample rate in hertz. | Valid range: 3000–768000. |
| | attribute | (AudioContextRenderSizeCategory or unsigned long) renderSizeHint = "default"; | Requested render quantum size in frames. | `"default"` and `"hardware"` give 128 frames. A number is used exactly; outside 1 to floor(6 × sampleRate) throws NotSupportedError. With a numeric hint other than 128, every node allocates its buffers at creation: about 4 bytes × renderQuantumSize × (input channels + output channels), plus 4 bytes × renderQuantumSize per AudioParam with a connected input; a DelayNode needs 8 bytes × renderQuantumSize more when the quantum exceeds 128 frames, and its delay line (allocated on audible input) is renderQuantumSize − 128 frames per channel longer than at the default quantum (shorter below 128). For example a 32-input ChannelMergerNode at 4,608,000 frames needs about 1.2 GB. When such a buffer cannot be allocated, node creation (factories and constructors), `channelCount`/`channelCountMode`/`channelInterpretation`, `ConvolverNode.buffer` and the context constructors throw NotSupportedError and `startRendering()` rejects with it. A failed change of `channelCount`, `channelCountMode`, `channelInterpretation` or `ConvolverNode.buffer` keeps the attribute's value, but the change may have resized some of the buses it reaches, so the context renders silence from then on; so does a failure while rendering or applying a connection. ConvolverNode keeps 128-frame FFT partitions: quanta that are not a multiple of 128 add 128 frames of latency to it, and a change of its input or output channel count then drops up to 128 frames (silence). Real-time contexts queue output in 128-frame chunks, at least two quanta deep; quanta below 128 frames are rendered in batches per wake-up, and a large quantum is rendered in one piece under the graph lock, so script calls that touch the graph (creating or connecting nodes, AudioParam setters) can wait for up to one quantum's render time. |
| | attribute | (DOMString or AudioSinkOptions) sinkId; | The initial sink, as for `setSinkId()`. | An unknown identifier does not throw: the context keeps the default device and fires `error` (as Chrome does). |
| [AudioContextRenderSizeCategory](https://webaudio.github.io/web-audio-api/#enumdef-audiocontextrendersizecategory) | enum | AudioContextRenderSizeCategory | `"default"`, `"hardware"` | |
| [AudioContextLatencyCategory](https://webaudio.github.io/web-audio-api/#enumdef-audiocontextlatencycategory) | enum | AudioContextLatencyCategory | `"balanced"`, `"interactive"`, `"playback"` | |
| [OfflineAudioContext](https://webaudio.github.io/web-audio-api/#OfflineAudioContext) | interface | OfflineAudioContext | Renders a connected graph into an AudioBuffer. | Fixed-length rendering only. |
| | constructor | constructor(OfflineAudioContextOptions contextOptions); | Creates an offline context from an options object. | A missing `length` or `sampleRate` throws TypeError. |
| | constructor | constructor(unsigned long numberOfChannels, unsigned long length, float sampleRate); | Creates a fixed-length offline context. | |
| | attribute | readonly unsigned long length; | Number of output sample frames. | |
| | attribute | EventHandler oncomplete; | Receives the rendered buffer after rendering finishes. | |
| | method | Promise<AudioBuffer> startRendering(); | Starts offline rendering once and resolves with the output buffer. | |
| | method | Promise<void> suspend(double suspendTime); | Suspends rendering at the next requested render-quantum boundary. | Fixed-length contexts only. |
| | method | Promise<void> resume(); | Resumes a suspended offline render. | Rendering must have started. |
| [OfflineAudioContextOptions](https://www.w3.org/TR/webaudio-1.0/#dictdef-offlineaudiocontextoptions) | dictionary | OfflineAudioContextOptions | Constructor options. | Web Audio 1.0 shape plus `renderSizeHint` from the editor's draft. |
| | attribute | (AudioContextRenderSizeCategory or unsigned long) renderSizeHint = "default"; | Requested render quantum size. | Same rules as AudioContextOptions; `"hardware"` also gives 128. |
| | attribute | unsigned long numberOfChannels = 1; | Output channels. | |
| | attribute | required unsigned long length; | Render length in frames. | The editor's draft `unsigned long? length = null` (undefined-length rendering) is not implemented; 0 throws NotSupportedError. |
| | attribute | required float sampleRate; | Render sample rate. | |
| [OfflineAudioCompletionEventInit](https://webaudio.github.io/web-audio-api/#dictdef-offlineaudiocompletioneventinit) | dictionary | OfflineAudioCompletionEventInit | Contains the rendered buffer. | |
| | attribute | AudioBuffer renderedBuffer; | Required rendered buffer. | |
| [OfflineAudioCompletionEvent](https://webaudio.github.io/web-audio-api/#OfflineAudioCompletionEvent) | interface | OfflineAudioCompletionEvent | Legacy completion event. | |
| | constructor | constructor(DOMString type, OfflineAudioCompletionEventInit eventInitDict); | Creates a completion event. | |
| | attribute | readonly AudioBuffer renderedBuffer; | The rendered PCM buffer. | |
| [AudioBufferOptions](https://webaudio.github.io/web-audio-api/#dictdef-audiobufferoptions) | dictionary | AudioBufferOptions | | |
| | attribute | unsigned long numberOfChannels = 1; | The number of channels for the buffer.  | |
| | attribute | required unsigned long length; | The length in sample frames of the buffer. | |
| | attribute | required float sampleRate; | The sample rate in Hz for the buffer. | |
| [AudioBuffer](https://webaudio.github.io/web-audio-api/#AudioBuffer) | interface | AudioBuffer | | |
| | constructor | constructor (AudioBufferOptions options); | | |
| | attribute | readonly attribute float sampleRate; | The sample-rate for the PCM audio data in samples per second. | |
| | attribute | readonly attribute unsigned long length; | Length of the PCM audio data in sample-frames.  | |
| | attribute | readonly attribute double duration; | Duration of the PCM audio data in seconds. | |
| | attribute | readonly attribute unsigned long numberOfChannels; | The number of discrete audio channels. | |
| | method | Float32Array getChannelData(unsigned long channel); | Accesses a channel's PCM samples. | After a node acquires the contents, the PCM is copied only if a node still shares it. |
| | method | void copyFromChannel(Float32Array destination, unsigned long channelNumber, optional unsigned long bufferOffset = 0); | Copies channel samples into an array. | |
| | method | void copyToChannel(Float32Array source, unsigned long channelNumber, optional unsigned long bufferOffset = 0); | Copies array samples into a channel. | |
| [ChannelCountMode](https://webaudio.github.io/web-audio-api/#enumdef-channelcountmode) | enum | ChannelCountMode | | |
| | value | "max" | computedNumberOfChannels is the maximum of the number of channels of all connections to an input. | |
| | value | "clamped-max" | computedNumberOfChannels is determined as for "max" and then clamped to a maximum value of the given channelCount. | |
| | value | "explicit" | computedNumberOfChannels is the exact value as specified by the channelCount. | |
| [ChannelInterpretation](https://webaudio.github.io/web-audio-api/#enumdef-channelinterpretation) | enum | ChannelInterpretation | | |
| | value | "speakers" | use up-mix equations or down-mix equations. | |
| | value | "discrete" | Up-mix by filling channels until they run out then zero out remaining channels. | |
| [AudioNodeOptions](https://webaudio.github.io/web-audio-api/#dictdef-audionodeoptions) | dictionary | AudioNodeOptions | Common channel configuration options. | Applied by every node constructor whose options dictionary inherits it. |
| | attribute | unsigned long channelCount; | Requested channel count. | |
| | attribute | ChannelCountMode channelCountMode; | Requested count mode. | |
| | attribute | ChannelInterpretation channelInterpretation; | Requested channel interpretation. | |
| [AudioNode](https://webaudio.github.io/web-audio-api/#audionode) | interface | AudioNode | | |
| | attribute | readonly BaseAudioContext context;| The BaseAudioContext which owns this AudioNode. | |
| | attribute | readonly unsigned long numberOfInputs; readonly unsigned long numberOfOutputs; | Input and output counts. | |
| | attribute | unsigned long channelCount; ChannelCountMode channelCountMode; ChannelInterpretation channelInterpretation; | Channel up/down-mixing configuration. | Per-node constraints from the spec throw on invalid values. |
| | method | AudioNode connect (AudioNode destinationNode, optional unsigned long output = 0, optional unsigned long input = 0); void connect(AudioParam destinationParam, optional unsigned long output = 0); | Connects an output to a node input or a parameter. | Parameter inputs are down-mixed to mono. |
| | method | void disconnect(); void disconnect(unsigned long output); void disconnect(AudioNode destinationNode); void disconnect(AudioNode destinationNode, unsigned long output); void disconnect(AudioNode destinationNode, unsigned long output, unsigned long input); void disconnect(AudioParam destinationParam); void disconnect(AudioParam destinationParam, unsigned long output); | Removes outgoing node or parameter connections. | |
| [AutomationRate](https://webaudio.github.io/web-audio-api/#enumdef-automationrate) | enum | AutomationRate | "a-rate", "k-rate" | |
| [AudioParam](https://webaudio.github.io/web-audio-api/#AudioParam) | interface | AudioParam | Controls a node parameter. | Connected node outputs modulate rendered values. |
| | attribute | float value; | Current intrinsic parameter value at the latest render-quantum boundary. | Direct assignment updates it immediately. |
| | attribute | AutomationRate automationRate; | Audio-rate or quantum-rate evaluation. | Parameters the spec fixes to k-rate (DynamicsCompressorNode, AudioBufferSourceNode) reject "a-rate". |
| | attribute | readonly float defaultValue, minValue, maxValue; | Default and nominal range. | |
| | method | AudioParam setValueAtTime(float value, double startTime); | Schedules a value change. | |
| | method | AudioParam linearRampToValueAtTime(float value, double endTime); | Schedules a linear ramp. | |
| | method | AudioParam exponentialRampToValueAtTime(float value, double endTime); | Schedules an exponential ramp. | |
| | method | AudioParam setTargetAtTime(float target, double startTime, float timeConstant); | Schedules an exponential approach to a target. | |
| | method | AudioParam setValueCurveAtTime(sequence&lt;float&gt; values, double startTime, double duration); | Schedules an interpolated value curve. | |
| | method | AudioParam cancelScheduledValues(double cancelTime); AudioParam cancelAndHoldAtTime(double cancelTime); | Cancels future events or holds the computed value. | |
| [GainOptions](https://webaudio.github.io/web-audio-api/#dictdef-gainoptions) | dictionary | GainOptions | AudioNodeOptions plus initial gain. | |
| | attribute | float gain = 1.0; | Initial gain value. | |
| [GainNode](https://webaudio.github.io/web-audio-api/#GainNode) | interface | GainNode | Multiplies each input sample by gain. | |
| | constructor | constructor(BaseAudioContext context, optional GainOptions options); | Creates a gain node. | |
| | attribute | readonly AudioParam gain; | Gain parameter. | |
| [StereoPannerOptions](https://webaudio.github.io/web-audio-api/#dictdef-stereopanneroptions) | dictionary | StereoPannerOptions | AudioNodeOptions plus initial pan. | |
| | attribute | float pan = 0; | Initial stereo position. | |
| [StereoPannerNode](https://webaudio.github.io/web-audio-api/#StereoPannerNode) | interface | StereoPannerNode | Equal-power mono/stereo panning to stereo output. | |
| | constructor | constructor(BaseAudioContext context, optional StereoPannerOptions options); | Creates a stereo panner. | |
| | attribute | readonly AudioParam pan; | Pan parameter, nominally -1 to +1. | |
| [PanningModelType](https://webaudio.github.io/web-audio-api/#enumdef-panningmodeltype) | enum | PanningModelType | `equalpower`, `HRTF` | HRTF uses the equal-power renderer. |
| [DistanceModelType](https://webaudio.github.io/web-audio-api/#enumdef-distancemodeltype) | enum | DistanceModelType | `linear`, `inverse`, `exponential` | |
| [PannerOptions](https://webaudio.github.io/web-audio-api/#dictdef-panneroptions) | dictionary | PannerOptions | Spatial position, orientation, distance, cone, and channel options. | |
| [PannerNode](https://webaudio.github.io/web-audio-api/#PannerNode) | interface | PannerNode | Spatial equal-power panning with three distance models and a sound cone. | HRTF selection renders with equal-power instead of impulse-response convolution to avoid a large HRTF database. |
| | constructor | constructor(BaseAudioContext context, optional PannerOptions options); | Creates a spatial panner. | |
| [ConvolverOptions](https://webaudio.github.io/web-audio-api/#dictdef-convolveroptions) | dictionary | ConvolverOptions | AudioNodeOptions with nullable buffer and disableNormalization. | |
| [ConvolverNode](https://webaudio.github.io/web-audio-api/#ConvolverNode) | interface | ConvolverNode | Mono/stereo or true-stereo convolution with buffer and normalize attributes. | Impulse responses are limited to the shorter of five seconds or 131072 frames to bound FFT partition memory. |
| | constructor | constructor(BaseAudioContext context, optional ConvolverOptions options); | Creates a convolver. | |
| | attribute | AudioBuffer? buffer; boolean normalize; | Sets an acquired impulse response and its next-buffer normalization policy. | Buffer setting accepts 1, 2, or 4 channels at the context sample rate. |
| [ConstantSourceOptions](https://webaudio.github.io/web-audio-api/#dictdef-constantsourceoptions) | dictionary | ConstantSourceOptions | Initial offset. | Not an AudioNodeOptions (as in the ED): channel members are ignored. |
| | attribute | float offset = 1; | Initial output value. | |
| [ConstantSourceNode](https://webaudio.github.io/web-audio-api/#ConstantSourceNode) | interface | ConstantSourceNode | Scheduled constant-valued mono source. | |
| | constructor | constructor(BaseAudioContext context, optional ConstantSourceOptions options); | Creates a constant source. | |
| | attribute | readonly AudioParam offset; | Sample-accurate output value. | |
| [OscillatorType](https://webaudio.github.io/web-audio-api/#enumdef-oscillatortype) | enum | OscillatorType | `sine`, `square`, `sawtooth`, `triangle`, `custom` | Directly selecting `custom` throws; use `setPeriodicWave()`. |
| [OscillatorOptions](https://webaudio.github.io/web-audio-api/#dictdef-oscillatoroptions) | dictionary | OscillatorOptions | AudioNodeOptions plus initial `type`, `frequency`, `detune`, and `periodicWave`. | A wave overrides the type option. |
| [OscillatorNode](https://webaudio.github.io/web-audio-api/#OscillatorNode) | interface | OscillatorNode | Scheduled mono oscillator with a-rate frequency and detune. | Built-in and custom periodic waveforms. |
| | constructor | constructor(BaseAudioContext context, optional OscillatorOptions options); | Creates an oscillator. | |
| | attribute | OscillatorType type; readonly AudioParam frequency; readonly AudioParam detune; | Selects a basic waveform and its computed frequency. | `type = "custom"` throws InvalidStateError. |
| | method | void setPeriodicWave(PeriodicWave periodicWave); | Selects a custom waveform without resetting oscillator phase. | |
| [PeriodicWaveConstraints](https://webaudio.github.io/web-audio-api/#dictdef-periodicwaveconstraints) | dictionary | PeriodicWaveConstraints | `disableNormalization` defaults to false. | |
| [PeriodicWaveOptions](https://webaudio.github.io/web-audio-api/#dictdef-periodicwaveoptions) | dictionary | PeriodicWaveOptions | Optional real and imaginary Fourier coefficients. | At most 8192 coefficients. |
| [PeriodicWave](https://webaudio.github.io/web-audio-api/#PeriodicWave) | interface | PeriodicWave | Custom periodic waveform associated with a context. | |
| | constructor | constructor(BaseAudioContext context, optional PeriodicWaveOptions options); | Copies coefficient arrays and ignores their DC terms. | |
| [DelayOptions](https://webaudio.github.io/web-audio-api/#dictdef-delayoptions) | dictionary | DelayOptions | AudioNodeOptions plus `maxDelayTime` and initial `delayTime`. | |
| [DelayNode](https://webaudio.github.io/web-audio-api/#DelayNode) | interface | DelayNode | A-rate delay line with a sparse, lazily allocated history. | Feedback cycles and history remixing beyond mono/stereo are incomplete. |
| | constructor | constructor(BaseAudioContext context, optional DelayOptions options); | Accepts a maximum delay greater than 0 and less than 180 seconds. | |
| | attribute | readonly AudioParam delayTime; | Delay duration in seconds, nominally 0 through `maxDelayTime`. | |
| [IIRFilterOptions](https://webaudio.github.io/web-audio-api/#dictdef-iirfilteroptions) | dictionary | IIRFilterOptions | Required feedforward and feedback coefficient sequences. | 1–20 coefficients per sequence. |
| [IIRFilterNode](https://webaudio.github.io/web-audio-api/#IIRFilterNode) | interface | IIRFilterNode | Fixed-coefficient IIR filtering with per-channel state. | |
| | constructor | constructor(BaseAudioContext context, IIRFilterOptions options); | Creates a filter from its coefficients. | |
| | method | void getFrequencyResponse(Float32Array frequencyHz, Float32Array magResponse, Float32Array phaseResponse); | Computes the magnitude and phase response. | |
| [BiquadFilterType](https://webaudio.github.io/web-audio-api/#enumdef-biquadfiltertype) | enum | BiquadFilterType | `lowpass`, `highpass`, `bandpass`, `lowshelf`, `highshelf`, `peaking`, `notch`, `allpass` | |
| [BiquadFilterOptions](https://webaudio.github.io/web-audio-api/#dictdef-biquadfilteroptions) | dictionary | BiquadFilterOptions | AudioNodeOptions plus initial type, Q, detune, frequency, and gain. | |
| [BiquadFilterNode](https://webaudio.github.io/web-audio-api/#BiquadFilterNode) | interface | BiquadFilterNode | Eight second-order filter types with a-rate parameters. | |
| | constructor | constructor(BaseAudioContext context, optional BiquadFilterOptions options); | Creates a configurable biquad. | |
| | attribute | BiquadFilterType type; readonly AudioParam frequency; readonly AudioParam detune; readonly AudioParam Q; readonly AudioParam gain; | Filter type and parameters. | |
| | method | void getFrequencyResponse(Float32Array frequencyHz, Float32Array magResponse, Float32Array phaseResponse); | Computes the current magnitude and phase response. | |
| [OverSampleType](https://webaudio.github.io/web-audio-api/#enumdef-oversampletype) | enum | OverSampleType | `none`, `2x`, `4x` | |
| [WaveShaperOptions](https://webaudio.github.io/web-audio-api/#dictdef-waveshaperoptions) | dictionary | WaveShaperOptions | AudioNodeOptions plus optional curve and oversampling mode. | |
| [WaveShaperNode](https://webaudio.github.io/web-audio-api/#WaveShaperNode) | interface | WaveShaperNode | Linear curve interpolation with optional 2x/4x resampling. | Lightweight linear/box resampling filters. |
| | constructor | constructor(BaseAudioContext context, optional WaveShaperOptions options); | Creates a wave shaper. | |
| | attribute | Float32Array? curve; OverSampleType oversample; | Shaping curve and oversampling mode. | A non-null curve may be assigned only once. |
| [AnalyserOptions](https://webaudio.github.io/web-audio-api/#dictdef-analyseroptions) | dictionary | AnalyserOptions | AudioNodeOptions plus FFT size, dB bounds, and smoothing. | |
| [AnalyserNode](https://webaudio.github.io/web-audio-api/#AnalyserNode) | interface | AnalyserNode | Pass-through audio node with time-domain and FFT analysis. | The 32768-frame history and FFT scratch buffers are allocated lazily. |
| | constructor | constructor(BaseAudioContext context, optional AnalyserOptions options); | Creates an analyser. | |
| | attribute | unsigned long fftSize; readonly unsigned long frequencyBinCount; double minDecibels; double maxDecibels; double smoothingTimeConstant; | Analysis size and scaling controls. | |
| | method | void getFloatFrequencyData(Float32Array array); void getByteFrequencyData(Uint8Array array); void getFloatTimeDomainData(Float32Array array); void getByteTimeDomainData(Uint8Array array); | Reads the most recent analysis data. | |
| [ScriptProcessorNode](https://webaudio.github.io/web-audio-api/#ScriptProcessorNode) | interface | ScriptProcessorNode | Runs script on bufferSize-frame blocks through `audioprocess` events. | Output lags input by 2 × bufferSize frames (double buffering). The events run on the main thread: an offline context waits for each one; a real-time context fires them from an 8 ms main-thread timer, so buffers below 512 frames, or long-running handlers, can drop blocks (silence). Native buffers (2 × input channels × bufferSize floats) are allocated on the first rendered quantum with a connection; the event's AudioBuffers on the first event, then reused. A node stays alive while it has an `audioprocess` listener or a connection, and keeps a running real-time context's timer armed while registered, even when disconnected. A node found with neither at a dispatch is dropped for good: connecting it and calling `addEventListener()` later brings no events back (setting `onaudioprocess` does). A connection to an AudioParam only does not count as a connection. With a render quantum of 2 × bufferSize or more (`renderSizeHint`), blocks whose event has not run before the next block in the same slot completes are dropped (silence), also in an `OfflineAudioContext`. |
| | attribute | attribute EventHandler onaudioprocess; readonly long bufferSize; | Event handler and block size. | channelCount (numberOfInputChannels) and channelCountMode ("explicit") cannot change: NotSupportedError. |
| [AudioProcessingEvent](https://webaudio.github.io/web-audio-api/#AudioProcessingEvent) | interface | AudioProcessingEvent | Carries one block's input, the buffer to fill, and when it plays. | `inputBuffer` is one reused buffer; `outputBuffer` alternates between two and is acquired when dispatch completes. |
| | constructor | constructor(DOMString type, AudioProcessingEventInit eventInitDict); | Creates an event. | |
| | attribute | readonly double playbackTime; readonly AudioBuffer inputBuffer; readonly AudioBuffer outputBuffer; | | |
| [AudioProcessingEventInit](https://webaudio.github.io/web-audio-api/#dictdef-audioprocessingeventinit) | dictionary | AudioProcessingEventInit | Required playbackTime, inputBuffer and outputBuffer. | |
| [DynamicsCompressorOptions](https://webaudio.github.io/web-audio-api/#dictdef-dynamicscompressoroptions) | dictionary | DynamicsCompressorOptions | AudioNodeOptions plus initial threshold, knee, ratio, attack, and release. | |
| [DynamicsCompressorNode](https://webaudio.github.io/web-audio-api/#DynamicsCompressorNode) | interface | DynamicsCompressorNode | Fixed-lookahead compression with k-rate parameters and reduction metering. | Lightweight quadratic knee and one-pole envelope. |
| | constructor | constructor(BaseAudioContext context, optional DynamicsCompressorOptions options); | Creates a compressor. | |
| | attribute | readonly AudioParam threshold; readonly AudioParam knee; readonly AudioParam ratio; readonly float reduction; readonly AudioParam attack; readonly AudioParam release; | Compression controls and metering. | |
| [ChannelMergerNode](https://webaudio.github.io/web-audio-api/#ChannelMergerNode) | interface | ChannelMergerNode | Down-mixes each input to mono and assembles channels in input order. | The output has numberOfInputs channels while an input is non-silent; with `AUDIO_WORKLET=1`, while an input is actively processing (as the ED says), otherwise one channel of silence. |
| | constructor | constructor(BaseAudioContext context, optional ChannelMergerOptions options); | Accepts 1–32 inputs. | |
| [ChannelMergerOptions](https://webaudio.github.io/web-audio-api/#dictdef-channelmergeroptions) | dictionary | ChannelMergerOptions | Inherits AudioNodeOptions; numberOfInputs defaults to 6. | |
| [ChannelSplitterNode](https://webaudio.github.io/web-audio-api/#ChannelSplitterNode) | interface | ChannelSplitterNode | Exposes input channels as separate mono outputs. | |
| | constructor | constructor(BaseAudioContext context, optional ChannelSplitterOptions options); | Accepts 1–32 outputs. | |
| [ChannelSplitterOptions](https://webaudio.github.io/web-audio-api/#dictdef-channelsplitteroptions) | dictionary | ChannelSplitterOptions | Inherits AudioNodeOptions; numberOfOutputs defaults to 6. | |
| [AudioScheduledSourceNode](https://webaudio.github.io/web-audio-api/#AudioScheduledSourceNode) | interface | AudioScheduledSourceNode | | |
| | attribute | EventHandler onended; | A property used to set the EventHandler (described in HTML[HTML]) for the ended event that is dispatched for AudioScheduledSourceNode node types. | |
| | method | void start(optional double when = 0); | Schedules a source to begin playback. | |
| | method | void stop(optional double when = 0); | Schedules a non-negative stop time after start. | Sources dispatch `ended` after rendering finishes. |
| [AudioBufferSourceOptions](https://webaudio.github.io/web-audio-api/#AudioBufferSourceNode) | dictionary | AudioBufferSourceOptions | | |
| | attribute | AudioBuffer? buffer; | Represents the audio asset to be played. | |
| | attribute | float playbackRate = 1; float detune = 0; | Initial k-rate playback parameters. | |
| | attribute | boolean loop = false; double loopStart = 0; double loopEnd = 0; | Initial loop controls in buffer time. | |
| [AudioBufferSourceNode](https://webaudio.github.io/web-audio-api/#AudioBufferSourceNode) | interface | AudioBufferSourceNode | | |
| | constructor | constructor (BaseAudioContext context, optional AudioBufferSourceOptions options = {}); | | |
| | attribute | AudioBuffer? buffer; | The buffer to play. | A non-null buffer may be assigned only once. |
| | attribute | readonly AudioParam playbackRate; readonly AudioParam detune; | K-rate playback speed and cent offset. | |
| | attribute | boolean loop; double loopStart; double loopEnd; | Controls repeated playback of a buffer region. | |
| | method | void start (optional double when = 0, optional double offset, optional double duration); | Schedules start, offset and optional duration. | |
| [AudioDestinationNode](https://webaudio.github.io/web-audio-api/#AudioDestinationNode) | interface | AudioDestinationNode | | |
| | attribute | readonly unsigned long maxChannelCount; | Maximum settable channelCount. | 2 for `AudioContext`; `numberOfChannels` for `OfflineAudioContext`, whose destination channelCount cannot change (InvalidStateError). |
| [MediaElementAudioSourceOptions](https://webaudio.github.io/web-audio-api/#dictdef-mediaelementaudiosourceoptions) | dictionary | MediaElementAudioSourceOptions | | |
| | attribute | required HTMLMediaElement mediaElement; | The media element to route. | |
| [MediaElementAudioSourceNode](https://webaudio.github.io/web-audio-api/#MediaElementAudioSourceNode) | interface | MediaElementAudioSourceNode | | |
| | constructor | constructor (AudioContext context, MediaElementAudioSourceOptions options) | Creates a MediaElementAudioSourceNode from an HTMLMediaElement. | |
| [MediaStreamAudioSourceNode](https://webaudio.github.io/web-audio-api/#MediaStreamAudioSourceNode) | interface | MediaStreamAudioSourceNode | `constructor (AudioContext context, MediaStreamAudioSourceOptions options)`, `mediaStream`. | Plays the stream's audio track that sorts first by id; `InvalidStateError` without an audio track. |
| [MediaStreamTrackAudioSourceNode](https://webaudio.github.io/web-audio-api/#MediaStreamTrackAudioSourceNode) | interface | MediaStreamTrackAudioSourceNode | `constructor (AudioContext context, MediaStreamTrackAudioSourceOptions options)`. | `InvalidStateError` for a track that is not audio. |
| [MediaStreamAudioDestinationNode](https://webaudio.github.io/web-audio-api/#MediaStreamAudioDestinationNode) | interface | MediaStreamAudioDestinationNode | `constructor (AudioContext context, optional AudioNodeOptions options)`, `stream`. | The stream has one audio track carrying the node's input. |
| | attribute | readonly HTMLMediaElement mediaElement | The media element originally passed to the constructor. | |
| [Worklet](https://html.spec.whatwg.org/multipage/worklets.html#worklets-worklet) | interface | Worklet | | Only with `AUDIO_WORKLET=1`; AudioWorklet is the only worklet type. |
| | method | Promise<undefined> addModule(USVString moduleURL, optional WorkletOptions options = {}); | Fetches a module script (CORS mode) and runs it in the worklet's global scope. | An invalid URL rejects with SyntaxError; a network error, a non-2xx status, a non-JavaScript MIME type, a URL blocked by the document's CSP (`script-src`, else `default-src`) or a document that is not fully active with AbortError; a parse error with a SyntaxError. A module with `import` declarations is rejected with AbortError, and `import()` in a worklet rejects with TypeError. Adding a URL that already ran resolves without running it again. `credentials` is ignored (same-origin). |
| [AudioWorklet](https://webaudio.github.io/web-audio-api/#AudioWorklet) | interface | AudioWorklet : Worklet | | Only with `AUDIO_WORKLET=1`. |
| | attribute | readonly MessagePort port; | Entangled with the global scope's `port`. | |
| [AudioWorkletGlobalScope](https://webaudio.github.io/web-audio-api/#AudioWorkletGlobalScope) | interface | AudioWorkletGlobalScope : WorkletGlobalScope | The worklet realm. | One per context, created on the first `addModule()` or `audioWorklet.port` access (none for a document that is not fully active: its port stays unentangled). It runs on the main thread (the ED uses the rendering thread). Its global names are `AudioWorkletGlobalScope`, `WorkletGlobalScope`, `AudioWorkletProcessor`, `DOMException`, `Event`, `EventTarget`, `MessageEvent`, `MessagePort` and `console`. Unloading the document drops its queued jobs, and an AudioWorkletNode constructed after that gets no processor. The document's CSP does not apply inside the realm: `eval()` and `Function()` work without `'unsafe-eval'`. |
| | method | undefined registerProcessor(DOMString name, AudioWorkletProcessorConstructor processorCtor); | Registers a processor class and its parameter descriptors. | |
| | attribute | readonly unsigned long long currentFrame; readonly double currentTime; readonly float sampleRate; readonly unsigned long renderQuantumSize; | The context's render position and configuration. | |
| | attribute | readonly MessagePort port; | Entangled with `AudioWorklet.port`. | |
| [AudioParamDescriptor](https://webaudio.github.io/web-audio-api/#AudioParamDescriptor) | dictionary | AudioParamDescriptor | Read from a processor class's `parameterDescriptors`. | |
| [AudioWorkletNode](https://webaudio.github.io/web-audio-api/#AudioWorkletNode) | interface | AudioWorkletNode : AudioNode | | Only with `AUDIO_WORKLET=1`. `[SecureContext]` is not enforced. |
| | constructor | constructor(BaseAudioContext context, DOMString name, optional AudioWorkletNodeOptions options = {}); | Creates the node and queues the construction of its processor in the global scope. | InvalidStateError for an unregistered name. At most 32 inputs and 32 outputs (a Starfish limit, the ED sets none): more throws NotSupportedError. The processor is constructed in a task on the main thread, also while the context is suspended or before rendering starts. Per node: the handler, one AudioParam per descriptor and two MessagePorts. |
| | attribute | readonly AudioParamMap parameters; readonly MessagePort port; | The descriptor-defined AudioParams and the node's end of the processor's port. | |
| | attribute | attribute EventHandler onprocessorerror; | Fired with an ErrorEvent (message, filename, lineno, colno) when the processor's constructor throws or its options cannot be deserialized in the worklet. | The event has no `error` object, which would belong to the worklet's realm. |
| [AudioWorkletNodeOptions](https://webaudio.github.io/web-audio-api/#dictdef-audioworkletnodeoptions) | dictionary | AudioWorkletNodeOptions : AudioNodeOptions | numberOfInputs, numberOfOutputs, outputChannelCount, parameterData, processorOptions. | `parameterData` is converted as `record<DOMString, double>` in C++ (the binding types it `object`). The processor receives a structured clone of the members that were present. |
| [AudioParamMap](https://webaudio.github.io/web-audio-api/#AudioParamMap) | interface | AudioParamMap | readonly maplike<DOMString, AudioParam>. | `get()` of a missing name returns null instead of undefined (binding generator). |
| [AudioWorkletProcessor](https://webaudio.github.io/web-audio-api/#AudioWorkletProcessor) | interface | AudioWorkletProcessor | Base class of processors; exposed in AudioWorkletGlobalScope. | Its constructor succeeds only once per AudioWorkletNode construction (the pending construction data), by `new` or `super()`; otherwise TypeError. `process()` runs on the main thread for every render quantum while the active source flag is true or an input has an actively processing source (a source that stopped is seen one quantum late). A real-time `AudioContext` switches to main-thread rendering when its first AudioWorkletNode is constructed (a constructor that throws does not switch it) and stays there for its lifetime: a timer (period: the render quantum, at least 1 ms) renders the due quanta, so long main-thread tasks underrun the output, and other script runs between quanta (the ED runs the worklet on the rendering thread). One timer callback starts no new quantum after 16 ms and drops the quanta still due, so a graph slower than real time underruns instead of blocking other tasks. `process` is read from the processor on every call. `inputs[n]` is empty without an actively processing source, `outputs` arrays are zero-filled, and a parameter array has length 1 when its values are constant over the quantum. The frozen arrays are rebuilt when a channel count or array length changes or one of them is transferred; a Float32Array whose channel or parameter keeps its length is reused. Microtasks run after each render quantum. A throwing `process()` fires processorerror and silences the node for good. While its active source flag is true the node is kept alive without references. Memory, allocated on the first call: 4 bytes × renderQuantumSize × (input channels + output channels + parameters) of JS arrays, and 4 bytes × renderQuantumSize per parameter natively. |
| | attribute | readonly MessagePort port; | The processor's end of the node's port. | |

## WebSocket
The following describes WebSocket APIs supported by lightweight web engine. Please, see [WebSocket Spec](https://html.spec.whatwg.org/multipage/web-sockets.html/) for more information.
The Websocket is limitedly supported.

> **Build flag:** WebSocket is gated by `STARFISH_ENABLE_WEBSOCKET` (turned on automatically for `CMAKE_SYSTEM_PROCESSOR=x86_64` and whenever `WEBRTC=1`). Builds without it will not expose the `WebSocket` global. See the [Build-Conditional Surface](#build-conditional-surface) section.

| Interface | Type | Name | Description | Note |
|-----------|------|------|-------------|------|
| [WebSocket](https://html.spec.whatwg.org/multipage/web-sockets.html) | interface | WebSocket | | |
| | constructor | constructor (USVString url, optional (DOMString or sequence<DOMString>) protocols); | Creates a WebSocket and offers the given subprotocols. A malformed name, or one repeated ASCII case-insensitively, throws a `SyntaxError`; a response that selects none of the offered subprotocols fails the connection. | |
| | attribute | readonly USVString url | Returns the URL that was used to establish the WebSocket connection. | |
| | value | "CONNECTING" | The connection has not yet been established. |
| | value | "OPEN" | The WebSocket connection is established and communication is possible. |
| | value | "CLOSING" | The connection is going through the closing handshake, or the close() method has been invoked. |
| | value | "CLOSED" | The connection has been closed or could not be opened. |
| | attribute | unsigned short readyState | Returns the state of the WebSocket object's connection. It can have the values described below. | |
| | attribute | readonly unsigned long long bufferedAmount | Returns the number of bytes of application data (UTF-8 text and binary data) that have been queued using send() but not yet been transmitted to the network. | |
| | attribute | EventHandler onopen | Fired at networking-related objects when a connection is established. | |
| | attribute | EventHandler onerror | Fired when unexpected errors occur. | |
| | attribute | EventHandler onclose | Fired when WebSocket elements when the connection is terminated. | |
| | method | void close(optional [Clamp] unsigned short code, optional USVString reason); | Closes the WebSocket connection. | |
| | attribute | EventHandler onmessage | Fired at an object when it receives a message. | |
| | attribute | BinaryType binaryType | Returns a string that indicates how binary data from the WebSocket object is exposed to scripts. | |
| | method | send(USVString data); | Transmits string data using the WebSocket connection. | |
| | method | send(Blob data); | Transmits Blob data using the WebSocket connection. | |
| | method | send(ArrayBuffer data); | Transmits ArrayBuffer data using the WebSocket connection. | |

### Final cleanup — remaining surfaces

A final pass of runtime probes (see also [Build-Conditional Surface](#build-conditional-surface)) on a default-flagged build (`CMAKE_SYSTEM_NAME=Linux SHELL=glfw BACKEND=uv_cairo_gl WEBGL=1`, all other features off) confirmed the following gaps. None are tracked elsewhere in this document at the API-shape level.

**Not exposed as globals (constructor / namespace returns `undefined`):**

| API | Notes / alternative in LWE |
|---|---|
| `URLPattern` | Not implemented. Use manual `URL` parsing + `RegExp` against `pathname`/`search`. |
| `CompressionStream` / `DecompressionStream` | Not implemented. No built-in gzip/deflate in JS; bundle a JS-side library (e.g. `pako`) if compression is required, or rely on HTTP `Content-Encoding`. |
| `FileSystem`, `FileSystemHandle`, `FileSystemFileHandle`, `FileSystemDirectoryHandle`, `FileSystemWritableFileStream` | Modern File System Access API not implemented. |
| `window.showOpenFilePicker` / `showSaveFilePicker` / `showDirectoryPicker` | Not implemented. Use `<input type="file">` with `change` for read access (subject to `FileReader`/`Blob`, which are supported). |
| `window.requestFileSystem` / `webkitRequestFileSystem` | Legacy FileSystem API not implemented. |
| `navigator.storage` | StorageManager (quota / persist) not exposed; the build flag block at the top of this section already lists the related quota-estimate gap. |
| `Notification`, `PushManager`, `PushSubscription` | Listed under SERVICE_WORKER build-flag deps; in default build they are absent. |
| `Cache`, `CacheStorage`, `caches` | Listed under SERVICE_WORKER build-flag deps; absent in default build. |

**Per-interface gaps (interface exists, specific member missing):**

| Interface.member | Status | Notes |
|---|---|---|
| `Event.prototype.composedPath()` | Implemented (`src/core/dom/Event.idl`) | Returns the event path, honoring closed-tree visibility. |
| `Event.prototype.composed` (attribute) | Supported (read-only, default `false`) | Useful as a no-op flag for code that copies events; no Shadow-DOM observable effect. |
| `HTMLFormElement.prototype.requestSubmit()` | Not exposed | Use `form.dispatchEvent(new Event('submit', { cancelable: true, bubbles: true }))` followed by `form.submit()` if the dispatch wasn't cancelled, or wire your own click handler on a `<button type="submit">`. |
| `Node.prototype.getRootNode()` | Supported | Returns the containing `ShadowRoot` inside a shadow tree, or the `Document`; `{composed: true}` returns the shadow-including root. |

**Confirmed working (called out because they're often assumed missing on embedded engines):**

- `MessageChannel` / `MessagePort` — constructible; `port1.postMessage` is callable. Already documented in the DOM table.
- `fetch()` — returns a thenable (`Promise`). The Promise integration with Web APIs is the standard one supplied by Escargot's microtask queue.
- `Event.prototype.stopImmediatePropagation()` — present.
- `<input>.autocomplete` — DOM property reflects the attribute and round-trips values like `"name"`, `"email"`, `"off"`. The visual effect (browser-managed autofill UI) does not exist in LWE; the attribute is purely informational for any host-side autofill bridge.
| | method | send(ArrayBufferView data); | Transmits ArrayBufferView data using the WebSocket connection. | | |
