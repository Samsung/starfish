#!/usr/bin/env python3

"""External CDP tests for Starfish.

Two layers, run from one entry point:

    schema    Send every listed CDP command with no parameters and check that
              the response carries the field names the pinned protocol
              declares non-optional. Broad and cheap, but it only checks
              shape: the protocol states no values, so neither can this.

    behavior  Run inspector-protocol tests with Chromium's harness and diff
              their output against the -expected.txt that ships with them.
              Chromium's tests stay unmodified. Starfish-owned tests stay in
              a separate directory so an upstream update cannot delete them.

No test is written here. Each layer keeps one file, tool/cdp_test/testlist-
<layer>.json, which is both the list of what to run and the result of the
last run:

    {"entries": {"Browser.getVersion": {"expected": "pass"},
                 "Animation.disable":  {"expected": "fail",
                                        "category": "not-implemented",
                                        "detail": "... returned -32601"}}}

An entry expected to pass runs on every run. An entry expected to fail runs
only under --include-fails, or when PATTERN or --list names it.

Every run writes its results back, and only for the entries it ran, so a
subset run updates its part and leaves the rest of the file alone. An entry
that was expected to pass and now fails is written as expected-fail, and the
run also reports it as FAIL and exits non-zero. An entry that was expected to
fail and now passes is promoted, which is why promotion needs --include-fails
or a name.

A category is derived from what the run saw, never from the expected output,
and names the observation rather than a cause: timeout, output-differs,
script-error, not-implemented, bad-params, no-connection, harness-error,
protocol-error, schema-mismatch, and probe-error. A schema request that cannot
run without parameters is reported as UNPROBEABLE and is not saved. A schema
entry also keeps a detail, the error it saw. A behavior entry keeps none: its
detail is the first line that differs, which moves with every change to the
output. The run prints it instead.
"""
import argparse
import concurrent.futures
import contextlib
import fnmatch
import json
import pathlib
import subprocess
import sys
import time

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
# tool/, so that driver.launcher reaches common and repo_paths.
sys.path.insert(0, str(SCRIPT_DIR.parent))

from driver import (behavior, blink_service, case, commands as command_table,  # noqa: E402
                    fixtures, launcher, static_server, testlist)

# What --workers means when given without a number. Chosen from one full
# behavior sweep: 4 at a time finished it in about a quarter of the time and
# left the time each entry took unchanged, so no entry was starved into a
# timeout. That was one machine, so it says which way to lean, not what any
# run will cost. Higher values were not tried on a full sweep.
DEFAULT_WORKERS = 4
# 16 browsers at once were checked to start, take their own port and answer.
# Beyond that nothing is known, so --workers says so rather than refusing.
VERIFIED_WORKERS = 16
# Enough to see which part of the suite is expensive, short enough to read.
SLOWEST_SHOWN = 5
# Fits the longest label in the timing report, "at the limit", plus a gap.
LABEL_WIDTH = 14
# Worst case past which a run is worth a word about --workers first: every
# entry using its whole timeout. Ten minutes leaves a schema sweep, which is
# short whatever the machine, unasked and catches a behavior sweep.
LONG_RUN_SECONDS = 600
# Downloaded and internal test data lives in tests/cdp, Chromium's suite in the
# third_party/blink checkout. Only the runner and its result lists live here.
SUITE_DIR = launcher.REPOSITORY_DIR / "tests" / "cdp"
PROTOCOL_DIR = SUITE_DIR / "protocol"
INSPECTOR_DIR = (launcher.REPOSITORY_DIR /
                 'third_party/blink/third_party/blink/web_tests/http/tests/inspector-protocol')
INTERNAL_INSPECTOR_DIR = SUITE_DIR / "inspector-protocol-internal"


def require(path, what):
    if not path.exists():
        raise SystemExit(
            "%s is missing at %s.\n"
            "The CDP test data lives in tests/cdp of this repository;\n"
            "Chromium's inspector-protocol suite is in the third_party/blink "
            "checkout:\n"
            "  ./tool/blink/fetch.sh"
            % (what, path))
    return path


class Layer:
    """What differs between the two layers, so the runner can share the rest."""

    def __init__(self, name, list_path, revision, known, run_one, label,
                 metadata=None, keeps_detail=True):
        self.name = name
        self.list_path = list_path
        self.revision = revision
        self.known = known           # every entry that may appear in the list
        self.run_one = run_one       # (starfish, entry, timeout) -> None
        self.label = label
        self.metadata = metadata or {}
        self.keeps_detail = keeps_detail


