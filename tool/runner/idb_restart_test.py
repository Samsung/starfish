#!/usr/bin/env python3
"""Check that IndexedDB versions survive a restart of the browser.

Every step runs in a new process that shares one storage directory, and the
process is killed as soon as the step reports. Run from the repo root on a
build with IDB=1; STARFISH_BIN selects the browser (default ./Starfish):

    xvfb-run -s '-screen 0 1920x1080x24' -a ./tool/runner/idb_restart_test.py
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

PREFIX = "IDB_RESTART:"
PAGE = """<!doctype html><script>
function report(result) { console.log('%s' + result + ';'); }
// Reports "<oldVersion>-<newVersion>" of the upgrade, if any, and the result.
function open(version, onupgrade, ondone) {
  var upgrade = 'none';
  var request = version ? indexedDB.open('db', version) : indexedDB.open('db');
  request.onupgradeneeded = function (e) {
    upgrade = e.oldVersion + '-' + e.newVersion;
    if (onupgrade) onupgrade(request);
  };
  request.onerror = function () { report(upgrade + ' ' + request.error.name); };
  request.onsuccess = function () {
    if (ondone) ondone(request.result, upgrade); else report(upgrade + ' ok');
  };
}
function put(request) {
  request.result.createObjectStore('s');
  request.transaction.objectStore('s').put('A', 1);
}
function get(db, upgrade) {
  var read = db.transaction('s').objectStore('s').get(1);
  read.onsuccess = function () { report(upgrade + ' ' + read.result); };
}
({
  create: function () { open(12, put); },
  read: function () { open(12, null, get); },
  readLatest: function () { open(0, null, get); },
  // The key exists, and an unhandled error aborts the upgrade.
  abort: function () {
    open(13, function (request) {
      request.transaction.objectStore('s').add('B', 1);
    });
  },
  upgrade: function () { open(13, null, get); },
  openOld: function () { open(12); },
  remove: function () {
    indexedDB.deleteDatabase('db').onsuccess = function (e) {
      report('deleted ' + e.oldVersion);
    };
  },
  recreate: function () { open(0, null, get); },
})[location.hash.slice(1)]();
</script>""" % PREFIX

STEPS = (
    ("create", "0-12 ok"),
    ("read", "none A"),
    ("readLatest", "none A"),
    ("abort", "12-13 AbortError"),
    ("upgrade", "12-13 A"),
    ("openOld", "none VersionError"),
    ("remove", "deleted 13"),
    ("recreate", "0-1 undefined"),
)


def run_step(browser, url, home):
    process = subprocess.Popen(
        [browser, url, "--hide-window"], env=dict(os.environ, HOME=home),
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        errors="replace")
    timer = threading.Timer(30, process.kill)
    timer.start()
    output = []
    try:
        for line in process.stdout:
            output.append(line)
            if PREFIX in line:
                return line.split(PREFIX, 1)[1].split(";", 1)[0], output
        return "no report", output
    finally:
        timer.cancel()
        process.kill()
        process.wait()
        process.stdout.close()


def main():
    browser = os.path.abspath(os.environ.get("STARFISH_BIN", "./Starfish"))
    with tempfile.TemporaryDirectory(prefix="starfish-idb-") as home:
        page = Path(home, "page.html")
        page.write_text(PAGE)
        for step, expected in STEPS:
            result, output = run_step(browser, page.as_uri() + "#" + step, home)
            if result != expected:
                print("".join(output[-40:]))
                print("FAIL %s: expected '%s', got '%s'" %
                      (step, expected, result))
                return 1
            print("PASS " + step)
    return 0


if __name__ == "__main__":
    sys.exit(main())
