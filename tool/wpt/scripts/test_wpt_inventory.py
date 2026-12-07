"""Inventory contract tests; never start WPT, Starfish, or worker daemons."""

import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from wpt_manifest_inventory import (ROOT_CATEGORY, count_excluded_types,
                                    enumerate_tests, group_manifest_urls, manifest_inventory)
from wpt_scope import compare_inventory
from wpt_status import main


class InventoryTests(unittest.TestCase):
    def test_full_manifest_preserves_variants_and_types(self):
        manifest = {"url_base": "/base/", "items": {
            "testharness": {"a.html": ["hash", [None, {}]],
                            "other": {"b.any.js": ["hash",
                                ["other/b.any.html?q=1", {}],
                                ["other/b.any.worker.html", {}]]}},
            "reftest": {"a.html": ["hash", [None, [["ref.html", "=="]], {}]]}}}
        origin = "http://web-platform.test:8000/base/"
        self.assertEqual(manifest_inventory(manifest, ("testharness", "reftest")), {
            ("testharness", origin + "a.html"),
            ("testharness", origin + "other/b.any.html?q=1"),
            ("testharness", origin + "other/b.any.worker.html"),
            ("reftest", origin + "a.html")})

    def test_whole_manifest_includes_uncurated_urls_and_assigns_overlaps_once(self):
        branch = {
            "a.html": ["hash", [None, {}]],
            "dom": {"events": {"b.any.js": ["hash", ["dom/events/b.any.html?q=1", {}],
                                            ["dom/events/b.any.worker.html", {}]]}},
            "webnn": {"new.https.html": ["hash", [None, {}]]},
        }
        manifest = {"url_base": "/", "items": {"testharness": branch}}
        urls = {url for _, url in manifest_inventory(manifest, ["testharness"])}
        targeted, _ = enumerate_tests(manifest, ["dom", "dom/events"], "testharness")

        by_category = group_manifest_urls(urls, targeted)
        scheduled = [url for entries in by_category.values() for url in entries]
        self.assertEqual(set(scheduled), urls)
        self.assertEqual(len(scheduled), len(urls))
        self.assertEqual(set(by_category), {ROOT_CATEGORY, "dom/events", "webnn"})
        self.assertEqual(len(by_category["dom/events"]), 2)
        self.assertTrue(by_category["webnn"][0].startswith("https://"))

    def test_status_filters_only_js_shell_variants_before_applying_limits(self):
        manifest = {"url_base": "/", "items": {
            "testharness": {"dom": {"b.any.js": ["hash",
                ["dom/b.any.js", {"jsshell": True}],
                ["dom/b.any.worker.html", {}],
                ["dom/b.any.html", {}]]}},
        }}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            manifest_path = path / "MANIFEST.json"
            manifest_path.write_text(json.dumps(manifest))
            targets = path / "targets.txt"
            targets.write_text("dom\n")
            metrics = path / "metrics.json"
            args = ["--manifest", str(manifest_path), "--targets", str(targets),
                    "--no-serve", "-o", str(path / "report.html"),
                    "--output-json", str(metrics)]
            for flags, expected, scope in [
                ([], {"b.any.html", "b.any.worker.html"}, "targets"),
                (["--all-manifest"], {"b.any.html", "b.any.worker.html"}, "full-manifest"),
                (["--limit", "1"], {"b.any.worker.html"}, "sample"),
            ]:
                with self.subTest(flags=flags), patch("wpt_status.run_all", return_value=[]) as run:
                    self.assertEqual(main(args + flags), 0)
                    tasks = run.call_args.args[0]
                    self.assertEqual({url.rsplit("/", 1)[-1] for _, url, _ in tasks}, expected)
                    self.assertEqual(len(tasks), len(expected))
                    report = json.loads(metrics.read_text())
                    self.assertEqual(report["scope"], scope)
                    self.assertEqual(report["selection"]["testharness"], {
                        "available": 3, "selected": len(expected), "requires_jsshell": 1,
                    })

    def test_excluded_counts_ignore_support_files_and_selected_types(self):
        manifest = {"url_base": "/", "items": {
            "testharness": {"run.html": ["hash", [None, {}]]},
            "manual": {"manual.html": ["hash", [None, {}]]},
            "test262": {"language.js": ["hash", ["language.test262.html", {}],
                                       ["language.test262.strict.html", {}]]},
            "support": {"helper.js": ["hash"]},
        }}
        self.assertEqual(count_excluded_types(manifest, ("testharness",)), {
            "manual": 1, "test262": 2,
        })

    def test_missing_manifest_branch_is_not_empty_success(self):
        with self.assertRaises(KeyError):
            manifest_inventory({"url_base": "/", "items": {}}, ("reftest",))

    def test_ci_duplicates_keep_provenance_and_workers(self):
        key = ("testharness", "http://example/workers/a.html")
        result = compare_inventory([key, key], {"testharness": [
            ("worker.res", key[1]), ("other.res", key[1]),
            ("worker.res", key[1])]})
        self.assertEqual(result["covered"], {key})
        self.assertEqual(result["ci_sources"][key], {"worker.res", "other.res"})
        self.assertEqual(result["missing"], {})

    def test_mismatches_are_not_added_to_candidates(self):
        candidates = {("testharness", "https://example/a.html?q=1"),
                      ("reftest", "http://example/ref.html")}
        urls = ["http://example/a.html?q=1", "http://example/a.html?q=2",
                "http://example/ref.html", "http://example/gone.html"]
        result = compare_inventory(candidates, {"testharness": [
            ("dom.res", url) for url in urls]})
        self.assertEqual(result["missing"], dict(zip(
            (("testharness", url) for url in urls),
            ("origin_mismatch", "absent", "type_mismatch", "absent"))))
        self.assertEqual(result["covered"], set())
        self.assertEqual(result["additional"], candidates)


if __name__ == "__main__":
    unittest.main()
