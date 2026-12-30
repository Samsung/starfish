# Browser mode

`Starfish browser` runs the x11 or tcore_wl shell as a small tabbed browser.
It is a development-time test bed.

## Purpose and scope

Starfish is meant to be embedded in real browsers later. A browser asks
things of an engine that a single-page shell never does: several views
alive at once, views that come and go, a host that composites them and
routes input between them, pages in the background, a chrome that is
itself a page. This mode exists so those paths are built against, run in
CI and kept working while the engine is developed, before a product
depends on them.

So it is deliberately the smallest host that exercises them:

- The shell owns one native window and its input. Every page, and the tab strip
  itself, is an `LWE::WebContainer` that renders into a texture, and the
  shell draws those textures into the window.
- It uses the public embedding API only (`inc/`), the way an embedder
  would. What it needs and the API lacks is a finding about the API, not
  something to reach around.

What it is not, and should not grow into here:

- A product. There are no settings, history,
  bookmarks, downloads, permission prompts, certificate UI, private mode
  or session restore, and the tab strip is as plain as it can be.
- A security boundary. Everything runs in one process on one thread; all
  tabs share one engine instance, and a crash in one page ends the run.
  The tab strip is kept apart from pages only as far as the embedding API
  allows (see Tab strip).
- A reference design for a product browser's shell. Its structure is
  chosen to keep the engine-facing parts clear and testable. The window adapters live in
  `x11/` and `tcore_wl/` and share the OpenGL ES 3 compositor.

The plain shell (`Starfish <URL>`) is a different path: one `LWE::WebView`
that the platform bridge puts in a window of its own. Nothing in this directory
is used by it.

## Build and run

The mode is compiled in with `-DSTARFISH_SHELL_BROWSER=ON` (off by default)
and needs `-DBACKEND=glib_cairo_gl` with either `-DSHELL=x11` or
`-DSHELL=tcore_wl`. Both variants require OpenGL ES 3. The `tcore_wl`
variant needs Tizen 11 or later and the Tizen Core Wayland and IMF development
packages. For a GBS build with a `tcore_wl` shell, pass
`--define "extra_cmake_options -DSTARFISH_SHELL_BROWSER=ON"`. The shell RPM
includes the UI files under `%{_datadir}/lwe/browser-ui` when browser mode is
enabled. Use `--ui-dir=<path>` to override the UI location.

```sh
./Starfish browser [URL...] [options]
```

Each URL opens in its own tab; without one a blank tab opens. The options
of the plain shell apply (`--width`, `--height`, `--timeout`,
`--storage-dir`, `--device-pixel-ratio`, `--screen-shot`,
`--regression-test`, ...). Its settings options (`--useragent=`,
`--disable-web-security`, `--use-http2`, ...) apply to every tab's page
and not to the tab strip. `--prefer-isolated-thread`, `--crash-test` and
`--headless` are errors, `--posX`, `--posY` and `--disable-console` do
nothing. `--screen-shot` and `--ref-test` run without the tab strip and
take a single URL: the engine keeps a requested capture in one place for
the process and takes it from the view that renders next, whichever that
is. On X11, `--hide-window` uses an off-screen window. On tcore_wl the window
must be visible, including during captures. Tizen touch presses use the
primary pointer path, and the input method delivers committed text.

Browser mode adds two options:

| Option | Effect |
|---|---|
| `--no-ui` | No tab strip or toolbar; the page fills the window. For test runners |
| `--ui-dir=<path>` | Read the tab strip and console panel pages from `<path>` instead of `ui/` here |

| Key | Action |
|---|---|
| Ctrl+T | Open a tab |
| Ctrl+W | Close the active tab; closing the last one exits |
| Ctrl+Tab, Ctrl+PageDown | Next tab |
| Ctrl+Shift+Tab, Ctrl+PageUp | Previous tab |
| Ctrl+L | Move to the address bar |
| F12 | Open or close the console panel |

