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

"""Organize archived and incoming nightly WPT reports in the Pages worktree."""

import argparse
from datetime import date, datetime
import filecmp
import json
from pathlib import Path
import re
import shutil


LEGACY_REPORT = re.compile(r"report-(\d{8})\.html")
LEGACY_DATE = re.compile(r"\d{8}")


def report_directory(pages, day):
    return pages / "reports" / day.strftime("%Y/%m/%d")


def move_archived_file(source, destination):
    """Retry identical moves safely and preserve both files on a collision."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    if not destination.exists():
        source.rename(destination)
        return
    if not filecmp.cmp(source, destination, shallow=False):
        raise ValueError("Conflicting archived files: %s and %s" % (source, destination))
    source.unlink()


def migrate_legacy_reports(pages):
    for report in sorted(pages.glob("report-*.html")):
        match = LEGACY_REPORT.fullmatch(report.name)
        if match:
            day = datetime.strptime(match[1], "%Y%m%d").date()
            move_archived_file(report, report_directory(pages, day) / "report.html")

    old_subtests = pages / "nightly-subtests"
    if not old_subtests.is_dir():
        return
    for folder in sorted(old_subtests.iterdir()):
        if not folder.is_dir() or not LEGACY_DATE.fullmatch(folder.name):
            continue
        day = datetime.strptime(folder.name, "%Y%m%d").date()
        destination = report_directory(pages, day) / "subtests"
        for chunk in sorted(folder.glob("*.json.gz")):
            move_archived_file(chunk, destination / chunk.name)
        if not any(folder.iterdir()):
            folder.rmdir()
    if not any(old_subtests.iterdir()):
        old_subtests.rmdir()


def publish_reports(artifact, pages):
    with (artifact / "metrics.json").open(encoding="utf-8") as metrics:
        day = date.fromisoformat(json.load(metrics)["date"])
    incoming_report = artifact / "report.html"
    if not incoming_report.is_file():
        raise ValueError("Missing report artifact: %s" % incoming_report)

    migrate_legacy_reports(pages)
    destination = report_directory(pages, day)
    destination.mkdir(parents=True, exist_ok=True)
    # A same-day rerun replaces the dashboard's report. Keep the immutable
    # chunks so cached copies of either report can still open their subtests.
    shutil.copyfile(incoming_report, destination / "report.html")
    chunks = artifact / "subtests"
    if chunks.is_dir():
        shutil.copytree(chunks, destination / "subtests", dirs_exist_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--artifact-dir", required=True, type=Path)
    parser.add_argument("--pages-dir", required=True, type=Path)
    args = parser.parse_args()
    publish_reports(args.artifact_dir, args.pages_dir)


if __name__ == "__main__":
    main()
