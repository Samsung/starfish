#!/usr/bin/env python3

import json
import pathlib
import subprocess
import sys
import unittest
from types import SimpleNamespace
from unittest.mock import patch

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR.parent))

from driver import behavior, launcher
from run import select_build_tests


class BuildSelectionTest(unittest.TestCase):
    def test_build_requirements_select_without_naming_tests(self):
        names = ["regular.js", "font.js"]
        requirements = {"font.js": {"HEADLESS_ACCURATE_LAYOUT": 1}}
        args = SimpleNamespace(starfish=pathlib.Path("Starfish"),
                               require_build_option=None)
        with patch("run.read_build_info", return_value={
            "BACKEND": "glib_headless", "HEADLESS_ACCURATE_LAYOUT": 0
        }):
            self.assertEqual((["regular.js"], {"font.js"}),
                             select_build_tests(args, names, requirements))
        args.require_build_option = "HEADLESS_ACCURATE_LAYOUT=1"
        with patch("run.read_build_info", return_value={
            "BACKEND": "glib_headless", "HEADLESS_ACCURATE_LAYOUT": 1
        }):
            self.assertEqual((["font.js"], set()),
                             select_build_tests(args, names, requirements))
        args.require_build_option = None
        with patch("run.read_build_info", return_value={
            "BACKEND": "glib_cairo_gl", "HEADLESS_ACCURATE_LAYOUT": 0
        }):
            self.assertEqual((names, set()),
                             select_build_tests(args, names, requirements))


class BehaviorReasonTest(unittest.TestCase):
    def test_output_difference_does_not_store_the_repository_path(self):
        local_url = (
            launcher.REPOSITORY_DIR
            / "third_party/blink/third_party/blink/web_tests/http/tests/inspector-protocol/resources/test-page.html"
        ).as_uri()
        error = AssertionError(
            "line 4: expected 'current location: "
            "http://127.0.0.1:8000/inspector-protocol/resources/test-page.html', "
            "got 'current location: %s'" % local_url
        )

        category, detail = behavior.reason(error)

        self.assertEqual("output-differs", category)
        self.assertNotIn(str(launcher.REPOSITORY_DIR), detail)
        self.assertIn("file://<repo>/third_party/blink/third_party/blink/web_tests/http/tests/inspector-protocol/", detail)

    def test_harness_error_does_not_store_the_repository_path(self):
        script = (
            launcher.REPOSITORY_DIR
            / "third_party/blink/third_party/blink/web_tests/http/tests/inspector-protocol/example/example.js"
        )

        category, detail = behavior.reason(
            RuntimeError("node exited 1: %s:23" % script)
        )

        self.assertEqual("harness-error", category)
        self.assertNotIn(str(launcher.REPOSITORY_DIR), detail)
        self.assertEqual(
            "node exited 1: <repo>/third_party/blink/third_party/blink/web_tests/http/tests/inspector-protocol/"
            "example/example.js:23",
            detail,
        )


class TargetBaseURLTest(unittest.TestCase):
    def test_upstream_and_internal_test_paths_use_posix_http_bases(self):
        cases = (
            (
                'accessibility/accessibility-getRootNode.js', False,
                "http://127.0.0.1:8000/inspector-protocol/accessibility/",
            ),
            (
                'page/internal-case.js', True,
                'http://127.0.0.1:8001/inspector-protocol-internal/page/',
            ),
        )

        for entry, internal, expected in cases:
            with self.subTest(entry=entry):
                self.assertEqual(expected, behavior.target_base_url(entry, internal))


class SessionFanoutTest(unittest.TestCase):
    def test_duplicate_sessions_fan_out_until_successful_disconnect(self):
        module_url = (
            SCRIPT_DIR / "driver/node/session_fanout.mjs"
        ).resolve().as_uri()
        script = """
import { installSessionFanout } from __MODULE__;

const sessions = new Map();
installSessionFanout(sessions);
const events = [];
const makeSession = name => ({
  _dispatchMessage(message) {
    events.push(`${name}:${message.method}`);
  },
  async disconnect() {
    return `${name}:disconnected`;
  },
});
const first = makeSession('first');
const second = makeSession('second');
sessions.set('wire-session', first);
sessions.set('wire-session', second);

const dispatch = message => {
  sessions.get(message.sessionId)?._dispatchMessage(message);
};
const assert = (condition, message) => {
  if (!condition)
    throw new Error(message);
};

dispatch({sessionId: 'wire-session', method: 'Event.active'});
assert(events.join(',') === 'first:Event.active,second:Event.active',
       'active duplicate sessions did not each receive one event');

assert(await first.disconnect() === 'first:disconnected',
       'disconnect result was not preserved');
dispatch({sessionId: 'wire-session', method: 'Event.remaining'});
assert(events.join(',') ===
       'first:Event.active,second:Event.active,second:Event.remaining',
       'disconnected session received an event or remaining session did not');

await second.disconnect();
assert(!sessions.has('wire-session'),
       'empty session group left a dispatcher behind');
console.log('ok');
""".replace("__MODULE__", json.dumps(module_url))

        result = subprocess.run(
            ["node", "--input-type=module", "--eval", script],
            capture_output=True,
            text=True,
            timeout=10,
        )

        self.assertEqual(0, result.returncode, result.stderr)
        self.assertEqual("ok", result.stdout.strip())


if __name__ == "__main__":
    unittest.main()
