#!/usr/bin/env python3
# Copyright (c) 2026-present Samsung Electronics Co., Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""On-demand Web Platform Tests server for local/CI test runs.

Wraps a pinned `wpt serve` checkout as a context manager so a WPT suite can
spin the server up only while it runs and tear it down cleanly afterwards --
replacing the legacy always-on external server.

Reliability notes (learned the hard way):
  * `wpt serve` forks many per-port subprocesses; if even one alt-port (e.g.
    8444) is still held by a previous run it aborts the WHOLE server. So we
    start it in its own session and kill the entire process group on exit,
    then wait for the ports to actually free before returning.
  * Startup is only considered healthy after several consecutive good probes;
    we also fail fast if the process dies during boot.

Prerequisite: WPT subdomains must resolve to loopback. Generate once with
    python3 <wpt_root>/wpt make-hosts-file | sudo tee -a /etc/hosts
"""

import os
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager
from http.client import HTTPConnection, HTTPSConnection, HTTPException

from wpt_urls import HOST, HTTP_PORT, HTTPS_PORT
# Ports that must be free for `wpt serve` to come up fully.
REQUIRED_PORTS = (8000, 8001, 8443, 8444, 9000)

_HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(_HERE, os.pardir, os.pardir))  # tool/
from repo_paths import REPO_ROOT as _REPO_ROOT  # noqa: E402

DEFAULT_TEST_TIMEOUT = 60
DEFAULT_INJECT = os.path.join(_REPO_ROOT, "tool", "wpt", "inject_report.js")
# Pinned WPT checkout (the `third_party/wpt` submodule). Override with WPT_ROOT.
DEFAULT_WPT_ROOT = os.environ.get(
    "WPT_ROOT", os.path.join(_REPO_ROOT, "third_party", "wpt"))


def wpt_direct_env():
    """Copy of the environment that reaches the WPT hosts without a proxy.

    They resolve to loopback, so every process requesting them (wpt serve,
    Starfish, the worker daemons) needs this on a machine with a proxy set.
    """
    env = dict(os.environ)
    wpt_domains = ".web-platform.test,.not-web-platform.test"
    for key in ("no_proxy", "NO_PROXY"):
        existing = env.get(key, "")
        env[key] = (existing + "," + wpt_domains) if existing else wpt_domains
    return env


def _port_open(port, host="127.0.0.1", timeout=0.5):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.settimeout(timeout)
        return s.connect_ex((host, port)) == 0


def _http_ok(path="/", timeout=2.0, https=False):
    conn = None
    try:
        if https:
            # The local WPT server uses a fixture CA, as in wpt_audit.py.
            conn = HTTPSConnection(HOST, HTTPS_PORT, timeout=timeout,
                                   context=ssl._create_unverified_context())
        else:
            conn = HTTPConnection(HOST, HTTP_PORT, timeout=timeout)
        conn.request("GET", path)
        return conn.getresponse().status == 200
    except (OSError, HTTPException):
        return False
    finally:
        if conn is not None:
            conn.close()


def _wait_ports_free(timeout=15):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if not any(_port_open(p) for p in REQUIRED_PORTS):
            return True
        time.sleep(0.5)
    return False


def _port_owner_pid(port):
    """Best-effort PID of the process listening on `port` (None if unknown)."""
    try:
        out = subprocess.check_output(
            ["ss", "-ltnp"], stderr=subprocess.DEVNULL).decode()
    except (OSError, subprocess.CalledProcessError):
        return None
    for line in out.splitlines():
        if (":%d " % port) in line and "pid=" in line:
            try:
                return int(line.split("pid=", 1)[1].split(",", 1)[0])
            except (ValueError, IndexError):
                return None
    return None


def _reclaim_ports(verbose=False):
    """Kill a stale `wpt serve` still holding our ports.

    A lingering server answers health probes, which would otherwise fool us
    into "succeeding" against the wrong server while our own boot silently
    aborts on a port collision. Kill the whole process group of the listener.
    """
    pid = _port_owner_pid(HTTP_PORT)
    if pid is None:
        return
    if verbose:
        print("[wpt] reclaiming port %d from stale pid %d" % (HTTP_PORT, pid),
              file=sys.stderr)
    try:
        os.killpg(os.getpgid(pid), signal.SIGKILL)
    except OSError:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    _wait_ports_free(timeout=15)


class WptServerError(RuntimeError):
    pass


def inject_script_for(mode):
    """The bridge script to inject for a run of `mode` tests, or None.

    Reftests are judged from the shell's own screenshot and need no bridge.
    Injecting it anyway is harmful: `wpt serve --inject-script` places the
    tag at a character offset into the raw bytes, so a page that starts
    with a UTF-8 BOM gets its doctype split (`<!DOCTYPE htm<script>...`)
    and renders the script source as text. A test and its reference then
    both show that text and "match" without testing anything.
    """
    return None if mode == "reftest" else DEFAULT_INJECT


@contextmanager
def wpt_serve(wpt_root, inject_script=DEFAULT_INJECT, http2=True,
              startup_timeout=60, verbose=False, inject_html=False):
    """Run `wpt serve` for the duration of the with-block.

    The HTTP/2 server stays on: `--no-h2` leaves `ports.h2` empty, and any
    page whose template reads `{{ports[h2][0]}}` -- every WebSocket test via
    websockets/constants.sub.js -- then fails to render with an IndexError
    before the engine is involved.

    Raises WptServerError if the server fails to come up healthy.
    """
    wpt_bin = os.path.join(wpt_root, "wpt")
    if not os.path.isfile(wpt_bin):
        raise WptServerError("no wpt checkout at %s (missing ./wpt)" % wpt_root)

    # A previous server (healthy-looking or not) holding our ports would make
    # our own boot abort on a collision while health probes hit the stale one.
    if _port_open(HTTP_PORT):
        _reclaim_ports(verbose=verbose)

    # wpt_serve_main.py is `wpt serve` with its injector fixed for responses
    # that carry no Content-Type (see that file).
    cmd = [sys.executable, os.path.join(_HERE, "wpt_serve_main.py"), "serve"]
    if not http2:
        cmd.append("--no-h2")
    alias_dir = None
    if inject_script:
        # Testharness uses its vendor hook. The upstream HTML injector also
        # wraps non-HTML endpoints and turns redirects without Content-Type
        # into a 500, changing the response under test. Crashtests need the
        # inline reporter since they do not load the vendor hook.
        if inject_html:
            cmd += ["--inject-script", inject_script]
        alias_dir = tempfile.mkdtemp(prefix="wpt_alias_")
        shutil.copyfile(inject_script,
                        os.path.join(alias_dir, "testharnessreport.js"))
        # The checkout's testdriver-vendor.js is an empty placeholder each
        # vendor replaces; serve Starfish's adapter in its place.
        shutil.copyfile(os.path.join(_REPO_ROOT, "tool", "wpt",
                                     "testdriver-vendor.js"),
                        os.path.join(alias_dir, "testdriver-vendor.js"))
        with open(os.path.join(alias_dir, "aliases.txt"), "w") as f:
            f.write("/resources/testharnessreport.js, %s\n" % alias_dir)
            f.write("/resources/testdriver-vendor.js, %s\n" % alias_dir)
        cmd += ["--alias_file", os.path.join(alias_dir, "aliases.txt")]

    log = open("/tmp/wpt_serve.log", "w")
    proc = subprocess.Popen(cmd, cwd=wpt_root, stdout=log, stderr=subprocess.STDOUT,
                            stdin=subprocess.DEVNULL, start_new_session=True,
                            env=wpt_direct_env())
    try:
        good = 0
        deadline = time.time() + startup_timeout
        while time.time() < deadline:
            if proc.poll() is not None:
                raise WptServerError(
                    "wpt serve exited during startup (code %s); see /tmp/wpt_serve.log"
                    % proc.returncode)
            if _http_ok("/") and _http_ok("/", https=True):
                good += 1
                if good >= 3:
                    break
            else:
                good = 0
            time.sleep(1)
        else:
            raise WptServerError(
                "wpt serve did not become healthy within %ss" % startup_timeout)
        if verbose:
            print("[wpt] serving on http://%s:%d and https://%s:%d (pid %d)"
                  % (HOST, HTTP_PORT, HOST, HTTPS_PORT, proc.pid), file=sys.stderr)
        yield "http://%s:%d" % (HOST, HTTP_PORT)
    finally:
        _terminate(proc, verbose=verbose)
        log.close()
        if alias_dir is not None:
            shutil.rmtree(alias_dir, ignore_errors=True)


def _terminate(proc, verbose=False):
    if proc.poll() is None:
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGTERM)
        except OSError:
            pass
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            except OSError:
                pass
    if not _wait_ports_free(timeout=15) and verbose:
        print("[wpt] warning: ports still busy after teardown", file=sys.stderr)


def _main(argv):
    import argparse
    p = argparse.ArgumentParser(description="Run wpt serve on demand.")
    p.add_argument("--wpt-root", default=DEFAULT_WPT_ROOT,
                   help="path to the wpt checkout (default: third_party/wpt)")
    p.add_argument("--inject", default=DEFAULT_INJECT)
    p.add_argument("--duration", type=int, default=0,
                   help="seconds to stay up (0 = until Ctrl-C)")
    args = p.parse_args(argv)
    if not args.wpt_root:
        p.error("--wpt-root or WPT_ROOT is required")

    # A plain `kill` of this process must still tear down the whole `wpt serve`
    # group: Python's default SIGTERM action skips the context manager's
    # cleanup, which leaves the per-port servers running and the next server
    # unable to come up. A repeated SIGTERM is ignored so it cannot interrupt
    # that teardown halfway and leave the same orphans.
    def exit_on_sigterm(signum, frame):
        signal.signal(signal.SIGTERM, signal.SIG_IGN)
        sys.exit(143)

    signal.signal(signal.SIGTERM, exit_on_sigterm)

    with wpt_serve(args.wpt_root, inject_script=args.inject, verbose=True):
        if args.duration:
            time.sleep(args.duration)
        else:
            print("Serving; press Ctrl-C to stop.", file=sys.stderr)
            try:
                while True:
                    time.sleep(3600)
            except KeyboardInterrupt:
                pass
    return 0


if __name__ == "__main__":
    sys.exit(_main(sys.argv[1:]))
