#!/usr/bin/env python3
"""Smoke an already-running network-none service via docker exec."""
import base64
import json
from pathlib import Path
import subprocess
import sys

container = sys.argv[1]
php = '''$s=stream_socket_client("tcp://127.0.0.1:8000", $errno, $error, 5);
if (!$s) {fwrite(STDERR, $error); exit(1);}
fwrite($s, base64_decode($argv[1])); stream_set_timeout($s, 10);
echo stream_get_contents($s);'''


def request(target, method='GET', headers='', body=''):
    raw = (f'{method} {target} HTTP/1.0\r\nHost: localhost\r\n' + headers +
           '\r\n' + body).encode('ascii')
    result = subprocess.check_output(['docker', 'exec', container, 'php', '-r', php,
                                      base64.b64encode(raw).decode()], timeout=20)
    header, separator, body = result.partition(b'\r\n\r\n')
    assert separator, result
    return int(header.split(b'\r\n')[0].split()[1]), header.lower(), body


root = Path(__file__).resolve().parents[3]
revision = subprocess.check_output(
    ['git', '-C', str(root), 'rev-parse', 'HEAD:third_party/blink'], text=True).strip()
status, _, body = request('/__starfish_blink_health')
assert status == 200 and json.loads(body) == {'blink': revision}
status, _, body = request('/inspector-protocol/resources/inspector-protocol-page.html')
assert status == 200 and b'<!doctype html>' in body.lower(), (status, body)
status, _, _ = request('/inspector-protocol-internal/resources/inspector-protocol-page.html')
assert status == 404, status
status, _, body = request('/devtools/network/resources/resource.php?size=37')
assert status == 200 and body == b'*' * 37, (status, body)
status, _, body = request('/devtools/network/resources/resource.php?size=37', method='HEAD')
assert status == 200 and body == b'', (status, body)
status, _, body = request('/inspector-protocol/network/resources/echo-headers.php?headers=HTTP_X_GENERIC',
                          method='POST', headers='X-Generic: hello\r\nContent-Length: 3\r\n', body='abc')
assert status == 200 and b'HTTP_X_GENERIC: hello' in body, (status, body)
status, header, _ = request('/inspector-protocol/fetch/resources/redirect.pl?https://example.test/')
assert status == 302 and b'location: https://example.test/' in header, (status, header)
for target in ('/inspector-protocol/network/resources/echo-headers.php.txt',
               '/inspector-protocol/network/resources/../resources/redirect1.pl',
               '/inspector-protocol/network/resources/%2e%2e/resources/redirect1.pl',
               '/etc/passwd'):
    status, _, _ = request(target)
    assert status in (400, 403, 404), (target, status)
print('PASS: health, static files, CGI, and suite separation')
