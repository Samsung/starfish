#!/usr/bin/env python3
"""Translate agent-browser's native test launch handshake to LWE CDP."""

import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import time
from urllib.parse import urlsplit
from urllib.request import ProxyHandler, build_opener


def main():
    prefix = '--user-data-dir='
    profile = next((arg[len(prefix):] for arg in sys.argv[1:] if arg.startswith(prefix)), None)
    if not profile:
        raise RuntimeError('agent-browser did not supply a test profile')

    with socket.socket() as listener:
        listener.bind(('127.0.0.1', 0))
        port = listener.getsockname()[1]
    env = dict(os.environ, HOME=profile, STARFISH_ENABLE_CDP='1', STARFISH_CDP_PORT=str(port))
    # Keep LWE in the same process group that the upstream launcher owns.
    with subprocess.Popen([env['STARFISH_E2E_LWE'], 'about:blank', '--headless'], env=env) as child:
        try:
            opener = build_opener(ProxyHandler({}))
            endpoint = f'http://127.0.0.1:{port}/json/version'
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if child.poll() is not None:
                    raise RuntimeError(f'LWE exited before CDP was ready ({child.returncode})')
                try:
                    with opener.open(endpoint, timeout=.3) as response:
                        info = json.load(response)
                except (OSError, ValueError):
                    time.sleep(.05)
                    continue
                url = urlsplit(info['webSocketDebuggerUrl'])
                if (not info['Browser'].startswith('Starfish/') or url.scheme != 'ws'
                        or url.hostname != '127.0.0.1' or url.port != port):
                    raise RuntimeError('unexpected LWE CDP endpoint')
                # The upstream launcher expects Chrome's port and WebSocket
                # path in this file before it attaches to the browser.
                active = Path(profile) / 'DevToolsActivePort'
                pending = active.with_suffix('.tmp')
                pending.write_text(f'{port}\n{url.path or "/"}\n', encoding='ascii')
                pending.replace(active)
                with open(env['STARFISH_E2E_LAUNCH_LOG'], 'a', encoding='utf-8') as log:
                    log.write(json.dumps({'browser': info['Browser'], 'pid': child.pid}) + '\n')
                return child.wait()
            raise RuntimeError('LWE CDP discovery timed out')
        finally:
            if child.poll() is None:
                child.terminate()
                try:
                    child.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    child.kill()


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, KeyError, RuntimeError) as error:
        sys.exit(str(error))
