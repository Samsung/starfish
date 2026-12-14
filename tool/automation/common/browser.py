"""Shared browser process and agent-browser CDP session management."""
import argparse
import json
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request
import uuid

ENGINES = {'lwe': 'LWE', 'lightpanda': 'Lightpanda', 'chrome-shell': 'Chrome-headless-shell',
           'chrome': 'Chrome-headless'}


def parse_targets(value):
    aliases = {'all': list(ENGINES), 'both': ['lwe', 'chrome']}
    selected = aliases.get(value, [target.strip() for target in value.split(',')])
    if any(target not in ENGINES for target in selected):
        raise argparse.ArgumentTypeError(f'use all, both, or a comma-separated list of {", ".join(ENGINES)}')
    if len(set(selected)) != len(selected):
        raise argparse.ArgumentTypeError('do not repeat a browser in --target')
    return selected


def add_options(parser):
    parser.add_argument('--target', type=parse_targets, default='all',
                        help='all, both, or a comma-separated browser list')
    parser.add_argument('--lwe-bin', default='out/headless/bin/lightweight-web-engine')
    parser.add_argument('--lightpanda-bin', default='lightpanda')
    parser.add_argument('--chrome-bin', default='google-chrome')
    parser.add_argument('--chrome-shell-bin', default='chrome-headless-shell')
    parser.add_argument('--report')


def targets(args):
    return args.target


def check_dependencies(args, selected):
    missing = []
    hints = {'lwe': 'Build LWE with CDP enabled; see README.md.',
             'lightpanda': 'Install Lightpanda, for example: brew install lightpanda.',
             'chrome': 'Install Google Chrome.',
             'chrome-shell': 'Install chrome-headless-shell from Chrome for Testing.'}
    for target in selected:
        path = getattr(args, target.replace('-', '_') + '_bin')
        if not shutil.which(path):
            missing.append(f'{ENGINES[target]}: {path}\n  {hints[target]} Use --{target}-bin PATH to select it.')
    if not shutil.which('agent-browser'):
        missing.append('agent-browser: not found\n  Install: npm install -g agent-browser@0.31.1')
    if missing:
        raise RuntimeError('Required executables are missing:\n' + '\n'.join(missing))


def elapsed(start):
    return round((time.monotonic() - start) * 1000)


class Browser:
    def __init__(self, target, args):
        self.target, self.args = target, args
        self.steps = []
        self.process = None
        self.session = 'starfish-e2e-' + uuid.uuid4().hex
        self.temp = None
        self.log = None

    def __enter__(self):
        start = time.monotonic()
        try:
            self.temp = tempfile.TemporaryDirectory(prefix='starfish-e2e-')
            with socket.socket() as sock:
                sock.bind(('127.0.0.1', 0))
                self.port = sock.getsockname()[1]
            env = os.environ.copy()
            binary = getattr(self.args, self.target.replace('-', '_') + '_bin')
            if self.target == 'lwe':
                env.update(HOME=self.temp.name, STARFISH_ENABLE_CDP='1', STARFISH_CDP_PORT=str(self.port))
                cmd = [binary, 'about:blank', '--headless']
            elif self.target == 'lightpanda':
                env['LIGHTPANDA_DISABLE_TELEMETRY'] = 'true'
                cmd = [binary, 'serve', '--host', '127.0.0.1', '--port', str(self.port)]
            else:
                cmd = [binary, '--headless', f'--user-data-dir={self.temp.name}',
                       '--remote-debugging-address=127.0.0.1', f'--remote-debugging-port={self.port}', 'about:blank']
            self.log = tempfile.TemporaryFile(mode='w+t')
            self.process = subprocess.Popen(cmd, env=env, start_new_session=True, stdout=self.log, stderr=self.log)
            deadline = time.monotonic() + 10
            prefix = {'lwe': 'Starfish/', 'lightpanda': 'Lightpanda/', 'chrome': 'Chrome/',
                      'chrome-shell': 'HeadlessChrome/'}[self.target]
            while time.monotonic() < deadline:
                if self.process.poll() is not None:
                    raise RuntimeError(f'browser exited: {self.process.returncode}')
                try:
                    with urllib.request.urlopen(f'http://127.0.0.1:{self.port}/json/version', timeout=.3) as response:
                        info = json.load(response)
                    if not info['Browser'].startswith(prefix):
                        raise RuntimeError(f'Unexpected browser: {info["Browser"]}')
                    self.version = ('Lightpanda/' + info['Lightpanda-Version']
                                    if info.get('Lightpanda-Version') else info['Browser'])
                    break
                except (urllib.error.URLError, TimeoutError, ConnectionError):
                    time.sleep(.05)
            else:
                raise RuntimeError('CDP discovery timed out')
            self.call('connect', str(self.port))
            self.setup_ms = elapsed(start)
            self.steps.clear()
            return self
        except Exception:
            self.__exit__(None, None, None)
            raise

    def __exit__(self, *_):
        if self.process:
            try:
                self.call('close', timeout=5)
            except Exception:
                pass
            try:
                os.killpg(self.process.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            try:
                self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(self.process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                self.process.wait()
        if self.log:
            self.log.close()
        if self.temp:
            self.temp.cleanup()

    def call(self, *command, timeout=10):
        start = time.monotonic()
        args = ['agent-browser', '--session', self.session, '--json', '--cdp', str(self.port)]
        if self.target == 'lightpanda':
            args += ['--engine', 'lightpanda']
        try:
            p = subprocess.run(args + list(command), capture_output=True, text=True, timeout=timeout)
            try:
                result = json.loads(p.stdout)
            except ValueError as error:
                raise RuntimeError(p.stderr or 'Invalid agent-browser response') from error
            if p.returncode or not result.get('success'):
                raise RuntimeError(f'{" ".join(command)}: {result.get("error") or p.stderr}')
            return result['data']
        finally:
            self.steps.append({'command': ' '.join(command), 'elapsed_ms': elapsed(start)})

    def find(self, role, name):
        refs = self.call('snapshot', '-i')['refs']
        matches = ['@' + key for key, value in refs.items()
                   if value['role'] == role and value['name'] == name]
        if len(matches) != 1:
            raise RuntimeError(f'expected one {role} {name}, found {len(matches)}')
        return matches[0]

    def expect_text(self, selector, expected):
        text = self.call('get', 'text', selector)['text']
        if text != expected:
            raise RuntimeError(f'{selector}: expected {expected!r}, got {text!r}')