def schema_layer(args):
    protocol_dir = require(PROTOCOL_DIR, "the CDP protocol definition")
    table = command_table.load(protocol_dir)
    # Schema-required parameters make a command impossible to call here.
    # Semantic parameter requirements are discovered from the response.
    candidates = command_table.candidates(table)
    return Layer(
        name="schema",
        list_path=SCRIPT_DIR / "testlist-schema.json",
        revision=command_table.revision(protocol_dir),
        known={m: c for m, c in table.items() if m in candidates},
        run_one=lambda starfish, entry, timeout: case.run(
            starfish, table[entry], timeout),
        label=lambda entry: entry)


def behavior_layer(args):
    suite_dir = require(INSPECTOR_DIR, "the inspector-protocol suite")
    internal_dir = require(INTERNAL_INSPECTOR_DIR,
                           "the internal inspector-protocol suite")
    roots = {entry: suite_dir for entry in behavior.entries(suite_dir)}
    for entry in behavior.entries(internal_dir):
        if entry in roots:
            raise SystemExit(
                "%s exists in both inspector-protocol suites; remove the "
                "internal copy" % entry)
        roots[entry] = internal_dir
    return Layer(
        name="behavior",
        list_path=SCRIPT_DIR / "testlist-behavior.json",
        revision=subprocess.check_output(
            ["git", "-C", str(suite_dir), "rev-parse", "HEAD"],
            text=True).strip(),
        known=set(roots),
        run_one=lambda starfish, entry, timeout: behavior.run(
            starfish, roots[entry], entry, timeout, suite_dir),
        label=behavior.label,
        metadata={entry: {"suite": "internal"}
                  for entry, root in roots.items()
                  if root == internal_dir},
        keeps_detail=False)


LAYERS = {"schema": schema_layer, "behavior": behavior_layer}


def read_build_info(binary):
    """Read build settings from the engine under test, not its checkout."""
    try:
        output = subprocess.check_output([str(binary.resolve()), '--build-info'],
                                         text=True, timeout=5)
        info = json.loads(output)
        if (not isinstance(info, dict) or not isinstance(info.get('BACKEND'), str)
                or type(info.get('HEADLESS_ACCURATE_LAYOUT')) is not int
                or info['HEADLESS_ACCURATE_LAYOUT'] not in (0, 1)):
            raise ValueError('expected BACKEND and HEADLESS_ACCURATE_LAYOUT (0 or 1)')
        return info
    except (OSError, subprocess.SubprocessError, ValueError) as error:
        raise SystemExit('cannot read Starfish build info: %s' % error) from error


def select_build_tests(args, names, requirements):
    """Select tests whose requirements are satisfied by the declared build."""
    if args.require_build_option:
        option, value = args.require_build_option.split('=', 1)
        names = [name for name in names
                 if requirements.get(name, {}).get(option) == int(value)]
        if not names:
            raise SystemExit("no selected test requires %s" % args.require_build_option)

    unavailable = set()
    if any(name in requirements for name in names):
        info = read_build_info(args.starfish)
        # Accurate layout configures glib_headless only. Cairo builds already
        # load web fonts when run headless, independent of this CMake option.
        if (info['BACKEND'] not in ('glib_cairo_gl', 'uv_cairo_gl') and
                info['HEADLESS_ACCURATE_LAYOUT'] != 1):
            unavailable = set(names) & requirements.keys()
    for name in sorted(unavailable):
        print("SKIP %s: requires HEADLESS_ACCURATE_LAYOUT=1" % name)
    if args.require_build_option and unavailable:
        raise SystemExit("the engine does not satisfy the selected requirement")
    return [name for name in names if name not in unavailable], unavailable