## How tabs are shown

One native window, split by the shell into rectangles. Each rectangle shows the
texture of one view; a view is one `WebContainer`.

```
 Native window (BrowserWindow)
+----------------------------------------------------------+
| [ Tab A ][ Tab B* ][ Tab C ] [+]                          |  tab strip view
| [<] [>] [R] [ address bar                               ] |  ui/ui.html, 76 CSS px
+----------------------------------------------------------+
|                                                          |
|                                                          |
|   view of the active tab (B)                             |  page view
|                                                          |
|                                                          |
+----------------------------------------------------------+
| Console                                      [Clear] [x] |  console panel view
|   log of the active tab                                  |  ui/console.html, 240 CSS
| > input line                                             |  px, only while open
+----------------------------------------------------------+
  with --no-ui there is no strip and no console panel, and the page view
  fills the window
```

The console panel takes at most half of what the tab strip leaves, so a
short window still shows the page.

Every tab has a view of its own, but only the active tab's view is on
screen. The others stay alive, paused, with their last frame:

```
                 WebContainer    GL context     texture
                 ------------    ----------     -------
 tab A  View ---- page A -------- context A ---> texture A     paused, not drawn
 tab B  View ---- page B -------- context B ---> texture B --+
 tab C  View ---- page C -------- context C ---> texture C   |  paused, not drawn
 strip  View ---- ui/ui.html - context U ---> texture U --+
                                                             |
                    contexts share textures with             v
                    the compositor's context           Compositor
                                                  copies the visible textures
                                                  to their rectangles, bottom
                                                  view first, and presents
                                                             |
                                                             v
                                                  EGL surface of the window
```

Switching to tab C changes which page view is listed as visible: B is
paused, C is resumed and resized to the page rectangle if the window
changed meanwhile, and the next composite draws texture C in the same
rectangle. No window, surface or context is created or destroyed.

Input takes the reverse route:

```
 Native event --> BrowserWindow --> Browser --+-- Ctrl+T/W/Tab/L --> tab command
                                         |
                                         +--> InputRouter
                                                |-- pointer, wheel --> view under the pointer
                                                |                      (strip or active page),
                                                |                      in that view's coordinates
                                                +-- keys, IME text --> focused view
```

And tab state flows one way, from the model to the strip:

```
 page events (load started/finished) --> TabModel --> BrowserUIChannel --> strip page redraws
 strip clicks --> BrowserUIChannel --> Browser::newTab/closeTab/activateTab --> TabModel
```

## Memory structure

Every statement in this section was checked in the code named with it or
measured on the build described at the end; nothing here is inferred.

```
 process (one thread runs the shell, every page and the tab strip)
 |
 +-- shared by all views
 |     garbage-collected heap     one collector instance, the one of the
 |                                thread all views run on
 |     engine instance            one per process: atomic and static
 |                                strings, line-break iterators, HTTP cache
 |     system font faces          one map for the thread: a font file is
 |                                opened once, whichever view asks first
 |     storage                    cookies and localStorage of one
 |                                --storage-dir, visible to every tab
 |     shell                      native window, EGL surface, compositor context
 |
 +-- per view (each tab, the tab strip, and the console panel once it
 |   has been opened)
       shell     View             texture of the view's size (width x height
                                  x 4 bytes), GL context, framebuffer
       engine    WebView          renderer, timers, font cache and font
                                  selector
                 script VM        one VM instance per view
                 script contexts  one for the top-level page and one for
                                  each iframe, all made in the view's VM
 |
 +-- per tab, in the shell
       console log                up to 1000 entries and 256 KB of text
                                  (`ConsoleLog`); kept only when there is a
                                  tab strip
```

The console panel costs about 10 MB of proportional memory (PSS) once it
is opened. Its view is kept when the panel is closed, and so is the
memory. (Release build, llvmpipe, Xvfb, 1280x720 window, blank page.)

Where each of these comes from:

