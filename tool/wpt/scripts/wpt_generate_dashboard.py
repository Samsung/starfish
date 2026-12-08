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

"""Generate WPT status dashboard HTML from cumulative data.json.

Creates a self-contained dashboard with weekly and daily comparisons.

    python3 tool/wpt/scripts/wpt_generate_dashboard.py \\
      --data-file data.json \\
      --output index.html
"""

import json
import os
import sys
from argparse import ArgumentParser
from datetime import date, timedelta
from pathlib import Path


WEEK = timedelta(weeks=1)
DASHBOARD_WEEKS = 12


def load_data(path):
    """Load cumulative data.json; return list of metrics dicts."""
    if not os.path.isfile(path):
        return []
    try:
        with open(path) as fp:
            data = json.load(fp)
        # Handle both list (default) and dict formats gracefully
        if isinstance(data, dict):
            return data.get("history", [])
        return data if isinstance(data, list) else []
    except (json.JSONDecodeError, IOError):
        return []


def weekly_history(data, today):
    """Keep the last published report in each ISO week, including gaps."""
    if not data:
        return []

    def monday(day):
        return day - timedelta(days=day.weekday())

    by_week = {}
    for entry in data:
        report_date = date.fromisoformat(entry["date"])
        by_week[monday(report_date)] = entry["date"]

    current_week = monday(today)
    latest_week = max(by_week)
    # Include one extra baseline for computing the oldest visible week's delta.
    oldest_week = max(min(by_week), latest_week - DASHBOARD_WEEKS * WEEK)
    weeks = []
    while latest_week >= oldest_week:
        iso = latest_week.isocalendar()
        weeks.append({
            "label": "%d-W%02d" % (iso.year, iso.week),
            "start": latest_week.isoformat(),
            "end": (latest_week + timedelta(days=6)).isoformat(),
            "in_progress": latest_week == current_week,
            "date": by_week.get(latest_week),
        })
        latest_week -= WEEK
    return weeks


def generate_html(data, today=None, *, notes=()):
    """Render daily metrics, weekly representative dates, and operational records."""
    data = sorted(data, key=lambda entry: entry["date"])
    reports = {}
    for entry in data:
        # Older reports ran testharness only and stored its counts at the top level.
        types = entry.get("types", {"testharness": entry})
        reports[entry["date"]] = {
            "date": entry["date"],
            "revision": entry.get("wpt_revision", "unknown"),
            "scope": entry.get("scope", "targets"),
            "selection": entry.get("selection", {}),
            "excludedTypes": entry.get("excluded_types", {}),
            "types": {
                kind: {
                    "passed": metrics.get("passed", 0),
                    "total": metrics.get("total", 0),
                    "categories": metrics.get("categories", {}),
                }
                for kind, metrics in types.items()
            },
        }
    dashboard = {
        "weeks": weekly_history(data, today or date.today()),
        "reports": reports,
        "notes": sorted(reversed(notes), key=lambda note: note["date"], reverse=True),
    }
    # Prevent embedded data from closing the JSON script element.
    dashboard_json = json.dumps(dashboard, separators=(",", ":")).replace("<", "\\u003c")
    template = Path(__file__).with_name("wpt_dashboard.html").read_text(encoding="utf-8")
    return template.replace("<!-- DASHBOARD_DATA -->", dashboard_json)


def main(argv):
    p = ArgumentParser(description=__doc__)
    p.add_argument("--data-file", default="data.json",
                   help="cumulative data.json file (default: data.json)")
    p.add_argument("--output", "-o", default="index.html",
                   help="output HTML file (default: index.html)")
    args = p.parse_args(argv)

    data = load_data(args.data_file)
    history_path = Path(__file__).with_name("wpt_dashboard_history.json")
    notes = json.loads(history_path.read_text(encoding="utf-8"))
    html = generate_html(data, notes=notes)

    with open(args.output, "w", encoding="utf-8") as fp:
        fp.write(html)

    print("Generated %s with %d data points" % (args.output, len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
