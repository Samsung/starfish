"""Regression tests for nightly failed-subtest report data."""

import gzip
import json
import tempfile
import unittest
from pathlib import Path

from wpt_status import render_html, write_failed_subtests


def result(url, subtests, *, category="dom", kind="testharness"):
    return {
        "url": url,
        "category": category,
        "type": kind,
        "status": "OK",
        "ok": all(subtest["status"] == "PASS" for subtest in subtests),
        "reason": "SUBTESTS_FAILED",
        "subtests": subtests,
    }


def read_chunk(directory, test):
    digest, index = test["failed_subtests_ref"].split(":")
    with gzip.open(Path(directory) / (digest + ".json.gz"), "rt", encoding="utf-8") as data:
        return json.load(data), int(index)


class FailedSubtestReports(unittest.TestCase):
    def test_stores_only_failed_subtests_and_matches_the_exact_area_execution(self):
        url = "http://web-platform.test/dom/events/example.html?case=1"
        parent = result(url, [{"name": "parent failure", "status": "FAIL"}])
        nested = result(url, [
            {"name": "passing subtest", "status": "PASS"},
            {"name": "<failure> 이름", "status": "FAIL"},
        ], category="dom/events")
        passed = result(url, [{"name": "pass", "status": "PASS"}])
        reftest = result(url, [], kind="reftest")
        results = [nested, parent, passed, reftest]
        with tempfile.TemporaryDirectory() as tmp:
            write_failed_subtests(results, tmp)
            parent_chunk, parent_index = read_chunk(tmp, parent)
            nested_chunk, nested_index = read_chunk(tmp, nested)
            self.assertEqual(parent_chunk, [["parent failure"], ["<failure> 이름"]])
            self.assertEqual(parent_chunk, nested_chunk)
            self.assertEqual((parent_index, nested_index), (0, 1))

        self.assertNotIn("failed_subtests_ref", passed)
        self.assertNotIn("failed_subtests_ref", reftest)
        html = render_html(results, "2026-12-07", [], test_types=["testharness", "reftest"])
        reference = nested["failed_subtests_ref"]
        self.assertIn('data-category="dom/events" data-failed-subtests="%s"' % reference, html)
        self.assertNotIn("<failure> 이름", html)

    def test_keeps_a_test_together_when_starting_a_new_chunk(self):
        subtests = [{"name": str(index), "status": "FAIL"} for index in range(4096)]
        first = result("http://web-platform.test/dom/a.html", subtests)
        second = result("http://web-platform.test/dom/b.html", [{"name": "b", "status": "FAIL"}])
        with tempfile.TemporaryDirectory() as tmp:
            write_failed_subtests([second, first], tmp)
            first_chunk, first_index = read_chunk(tmp, first)
            second_chunk, second_index = read_chunk(tmp, second)
        self.assertEqual((first_index, second_index), (0, 0))
        self.assertEqual(len(first_chunk), 1)
        self.assertEqual(len(first_chunk[0]), 4096)
        self.assertEqual(second_chunk, [["b"]])

    def test_same_day_rerun_keeps_both_versions_addressable(self):
        url = "http://web-platform.test/dom/same-test.html"
        first = result(url, [{"name": "first failure", "status": "FAIL"}])
        second = result(url, [{"name": "second failure", "status": "FAIL"}])
        with tempfile.TemporaryDirectory() as tmp:
            write_failed_subtests([first], tmp)
            write_failed_subtests([second], tmp)
            self.assertEqual(read_chunk(tmp, first), ([["first failure"]], 0))
            self.assertEqual(read_chunk(tmp, second), ([["second failure"]], 0))
        self.assertNotEqual(first["failed_subtests_ref"], second["failed_subtests_ref"])

    def test_legacy_report_and_all_passing_run_need_no_subtest_data(self):
        passing = result("http://web-platform.test/dom/pass.html", [{"name": "pass", "status": "PASS"}])
        with tempfile.TemporaryDirectory() as tmp:
            write_failed_subtests([passing], tmp)
            self.assertEqual(list(Path(tmp).iterdir()), [])
        self.assertNotIn("data-failed-subtests", render_html([passing], "2026-12-07", []))


if __name__ == "__main__":
    unittest.main()