- One thread: the shell initializes the engine without
  `PreferSeparateThread` (`Browser::init`); the engine logs
  `isThreadMode=0`.
- One heap: the collector is built with `GC_THREAD_ISOLATE`, which gives
  every thread its own collector instance
  (`third_party/escargot/third_party/GCutil`), and all views are on one
  thread.
- One engine instance: `g_starfishInstance` in
  `src/public/delegate/LWEDelegate.cpp`; its members are in
  `src/Starfish.h`.
- One VM per view: `WebView::ensureScriptEngineInstance` in
  `src/core/page/WebView.cpp`. `WebView::navigateCrossDocument` in the same
  file removes the VM and makes a new one before it opens the next
  document.
- Script contexts: every `Window`, top-level or of an iframe, builds its
  binding instance from the view's VM (`src/core/page/Window.cpp`).
- Font cache and selector, timers and renderer are members of the
  engine's `WebView` and are released in `WebView::destroy`.
- System font faces: `g_systemFontFaces` in
  `src/platform/canvas/font/FontImplCairo.cpp`, a thread-local map from
  font file to face that lives until the engine instance is destroyed.
  Web font faces belong to their document.

Measured behaviour:

- Script globals are per tab. A global set in one tab is `undefined` in
  another tab showing the same page.
- Storage is shared. `localStorage` written in one tab is read in another
  tab of the same origin (checked for `file:` and `http:`), and so is a
  cookie (`http:`).
- A background tab is paused: `requestAnimationFrame` callbacks stop
  (`BackgroundTabStopsAnimating` in `BrowserTest.cpp`). Timers do not: a
  10 ms `setInterval` in a background tab ran 97 times in one second. The
  tab keeps its document and form state
  (`TabKeepsItsFocusedElementInTheBackground`). The shell discards nothing
  from background tabs and has no memory limit.
- Tabs block each other. A 1500 ms busy loop in the active tab held up a
  10 ms interval timer in a background tab for 1507 ms.

Resident size with N tabs open, each in a separate run (1280x720 window,
no tab strip, six seconds after start):

| Tabs | Blank pages | Pages of 200 paragraphs |
|---|---|---|
| 1 | 207 MB | 213 MB |
| 2 | 219 MB | 226 MB |
| 4 | 245 MB | 255 MB |
| 8 | 296 MB | 313 MB |
| 16 | 398 MB | 429 MB |

That is about 13 MB for each added blank tab and 14 MB for each added
text tab. A view's texture at this size is 3.7 MB of it.

Closing tabs returns their memory. Starting from one tab, opening 15 more
and closing them again, 14 times over (text pages, 1280x720, eight seconds
after the last close; 207 MB resident before the first round):

| Tabs closed so far | Resident | Proportional (PSS) |
|---|---|---|
| 15 | 214 MB | 169 MB |
| 30 | 214 MB | 170 MB |
| 60 | 215 MB | 171 MB |
| 90 | 216 MB | 171 MB |
| 120 | 210 MB | 165 MB |
| 150 | 210 MB | 165 MB |
| 180 | 213 MB | 169 MB |
| 210 | 209 MB | 165 MB |

The process had two font files mapped at every step of this run, with 16
tabs open as well as after closing them.

Rounds of 15 plain `WebContainer::CreateGL` views, each with a window and
context of its own (no browser mode; text pages, 1280x720, eight seconds
after closing them), leave the process larger after every round: 304, 413,
511, 570 and 612 MB after 15, 30, 45, 60 and 75 views. Most of that is
memory the allocator holds without using it: it reported 2 MB in use and
466 MB free after 75 views. With `malloc_trim` called after every round
the resident size was 214, 220, 226, 222 and 228 MB, and between 227 and
251 MB over the nine rounds after those (to 210 views). With two
collections forced before each trim it stayed between 165 and 170 MB over
the 14 rounds, and with one collection between 209 and 220 MB.