def run_layer(args, layer):
    listed_revision = testlist.revision_of(layer.list_path)
    if listed_revision and listed_revision != layer.revision:
        print("WARNING %s: the list was built against %s but upstream is now "
              "%s; rerun with --include-fails" %
              (layer.name, listed_revision, layer.revision))

    # Validate before running: a stale list should fail now, not after
    # minutes of browser starts. The claim comes first, so a second run says
    # so immediately instead of after its first entry.
    testlist.hold(layer.list_path)
    was_active, was_skipped, requirements = testlist.load(layer.list_path, layer.known)

    # A selection picks entries whatever the list expects of them, because a
    # person debugging one test should not have to promote it first.
    if args.pattern:
        to_run = sorted(name for name in layer.known
                        if fnmatch.fnmatch(name, args.pattern))
        if not to_run:
            raise SystemExit("%s: no entry matches %s" %
                             (layer.name, args.pattern))
    elif args.list:
        to_run = sorted(testlist.names(args.list, layer.known))
    elif args.require_build_option:
        to_run = sorted(requirements)
    else:
        # A plain run covers the entries expected to pass, so it can only
        # demote. A full sweep also probes entries added by an upstream update
        # that have no saved result yet.
        to_run = list(was_active)
        if args.include_fails:
            listed = set(was_active) | set(was_skipped)
            to_run += sorted(set(was_skipped) | (set(layer.known) - listed))
    to_run, unavailable = select_build_tests(args, to_run, requirements)
    was_active_set = set(was_active)
    unavailable &= was_active_set
    if args.require_build_option:
        was_active_set.update(to_run)
    metadata = {**layer.metadata,
                **{name: {**layer.metadata.get(name, {}), "requires": required}
                   for name, required in requirements.items()}}
    server = contextlib.nullcontext()
    confirm_long_run(args, layer, len(to_run))
    if layer.name == 'behavior':
        internal = [entry for entry in to_run
                    if layer.metadata.get(entry, {}).get('suite') == 'internal']
        if len(internal) != len(to_run):
            try:
                blink_service.verify(layer.revision)
            except blink_service.ServiceError as error:
                raise SystemExit('cannot start Blink CDP tests: %s' % error) from error
        if internal:
            try:
                responses = fixtures.load(internal)
                if any(not target.startswith(static_server.INTERNAL_PATH)
                       for _, target in responses):
                    raise ValueError('internal fixtures must use the internal URL namespace')
            except (OSError, ValueError) as error:
                raise SystemExit('invalid CDP fixture manifest: %s' % error) from error
            server = static_server.running(responses)

    now_active, now_skipped, regressions = [], {}, []
    ran = set()

    def save_progress():
        """Merge what has run so far into the list, rewrite it, and return the
        merged (active, skipped) so the summary can describe the whole file.

        Results go back into the layer's own list, and only for the entries
        that ran: everything else keeps the verdict the file already held, so
        a selection updates its part and leaves the rest as the last full run
        left it.

        Called after every entry rather than once at the end. A sweep costs
        about a second per entry and Ctrl-C kills the runner outright, since
        launcher's handler re-raises the signal with its default disposition,
        so a run that only saved at the end would lose everything it measured.
        """
        active = now_active + [entry for entry in was_active
                               if entry not in ran]
        skipped = dict(now_skipped)
        for entry, record in was_skipped.items():
            if entry not in ran:
                skipped[entry] = record
        testlist.save(layer.list_path, layer.name, layer.revision,
                      sorted(active), skipped, metadata, layer.keeps_detail)
        return active, skipped

    def measure(entry):
        """Run one entry in a worker thread and time it.

        Nothing here touches the list: a worker returns its verdict and the
        thread that owns the list does the recording, so the one-writer rule
        holds however many workers there are.
        """
        started = time.monotonic()
        category, detail = classify(args, layer, entry)
        return entry, category, detail, time.monotonic() - started

    # map hands results back in submission order, so the progress numbers keep
    # meaning what they did when the run was sequential and a parallel run can
    # be diffed against one. It costs nothing in wall time: workers run ahead
    # while an earlier entry is still being waited for.
    started = time.monotonic()
    durations = {}
    pool = concurrent.futures.ThreadPoolExecutor(max_workers=args.workers)
    with server, pool:
        for position, result in enumerate(pool.map(measure, to_run), 1):
            entry, category, detail, spent = result
            durations[entry] = spent
            name = layer.label(entry)
            if category == "active":
                now_active.append(entry)
                print("%d/%d PASS %s" % (position, len(to_run), name))
            elif category == "unprobeable":
                if entry in was_active_set:
                    now_skipped[entry] = {
                        "category": category, "detail": detail
                    }
                    regressions.append(name)
                    print("%d/%d FAIL %s: %s: %s"
                          % (position, len(to_run), name, category, detail))
                else:
                    print("%d/%d UNPROBEABLE %s: %s"
                          % (position, len(to_run), name, detail))
                print("      Use an existing Chromium behavior test, or add "
                      "one under tests/cdp/inspector-protocol-internal/.")
            else:
                now_skipped[entry] = {"category": category, "detail": detail}
                # Only a demotion is a failure of this run: an entry already
                # expected to fail, which fails again, is the state the list
                # records.
                if entry in was_active_set:
                    regressions.append(name)
                    print("%d/%d FAIL %s: %s: %s"
                          % (position, len(to_run), name, category, detail))
                else:
                    print("%d/%d %s %s: %s"
                          % (position, len(to_run), category, name,
                             testlist.fit(detail)))
            ran.add(entry)
            save_progress()
    elapsed = time.monotonic() - started

    # Saved once more so a run over no entries still refreshes the header.
    merged_active, merged_skipped = save_progress()

    # A demotion is counted as failed rather than skipped, so the totals say
    # what this run observed instead of what the rewritten list now holds.
    passed = len(merged_active) - len(unavailable)
    skipped = len(merged_skipped) - len(regressions) + len(unavailable)
    print(summary(layer.name, passed, len(regressions), skipped))
    print(timing(layer.name, durations, elapsed, args))
    return (1 if regressions else 0), (passed, len(regressions), skipped)


