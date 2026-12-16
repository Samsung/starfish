// Run one Chromium inspector-protocol test and print its log to stdout.
//
// Chromium's inspector-protocol-test.js runs unmodified. It already takes
// log, completeTest and fetch as constructor arguments, and sends every
// outbound protocol message through DevToolsHost.sendMessageToEmbedder, so
// that function plus those three callbacks is the whole surface to supply.
// Its log formatting, which every -expected.txt is diffed against, is
// therefore Chromium's own.
//
// Usage: node driver/node/main.mjs <ws-url> <suite-dir> <test.js>
//        <target-base-url> [timeout]

import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import vm from 'node:vm';

import { installSessionFanout } from './session_fanout.mjs';
import { WebSocketClient } from './websocket.mjs';

const [
  wsUrl, suiteDir, testPath, targetBaseURLArg, timeoutArg,
] = process.argv.slice(2);
if (!wsUrl || !suiteDir || !testPath || !targetBaseURLArg) {
  console.error(
    'usage: main.mjs <ws-url> <suite-dir> <test.js> '
    + '<target-base-url> [timeout-seconds]');
  process.exit(2);
}
const timeoutMs = (Number(timeoutArg) || 30) * 1000;

// The suite, including the harness Chromium ships with it, is checked out in
// the third_party/blink checkout rather than beside this file.
const VENDORED = resolve(suiteDir, 'resources/inspector-protocol-test.js');

const output = [];
let finish;
const finished = new Promise((resolve_) => { finish = resolve_; });
let socket;

// In content_shell a test script runs in a real browser context, so it may
// reach for any web platform global. Node has most of them, and leaving one
// out fails the test here before it sends a single CDP message. Pass through
// everything Node already provides rather than guessing what tests use.
const WEB_GLOBALS = [
  'atob', 'btoa', 'AbortController', 'AbortSignal', 'Blob', 'ByteLengthQueuingStrategy',
  'CompressionStream', 'CountQueuingStrategy', 'crypto', 'Crypto', 'CryptoKey',
  'CustomEvent', 'DecompressionStream', 'DOMException', 'Event', 'EventTarget',
  'fetch', 'File', 'FormData', 'Headers', 'MessageChannel', 'MessageEvent',
  'MessagePort', 'performance', 'ReadableStream', 'Request', 'Response',
  'structuredClone', 'SubtleCrypto', 'TextDecoderStream', 'TextEncoderStream',
  'TransformStream', 'WebSocket', 'WritableStream',
];

// Absolute URLs and the initial target stay on the selected suite's server.
const targetNavigationBaseURL = new URL(targetBaseURLArg);
const TEST_ORIGIN = targetNavigationBaseURL.origin;
const suitePath = targetNavigationBaseURL.pathname.split('/')[1];
const DUMMY_PAGE_URL =
  `${TEST_ORIGIN}/${suitePath}/resources/inspector-protocol-page.html`;

const sandbox = {
  console,
  setTimeout, clearTimeout, setInterval, clearInterval, queueMicrotask,
  URL, URLSearchParams, TextEncoder, TextDecoder,
  DevToolsHost: {
    // Match content_shell's initial page URL. Tests expose this URL through
    // protocol results even when they replace the page with document.write.
    dummyPageURL: DUMMY_PAGE_URL,
    sendMessageToEmbedder(json) {
      const message = JSON.parse(json);
      if (message.method === 'dispatchProtocolMessage') {
        socket.send(message.params[0]);
      }
      // Other embedder messages, such as setAllowUnsafeOperations, have no
      // meaning outside content_shell.
    },
  },
  // A test script runs in a page under content_shell, so the DOM interface
  // objects are globals there. Node is not one of the globals Node.js has.
  // Only the nodeType constants are read, so the values come from the DOM
  // standard rather than from an implementation.
  Node: {
    ELEMENT_NODE: 1,
    ATTRIBUTE_NODE: 2,
    TEXT_NODE: 3,
    CDATA_SECTION_NODE: 4,
    ENTITY_REFERENCE_NODE: 5,
    ENTITY_NODE: 6,
    PROCESSING_INSTRUCTION_NODE: 7,
    COMMENT_NODE: 8,
    DOCUMENT_NODE: 9,
    DOCUMENT_TYPE_NODE: 10,
    DOCUMENT_FRAGMENT_NODE: 11,
    NOTATION_NODE: 12,
  },
  // Load-time stubs. The DevToolsAPI statics that would touch document or
  // XMLHttpRequest are all replaced below, so these need only exist.
  window: { addEventListener() {}, location: { search: '', href: '' } },
  self: { origin: TEST_ORIGIN },
  document: {},
  location: { search: '', href: '', origin: TEST_ORIGIN },
};
for (const name of WEB_GLOBALS) {
  if (name in globalThis) {
    sandbox[name] = globalThis[name];
  }
}
sandbox.globalThis = sandbox;
vm.createContext(sandbox);

