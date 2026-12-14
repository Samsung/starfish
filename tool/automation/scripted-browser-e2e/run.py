#!/usr/bin/env python3
"""Run scripted E2E scenarios on real browsers through agent-browser."""
import argparse
from contextlib import contextmanager
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import importlib.util
import json
import os
from pathlib import Path
import sys
from threading import Thread
import time

AUTOMATION = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(AUTOMATION))

from common.browser import Browser, ENGINES, add_options, check_dependencies, elapsed, targets
from common.statistics_util import distribution

ROOT = AUTOMATION.parents[1]
SCENARIOS = ROOT / 'tests/automation/scenarios'


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *_):
        pass


@contextmanager
def fixtures():
    handler = partial(QuietHandler, directory=str(ROOT / 'tests/automation/fixtures'))
    with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
        thread = Thread(target=server.serve_forever)
        thread.start()
        try:
            yield f'http://127.0.0.1:{server.server_port}/'
        finally:
            server.shutdown()
            thread.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    add_options(parser)
    parser.add_argument('--scenario', action='append')
    parser.add_argument('--count', type=int, default=1)
    parser.add_argument('--verbose', action='store_true')
    parser.add_argument('--no-color', action='store_true')
    args = parser.parse_args()
    if args.count < 1:
        parser.error('--count must be positive')
    available = {p.stem: p for p in SCENARIOS.glob('*.py') if p.stem != '__init__'}
    names = list(dict.fromkeys(args.scenario or sorted(available)))
    for name in names:
        if name not in available:
            parser.error(f'unknown scenario: {name}')
    selected = targets(args)
    check_dependencies(args, selected)
    results = []
    started = time.monotonic()
    with fixtures() as origin:
        for index, name in enumerate(names):
            if index:
                print('-' * 72)
            spec = importlib.util.spec_from_file_location('scenario', available[name])
            scenario = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(scenario)
            for iteration in range(args.count):
                for offset in range(len(selected)):
                    target = selected[(iteration + offset) % len(selected)]
                    result = {'target': target, 'scenario': name, 'iteration': iteration + 1,
                              'status': 'fail', 'scenario_ms': None, 'steps': []}
                    setup = time.monotonic()
                    try:
                        with Browser(target, args) as browser:
                            result.update(browser=browser.version, setup_ms=browser.setup_ms)
                            start = time.monotonic()
                            try:
                                browser.call('open', origin + scenario.FIXTURE)
                                scenario.run(browser, origin)
                                result['status'] = 'pass'
                            finally:
                                result['scenario_ms'] = elapsed(start)
                                result['steps'] = list(browser.steps)
                    except Exception as error:
                        result['error'] = str(error)
                        result.setdefault('setup_ms', elapsed(setup))
                    results.append(result)
                    status = '[ PASS ]' if result['status'] == 'pass' else '[FAILED]'
                    if not args.no_color and sys.stdout.isatty() and 'NO_COLOR' not in os.environ:
                        status = f'\033[{32 if result["status"] == "pass" else 31}m{status}\033[0m'
                    duration = str(result['scenario_ms']) + ' ms' if result['scenario_ms'] is not None else 'no scenario timing'
                    print(f'{status}  {name:<14}  {target:<10}  {iteration + 1}/{args.count}  {duration:>18}  (setup {result["setup_ms"]:>5} ms)', flush=True)
                    if args.verbose and result.get('error'):
                        print('  ' + result['error'], file=sys.stderr)
    summary, rows = [], []
    for name in names:
        for target in selected:
            cases = [x for x in results if x['scenario'] == name and x['target'] == target]
            passed = [x for x in cases if x['status'] == 'pass']
            stats = distribution([x['scenario_ms'] for x in passed])
            summary.append({'scenario': name, 'target': target, 'runs': len(cases), 'passed': len(passed),
                            'scenario_ms': stats, 'setup_ms': distribution([x['setup_ms'] for x in cases if x['scenario_ms'] is not None])})
            status = '[ PASS ]' if len(passed) == len(cases) else '[FAILED]'
            count = f'{len(passed)}/{len(cases)}'
            if args.count == 1:
                rows.append([name, ENGINES[target], status, count, f'{stats["median"]:g} ms' if stats else '-'])
            else:
                rows.append([name, ENGINES[target], status, count, f'{stats["median"]:g}' if stats else '-',
                             str(stats['whiskers']) if stats and 'whiskers' in stats else '-',
                             str(stats['outliers']) if stats and 'outliers' in stats else '-'])
    header = ['Scenario', 'Browser', 'Status', 'Passed/total'] + (['Time'] if args.count == 1 else ['Median', 'Whiskers', 'Outliers'])
    widths = [max(len(row[i]) for row in [header, *rows]) for i in range(len(header))]
    def line(row):
        cells = [(v.ljust(widths[i]) if i < 3 else v.rjust(widths[i])) for i, v in enumerate(row)]
        if not args.no_color and sys.stdout.isatty() and 'NO_COLOR' not in os.environ:
            if row[2] == '[ PASS ]':
                cells[2] = '\033[32m' + cells[2] + '\033[0m'
            elif row[2] == '[FAILED]':
                cells[2] = '\033[31m' + cells[2] + '\033[0m'
        return '  '.join(cells)
    print('\nPassed/total: successful runs / total runs')
    if args.count > 1:
        print('Median and whiskers are in ms, for successful runs only. Whiskers require 5 samples.')
    print(line(header)); print('  '.join('-' * x for x in widths))
    previous = None
    for row in rows:
        if previous is not None and row[0] != previous:
            print('  '.join('-' * x for x in widths))
        print(line(row)); previous = row[0]
    total = elapsed(started)
    print(f'\nTotal: {total} ms')
    if args.report:
        Path(args.report).write_text(json.dumps({'total_ms': total, 'count': args.count, 'summary': summary, 'results': results}, indent=2) + '\n')
    return int(any(x['scenario_ms'] is None for x in results))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