def confirm_long_run(args, layer, count):
    """Offer a faster way out before a long run starts, and ask to go ahead.

    Only when the worker count was left alone: someone who passed --workers
    has already made this choice. Skipped when the estimate is short, and
    when nothing is there to answer, so CI never waits on a prompt.
    """
    if args.workers_given or not sys.stdin.isatty():
        return
    # How long this takes depends on the machine, so the gate is the work
    # itself: entries times the timeout each may spend, over the workers
    # sharing them. No time is quoted, because a number measured here would
    # not hold anywhere else.
    if count * args.timeout / args.workers < LONG_RUN_SECONDS:
        return
    print("%s: this runs all %d entries, each in a browser of its own, one "
          "after another." % (layer.name, count))
    print("--workers runs %d at a time and --workers N runs N, which shortens "
          "the wait." % DEFAULT_WORKERS)
    if input("Continue? [Y/n] ").strip().lower() in ("n", "no"):
        raise SystemExit("Stopped before running anything.")


def timing(name, durations, elapsed, args):
    """What the run spent its time on, so a timeout or a worker count can be
    chosen from measurement instead of guessed.

    Entry time is the sum of the entries, so it exceeds the elapsed time when
    workers run in parallel. The two together say what the parallelism bought.
    An entry that reaches the timeout is called out separately, because that
    is the part --timeout controls.
    """
    if not durations:
        return "%s: nothing ran" % name
    spent = sorted(durations.items(), key=lambda pair: -pair[1])
    total = sum(durations.values())
    # A worker is stopped by the timeout a shade after it expires, so compare
    # against slightly less than the limit rather than against it exactly.
    at_limit = [pair for pair in spent if pair[1] >= args.timeout * 0.95]
    # One fact per line under a label, because these numbers are read against
    # each other: wall against entry time says what the workers bought, and
    # entry time against the limit says where the time went.
    lines = ["%s stats:" % name,
             _row("elapsed", "%s with %s"
                  % (_span(elapsed),
                     _plural(args.workers, "worker", "workers"))),
             _row("entry time", "%s added up, %.1fs per entry on average"
                  % (_span(total), total / len(durations)))]
    if at_limit:
        lines.append(_row("at the limit",
                          "%d of %d entries used the full %gs, %s of that time"
                          % (len(at_limit), len(durations), args.timeout,
                             _span(sum(pair[1] for pair in at_limit)))))
    # The names are long, so one entry per line. Skipped when only one entry
    # ran, because the average above already reports its time.
    if len(spent) > 1:
        lines.append(_row("slowest", ""))
        lines.extend("      %5.1fs  %s" % (seconds, entry)
                     for entry, seconds in spent[:SLOWEST_SHOWN])
    return "\n".join(lines)


def _row(label, text):
    if not text:
        return "  " + label
    return "  %-*s%s" % (LABEL_WIDTH, label, text)


def _plural(count, one, many):
    return "%d %s" % (count, one if count == 1 else many)


