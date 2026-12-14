#!/usr/bin/env python3
"""Build and run the pinned agent-browser native E2E suite."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile

HARNESS = Path(__file__).resolve().parent
ROOT = HARNESS.parents[2]
TEST_MODULE = 'native::e2e_tests::'
TEST_RESULT = re.compile(r'^test (native::e2e_tests::\S+) \.\.\. (ok|FAILED|ignored)\b.*$')
STATUS = {'ok': ('[ PASS ]', 32), 'FAILED': ('[FAILED]', 31),
          'timeout': ('[FAILED]', 31), 'ignored': ('[ SKIP ]', 33)}
LABELS = {'chrome': 'Chrome-headless', 'lwe': 'LWE', 'lightpanda': 'Lightpanda'}


def parse_targets(value):
    aliases = {'both': ('lwe', 'chrome'), 'all': ('lwe', 'lightpanda', 'chrome')}
    selected = aliases.get(value, tuple(item.strip() for item in value.split(',')))
    if any(target not in LABELS for target in selected):
        raise argparse.ArgumentTypeError('use a comma-separated list of lwe, chrome, and lightpanda')
    if len(set(selected)) != len(selected):
        raise argparse.ArgumentTypeError('do not repeat a browser in --target')
    return selected


def executable(path):
    binary = shutil.which(path)
    if binary is None:
        raise RuntimeError(f'executable not found: {path}')
    return str(Path(binary).absolute())


def test_environment():
    # Do not inherit a user's remote CDP endpoint, browser profile or auth vault.
    return {key: value for key, value in os.environ.items()
            if not key.startswith('AGENT_BROWSER_')}


def build_test_binary(args, output):
    command = ['bash', str(HARNESS / 'build-agent-browser-test.sh'), '--output', str(output)]
    if args.source:
        command += ['--source', str(args.source)]
    if args.offline:
        command.append('--offline')
    return executable(subprocess.check_output(command, env=test_environment(), text=True).strip())


def mark(outcome, color):
    if outcome is None:
        return '-'
    label, code = STATUS[outcome]
    return f'\033[{code}m{label}\033[0m' if color else label


def stop_test(process):
    # The native Chrome launcher starts its own process group inside the
    # test's session. Stop all groups in that session, not only the test PID.
    members = subprocess.run(['ps', '-s', str(process.pid), '-o', 'pid='],
                             capture_output=True, text=True).stdout.split()
    try:
        os.killpg(process.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    for member in members:
        pid = int(member)
        try:
            if os.getsid(pid) == process.pid:
                os.kill(pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
    process.wait()


def run_test(binary, name, env, timeout, log):
    command = [binary, TEST_MODULE + name, '--exact', '--ignored']
    with tempfile.TemporaryFile(mode='w+t', encoding='utf-8', errors='replace') as capture:
        with subprocess.Popen(command, env=env, stdout=capture, stderr=subprocess.STDOUT,
                              start_new_session=True) as process:
            try:
                status = process.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                stop_test(process)
                status = 124
            except KeyboardInterrupt:
                stop_test(process)
                raise
        capture.seek(0)
        lines = capture.read()
    log.write(f'\n=== {name} ===\n{lines}')
    if status == 124:
        log.write(f'Timed out after {timeout:g} seconds\n')
        return 'timeout'
    if status:
        return 'FAILED'
    for line in lines.splitlines():
        match = TEST_RESULT.match(line)
        if match and match[1] == TEST_MODULE + name:
            return match[2]
    log.write('No result for the selected test\n')
    return 'FAILED'


def run_target(binary, target, args, output, names, color):
    env = test_environment()
    receipts = output / 'lwe-launches.jsonl'
    if target == 'lwe':
        launcher = Path(__file__).with_name('lwe_launcher.py')
        env['AGENT_BROWSER_EXECUTABLE_PATH'] = executable(str(launcher))
        env['STARFISH_E2E_LWE'] = executable(args.lwe_bin)
        env['STARFISH_E2E_LAUNCH_LOG'] = str(receipts)
        receipts.write_text('', encoding='utf-8')
    elif target == 'lightpanda':
        lightpanda = executable(args.lightpanda_bin)
        help_text = subprocess.check_output([lightpanda, 'serve', '--help'], text=True,
                                            stderr=subprocess.STDOUT, timeout=5)
        if not re.search(r'^\s*--timeout(?:\s|$)', help_text, re.MULTILINE):
            env['STARFISH_E2E_LIGHTPANDA_BIN'] = lightpanda
            lightpanda = executable(str(HARNESS / 'lightpanda-launcher.sh'))
        env.update(AGENT_BROWSER_ENGINE='lightpanda', AGENT_BROWSER_EXECUTABLE_PATH=lightpanda,
                   LIGHTPANDA_BIN=lightpanda, LIGHTPANDA_DISABLE_TELEMETRY='true')
    elif args.chrome_bin:
        env['AGENT_BROWSER_EXECUTABLE_PATH'] = executable(args.chrome_bin)

    log = output / f'{target}.log'
    print(f'\n{LABELS[target]}: {len(names)} tests. Log: {log}', flush=True)
    name_width = max(map(len, names))
    index_width = len(str(len(names)))
    results = {}
    with log.open('w', encoding='utf-8') as stream:
        for index, name in enumerate(names, start=1):
            progress = f'[{index:>{index_width}}/{len(names)}]  {name:<{name_width}}  {LABELS[target]}'
            # On a terminal, replace the start line with its final status.
            print(f'[ RUN  ]  {progress}', end='\r' if sys.stdout.isatty() else '\n', flush=True)
            outcome = run_test(binary, name, env, args.timeout, stream)
            results[name] = outcome
            suffix = f' (timeout after {args.timeout:g}s)' if outcome == 'timeout' else ''
            print(f'{mark(outcome, color)}  {progress}{suffix}', flush=True)
            stream.flush()
    failed = any(outcome in ('FAILED', 'timeout') for outcome in results.values())
    result = {'target': target, 'exit_code': int(failed),
              'log': str(log), 'tests': results}
    if target == 'lwe':
        result['lwe_launches'] = [json.loads(line) for line in receipts.read_text().splitlines()]
        print(f'Confirmed LWE CDP launches: {len(result["lwe_launches"])}')
    return result


def print_report(names, results, color):
    width = max(len('Test'), max(map(len, names)))
    columns = [max(len(LABELS[row['target']]), len('[FAILED] timeout')) for row in results]
    print('\nResults by test')
    print('  '.join(['Test'.ljust(width)] + [LABELS[row['target']].ljust(size)
                   for row, size in zip(results, columns)]).rstrip())
    print('  '.join('-' * size for size in [width, *columns]))
    for name in names:
        cells = [name.ljust(width)]
        for row, size in zip(results, columns):
            outcome = row['tests'].get(name)
            suffix = ' timeout' if outcome == 'timeout' else ''
            padding = size - len(mark(outcome, False)) - len(suffix)
            cells.append(mark(outcome, color) + suffix + ' ' * padding)
        print('  '.join(cells).rstrip())


def read_pass_list(path, revision, full):
    if not path.is_file():
        if full:
            return {}
        raise RuntimeError(f'No pass list at {path}. Run with --full first.')
    data = json.loads(path.read_text(encoding='utf-8'))
    if data['revision'] != revision:
        if full:
            return {}
        raise RuntimeError('Pass list is for another agent-browser revision. Run with --full first.')
    return data['targets']


def selected_tests(names, targets, passes, full):
    if full:
        return {target: names for target in targets}
    selected = {}
    for target in targets:
        if not passes.get(target):
            raise RuntimeError(f'No passing tests saved for {target}. Run --target {target} --full first.')
        active = set(passes[target])
        selected[target] = [name for name in names if name in active]
        if not selected[target]:
            raise RuntimeError(f'No tests in the pass list for {target} match this selection.')
    return selected


def write_pass_list(path, revision, passes, results):
    updated = dict(passes)
    for row in results:
        if row.get('lwe_launches') == []:
            print('Not updating the LWE pass list: no LWE launches were confirmed.', file=sys.stderr)
            continue
        updated[row['target']] = [name for name, outcome in row['tests'].items() if outcome == 'ok']
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode='w', encoding='utf-8', dir=path.parent,
                                     delete=False) as stream:
        json.dump({'revision': revision, 'targets': updated}, stream, indent=2)
        stream.write('\n')
    Path(stream.name).replace(path)
    print(f'Updated pass list: {path}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path,
                        help='use an existing checkout instead of the managed source cache')
    parser.add_argument('--target', type=parse_targets, default=('lwe',), metavar='BROWSERS',
                        help='comma-separated targets in run order: lwe, chrome, lightpanda '
                             '(default: lwe). Aliases: both, all.')
    parser.add_argument('--lwe-bin', default=str(ROOT / 'out/headless/bin/lightweight-web-engine'))
    parser.add_argument('--chrome-bin', help='override upstream headless Chrome discovery')
    parser.add_argument('--lightpanda-bin', default='lightpanda', help='Lightpanda executable')
    parser.add_argument('--filter', default='', help='native test name prefix, e.g. e2e_form_interaction')
    parser.add_argument('--output', type=Path, default=ROOT / 'out/agent-browser-e2e')
    parser.add_argument('--pass-list', type=Path, help='override the pass-list.json path')
    parser.add_argument('--full', action='store_true',
                        help='run tests outside the pass list; update the list if unfiltered')
    parser.add_argument('--offline', action='store_true', help='use only cached Cargo dependencies')
    parser.add_argument('--no-color', action='store_true', help='disable status colors')
    parser.add_argument('--timeout', type=float, default=15,
                        help='maximum seconds per test (default: %(default)s)')
    args = parser.parse_args()
    if not 0 < args.timeout < float('inf'):
        parser.error('--timeout must be a positive, finite number')
    output = args.output.resolve()
    revision = (HARNESS / 'revision').read_text().strip()
    pass_list = args.pass_list or output / 'pass-list.json'
    passes = read_pass_list(pass_list, revision, args.full)
    binary = build_test_binary(args, output)
    selection = [binary, TEST_MODULE + args.filter, '--ignored']
    listing = subprocess.check_output([*selection, '--list'], text=True, env=test_environment())
    names = [line.removeprefix(TEST_MODULE).removesuffix(': test') for line in listing.splitlines()
             if line.startswith(TEST_MODULE) and line.endswith(': test')]
    if not names:
        raise RuntimeError('no native E2E tests match the filter')
    color = not args.no_color and sys.stdout.isatty() and 'NO_COLOR' not in os.environ
    by_target = selected_tests(names, args.target, passes, args.full)
    results = [run_target(binary, target, args, output, by_target[target], color)
               for target in args.target]
    executed = {name for row in results for name in row['tests']}
    print_report([name for name in names if name in executed], results, color)
    print('\nTarget      Passed  Failed  Timeout  Ignored  Exit')
    for row in results:
        checks = list(row['tests'].values())
        print(f'{row["target"]:<11} {checks.count("ok"):>6}  {checks.count("FAILED"):>6}  '
              f'{checks.count("timeout"):>7}  {checks.count("ignored"):>7}  {row["exit_code"]:>4}')
    report = output / 'report.json'
    report.write_text(json.dumps({'revision': revision, 'filter': args.filter,
                                  'mode': 'full' if args.full else 'pass-list',
                                  'timeout_s': args.timeout, 'results': results},
                                 indent=2) + '\n', encoding='utf-8')
    print(f'JSON report: {report}')
    if args.full and not args.filter:
        write_pass_list(pass_list, revision, passes, results)
    return int(any(row['exit_code'] or not row['tests'] or row.get('lwe_launches') == []
                   for row in results))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as error:
        sys.exit(error.returncode)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
        sys.exit(str(error))