Two font files were mapped after every one of these rounds: the font
faces outlive the views, so the next round draws with the same ones.

All measurements: debug build, Mesa software rendering (llvmpipe), Xvfb.
Software rendering keeps textures in ordinary memory, so sizes on a GPU
will differ.

## Parts

| File | Responsibility | Knows about |
|---|---|---|
| `TabModel` | Tab order, the active tab, each tab's URL, title, loading and history state. The only place tab state lives | nothing |
| `BrowserWindow` | Owns the native window and reports input and lifecycle events through `Client` | Xlib/XIM or Tizen Core Wayland/IMF |
| `Compositor` | The window's EGL surface, the GL contexts and textures of the views, and drawing the view textures into the window | EGL, GLES |
| `View` | One `WebContainer`, the texture it renders into and its rectangle in the window | `Compositor`, LWE |
| `InputRouter` | Which view an input event belongs to: pointer by position, keys by focus | `View` |
| `PageChannel` | How the shell and one of its own pages exchange messages: commands of the page's `shell` object, scripts evaluated in the page | LWE |
| `BrowserUIChannel` | The messages between the shell and the tab strip page | `TabModel` types, `PageChannel` |
| `ConsoleLog` | What the console panel shows for one tab, bounded | nothing |
| `BrowserConsoleChannel` | The messages between the shell and the console panel page | `ConsoleLog`, `PageChannel` |
| `Browser` | Ties the parts together; tab commands and keyboard commands | all of the above |
| `ui/` | The tab strip and toolbar page (`ui.*`), the console panel page (`console.*`) and the function typed lines run through (`console_inspect.js`) | the messages of the two channels |

Rules the structure relies on:

- Tab state is read from `TabModel`. The tab strip draws a copy it is sent;
  nothing else keeps one.
- Tabs change only through `Browser::newTab`, `closeTab` and `activateTab`.
  Keyboard commands and the tab strip both end up there.
- The shell and the tab strip page exchange only the messages defined in
  `BrowserUIChannel.h`, the shell and the console panel page only those in
  `BrowserConsoleChannel.h`.
- A tab's console log is read from its `ConsoleLog`. The panel draws a
  copy of the active tab's log; the lines typed so far are the only state
  it keeps itself.
- Headers here name Xlib, GLib and EGL types without including their
  headers: Xlib defines `None`, `Bool` and `Status` as macros.

## Rendering

Every view has its own GL context. All contexts share objects with the
compositor's, so a texture a page rendered into can be drawn by the
compositor.

1. `View` creates a texture of its size and a `WebContainer` with
   `CreateGLWithRenderTarget`.
2. When the page paints, the engine asks for a render target; the view
   returns a framebuffer with its texture attached. Framebuffer objects are
   not shared between contexts, so this one lives in the view's context.
3. When the frame is done the view flushes and tells `Browser`, which
   composites if the view is on screen.
4. `Compositor::composite` copies each visible view's texture to its
   rectangle of the window, bottom view first, and presents.

Two things to keep in mind when changing this:

- The engine remembers which context it bound last and does not bind it
  again (`RendererGL::getCurrentContext` in
  `src/core/modules/renderer/RendererGL.cpp`). Shell code that binds
  another context must put the previous one back; `Compositor` does this
  with a scoped helper.
- A view deletes its framebuffer itself before its context goes. Left to
  the destruction of the context, the framebuffer stayed and kept the
  view's texture storage: about 4 MB for every closed tab at 1280x720
  (`ClosedTabsReturnTheirTextures` in `BrowserTest.cpp`).
- On resize a view gets a new texture and drops its framebuffer attachment
  explicitly. Comparing texture names is not enough to see that the
  attachment is stale: GL handed the deleted texture's name to the new
  one, and the resized view then stayed empty
  (`PageFollowsWindowSize` in `BrowserTest.cpp` covers it).
