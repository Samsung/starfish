"""wpt_status server setup tests; never start WPT or Starfish."""

import json
import tempfile
import unittest
from contextlib import contextmanager
from pathlib import Path
from unittest.mock import patch

from wpt_status import main


class ServeTests(unittest.TestCase):
    def test_only_crashtests_run_under_the_html_injector(self):
        manifest = {"url_base": "/", "items": {
            "testharness": {"dom": {"a.html": ["hash", [None, {}]]}},
            "reftest": {"dom": {"b.html": ["hash",
                [None, [["/dom/b-ref.html", "=="]], {}]]}},
            "crashtest": {"dom": {"c-crash.html": ["hash", [None, {}]]}},
        }}
        serving = []
        runs = []

        @contextmanager
        def fake_serve(wpt_root, inject_html=False, **kwargs):
            serving.append(inject_html)
            try:
                yield "http://web-platform.test:8000"
            finally:
                serving.pop()

        def fake_run_all(tasks, *args):
            # Fails with IndexError when tests run without a server.
            runs.append((serving[-1], sorted(t[2] for t in tasks)))
            return []

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            manifest_path = path / "MANIFEST.json"
            manifest_path.write_text(json.dumps(manifest))
            with patch("wpt_status.wpt_serve", fake_serve), \
                    patch("wpt_status.run_all", fake_run_all), \
                    patch("wpt_status.ensure_imgdiff"):
                self.assertEqual(main([
                    "--manifest", str(manifest_path), "--all-manifest",
                    "--test-types", "testharness,reftest,crashtest",
                    "-o", str(path / "report.html")]), 0)

        self.assertEqual(runs, [(False, ["reftest", "testharness"]),
                                (True, ["crashtest"])])


if __name__ == "__main__":
    unittest.main()
