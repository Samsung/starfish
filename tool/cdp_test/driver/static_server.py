"""Serve Starfish-owned CDP test pages and responses on loopback."""

import contextlib
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import pathlib
import threading
import time
from urllib.parse import unquote, urlsplit

from . import launcher

HOST = '127.0.0.1'
PORT = 8001
ORIGIN = f'http://{HOST}:{PORT}'
DOCUMENT_ROOT = launcher.REPOSITORY_DIR / 'tests' / 'cdp'
INTERNAL_PATH = '/inspector-protocol-internal/'


class _InternalHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, responses, **kwargs):
        self._responses = responses
        super().__init__(*args, **kwargs)

    def do_GET(self):
        self._handle()

    def do_HEAD(self):
        self._handle()

    def _handle(self):
        target = self.requestline.split()[1]
        path = unquote(urlsplit('http://internal.test' + target).path)
        if not target.startswith(INTERNAL_PATH) or '..' in path.split('/'):
            self.send_error(404)
            return
        response = self._responses.get((self.command, target))
        if response is None:
            if self.command == 'GET':
                super().do_GET()
            else:
                super().do_HEAD()
            return
        if response.header_delay_ms:
            time.sleep(response.header_delay_ms / 1000)
        self.send_response(response.status)
        for name, value in response.headers:
            self.send_header(name, value)
        if not response.eof_delay_ms and response.status not in (204, 304):
            self.send_header('Content-Length', str(len(response.body)))
        self.end_headers()
        if response.body:
            self.wfile.write(response.body)
        if response.eof_delay_ms:
            self.wfile.flush()
            time.sleep(response.eof_delay_ms / 1000)
            self.close_connection = True

    def translate_path(self, path):
        translated = super().translate_path(path)
        root = (pathlib.Path(self.directory) / INTERNAL_PATH.strip('/')).resolve()
        if not pathlib.Path(translated).resolve().is_relative_to(root):
            return str(root / '__invalid_internal_path__')
        return translated

    def log_message(self, _format, *args):
        pass


@contextlib.contextmanager
def running(responses, document_root=DOCUMENT_ROOT):
    handler = partial(_InternalHandler, directory=str(document_root), responses=responses)
    server = ThreadingHTTPServer((HOST, PORT), handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield
    finally:
        server.shutdown()
        server.server_close()
