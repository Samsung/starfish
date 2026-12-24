#!/usr/bin/env python3

from http.client import HTTPConnection
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from driver import blink_service, fixtures, static_server


class FixtureTest(unittest.TestCase):
    def test_selected_internal_fixture_and_conflict(self):
        selected = ['network/navigation-no-content-retains-page.js']
        responses = fixtures.load(selected)
        self.assertIn(('GET', '/inspector-protocol-internal/network/resources/nav-retain-204'),
                      responses)
        self.assertFalse(fixtures.load(['network/get-durable-redirected-resource.js']))
        definition = {'method': 'GET', 'target': '/fixture', 'status': 200,
                      'headers': {}, 'body': {'text': 'first'}}
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'fixtures.json'
            other = dict(definition, body={'text': 'second'})
            path.write_text(json.dumps({'a': [definition], 'b': [other]}))
            with self.assertRaisesRegex(ValueError, 'conflicting fixture'):
                fixtures.load(['a', 'b'], path)

    def test_header_delay_is_bounded(self):
        entry = {'method': 'GET', 'target': '/pending', 'status': 200,
                 'headers': {}, 'body': {'text': 'page'}}
        for delay in (-1, 1001, True, '500'):
            with self.subTest(delay=delay), self.assertRaisesRegex(
                    ValueError, 'invalid header_delay_ms'):
                fixtures._definition(dict(entry, header_delay_ms=delay))

    def test_health_and_missing_service_fail_closed(self):
        with patch.object(blink_service, 'HTTPConnection') as connect:
            response = connect.return_value.getresponse.return_value
            response.status = 200
            previous, current = ('a' * 40, 'b' * 40)
            response.read.return_value = json.dumps({'blink': previous}).encode()
            blink_service.verify(previous)
            with self.assertRaisesRegex(blink_service.ServiceError, 'revision mismatch'):
                blink_service.verify(current)
            response.read.return_value = json.dumps({'blink': current}).encode()
            blink_service.verify(current)
            connect.return_value.getresponse.side_effect = OSError('unavailable')
            with self.assertRaisesRegex(blink_service.ServiceError, 'health check failed'):
                blink_service.verify(current)

    def test_python_server_only_serves_internal_fixtures_and_files(self):
        responses = fixtures.load(['network/navigation-no-content-retains-page.js'])
        with static_server.running(responses):
            for target, expected in (
                ('/inspector-protocol-internal/network/resources/nav-retain-204', 204),
                ('/inspector-protocol-internal/resources/inspector-protocol-page.html', 200),
                ('/inspector-protocol/resources/inspector-protocol-page.html', 404),
            ):
                with self.subTest(target=target):
                    conn = HTTPConnection(static_server.HOST, static_server.PORT, timeout=3)
                    try:
                        conn.request('GET', target)
                        result = conn.getresponse()
                        self.assertEqual(expected, result.status)
                        result.read()
                    finally:
                        conn.close()
