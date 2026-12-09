#!/usr/bin/env python3

"""Serve the pages used by Chromium's CDP behavior tests over HTTP."""

import contextlib
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import os
import pathlib
import threading
import time
from types import MappingProxyType
from urllib.parse import quote

from . import launcher

# Chromium's behavior tests expect their pages at this address.
HOST = "127.0.0.1"
PORT = 8000
DOCUMENT_ROOT = launcher.REPOSITORY_DIR / "tests" / "cdp"
# Chromium's suite comes from the third_party/blink checkout, and its tests
# expect their pages under this URL path.
INSPECTOR_ROOT = (launcher.REPOSITORY_DIR /
                  "third_party/blink/third_party/blink/web_tests/http/tests"
                  "/inspector-protocol")
INSPECTOR_URL_PATH = "/inspector-protocol"

_EMPTY_RESPONSES = MappingProxyType({})


def target_base_url(test_path):
    """Return the HTTP directory that TestRunner.url() should resolve from."""
    parent = pathlib.Path(os.path.abspath(test_path)).parent
    if parent.is_relative_to(INSPECTOR_ROOT):
        relative = pathlib.PurePosixPath(
            INSPECTOR_URL_PATH.lstrip("/")
        ) / parent.relative_to(INSPECTOR_ROOT).as_posix()
    else:
        relative = parent.relative_to(DOCUMENT_ROOT)
    return "http://%s:%d/%s/" % (HOST, PORT,
                                 quote(relative.as_posix(), safe="/"))


class _QuietHandler(SimpleHTTPRequestHandler):
    """Serve files without logging each request."""

    def __init__(self, *args, responses, **kwargs):
        self._responses = responses
        super().__init__(*args, **kwargs)

    def do_GET(self):
        # BaseHTTPRequestHandler normalizes a leading // in self.path.
        # Match the original request target, not an alias of a fixture URL.
        target = self.requestline.split()[1]
        response = self._responses.get(("GET", target))
        if response is None:
            super().do_GET()
            return
        body = response.body
        if response.echo_x_devtools_test:
            # The selected PHP original reads one CGI variable. Do not use
            # the query to choose a header or reflect a folded field value.
            values = self.headers.get_all("X-DevTools-Test", [])
            value = values[0] if values else "<not set>"
            if (len(values) > 1 or len(value) > 1024 or
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in value)):
                self.send_error(400)
                return
            # HTTP header parsing uses ISO-8859-1, so recover the wire bytes.
            body = ("HTTP_X_DEVTOOLS_TEST: " + value + "\n").encode("iso-8859-1")
        self.send_response(response.status)
        for name, value in response.headers:
            self.send_header(name, value)
        # Content-Length would let the client finish before the delayed EOF.
        if not response.eof_delay_ms and response.status not in (204, 304):
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if body:
            self.wfile.write(body)
        if response.eof_delay_ms:
            self.wfile.flush()
            time.sleep(response.eof_delay_ms / 1000)
            self.close_connection = True

    def log_message(self, _format, *args):
        pass

    def translate_path(self, path):
        root = self.directory
        if path.startswith(INSPECTOR_URL_PATH + "/"):
            self.directory = str(INSPECTOR_ROOT)
            path = path[len(INSPECTOR_URL_PATH):]
        try:
            return super().translate_path(path)
        finally:
            self.directory = root


@contextlib.contextmanager
def running(document_root=DOCUMENT_ROOT, *, responses=_EMPTY_RESPONSES):
    """Serve static files and selected responses on HOST:PORT."""
    handler = partial(_QuietHandler, directory=str(document_root),
                      responses=responses)
    server = ThreadingHTTPServer((HOST, PORT), handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield "http://%s:%d" % server.server_address
    finally:
        server.shutdown()
        server.server_close()