- On X11 in x64 builds the window also gets a new EGL surface when it is
  resized. Mesa's software EGL path on a server without MIT-SHM, such as
  a remote display, kept presenting the old height and left the grown
  part of the window blank. `ShellBrowserNoMitShmTest` in
  `BrowserTest.cpp` runs the resize tests on such a server of its own.

Only the active tab and the tab strip are on screen. A tab in the
background is paused and keeps its last frame; it takes the current window
size when it is shown again.

Sizes and positions are window pixels throughout the shell.
`--device-pixel-ratio` only changes how many of them a CSS pixel covers.

## Input

`BrowserWindow` delivers events to `Browser`. Keys held with Control are
checked against the keyboard commands first; a command key is not passed
on to a page. Everything else goes to `InputRouter`:

- Pointer and wheel events go to the topmost view at that position,
  translated to the view's own coordinates.
- A press gives its view the focus. The view keeps the pointer until the
  button is released, so a drag that leaves it still ends in it.
- Keys and input-method text go to the focused view. The page shows the
  text of a composition in progress when the input method reports it.
- A composition ends in the field it started in when the pointer is
  pressed or the keys move to another view. The shell ends it there with
  the text composed so far, resets the platform input context, and drops the
  same text if the input method commits it afterwards. With IBus Hangul,
  a syllable being composed stays in its field when another field, the
  same field or the address bar is clicked.
- On X11 the input method can exit or be replaced while the browser runs.
  A composition in progress then stays in the page as it is, keys arrive as
  plain keys, and the window connects again when an input method is back.
- The input method is on while the focused view has a text field focused.
  Every view reports when its page starts and stops wanting text, a page
  in a background tab too (it stops on each navigation), so the reports
  are kept per view and only the focused view's counts.
- When the window loses the keyboard focus, the modifier keys that are
  down are released in the focused view; their real releases go to
  another window.

## Optional DevTools build

Enable `STARFISH_SHELL_BROWSER` and `STARFISH_DEVTOOLS` together to wrap
the existing Console in a Lit tab bar. The shell still owns the log and
command history. The first panel is Console. Register additional panels
in `ui/devtools/devtools.ts` and list new source files in
`build/devtools.cmake`. Each panel supplies a factory and a focus hook.
The tab bar creates its view on first selection and reuses it thereafter.

Node.js and npm run on the build host. CMake stages the TypeScript
sources and dependencies in `<build>/devtools`. Changes to package.json
or the lockfile trigger a clean install. TypeScript errors fail the build.
After frontend changes, run `cmake --build <build> --target browser-devtools`
and restart the browser. When changing the option, rebuild the shell, too.
An OFF build ignores leftover bundles in the default search paths.

For an offline Tizen build, first run the frontend target on a Linux
host for the same revision. Supply `<build>/browser-ui/devtools.js`
as a trusted input in the GBS build root. Pass these flags through
`extra_cmake_options`, replacing the path with the one inside GBS.

```sh
--define 'extra_cmake_options -DSTARFISH_SHELL_BROWSER=ON -DSTARFISH_DEVTOOLS=ON -DSTARFISH_DEVTOOLS_BUNDLE=/path/in/build/root/devtools.js'
```

This path skips npm and type checking. The shell package includes the
static assets and Lit's license. Keep the generated bundle and
`node_modules` out of source control. A custom `--ui-dir` must point
to the complete staged UI to use the tab bar.

With `ENABLE_TEST=1`, run the X11 suite with the option on and off.
The panel test checks the selected tab, prompt focus and unfinished
input after reopening F12, or the plain Console when disabled.

```sh
xvfb-run -s '-screen 0 1920x1080x24 -noreset' -a ./Starfish shell-test \
    --gtest_filter='ShellBrowserUITest.*:ShellBrowserConsoleTest.*'
```

## Tab strip

`ui/ui.html` is loaded from disk at start-up into a view above the
pages, so it can be edited without rebuilding. By default it is found by
walking up from the executable to the `src/shell/browser/ui` of the source
tree it was built in; a build that is moved away from its tree needs
`--ui-dir`. With DevTools enabled, Linux uses the staged `browser-ui`
directory next to `bin` and Tizen uses the installed directory.

