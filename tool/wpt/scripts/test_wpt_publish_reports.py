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

"""Regression tests for organizing the nightly WPT Pages archive."""

import tempfile
import unittest
from pathlib import Path

from wpt_publish_reports import migrate_legacy_reports, publish_reports


class PublishReportsTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        self.pages = root / "pages"
        self.artifact = root / "artifact"
        self.pages.mkdir()
        self.artifact.mkdir()

    def write(self, root, name, contents):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)
        return path

    def test_migrates_existing_reports_and_uses_the_incoming_metric_date(self):
        report = self.write(self.pages, "report-20251231.html", b"archived report")
        self.write(self.pages, "nightly-subtests/20251231/old.json.gz", b"archived chunk")
        self.write(self.pages, "data.json", b"history")
        self.write(self.artifact, "report.html", b"new report")
        self.write(self.artifact, "metrics.json", b'{"date":"2026-01-01"}')
        self.write(self.artifact, "subtests/new.json.gz", b"new chunk")

        publish_reports(self.artifact, self.pages)
        publish_reports(self.artifact, self.pages)

        self.assertFalse(report.exists())
        self.assertFalse((self.pages / "nightly-subtests").exists())
        self.assertEqual((self.pages / "data.json").read_bytes(), b"history")
        old = self.pages / "reports/2025/12/31"
        new = self.pages / "reports/2026/01/01"
        self.assertEqual((old / "report.html").read_bytes(), b"archived report")
        self.assertEqual((old / "subtests/old.json.gz").read_bytes(), b"archived chunk")
        self.assertEqual((new / "report.html").read_bytes(), b"new report")
        self.assertEqual((new / "subtests/new.json.gz").read_bytes(), b"new chunk")

    def test_same_day_publish_keeps_chunks_used_by_the_previous_report(self):
        self.write(self.pages, "report-20260101.html", b"previous report")
        self.write(self.pages, "nightly-subtests/20260101/old.json.gz", b"previous chunk")
        self.write(self.artifact, "report.html", b"new report")
        self.write(self.artifact, "metrics.json", b'{"date":"2026-01-01"}')

        publish_reports(self.artifact, self.pages)

        day = self.pages / "reports/2026/01/01"
        self.assertEqual((day / "report.html").read_bytes(), b"new report")
        self.assertEqual((day / "subtests/old.json.gz").read_bytes(), b"previous chunk")

    def test_migration_preserves_conflicting_files(self):
        legacy = self.write(self.pages, "report-20260101.html", b"legacy report")
        dated = self.write(self.pages, "reports/2026/01/01/report.html", b"dated report")
        with self.assertRaisesRegex(ValueError, "Conflicting archived files"):
            migrate_legacy_reports(self.pages)
        self.assertEqual(legacy.read_bytes(), b"legacy report")
        self.assertEqual(dated.read_bytes(), b"dated report")

        legacy.write_bytes(b"dated report")
        migrate_legacy_reports(self.pages)
        self.assertFalse(legacy.exists())
        self.assertEqual(dated.read_bytes(), b"dated report")


if __name__ == "__main__":
    unittest.main()
