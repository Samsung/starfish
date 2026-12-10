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

"""Generate an overall WPT status report for Starfish.

Unlike tool/wpt/scripts/wpt_runner.py (which runs the CI-gate `.res` lists,
always ~100% pass), this runs *un-curated* spec directories so the report
reveals where Starfish is strong or weak per spec area.

It enumerates tests from third_party/wpt/MANIFEST.json. By default it
selects directories from tool/wpt/wpt_status_targets.txt. With --all-manifest
it selects every unique browser URL for the requested test types. It runs the
selected URLs in the Starfish shell under an on-demand `wpt serve`, and writes a self-contained HTML report grouped by
spec category. No external reporting dependency (mozlog / wptrunner) is used.

By default only testharness is run; --test-types also accepts reftest and/or
crashtest (comma-separated), reusing wpt_runner.py's run_one_reftest /
run_one_crashtest for those. testharness is scored at the subtest level
(wpt.fyi's rule); reftest/crashtest have no subtests, so each test is simply
1 pass or 1 fail.

The per-test result keeps each subtest's name and status, so a future
`render_wptreport()` (wpt.fyi format) can be added without re-running anything.

    xvfb-run -s '-screen 0 1920x1080x24' -a \
      python3 tool/wpt/scripts/wpt_status.py --only css/selectors --limit 30 \
      -o report.html
    xvfb-run -s '-screen 0 1920x1080x24' -a \
      python3 tool/wpt/scripts/wpt_status.py -j8 -o report.html
    xvfb-run -s '-screen 0 1920x1080x24' -a \
      python3 tool/wpt/scripts/wpt_status.py \
      --test-types testharness,reftest,crashtest \
      -o report.html --output-json metrics.json
"""

import gzip
import hashlib
import json
import os
import subprocess
import sys
from argparse import ArgumentParser
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime
from html import escape
from pathlib import Path
from urllib.parse import urlsplit

_HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, _HERE)                                      # sibling wpt_*
sys.path.insert(0, os.path.join(_HERE, os.pardir, os.pardir))  # tool/
from wpt_server import wpt_serve, DEFAULT_WPT_ROOT, DEFAULT_TEST_TIMEOUT  # noqa: E402
from wpt_manifest_inventory import (DEFAULT_TARGETS, ROOT_CATEGORY,  # noqa: E402
                                    count_excluded_types, enumerate_tests,
                                    group_manifest_urls, jsshell_urls, manifest_inventory,
                                    read_targets)
from wpt_runner import (RE_PASS, RE_FAIL, RE_DONE, STARFISH,  # noqa: E402
                        run_one_reftest, run_one_crashtest, isolated_storage_dir)
# ensure_manifest is re-exported for the existing test_runner.py caller;
# actually defined in wpt_reftest.py, the lowest-level module
# that needs it, so no module here needs a deferred/circular-avoiding import
# for it. ensure_imgdiff is reftest's own prerequisite (see main()'s reftest
# setup, mirroring wpt_runner.py's --mode reftest path). The manifest itself
# is parsed once in main() and passed directly to enumerate_tests()/
# run_one_reftest() -- no separate load_manifest() call (see enumerate_tests()
# docstring).
from wpt_reftest import ensure_manifest, ensure_imgdiff, starfish_env  # noqa: E402,F401

TEST_TYPES = ("testharness", "reftest", "crashtest")

# WPTR DONE status codes emitted by tool/wpt/inject_report.js (testharness.js
# harness status: 0 OK, 1 ERROR, 2 TIMEOUT, 3 PRECONDITION_FAILED).
HARNESS_STATUS = {0: "OK", 1: "ERROR", 2: "TIMEOUT", 3: "PRECONDITION_FAILED"}


def wpt_revision(wpt_root):
    """Return a human-readable WPT version string for the checkout.

    WPT publishes daily/weekly epoch tags (e.g. epochs/daily/2026-06-08_05H),
    so `git describe` gives a readable version and the short hash pins it
    exactly. Recording this per run means the dashboard can show which WPT
    revision produced each number -- so a count that shifts after a submodule
    bump is not mistaken for a regression. Returns "unknown" if git is
    unavailable (e.g. a tarball checkout).
    """
    def git(*args):
        return subprocess.run(
            ["git", "-C", wpt_root] + list(args),
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        ).stdout.decode("utf-8", "replace").strip()
    try:
        tag = git("describe", "--tags", "--always")
        sha = git("rev-parse", "--short", "HEAD")
    except OSError:
        return "unknown"
    if tag and sha and tag != sha:
        return "%s (%s)" % (tag, sha)
    return tag or sha or "unknown"


