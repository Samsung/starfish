# agent-browser native E2E harness

Run this suite separately from Starfish's scripted browser scenarios. It
builds the upstream Rust tests with Cargo and runs the same test binary
against Chrome, LWE, or Lightpanda. It does not use the npm release of
agent-browser.

## How the harness fits together

```text
Starfish harness: run-agent-browser-test.sh -> run_native_e2e.py
  Build: build-agent-browser-test.sh -> Cargo -> one Rust test executable
  Run:   Rust test executable --exact <test name>
         -> agent-browser command handler -> CDP -> selected browser
```

Cargo compiles the Rust tests in upstream `cli/src/native/e2e_tests.rs`
into **one test executable**, not one binary per `.rs` file or test case.
The Python runner lists the tests in that executable and starts a new
process with `--exact` for each selected test. The same executable is
reused across browsers. Process isolation lets the runner enforce a
per-test deadline and continue after a timeout.

The Rust test supplies the steps and assertions. It calls the
`agent-browser` command handler in the test process; it does not start a
separate CLI or daemon for the ordinary command path. The handler sends
CDP commands to the selected browser and returns responses to the test.
For LWE, `lwe_launcher.py` adapts browser startup and CDP discovery;
it does not run the steps or decide whether a test passes.

The Python runner selects tests from the pass list (or the full catalog),
starts each test process, and records the results in the terminal table
and JSON report.

## Run the suite

Install Python 3, Git, a stable Rust toolchain (`cargo` and `rustc`), and a C
compiler and linker. Run the command from the Starfish checkout with a
CDP-enabled headless LWE already built. The build script fetches the revision
in `revision` from
`vercel-labs/agent-browser` into `out/agent-browser-e2e/source/` if needed.
No source path is required. Use `--source PATH` only to reuse an existing
clean checkout at the pinned revision.

```bash
# Build only. Prints the test executable path.
tool/automation/agent-browser-e2e/build-agent-browser-test.sh

# Run one test on LWE without a pass list.
tool/automation/agent-browser-e2e/run-agent-browser-test.sh \
  --full --filter e2e_form_interaction

# Run the full suite and save LWE's passing tests.
tool/automation/agent-browser-e2e/run-agent-browser-test.sh --full

# Run only the passing tests saved by the full run.
tool/automation/agent-browser-e2e/run-agent-browser-test.sh
```

An unfiltered `--full` run refreshes the selected browsers' pass lists in
`out/agent-browser-e2e/pass-list.json`. Failed, skipped, and timed-out tests
are not saved. The list is tied to the pinned revision. A normal run uses only
the saved tests and leaves the list unchanged so failures remain visible on
the next run. A filtered `--full` run is diagnostic and never updates the
list. Use `--pass-list PATH` to store or read it elsewhere.

The Automation CI job uses the checked-in `ci-pass-list.json` for its
CDP-enabled LWE build. Its initial entries came from the full suite's
[CI report](https://github.sec.samsung.net/lws/starfish/actions/runs/33785495/job/108654976).
To update the list, run `--full` on the same CI build profile and review the
passing cases before committing the new list. An active failure fails the
native E2E CI step instead of removing that case from the list.

The default target is LWE. Use `--target lwe,chrome` to run LWE first and headless Chrome
second. Use `--target lightpanda` to run only Lightpanda. `--target both`
means LWE then Chrome, and `--target all` means LWE, Lightpanda, then Chrome.
Use `--lwe-bin`, `--chrome-bin`, or
`--lightpanda-bin` to override a browser executable. Lightpanda must already
be installed for its target. The first build may download Cargo dependencies;
`--offline` requires the source and all locked dependencies to be cached
already.

Each test runs in a separate process with a 15-second deadline. Use
`--timeout SECONDS` to change it. On timeout the runner stops that test,
records a timeout, and continues with the next case. Progress shows the
current test and total count. The final table compares results by test and
browser. Use `--no-color` to disable ANSI colors.

Logs, the JSON test report, and Cargo's build directory go under
`out/agent-browser-e2e/` by default. The runner exits nonzero if a requested
suite fails, matches no cases, or reports no LWE launch for the LWE target.

For LWE, the harness passes a launcher through the upstream executable
override. The launcher starts LWE in the upstream test's profile, confirms
the CDP endpoint, and supplies the discovery file the upstream launcher
expects. Each upstream launch still gets its own browser process. The
upstream tests and agent-browser source are not patched. For Lightpanda
releases that omit the legacy `--timeout` launch option, a wrapper drops
that option. It does not change the test runner's per-test deadline.

This launch adapter does not implement Chrome-specific flags or profile
features. Some upstream cases start an explicitly selected executable or
connect to another test session; the LWE launch count confirms use of LWE in
the invocation, not for every individual case. The full suite also contains
external URLs. Treat its results as exploratory coverage, not a Starfish PR
CI baseline.
