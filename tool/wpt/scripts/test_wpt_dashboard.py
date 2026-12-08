"""Regression tests for operational records in the WPT dashboard."""

import json
import tempfile
import unittest
from pathlib import Path

from wpt_generate_dashboard import generate_html, main


def dashboard_data(html):
    payload = html.split('id="dashboard-data">', 1)[1].split("</script>", 1)[0]
    return json.loads(payload)


class DashboardTests(unittest.TestCase):
    def test_committed_records_are_published_without_metrics(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output = root / "index.html"
            metrics = root / "data.json"
            metrics.write_text("[]", encoding="utf-8")
            self.assertEqual(main(["--data-file", str(metrics), "--output", str(output)]), 0)
            dashboard = dashboard_data(output.read_text(encoding="utf-8"))
            self.assertEqual(dashboard["reports"], {})
            self.assertTrue(any(note["date"] == "2026-12-07" for note in dashboard["notes"]))

    def test_records_are_sorted_newest_first_and_embedded_as_text(self):
        first = {"date": "2026-12-07", "title": "Old report", "description": "First note"}
        second = {"date": "2026-12-08", "title": "New report", "description": "</script><em>example</em>"}
        html = generate_html([], notes=[first, second])
        self.assertEqual(dashboard_data(html)["notes"], [second, first])
        self.assertNotIn(second["description"], html)


if __name__ == "__main__":
    unittest.main()