def run_test(url, timeout, test_type="testharness", manifest=None):
    """Run one test in the Starfish shell; return a result dict.

    testharness parses WPTR PASS/FAIL/DONE lines and keeps each subtest's
    name+status (not just counts) so the same data can later be rendered as a
    wpt.fyi-format wptreport. reftest/crashtest have no subtests, so this
    reuses wpt_runner.py's run_one_reftest/run_one_crashtest (whole-file
    pass/fail) instead of duplicating their capture/diff or crash-marker
    mechanisms here; the result is normalized to the same dict shape so
    verdict()/score() work unchanged across all three types.
    """
    if test_type == "reftest":
        ok, reason, _, _, _ = run_one_reftest(url, timeout, manifest)
        return {"status": "OK" if ok else reason, "subtests": [],
                "message": None if ok else reason}
    if test_type == "crashtest":
        ok, reason, _, _, _ = run_one_crashtest(url, timeout)
        return {"status": "OK" if ok else reason, "subtests": [],
                "message": None if ok else reason}

    env = starfish_env()
    try:
        with isolated_storage_dir() as storage_dir:
            cmd = [STARFISH, url, "--hide-window", "--width=800", "--height=600",
                  "--storage-dir=" + storage_dir]
            out = subprocess.run(
                cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                env=env, timeout=timeout).stdout.decode("utf-8", "replace")
    except subprocess.TimeoutExpired:
        return {"status": "TIMEOUT", "subtests": [], "message": "shell timeout"}
    except OSError as e:
        return {"status": "CRASH", "subtests": [], "message": str(e)}

    subtests = []
    for line in out.splitlines():
        m = RE_PASS.search(line)
        if m:
            subtests.append({"name": m.group(1), "status": "PASS"})
            continue
        m = RE_FAIL.search(line)
        if m:
            subtests.append({"name": m.group(1), "status": "FAIL"})

    done = RE_DONE.search(out)
    if done is None:
        return {"status": "ERROR", "subtests": subtests,
                "message": "no harness completion"}
    return {"status": HARNESS_STATUS.get(int(done.group(1)), "ERROR"),
            "subtests": subtests, "message": None}


def verdict(result, test_type="testharness"):
    """Pass/fail of a whole test, matching wpt_runner's criteria.

    reftest/crashtest have no subtests by design -- an "OK" status alone is
    a pass for them (see run_test()) -- so the NO_SUBTESTS rule below only
    applies to testharness.
    """
    if result["status"] != "OK":
        return False, result["status"]
    if test_type == "testharness" and not result["subtests"]:
        return False, "NO_SUBTESTS"
    if any(s["status"] == "FAIL" for s in result["subtests"]):
        return False, "SUBTESTS_FAILED"
    return True, "OK"


def score(result):
    """Return (passing, total) subtest counts using wpt.fyi's summary rule.

    wpt.fyi (results-processor) scores each test at the *subtest* level so its
    numbers are comparable across browsers:
      - with subtests: total = #subtests, passing = #PASS subtests
        (the harness status itself is not counted separately);
      - without subtests (single-page test, or harness ERROR/TIMEOUT that
        produced none): total = 1, passing = 1 if the harness status is OK,
        else 0.
    """
    subs = result["subtests"]
    if subs:
        return sum(1 for s in subs if s["status"] == "PASS"), len(subs)
    return (1, 1) if result["status"] in ("OK", "PASS") else (0, 1)