Messages, defined in `BrowserUIChannel.h` and mirrored in `ui/ui.js`:

| Direction | Message |
|---|---|
| Page to shell | `shell.newTab()`, `shell.closeTab(id)`, `shell.activateTab(id)`, `shell.navigate(text)`, `shell.goBack()`, `shell.goForward()`, `shell.reload()` |
| Shell to page | `browserUI.tabsChanged(tabs, activeId)`, `browserUI.tabUpdated(tab)`, `browserUI.focusAddress()` |

A tab is `{ id, url, title, isLoading, canGoBack, canGoForward }`.

- A command is run on a later turn of the main loop, not inside the page's
  call, so it may create and destroy views.
- The `shell` object exists only in the tab strip's view. Pages cannot
  reach it. A navigation of the tab strip's view by `location.href` or
  `location.assign()` is refused; `location.replace()` is not, because the
  engine asks the embedder only for the former.
- Text sent to the page is escaped as a JavaScript string literal; page
  titles and URLs are untrusted.

## Console panel

F12 opens a panel along the bottom of the window, and F12 or its close
button closes it. It shows what the page of the active tab wrote to its
console and runs lines of script in that page. It is part of the UI:
with `--no-ui` there is none, F12 is an ordinary key and no log is kept.

On Tizen, the TV keyboard layout can report the physical F12 key as
`XF86PictureSize`. The browser recognizes that name at XKB keycode 96
and handles the shortcut even when the console input has focus.

There is one panel for the window, a view of its own showing
`ui/console.html`, and it is made the first time it is opened. The log is
per tab and the shell keeps it: every tab's page reports its console
messages through `WebContainer::RegisterOnConsoleMessageHandler` from the
moment the tab is opened, into a `ConsoleLog` of at most 1000 entries and
256 KB of text. When the log drops its oldest entries, the panel drops
them with the next ones it is sent, so the rows it holds are bounded too.
The panel also shows what was written before it was opened and what a tab
wrote in the background. Switching tabs makes the panel show the other
tab's log; closing a tab drops its log. The lines typed so far are kept
by the panel page, so they are the same in every tab.

```
 page script: console.log(...) --> console message handler --> ConsoleLog of the tab
                                   (inside the page's script)        |
                                                            later turn of the loop
                                                                     v
                                    BrowserConsoleChannel --> panel appends the new entries

 panel input line --> BrowserConsoleChannel --> Browser runs the line in the active tab's
                                                page and adds the line and its result
```

Messages, defined in `BrowserConsoleChannel.h` and mirrored in
`ui/console.js`:

| Direction | Message |
|---|---|
| Page to shell | `shell.evaluate(source)`, `shell.clearConsole()`, `shell.closeConsole()` |
| Shell to page | `consoleUI.reset(entries)`, `consoleUI.append(entries, keptCount)`, `consoleUI.focusInput()` |

An entry is `{ kind, text }`, where kind is `log`, `info`, `warning` or
`error` for what the page wrote, and `input`, `result` or `exception` for
a typed line and what it gave.

- The handler is called while the script that wrote the message is still
  running, so it only stores the entry. The panel is sent the new entries
  on a later turn of the main loop, all that came in one turn together.
- A typed line runs in the top-level document of the active tab through
  `WebContainer::EvaluateJavaScript`. That call returns the result as a
  string only, so the shell wraps the line in the function of
  `ui/console_inspect.js`, which runs it in the page as global code and
  reports whether the line threw. It previews objects and arrays one
  level deep, showing `(…)` for accessor properties and array elements
  with accessors. Where the page's content security policy
  forbids `eval`, the shell runs the line as it is instead and shows the
  string the call returns.
- What the page logs while a line runs is listed between the line and
  its result.
