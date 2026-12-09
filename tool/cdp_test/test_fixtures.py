#!/usr/bin/env python3

from http.client import HTTPConnection
import json
from pathlib import Path
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from driver import fixtures, static_server


class FixtureTest(unittest.TestCase):
    def load(self, definitions, selected):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'fixtures.json'
            path.write_text(json.dumps(definitions), encoding='utf-8')
            return fixtures.load(selected, path)

    def definition(self, **overrides):
        result = {'method': 'GET', 'target': '/fixture?mode=1', 'status': 201,
                  'headers': {'Content-Type': 'text/plain; charset=utf-8'},
                  'body': {'hex': '0080feff'}}
        result.update(overrides)
        return result

    def test_selection_and_conflicts(self):
        definitions = {'first.js': [self.definition()],
                       'second.js': [self.definition(body={'text': 'é'})],
                       'same.js': [self.definition(eof_delay_ms=0)],
                       'delayed.js': [self.definition(eof_delay_ms=100)]}
        key = ('GET', '/fixture?mode=1')
        responses = self.load(definitions, ['first.js', 'same.js'])
        self.assertEqual(b'\x00\x80\xfe\xff', responses[key].body)
        with self.assertRaises(TypeError):
            responses[key] = None
        self.assertEqual(b'\xc3\xa9', self.load(definitions, ['second.js'])[key].body)
        with self.assertRaisesRegex(ValueError, 'conflicting fixture'):
            self.load(definitions, ['first.js', 'second.js'])
        with self.assertRaisesRegex(ValueError, 'conflicting fixture'):
            self.load(definitions, ['first.js', 'delayed.js'])
        self.assertEqual({}, self.load(definitions, ['unrelated.js']))
        query = '/fixture?contentType=text/html;%20charset=utf-8'
        self.assertIn(('GET', query),
                      self.load({'query.js': [self.definition(target=query)]},
                                ['query.js']))

    def test_reject_invalid_definitions(self):
        for overrides in (
                {'method': 'POST'}, {'target': '//fixture'},
                {'target': '/a/../fixture'}, {'target': '/%2e/fixture'},
                {'target': '/fixture?bad=%0'}, {'target': '/fixture?bad=%GG'},
                {'target': '/fixture?bad=hello%0d%0aInjected'},
                {'target': 'http://example.test/fixture'}, {'status': 204},
                {'status': True}, {'headers': {'Content-Type': 'x\r\ny'}},
                {'headers': {'Content-Length': '3'}}, {'body': {'hex': 'a b'}},
                {'body': {'base64': 'YR=='}},
                {'body': {'text': 'x' * (fixtures.MAX_BODY_BYTES + 1)}},
                {'eof_delay_ms': -1}, {'eof_delay_ms': True},
                {'eof_delay_ms': fixtures.MAX_EOF_DELAY_MS + 1},
                {'eof_delay_ms': 10, 'body': {'text': ''}},
        ):
            with self.subTest(fields=list(overrides)), self.assertRaises(ValueError):
                self.load({'selected.js': [self.definition(**overrides)]},
                          ['selected.js'])

    def test_delayed_eof_and_empty_response(self):
        selected = ['network/fetch-completed-body-loading-finished.js']
        with static_server.running(responses=fixtures.load(selected)):
            conn = HTTPConnection(static_server.HOST, static_server.PORT,
                                  timeout=3)
            try:
                conn.request('GET', '/devtools/network/resources/resource.php?tail_wait=100')
                response = conn.getresponse()
                self.assertEqual(200, response.status)
                self.assertEqual('no-store, no-cache, must-revalidate',
                                 response.getheader('Cache-Control'))
                self.assertEqual('text/plain', response.getheader('Content-Type'))
                self.assertIsNone(response.getheader('Content-Length'))
                self.assertEqual(b'Hello world', response.read(11))
                start = time.monotonic()
                self.assertEqual(b'', response.read())
                self.assertGreaterEqual(time.monotonic() - start, 0.075)

                conn.request('GET', '/inspector-protocol/network/resources/content-length-0.pl')
                response = conn.getresponse()
                self.assertEqual(200, response.status)
                self.assertEqual('0', response.getheader('Content-Length'))
                self.assertEqual('text/html', response.getheader('Content-Type'))
                self.assertEqual('nosniff', response.getheader('X-Content-Type-Options'))
                self.assertEqual(b'', response.read())
            finally:
                conn.close()

    def test_navigation_204_response(self):
        selected = ['network/navigation-204-loading-failed.js']
        with static_server.running(responses=fixtures.load(selected)):
            conn = HTTPConnection(static_server.HOST, static_server.PORT,
                                  timeout=3)
            try:
                conn.request('GET', '/inspector-protocol/page/resources/http204.php')
                response = conn.getresponse()
                self.assertEqual((204, 'No Content'),
                                 (response.status, response.reason))
                self.assertIsNone(response.getheader('Content-Length'))
                self.assertEqual(b'', response.read())
            finally:
                conn.close()

    def test_server_exact_match_and_static_fallback(self):
        definitions = {'selected.js': [self.definition()]}
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory) / 'fixture').write_bytes(b'static')
            for selected in (['selected.js'], []):
                responses = self.load(definitions, selected)
                with static_server.running(directory, responses=responses):
                    conn = HTTPConnection(static_server.HOST, static_server.PORT,
                                          timeout=3)
                    try:
                        conn.request('GET', '/fixture?mode=1')
                        response = conn.getresponse()
                        if selected:
                            self.assertEqual(201, response.status)
                            self.assertEqual('text/plain; charset=utf-8',
                                             response.getheader('Content-Type'))
                            self.assertEqual('4', response.getheader('Content-Length'))
                            self.assertEqual(b'\x00\x80\xfe\xff', response.read())
                        else:
                            self.assertEqual(200, response.status)
                            self.assertEqual(b'static', response.read())
                        for target in ('/fixture?mode=2', '//fixture?mode=1'):
                            conn.request('GET', target)
                            response = conn.getresponse()
                            self.assertEqual(200, response.status)
                            self.assertEqual(b'static', response.read())
                        conn.request('HEAD', '/fixture?mode=1')
                        response = conn.getresponse()
                        self.assertEqual(200, response.status)
                        self.assertEqual('6', response.getheader('Content-Length'))
                        response.read()
                    finally:
                        conn.close()


if __name__ == '__main__':
    unittest.main()