def run_all(tasks, jobs, timeout, manifest=None):
    """tasks: [(category, url, test_type)]; returns result dicts w/ verdicts."""
    results = []
    total = len(tasks)
    done_n = 0
    with ThreadPoolExecutor(max_workers=jobs) as ex:
        futs = {ex.submit(run_test, url, timeout, ttype, manifest):
                (cat, url, ttype) for cat, url, ttype in tasks}
        for fut in as_completed(futs):
            cat, url, ttype = futs[fut]
            r = fut.result()
            ok, reason = verdict(r, ttype)
            r.update({"category": cat, "url": url, "type": ttype,
                      "ok": ok, "reason": reason})
            results.append(r)
            done_n += 1
            mark = "PASS" if ok else "FAIL"
            print("[%4d/%d] %s %s %s" % (done_n, total, mark, ttype, url))
    return results


HTML_HEAD = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<title>Starfish WPT status</title>
<style>
 body{font:14px/1.5 system-ui,sans-serif;margin:0;padding:1.5rem;color:#1a1a1a}
 h1{font-size:1.4rem;margin:0 0 .25rem}
 .meta{color:#666;margin-bottom:1rem}
 .bar{height:14px;border-radius:7px;background:#e33;overflow:hidden;margin:.5rem 0}
 .bar>span{display:block;height:100%;background:#2a2}
 details{border:1px solid #ddd;border-radius:6px;margin:.4rem 0}
 details details{margin:.4rem .4rem .4rem 1rem;border-left:3px solid #eee}
 summary{cursor:pointer;padding:.5rem .75rem;font-weight:600;
         display:flex;justify-content:space-between;gap:1rem}
 summary .n{font-weight:400;color:#666}
 table{width:100%;border-collapse:collapse;font-size:13px}
 td{padding:.3rem .75rem;border-top:1px solid #eee;vertical-align:top}
 td.s{width:3.2rem;font-weight:700}
 tr.pass td.s{color:#2a2} tr.fail td.s{color:#e33}
 .u{font-family:ui-monospace,monospace;word-break:break-all}
 .sub{color:#888;white-space:nowrap}
 .toggle{margin-bottom:1rem}
 body.failonly tr.pass{display:none}
 body.failonly details.allpass{display:none}
</style>
<script>
 function failOnly(cb){document.body.classList.toggle('failonly',cb.checked)}
 // Reorder directory <details> and test <tr> siblings at every tree level by
 // the chosen key/direction. Preserves the tree (dirs first, table last) and
 // each <details> open state, since we only re-append existing nodes.
 function sortAll(){
   var key=document.getElementById('sortKey').value;
   var sign=document.getElementById('sortDir').value==='asc'?1:-1;
   function val(el){return key==='name'?(el.getAttribute('data-name')||''):
     parseFloat(el.getAttribute('data-rate'))||0}
   function cmp(a,b){var x=val(a),y=val(b);
     if(key==='name')return sign*String(x).localeCompare(String(y));
     return sign*(x-y)}
   function sortIn(container){
     var kids=Array.prototype.slice.call(container.children);
     var dets=kids.filter(function(e){return e.tagName==='DETAILS'&&
       e.classList.contains('dir')});
     var tables=kids.filter(function(e){return e.tagName==='TABLE'});
     dets.sort(cmp);
     dets.forEach(function(d){container.appendChild(d)});
     tables.forEach(function(tb){
       container.appendChild(tb);
       // Browsers wrap bare <tr> in an implicit <tbody>, so match both and
       // re-append to each row's actual parent.
       var rows=Array.prototype.slice.call(
         tb.querySelectorAll(':scope>tr, :scope>tbody>tr'));
       rows.sort(cmp);
       rows.forEach(function(r){r.parentNode.appendChild(r)})});
     dets.forEach(sortIn);
   }
   sortIn(document.body);
 }
</script>
</head><body>
"""


def build_tree(results):
    """Group results into a nested directory tree keyed on the test URL path.

    Mirrors wpt.fyi's drill-down: /css/selectors/foo.html becomes
    css -> selectors -> foo.html, with each directory aggregating the subtest
    counts of everything beneath it. A node is {"dirs": {name: node},
    "tests": [result], "pass": int, "total": int}; a directory may hold both
    subdirectories and its own direct test files.
    """
    root = {"dirs": {}, "tests": [], "pass": 0, "total": 0}
    for r in results:
        parts = urlsplit(r["url"]).path.strip("/").split("/")
        node = root
        for part in (parts[:-1] or [ROOT_CATEGORY]):
            node = node["dirs"].setdefault(
                part, {"dirs": {}, "tests": [], "pass": 0, "total": 0})
        node["tests"].append(r)
    _accumulate(root)
    return root


def _accumulate(node):
    """Sum subtest (pass, total) bottom-up into each node; return its totals."""
    p = sum(score(r)[0] for r in node["tests"])
    t = sum(score(r)[1] for r in node["tests"])
    for child in node["dirs"].values():
        cp, ct = _accumulate(child)
        p += cp
        t += ct
    node["pass"], node["total"] = p, t
    return p, t


def write_failed_subtests(results, directory):
    """Write gzip chunks and attach a reference to each test with failed subtests."""
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    chunk = []
    name_count = 0

    def flush():
        names = [failures for _, failures in chunk]
        payload = json.dumps(names, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        # Content-based names keep a cached report tied to the right data after a rerun.
        digest = hashlib.sha256(payload).hexdigest()[:20]
        with (directory / ("%s.json.gz" % digest)).open("wb") as output:
            with gzip.GzipFile(filename="", mode="wb", fileobj=output, mtime=0) as compressed:
                compressed.write(payload)
        for index, (test, _) in enumerate(chunk):
            test["failed_subtests_ref"] = "%s:%d" % (digest, index)

    for result in sorted(results, key=lambda item: (item["category"], item["url"])):
        if result["type"] != "testharness":
            continue
        failed = [subtest["name"] for subtest in result["subtests"] if subtest["status"] == "FAIL"]
        if not failed:
            continue

        if chunk and (len(chunk) >= 128 or name_count + len(failed) > 4096):
            flush()
            chunk.clear()
            name_count = 0
        chunk.append((result, failed))
        name_count += len(failed)

    if chunk:
        flush()


def render_node(name, node, parts):
    """Render a directory node as a nested <details>, recursing into subdirs.

    Each node and test row carries data-name / data-pass / data-total /
    data-rate so the client-side sort (sortAll() in HTML_HEAD) can reorder
    siblings at every tree level without re-running anything.
    """
    p, t = node["pass"], node["total"]
    allpass = " allpass" if p == t else ""
    rate = (p / t) if t else 0.0
    # Collapsed by default (like wpt.fyi); the reader expands what they want.
    parts.append('<details class="dir%s" data-name="%s" data-pass="%d" '
                 'data-total="%d" data-rate="%.6f"><summary>%s/'
                 '<span class="n">%d/%d</span></summary>'
                 % (allpass, escape(name), p, t, rate, escape(name), p, t))
    for sub in sorted(node["dirs"]):
        render_node(sub, node["dirs"][sub], parts)
    tests = sorted(node["tests"], key=lambda r: r["url"])
    if tests:
        parts.append("<table>")
        for r in tests:
            cls = "pass" if r["ok"] else "fail"
            np, nt = score(r)
            rrate = (np / nt) if nt else 0.0
            # reftest/crashtest have no subtests (score() always returns
            # (1, 1) or (0, 1) for them, see score()'s docstring), so an
            # "N/N subtests" detail would be misleading -- just say PASS/FAIL.
            if r.get("type", "testharness") != "testharness":
                detail = "OK" if r["ok"] else r["reason"]
            else:
                detail = "%d/%d subtests" % (np, nt)
                if not r["ok"] and r["reason"] not in ("SUBTESTS_FAILED", "OK"):
                    detail = r["reason"]
            leaf = urlsplit(r["url"]).path.rstrip("/").rsplit("/", 1)[-1]
            query = urlsplit(r["url"]).query
            if query:
                leaf += "?" + query
            failure_ref = r.get("failed_subtests_ref")
            failure_attr = (' data-failed-subtests="%s"' % escape(failure_ref)) if failure_ref else ""
            parts.append('<tr class="%s" data-name="%s" data-pass="%d" '
                         'data-total="%d" data-rate="%.6f" data-category="%s"%s>'
                         '<td class="s">%s</td>'
                         '<td class="u">%s</td><td class="sub">%s</td></tr>'
                         % (cls, escape(leaf), np, nt, rrate, escape(r.get("category", "")), failure_attr,
                            "PASS" if r["ok"] else "FAIL",
                            escape(leaf), escape(detail)))
        parts.append("</table>")
    parts.append("</details>")


def render_html(results, generated_at, missing, revision=None, test_types=None):
    """Render the report; one section per requested test type.

    testharness is scored at the subtest level (wpt.fyi's rule, see score());
    reftest/crashtest have no subtests, so each is simply 1 pass or 1 fail.
    The single-type (testharness-only) case keeps the original flat layout
    (no per-type <h2>) since that's still the default/most common invocation.
    """
    test_types = list(test_types) if test_types else ["testharness"]

    parts = [HTML_HEAD]
    parts.append("<h1>Starfish WPT status</h1>")
    parts.append('<div class="meta">Generated {date} &middot; WPT revision: '
                 "<strong>{rev}</strong></div>"
                 .format(date=escape(generated_at), rev=escape(revision or "unknown")))
    if missing:
        parts.append('<div class="meta">Not in manifest for any requested '
                     "type (skipped): %s</div>" % escape(", ".join(missing)))
    if test_types == ["testharness"]:
        parts.append('<div class="meta">Counts <strong>testharness</strong> '
                     "subtests only (reftest / crashtest / wdspec excluded), so "
                     "the total test count looks smaller than wpt.fyi's full set; "
                     "read the comparison at the subtest level.</div>")
    else:
        parts.append('<div class="meta">Includes <strong>%s</strong> '
                     "(wdspec still excluded). testharness is counted at the "
                     "subtest level (wpt.fyi rule); reftest/crashtest are "
                     "whole-file pass/fail (no subtests).</div>"
                     % escape(", ".join(test_types)))
    parts.append('<label class="toggle"><input type="checkbox" '
                 'onchange="failOnly(this)"> Show failures only</label>')
    parts.append('<div class="toggle">Sort: '
                 '<select id="sortKey" onchange="sortAll()">'
                 '<option value="name">Directory name</option>'
                 '<option value="rate">Pass rate</option></select> '
                 '<select id="sortDir" onchange="sortAll()">'
                 '<option value="asc">Ascending</option>'
                 '<option value="desc">Descending</option></select></div>')

    for ttype in test_types:
        rs = [r for r in results if r.get("type", "testharness") == ttype]
        # wpt.fyi-style "N tests (M subtests)" so the file count and subtest
        # count are both visible (a smaller total here is scope, not a
        # regression).
        passed = sum(score(r)[0] for r in rs)
        total = sum(score(r)[1] for r in rs)
        pct = (100.0 * passed / total) if total else 0.0
        if len(test_types) > 1:
            parts.append("<h2>%s</h2>" % escape(ttype))
        tail = " &middot; comparable to wpt.fyi" if ttype == "testharness" else ""
        parts.append('<div class="meta">Showing {files:,} tests ({total:,} '
                     "subtests) &middot; {passed:,}/{total:,} subtests passed "
                     "({pct:.1f}%){tail}</div>"
                     .format(files=len(rs), total=total, passed=passed,
                             pct=pct, tail=tail))
        parts.append('<div class="bar"><span style="width:%.2f%%"></span></div>'
                     % pct)
        root = build_tree(rs)
        for name in sorted(root["dirs"]):
            render_node(name, root["dirs"][name], parts)

    parts.append("</body></html>")
    return "".join(parts)


def _summarize(results):
    """Subtest-level (passed, failed, total, rate, files_*, categories) for
    one set of results -- the same shape as the top-level metrics dict, so
    it can be reused per-type in the "types" breakdown below.
    """
    passed = sum(score(r)[0] for r in results)
    total = sum(score(r)[1] for r in results)
    categories = {}
    for r in results:
        p, t = score(r)
        agg = categories.setdefault(r["category"], [0, 0])
        agg[0] += p
        agg[1] += t
    return {
        "passed": passed,
        "failed": total - passed,
        "total": total,
        "rate": round(100.0 * passed / total, 1) if total else 0.0,
        "files_passed": sum(1 for r in results if r["ok"]),
        "files_total": len(results),
        "categories": categories,
    }


def extract_metrics(results, now=None, revision=None, test_types=None):
    """Extract metrics from test results for dashboard JSON.

    The top-level fields are the union across every type actually run:
    testharness contributes its subtest-level (passed, total) (see score());
    reftest/crashtest each contribute whole-file (1, 1) or (0, 1) per test.
    Summing these into one number blends two different units (subtest vs.
    file), but that's the tradeoff for the dashboard's trend charts and
    Recent Reports table to reflect the *whole* run rather than testharness
    alone -- see [[wpt-status-board]]/the dashboard note for the caveat.
    files_passed/files_total keep the per-test-file view for our own
    diagnostics, and categories holds the per-spec-dir [passed, total]
    breakdown (used by the browser comparison in Phase 2). wpt_revision
    records which WPT checkout produced these numbers so historical entries
    stay interpretable across submodule bumps.

    Older data.json entries (predating reftest/crashtest) only ever ran
    testharness, so their combined total already equals their testharness
    total -- no migration needed. When test_types requests more than just
    testharness, an additional "types" key holds the same breakdown split
    out per type (testharness included, for symmetry).

    now: datetime to use (defaults to datetime.now()); pass the same value
    used for the HTML report so timestamps are consistent.
    revision: WPT version string (see wpt_revision()).
    test_types: test kinds that were actually run (defaults to
    ["testharness"], matching the pre-existing behavior).
    """
    if now is None:
        now = datetime.now()
    test_types = list(test_types) if test_types else ["testharness"]

    metrics = {
        "date": now.strftime("%Y-%m-%d"),
        "time": now.strftime("%H:%M:%S"),
        "timestamp": int(now.timestamp()),
        "wpt_revision": revision or "unknown",
    }
    metrics.update(_summarize(results))

    if test_types != ["testharness"]:
        metrics["types"] = {
            t: _summarize([r for r in results
                          if r.get("type", "testharness") == t])
            for t in test_types
        }
    return metrics


def main(argv):
    p = ArgumentParser(description=__doc__)
    p.add_argument("--targets", default=DEFAULT_TARGETS,
                   help="spec-dir list file (default: wpt_status_targets.txt)")
    scope_group = p.add_mutually_exclusive_group()
    scope_group.add_argument("--only", action="append", metavar="DIR",
                             help="run only this spec dir (repeatable); overrides file")
    scope_group.add_argument("--all-manifest", action="store_true",
                             help="run all browser URLs in the requested MANIFEST branches")
    p.add_argument("--wpt-root", default=DEFAULT_WPT_ROOT,
                   help="path to the wpt checkout (default: third_party/wpt)")
    p.add_argument("--manifest", default=None,
                   help="MANIFEST.json path (default: <wpt-root>/MANIFEST.json)")
    p.add_argument("-j", "--jobs", type=int, default=8, help="parallel shells")
    p.add_argument("--timeout", type=int, default=DEFAULT_TEST_TIMEOUT,
                   help="per-test seconds (default: %(default)s)")
    p.add_argument("--limit", type=int, default=0,
                   help="cap tests per category (0 = no cap; quick trials)")
    p.add_argument("-o", "--output", default="report.html",
                   help="HTML report path (default: report.html)")
    p.add_argument("--output-json", default=None,
                   help="JSON metrics file (for dashboard)")
    p.add_argument("--failed-subtests-dir",
                   help="directory for compressed failed-subtest data referenced by the HTML report")
    p.add_argument("--no-serve", action="store_true",
                   help="assume a server is already running")
    p.add_argument("--test-types", default="testharness",
                   help="comma-separated MANIFEST.json branches to run: "
                        "testharness, reftest, crashtest (default: "
                        "testharness)")
    args = p.parse_args(argv)

    test_types = [t.strip() for t in args.test_types.split(",") if t.strip()]
    for t in test_types:
        if t not in TEST_TYPES:
            p.error("--test-types: unknown type %r (choose from %s)"
                    % (t, ", ".join(TEST_TYPES)))
    if not test_types:
        p.error("--test-types: at least one type is required")

    targets = args.only if args.only else read_targets(args.targets)
    manifest_path = args.manifest or os.path.join(args.wpt_root, "MANIFEST.json")
    ensure_manifest(args.wpt_root, manifest_path)
    # Parsed once here and reused for every requested type's enumerate_tests()
    # call below AND as run_one_reftest()'s manifest -- MANIFEST.json can be
    # tens of MB, so re-parsing it per type (or via a separate load_manifest()
    # call keyed on --wpt-root, which would silently ignore --manifest) is
    # both wasteful and a footgun for a custom --manifest path.
    with open(manifest_path) as fp:
        manifest = json.load(fp)

    reftest_manifest = None
    if "reftest" in test_types:
        # Mirrors wpt_runner.py's --mode reftest setup: imgdiff is the only
        # extra prerequisite reftest needs beyond the manifest already parsed
        # above (which run_one_reftest() uses the same way wpt_runner.py's
        # load_manifest() result does, to resolve reference/relation/fuzzy).
        ensure_imgdiff()
        reftest_manifest = manifest

    # Enumerate every requested type up front. A target dir absent from one
    # type's branch is normal (most spec dirs are testharness-only, some are
    # reftest-only) -- only a dir missing from *every* requested branch is
    # worth a warning.
    tasks = []
    missing_by_type = {}
    selection = {}
    scope = "full-manifest" if args.all_manifest else "targets"
    if args.limit or args.only:
        scope = "sample"
    for ttype in test_types:
        by_category, missing = enumerate_tests(manifest, targets, ttype)
        missing_by_type[ttype] = set(missing)
        available = {url for _, url in manifest_inventory(manifest, (ttype,))}
        requires_jsshell = jsshell_urls(manifest) if ttype == "testharness" else set()
        if args.all_manifest:
            by_category = group_manifest_urls(available, by_category)
        scheduled = []
        for category, urls in by_category.items():
            urls = [url for url in urls if url not in requires_jsshell]
            if args.limit:
                urls = urls[:args.limit]
            scheduled.extend((category, url, ttype) for url in urls)
        tasks.extend(scheduled)
        selected = len({url for _, url, _ in scheduled})
        selection[ttype] = {"selected": selected, "available": len(available)}
        if ttype == "testharness":
            selection[ttype]["requires_jsshell"] = len(requires_jsshell)
        if requires_jsshell:
            print("Excluded %d testharness URLs requiring a JavaScript shell" % len(requires_jsshell))
        print("Enumerated %d %s runs (%d of %d unique URLs)" %
              (len(scheduled), ttype, selected, len(available)))

    missing = [] if args.all_manifest else sorted(set.intersection(*missing_by_type.values()))
    if missing:
        print("WARNING: not found in manifest for any requested type: %s" % ", ".join(missing))
    if not tasks:
        print("No tests to run.")
        return 1

    def go(group):
        return run_all(group, args.jobs, args.timeout, reftest_manifest)

    if args.no_serve:
        results = go(tasks)
    else:
        # Crashtests do not load the testharness vendor hook and report only
        # through the HTML injector, which alters the responses testharness
        # pages test (see wpt_server.py). Serve each group on its own.
        results = []
        for inject_html in (False, True):
            group = [t for t in tasks if (t[2] == "crashtest") == inject_html]
            if group:
                with wpt_serve(args.wpt_root, inject_html=inject_html, verbose=True):
                    results += go(group)

    revision = wpt_revision(args.wpt_root)
    generated_at_dt = datetime.now()
    generated_at = generated_at_dt.strftime("%Y-%m-%d %H:%M:%S")
    if args.failed_subtests_dir:
        write_failed_subtests(results, args.failed_subtests_dir)
    html = render_html(results, generated_at, missing, revision, test_types)
    with open(args.output, "w") as fp:
        fp.write(html)

    sub_pass = sum(score(r)[0] for r in results)
    sub_total = sum(score(r)[1] for r in results)
    files_pass = sum(1 for r in results if r["ok"])
    print("\nWrote %s  (%d/%d subtests passed; %d/%d files all-pass)"
          % (args.output, sub_pass, sub_total, files_pass, len(results)))

    if args.output_json:
        metrics = extract_metrics(results, generated_at_dt, revision, test_types)
        metrics.update(scope=scope, selection=selection,
                       excluded_types=count_excluded_types(manifest, test_types))
        with open(args.output_json, "w") as fp:
            json.dump(metrics, fp, indent=2)
        print("Wrote %s" % args.output_json)

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