def _span(seconds):
    if seconds < 60:
        return "%.1fs" % seconds
    return "%dm%02ds" % (seconds // 60, seconds % 60)


def summary(name, passed, failed, skipped):
    """One line per layer. The total counts skipped entries, so the rate says
    how much of the suite actually runs, not how much of what ran passed."""
    total = passed + failed + skipped
    rate = (100.0 * passed / total) if total else 0.0
    return ("%s: %d passed, %d failed, %d skipped of %d (%.1f%%)"
            % (name, passed, failed, skipped, total, rate))


def classify(args, layer, entry):
    """Probe one entry and return ("active", "") or (category, detail)."""
    try:
        layer.run_one(args.starfish, entry, args.timeout)
    except case.ProtocolError as error:
        detail = " ".join(str(error).split())
        if layer.name == "schema":
            if error.code == -32601:
                return "not-implemented", detail
            if error.code in (-32602, -32000):
                return "unprobeable", detail
        return "protocol-error", detail
    except AssertionError as error:
        if layer.name == "behavior":
            return behavior.reason(error)
        return "schema-mismatch", " ".join(str(error).split())
    except (OSError, RuntimeError, ValueError) as error:
        if layer.name == "behavior":
            return behavior.reason(error)
        return "probe-error", " ".join(str(error).split())
    return "active", ""


LAYER_HELP = {
    "schema": """\
Send each listed CDP command with no parameters and check that the response
carries every field the pinned protocol declares non-optional.

Broad and cheap, but it only checks shape. The protocol states no values, so
neither can this. It also cannot reach a command that takes a required
parameter, because the protocol does not say where such a value comes from.
If an optional parameter is semantically required, the rejected request is
reported as UNPROBEABLE with guidance to add behavior coverage.
""",
    "behavior": """\
Run Chromium and Starfish-owned inspector-protocol tests with Chromium's
harness. Compare each test's output with the -expected.txt beside it.

Chromium's tests stay unmodified. Starfish-owned tests stay outside the
downloaded upstream corpus and may be proposed upstream. The tests are
JavaScript, so this layer needs a Node binary; the schema layer does not.
""",
}

ALL_HELP = """\
Run every layer in order: schema, then behavior.

Each layer keeps its own list and its own totals, and one failing layer does
not stop the next. The exit status is non-zero if any layer failed.
"""

INCLUDE_FAILS_HELP = """\
also run entries that failed before or have no saved result, so one that now
passes is promoted back to expected-pass and new upstream entries are probed.
It starts a browser per entry, so a full sweep takes a while. Without it a run
covers the expected-pass entries only, and can only demote"""

EXAMPLES = """\
examples:
  run.py all                          both layers, then a combined total
  run.py behavior                     the entries expected to pass
  run.py behavior --include-fails     every entry, so one can be promoted
  run.py behavior 'dom/*.js'          one directory, whatever it expects
  run.py behavior access-inspected-object.js
                                      one entry, whatever it expects
  run.py behavior --list subset.json  the entries that file names

  Exit status is 0 unless an entry expected to pass failed.
"""


def add_pattern(parser):
    parser.add_argument(
        "pattern", nargs="?", metavar="PATTERN",
        help="run the entries whose name matches this shell pattern, "
             "whatever the list expects of them. A name is a CDP method "
             "('DOM.getDocument') for the schema layer, or a path under the "
             "suite root ('dom/resolve-node-blocked.js') for the behavior "
             "layer. No match is an error")


def add_shared_options(parser):
    parser.add_argument(
        "--starfish", metavar="PATH", type=pathlib.Path,
        help="the Starfish binary to test. When omitted, the CDP-enabled "
             "build under out/ is used, preferring a headless one. Anything "
             "other than a single match is an error that names the "
             "candidates")
    parser.add_argument(
        "--list", metavar="PATH", type=pathlib.Path,
        help="run the entries this file names, whatever the layer's own list "
             "expects of them. Results still go into the layer's own list")
    parser.add_argument(
        "--include-fails", action="store_true", help=INCLUDE_FAILS_HELP)
    parser.add_argument(
        # Three settings from one flag: absent, bare, and with a number. The
        # default stays None so a run can tell "not asked for" from "asked
        # for 1", and only remind the first.
        "--workers", metavar="N", type=int, nargs="?",
        const=DEFAULT_WORKERS, default=None,
        help="how many entries to run at once, each in its own browser on "
             "its own port. Without this flag entries run one at a time; "
             "--workers on its own runs %d at a time; --workers N runs N. "
             "Entries are independent, so this only shortens the elapsed "
             "time, but a loaded machine is slower per entry and can turn a "
             "slow entry into a timeout" % DEFAULT_WORKERS)
    parser.add_argument(
        "--timeout", metavar="SECONDS", type=float,
        help="how long one entry may take, browser start-up included "
             "(default 10, or 5 with --include-fails). An entry that times "
             "out costs the full value")
    parser.add_argument(
        "--virtual-display", action="store_true",
        help="run the browser under xvfb-run on a throwaway 1920x1080x24 "
             "screen, which needs xvfb-run on PATH. Only an efl or "
             "x11_webcontainer build needs this, unless DISPLAY is already "
             "set; every other build runs with --headless")


def main():
    parser = argparse.ArgumentParser(
        description=__doc__.strip(), epilog=EXAMPLES,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    subcommands = parser.add_subparsers(
        dest="command", required=True, metavar="COMMAND")

    schema = subcommands.add_parser(
        "schema", description=LAYER_HELP["schema"],
        formatter_class=argparse.RawDescriptionHelpFormatter,
        help="check that responses carry the fields the protocol declares")
    behavior_parser = subcommands.add_parser(
        "behavior", description=LAYER_HELP["behavior"],
        formatter_class=argparse.RawDescriptionHelpFormatter,
        help="run inspector-protocol behavior tests")
    for name, layer_parser in (("schema", schema),
                               ("behavior", behavior_parser)):
        add_shared_options(layer_parser)
        add_pattern(layer_parser)
        layer_parser.set_defaults(handler=run_layer, layer=name,
                                  default_timeout=10)

    every = subcommands.add_parser(
        "all", description=ALL_HELP,
        formatter_class=argparse.RawDescriptionHelpFormatter,
        help="run every layer in order")
    add_shared_options(every)
    add_pattern(every)
    every.set_defaults(handler=None, layer=None, default_timeout=10)
    parser.set_defaults(require_build_option=None)
    behavior_parser.add_argument(
        "--require-build-option", choices=("HEADLESS_ACCURATE_LAYOUT=1",),
        help="run only entries that declare this build requirement")

    args = parser.parse_args()
    args.workers_given = args.workers is not None
    if not args.workers_given:
        args.workers = 1
    if args.workers < 1:
        raise SystemExit("--workers must be at least 1")
    if args.workers > VERIFIED_WORKERS:
        # Not refused: a bigger machine may well take it. Said out loud
        # because past this point nobody has checked that the entries still
        # get their time, and a starved entry is recorded as a timeout.
        print("WARNING: %d workers is past the %d this was tried with; "
              "watch for entries that time out only under load"
              % (args.workers, VERIFIED_WORKERS))
    if args.include_fails:
        # A sweep pays the timeout on every unsupported entry, so it waits
        # less per entry than a run over the active ones alone.
        args.default_timeout = 5
    if args.timeout is None:
        args.timeout = args.default_timeout

    # Arm cleanup before the first browser starts, and clear anything a run
    # that was killed outright left behind.
    launcher.virtual_display = args.virtual_display
    launcher.install_cleanup()
    report_strays(launcher.sweep_strays(), "an earlier run")
    stale_storage = launcher.sweep_storage()
    if stale_storage:
        print("Removed the browser storage of %d run(s) that were killed"
              % stale_storage)

    if args.starfish is None:
        args.starfish = launcher.find_starfish()
    elif not args.starfish.is_file():
        # Every entry would otherwise fail on the same missing binary and the
        # list would be rewritten with that error as each entry's detail.
        raise SystemExit("No such binary: %s" % args.starfish)
    try:
        if args.command == "all":
            return run_every_layer(args)
        result = args.handler(args, LAYERS[args.layer](args))
        # run_layer also returns its counts, which only "all" needs.
        return result[0] if isinstance(result, tuple) else result
    finally:
        # Sweep again on the way out: a browser that escaped its own stop()
        # must not outlive the run that started it.
        report_strays(launcher.sweep_strays(), "this run")


def run_every_layer(args):
    """Run both layers. One failing layer must not hide the other's result."""
    status = 0
    totals = [0, 0, 0]
    for name in ("schema", "behavior"):
        print("== %s ==" % name)
        code, counts = run_layer(args, LAYERS[name](args))
        status |= code
        totals = [a + b for a, b in zip(totals, counts)]
        print()
    print(summary("total", *totals))
    return status


def report_strays(count, whose):
    if count:
        print("Killed %d browser(s) left behind by %s" % (count, whose))


if __name__ == "__main__":
    sys.exit(main())
