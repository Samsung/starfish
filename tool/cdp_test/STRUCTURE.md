# CDP test harness structure

What each part of `tool/cdp_test` does, and what talks to what.

## One run

`run.py` is one Python process. It reads the test list, decides what to run,
and gives entries to worker threads. Below a worker everything is a child
process: one Starfish per entry, and one Node as well for a behavior entry.

```text
                run.py                 one process owns the
                        │                     list, workers and report
     ┌──────────────────┴──────────────────┐
     ▼                                     ▼
  worker thread                       worker thread    --workers N
     │                                     │
     ├─ schema entry                       ├─ behavior entry
     │    case.py                          │    behavior.py
     │      │ CDP request                  │      │ spawns
     │      ▼                              │      ▼
     │  client.py ──ws──┐                  │   node main.mjs
     │                  │                  │      │ websocket.mjs
     │                  ▼                  │      ▼
     └──────────► Starfish ◄───────────────┴─── ws://127.0.0.1:PORT
                  own port
                  own HOME
```

Blink tests load pages directly from Apache at `http://127.0.0.1:8000`.
Starfish internal tests load pages from `driver/static_server.py` at
`http://127.0.0.1:8001`.

A worker takes one entry and stays with it until it ends. Starfish starts for
that entry and stops when the entry ends. A browser that hangs therefore
cannot affect the next entry.

## Why use Node.js to run the behavior tests

The runner is Python. Node is here because the behavior tests are Chromium's
`.js` files. We do not change those files, so we need a tool that runs
JavaScript. If we rewrote them in Python, we would also decide what each test
checks. Chromium decided that already.

## Files

| File | What it does |
| --- | --- |
| `run.py` | Command line, layer choice, worker pool, progress and stats |
| `driver/testlist.py` | Reads and writes a list, and locks it for one run |
| `driver/launcher.py` | Finds a build, starts and stops Starfish, cleans up |
| `driver/static_server.py` | Serves Starfish internal test pages and fixture responses |
| `driver/blink_service.py` | Checks the external Blink server and defines its origin |
| `driver/client.py` | HTTP discovery, a WebSocket, and one CDP call |
| `driver/commands.py` | Turns the protocol JSON into the schema layer's cases |
| `driver/case.py` | Runs one schema case: send, then check the response |
| `driver/behavior.py` | Runs one behavior test under Node and diffs output |
| `driver/node/main.mjs` | Loads Chromium's harness and the test under Node |
| `driver/node/session_fanout.mjs` | Temporary: sends a reused session id's messages to every harness Session |
| `driver/node/websocket.mjs` | The WebSocket the Node side speaks |

No file here imports Starfish. The tests reach the build only through the CDP
endpoint, like any other client.

## What a worker does

Both layers start a browser the same way. They differ in who checks the
result.

**schema**, in Python:

1. `launcher` starts Starfish and waits for the endpoint to answer.
2. `client` opens the WebSocket. Most commands are sent without parameters.
   DOM node queries that require an identifier resolve a fixture element.
   The geometry cases use its `backendNodeId`; the others use its `nodeId`.
3. `case` checks that every field the protocol requires is in the response.

**behavior**, in Node:

1. `run.py` checks Apache if Blink tests are selected and starts the Python
   server if internal tests are selected.
2. `launcher` starts Starfish and waits for the endpoint to answer.
3. `behavior` reads the browser WebSocket URL and starts
   `node main.mjs <ws-url> <suite-dir> <test.js> <target-base-url> <timeout>`.
4. Node loads harness helper scripts from local files, but resolves
   `TestRunner.url()` navigation below the test's HTTP suite directory.
5. `behavior` compares Node's log with the test's `-expected.txt`. It reports
   the first line that differs.

The Node side has its own notes in
[driver/node/README.md](driver/node/README.md).

## Test data

The test cases are not written here. They live in `tests/cdp/` and the
`third_party/blink` checkout, and each is fixed to one upstream revision.

| Path | Source | Used by |
| --- | --- | --- |
| `tests/cdp/protocol/` | ChromeDevTools/devtools-protocol | schema |
| `web_tests/http/tests/inspector-protocol/` in the `third_party/blink` checkout | chromium/chromium | behavior |

`tests/cdp/protocol/revision.txt` and the pin of `third_party/blink` name those
revisions. A run writes the revision into the
list, so you can tell which upstream a list was built from.

## State a run keeps

| Where | What | Removed |
| --- | --- | --- |
| `testlist-<layer>.json` | The list, and the last result of each entry | Kept: it is the output |
| `testlist-<layer>.json.lock` | The pid that holds the list | When the run ends |
| `testlist-<layer>.json.<pid>.partial` | The save in progress | On every save |
| `.tmp/test-cdp/<pid>/<random>/` | One browser's HOME: cookies, storage, cache | When the entry ends |
| `127.0.0.1:8000` | Apache server for Blink tests | Managed outside the runner |
| `127.0.0.1:8001` | Python server for internal tests | When the behavior pool ends |

The list is saved after every entry. A run that is killed therefore keeps its
results so far. The other files are temporary. Ctrl-C leaves a lock file and a
storage directory behind, and the next run deletes the ones a dead pid owned.

The private homes and both sweeps come from
[`tool/common/storage.py`](../common/storage.py), which the CLI suite uses
too. The owner stamp there is one name for every suite, so whichever suite
runs next also clears what an interrupted run of the other one left.

See [TESTLIST.md](TESTLIST.md) for the fields inside a list.