- The `shell` object of the panel has the three commands above and exists
  only in the panel's view. Messages and results are page content: they
  are sent to the panel as escaped string literals and shown as text.

### Known limitations and potential improvements

The preview reads property descriptors to avoid calling getters when
listing object properties and array elements. Inspection still runs in
the page's JavaScript context and can change page state. For example,
identifying an object's type can invoke a `Symbol.toStringTag` getter,
and displaying an error can invoke a `stack` getter. Custom string
conversions and Proxy traps can also run page code.

An engine-level inspection API could let the panel read values and
type information without invoking page-defined hooks.

## Tests

They run with `Starfish shell-test` on a build that has the mode enabled.

- `src/shell/test/BrowserTabModelTest.cpp` covers `TabModel` alone.
- `src/shell/test/BrowserConsoleLogTest.cpp` covers `ConsoleLog` alone.
- `src/shell/test/XimConnectionTest.cpp` covers an X input method that
  exits and comes back, with an input method server of its own.
- `src/shell/test/BrowserTest.cpp` drives a real browser the way a user
  does: a second X connection sends pointer and key events to the window
  and reads its pixels back. It covers what is on screen, input reaching
  the right page, tab commands, the tab strip, the console panel, resize,
  device pixel ratio and exit.

Test runners that judge a single page can use the mode through a wrapper
that adds `--no-ui`, passed as `STARFISH_BIN`:

```sh
#!/bin/bash
exec /path/to/Starfish browser "$@" --no-ui
```

## Known limits

Left out on purpose, as outside the scope above:

- Product features and hardening; see Purpose and scope.
- Window backends other than X11 and tcore_wl, and rendering backends
  other than `glib_cairo_gl`.
- Running the engine on its own thread: `--prefer-isolated-thread` is
  rejected.

Findings about the engine or its embedding API that a product browser
would run into as well:

- The API has no callback for a title change. A tab's title is read when a
  load finishes, so a later change to `document.title` is not shown.
- Nothing is reported for a navigation within a document (a fragment
  link, `history.pushState`): the page-started and page-loaded callbacks
  are not called. A tab's URL and its back and forward state are read in
  those callbacks, so they are stale until the next full load.
- `WebContainer::Blur()` clears the focused element, so moving focus
  between the tab strip and a page loses the page's caret. Switching tabs
  avoids `Blur()` and keeps the caret.

- The page-started callback comes on a later turn of the loop, by which
  time the first scripts of the new document may have run and logged. The
  console panel therefore cannot mark where one document's messages end
  and the next one's begin; a tab's log runs on across navigations.
- The console message handler gets each message as one string. The
  arguments of a console call are joined by the engine before the
  embedder sees them, so an object logged by a page is shown as
  `[object Object]`, and a message carries no source position.

Limits of this implementation:

- A line typed into the console panel runs as an indirect `eval`. Its
  `var` and function declarations stay for the next line; its top-level
  `let` and `const` do not.
- Where the page's content security policy forbids `eval`, the panel
  cannot ask the line itself whether it threw, because
  `EvaluateJavaScript` returns a string either way. It takes the line to
  have thrown when the last message that arrived while it ran is an
  uncaught exception, which is a guess.
- A promise a typed line gives is not awaited, and the panel shows
  objects one level deep without a way to open them further.
- The panel runs lines in the top-level document only, not in an iframe,
  and shows nothing of workers.

- The shell ends a composition only before a change it makes itself. A
  focus change the shell does not cause, such as a script calling
  `focus()`, does not end the composition.
- When all the text of a composition is deleted, the page gets no
  `compositionend`; the next composition begins with another
  `compositionstart`.
- On X11, input methods without `XIMPreeditCallbacks` deliver only
  committed text.
- A resized view is left out of the composite, so its rectangle is blank,
  until its page has painted at the new size.
- Every frame of a visible view recomposites the whole window.
- Not tried under a window manager; tests run on a bare Xvfb display.
