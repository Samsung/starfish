"""wpt_annotate.py marker handling."""

import os
import tempfile
import unittest

from wpt_annotate import annotate_file

URL = "http://web-platform.test:8000/a/%s.html"


class AnnotateTests(unittest.TestCase):
    def annotate(self, lines, verdicts, refresh):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "list.res")
            with open(path, "w") as f:
                f.write("\n".join(lines) + "\n")
            annotate_file(path, verdicts, refresh)
            with open(path) as f:
                return f.read().splitlines()

    def test_refresh_revisits_only_measured_failure_markers(self):
        lines = ["# [auto-fail:TIMEOUT] " + URL % "fixed",
                 "# [auto-fail:TIMEOUT] " + URL % "changed",
                 "# [auto-fail] " + URL % "unlabeled",
                 "# [known-fail:WHY] " + URL % "known",
                 "# [known-fail:WHY] " + URL % "still",
                 "# [vacuous-pass:GAP] " + URL % "vacuous",
                 "# a note " + URL % "note",
                 URL % "regressed"]
        verdicts = {URL % "fixed": (True, "OK"),
                    URL % "changed": (False, "IMG_MISMATCH"),
                    URL % "unlabeled": (True, "OK"),
                    URL % "known": (True, "OK"),
                    URL % "still": (False, "TIMEOUT"),
                    URL % "vacuous": (True, "OK"),
                    URL % "note": (True, "OK"),
                    URL % "regressed": (False, "TIMEOUT")}
        self.assertEqual(self.annotate(lines, verdicts, True), [
            URL % "fixed",
            "# [auto-fail:IMG_MISMATCH] " + URL % "changed",
            URL % "unlabeled",
            URL % "known",
            "# [known-fail:WHY] " + URL % "still",
            "# [vacuous-pass:GAP] " + URL % "vacuous",
            "# a note " + URL % "note",
            "# [auto-fail:TIMEOUT] " + URL % "regressed"])

    def test_default_keeps_comments_write_once(self):
        lines = ["# [auto-fail:TIMEOUT] " + URL % "fixed"]
        self.assertEqual(self.annotate(lines, {URL % "fixed": (True, "OK")}, False),
                         lines)


if __name__ == "__main__":
    unittest.main()
