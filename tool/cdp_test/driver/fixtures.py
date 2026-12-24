"""Read bounded, declarative HTTP fixtures for selected behavior tests."""

import base64
import binascii
from dataclasses import dataclass
import json
from pathlib import Path
import re
from types import MappingProxyType


MANIFEST = Path(__file__).resolve().parent.parent / 'fixtures.json'
MAX_MANIFEST_BYTES = 256 * 1024
MAX_BODY_BYTES = 64 * 1024
MAX_DELAY_MS = 1000
_PATH = re.compile(
    r'/[A-Za-z0-9_./~-]+(?:\?(?:[A-Za-z0-9_.~/;=&+-]|%20)+)?'
)
_HEADER_NAME = re.compile(r"[!#$%&'*+.^_`|~0-9A-Za-z-]{1,64}")
_SERVER_HEADERS = {'connection', 'content-length', 'date', 'server',
                   'trailer', 'transfer-encoding', 'upgrade'}

@dataclass(frozen=True)
class Response:
    status: int
    headers: tuple
    body: bytes
    eof_delay_ms: int
    header_delay_ms: int


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('duplicate key: %s' % key)
        result[key] = value
    return result


def _definition(entry):
    required = {'method', 'target', 'status', 'headers', 'body'}
    if (not isinstance(entry, dict) or not required <= entry.keys() or
            entry.keys() - required - {'eof_delay_ms', 'header_delay_ms'}):
        raise ValueError('expected method, target, status, headers and body, '
                         'with optional eof_delay_ms or header_delay_ms')
    method, target = entry['method'], entry['target']
    if method != 'GET':
        raise ValueError('only GET fixtures are supported')
    if (not isinstance(target, str) or len(target) > 1024 or
            not _PATH.fullmatch(target) or
            any(part in ('', '.', '..')
                for part in target.partition('?')[0][1:].split('/'))):
        raise ValueError('invalid fixture request target: %r' % target)
    status = entry['status']
    if type(status) is not int or not 200 <= status <= 599:
        raise ValueError('invalid final HTTP status')

    headers = entry['headers']
    if not isinstance(headers, dict) or len(headers) > 32:
        raise ValueError('expected at most 32 headers')
    normalized = {}
    for name, value in headers.items():
        if (not _HEADER_NAME.fullmatch(name) or name.lower() in _SERVER_HEADERS
                or name.lower() in normalized):
            raise ValueError('invalid or duplicate fixture header: %r' % name)
        if (not isinstance(value, str) or len(value) > 1024 or
                any(not 32 <= ord(ch) <= 126 for ch in value)):
            raise ValueError('invalid fixture header value: %r' % name)
        normalized[name.lower()] = (name, value)

    body = entry['body']
    if not isinstance(body, dict) or len(body) != 1:
        raise ValueError('expected one body encoding')
    encoding, data = next(iter(body.items()))
    if not isinstance(data, str):
        raise ValueError('expected a string body')
    elif encoding == 'text':
        decoded = data.encode('utf-8')
    elif encoding == 'hex' and re.fullmatch(r'(?:[0-9a-fA-F]{2})*', data):
        decoded = bytes.fromhex(data)
    elif encoding == 'base64':
        decoded = base64.b64decode(data, validate=True)
        if base64.b64encode(decoded).decode('ascii') != data:
            raise ValueError('expected canonical base64')
    else:
        raise ValueError('invalid fixture body encoding')
    if len(decoded) > MAX_BODY_BYTES or (status in (204, 205, 304) and decoded):
        raise ValueError('body exceeds limit or is not allowed for this status')

    def delay_ms(key):
        delay = entry.get(key, 0)
        if type(delay) is not int or not 0 <= delay <= MAX_DELAY_MS:
            raise ValueError('invalid ' + key)
        return delay

    eof_delay = delay_ms('eof_delay_ms')
    if eof_delay and not decoded:
        raise ValueError('eof_delay_ms requires a non-empty body')
    response = Response(status, tuple(sorted(normalized.values())), decoded,
                        eof_delay, delay_ms('header_delay_ms'))
    return (method, target), response


def load(selected, path=MANIFEST):
    """Return an immutable method/target map without opening per-test paths."""
    with path.open('rb') as file:
        data = file.read(MAX_MANIFEST_BYTES + 1)
    if len(data) > MAX_MANIFEST_BYTES:
        raise ValueError('fixture manifest exceeds size limit')
    manifest = json.loads(data.decode('utf-8'), object_pairs_hook=_unique_object)
    if not isinstance(manifest, dict):
        raise ValueError('fixture manifest must map test names to definitions')

    responses = {}
    for name in sorted(set(selected) & manifest.keys()):
        entries = manifest[name]
        if not isinstance(entries, list):
            raise ValueError('%s: expected a fixture list' % name)
        for entry in entries:
            try:
                key, response = _definition(entry)
                if key in responses and responses[key] != response:
                    raise ValueError('conflicting fixture for %s %s' % key)
                responses[key] = response
            except (ValueError, binascii.Error) as error:
                raise ValueError('%s: %s' % (name, error)) from error
    return MappingProxyType(responses)