// Append an epilogue instead of editing the vendored file: a top-level class
// declaration is not a property of the context, so it is otherwise
// unreachable from here.
const source = readFileSync(VENDORED, 'utf8')
  + '\nglobalThis.__harness = { TestRunner, DevToolsAPI };\n';
vm.runInContext(source, sandbox, { filename: VENDORED });
const { TestRunner, DevToolsAPI } = sandbox.__harness;

// FIXME: Temporary workaround. Remove it when Starfish supports multiple
// sessions. See session_fanout.mjs.
installSessionFanout(DevToolsAPI._sessions);

DevToolsAPI._log = (text) => { output.push(String(text)); };
DevToolsAPI._completeTest = () => { finish(); };
DevToolsAPI._fetch = async (url) => {
  const path = url.startsWith('file://') ? fileURLToPath(url) : url;
  return readFileSync(path, 'utf8');
};

async function report(exitCode) {
  // The Python driver captures stdout through a pipe. Wait for the write
  // before exiting so large test logs survive pipe backpressure.
  await new Promise((resolveWrite, rejectWrite) => {
    process.stdout.write(output.join('\n') + '\n', (error) => {
      if (error)
        rejectWrite(error);
      else
        resolveWrite();
    });
  });
  process.exit(exitCode);
}

// A socket read can contain several messages. Dispatch each as a separate
// task, like browser WebSocket messages, so promise continuations can install
// the next listener before the next message is dispatched.
const pendingMessages = [];
function dispatchNextMessage() {
  const text = pendingMessages[0];
  try {
    DevToolsAPI.dispatchMessage(text);
  } catch (error) {
    output.push(`Error dispatching message: ${error}`);
    finish();
  }
  pendingMessages.shift();
  if (pendingMessages.length)
    setImmediate(dispatchNextMessage);
}

socket = new WebSocketClient(
  (text) => {
    pendingMessages.push(text);
    if (pendingMessages.length === 1)
      setImmediate(dispatchNextMessage);
  },
  (error) => {
    output.push(`WebSocket error: ${error.message}`);
    finish();
  });

try {
  await socket.connect(wsUrl, timeoutMs);
} catch (error) {
  output.push(`Could not connect to ${wsUrl}: ${error.message}`);
  await report(1);
}

// Harness helpers remain local files loaded by Node. Target navigation goes
// through the selected suite's HTTP server.
const localTestBaseURL = pathToFileURL(dirname(resolve(testPath))).href + '/';
const runner = new TestRunner(
  localTestBaseURL, targetNavigationBaseURL.href,
  DevToolsAPI._log, DevToolsAPI._completeTest, DevToolsAPI._fetch,
  new URLSearchParams(''));

// A test file is already a parenthesized function expression, sometimes with
// a trailing semicolon. Evaluate it as is, exactly as content_shell does, and
// take the completion value. Adding another pair of parentheses here breaks
// every file that ends in ");".
const testFunction = vm.runInContext(
  readFileSync(testPath, 'utf8'), sandbox, { filename: testPath });
if (typeof testFunction !== 'function') {
  output.push(`Test script did not evaluate to a function: ${testPath}`);
  await report(1);
}

const timer = setTimeout(() => {
  output.push('HARNESS TIMEOUT');
  finish();
}, timeoutMs);

try {
  // A test signals completion through completeTest, which may happen before
  // or after its own promise settles, so wait for whichever comes first and
  // then for completion.
  await Promise.race([Promise.resolve(testFunction(runner)), finished]);
  await Promise.race([
    finished,
    new Promise((ok) => setTimeout(ok, timeoutMs)),
  ]);
} catch (error) {
  output.push(`Error while executing test script: ${error}\n${error.stack}`);
}
clearTimeout(timer);
socket.close();
await report(0);
