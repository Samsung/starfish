#!/usr/bin/env python3
"""Measure Linux browser process-tree PSS after opening the same URL."""
import argparse
import errno
import json
from pathlib import Path
import statistics
import sys
import time
from urllib.parse import urlsplit

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from common.browser import Browser, ENGINES, add_options, check_dependencies, targets
from common.statistics_util import distribution


def tree_pss(pid):
    pending, seen, total = [pid], set(), 0
    while pending:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        root = Path('/proc') / str(current)
        # Do not silently drop disappearing children: that would undercount PSS.
        for line in (root / 'smaps_rollup').read_text().splitlines():
            if line.startswith('Pss:'):
                total += int(line.split()[1])
                break
        else:
            raise RuntimeError(f'PSS missing for PID {current}')
        for task in (root / 'task').iterdir():
            pending.extend(int(child) for child in (task / 'children').read_text().split())
    return total


def stable_tree_pss(process, attempts=10):
    """Retry a whole sample if a process or thread disappears while reading."""
    for attempt in range(attempts):
        if process.poll() is not None:
            raise RuntimeError('browser exited during measurement')
        try:
            return tree_pss(process.pid)
        except OSError as error:
            if error.errno not in (errno.ENOENT, errno.ESRCH):
                raise
            if process.poll() is not None:
                raise RuntimeError('browser exited during measurement') from error
            if attempt + 1 == attempts:
                raise RuntimeError(f'could not collect a stable process tree after {attempts} attempts') from error
            time.sleep(.05)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    add_options(parser)
    config = Path(__file__).with_name('memory.json')
    examples = json.loads(config.read_text())['examples']
    parser.add_argument('--url', help='measure a single HTTP or HTTPS URL instead of the configured examples')
    parser.add_argument('--load-timeout', type=float, default=60, help='maximum seconds to wait for page load')
    parser.add_argument('--count', type=int, default=5, help='fresh browser runs per target (default: 5)')
    parser.add_argument('--samples', type=int, default=1, help='PSS samples per run (default: 1)')
    parser.add_argument('--interval', type=float, default=.5, help='seconds between samples')
    parser.add_argument('--settle', type=float, default=2, help='seconds after navigation')
    args = parser.parse_args()
    if args.url:
        examples = [{'name': 'custom', 'url': args.url}]
    for example in examples:
        url = urlsplit(example['url'])
        if url.scheme not in ('http', 'https') or not url.hostname:
            parser.error('each example must have an HTTP or HTTPS URL')
    if not examples or len({e['name'] for e in examples}) != len(examples):
        parser.error('examples must have unique names')
    if args.count < 1 or args.samples < 1 or args.interval <= 0 or args.settle < 0 or args.load_timeout <= 0:
        parser.error('count, samples, interval and load timeout must be positive; settle must be non-negative')
    selected = targets(args)
    check_dependencies(args, selected)
    results = []
    example_width = max(len(example['name']) for example in examples)
    browser_width = max(len(ENGINES[target]) for target in selected)
    for example in examples:
        for iteration in range(args.count):
            # Rotate the first browser to distribute order-dependent effects.
            for offset in range(len(selected)):
                target = selected[(iteration + offset) % len(selected)]
                with Browser(target, args) as browser:
                    start = time.monotonic()
                    browser.call('open', example['url'], timeout=args.load_timeout)
                    deadline = start + args.load_timeout
                    while True:
                        remaining = deadline - time.monotonic()
                        if remaining <= 0:
                            raise RuntimeError(f'{example["name"]} {target}: page load timed out')
                        state = browser.call('eval', 'document.readyState', timeout=remaining).get('result')
                        if state == 'complete':
                            break
                        time.sleep(min(.1, max(0, deadline - time.monotonic())))
                    load_ms = round((time.monotonic() - start) * 1000)
                    time.sleep(args.settle)
                    samples = []
                    for index in range(args.samples):
                        if browser.process.poll() is not None:
                            raise RuntimeError(f'{target} exited during measurement')
                        samples.append(stable_tree_pss(browser.process))
                        if index + 1 < args.samples:
                            time.sleep(args.interval)
                    result = {'example': example['name'], 'url': example['url'], 'target': target,
                              'iteration': iteration + 1, 'browser': browser.version,
                              'load_ms': load_ms, 'pss_kib': samples}
                    results.append(result)
                    count = f'[{iteration + 1}/{args.count}]'
                    print(f'{count:<{2 * len(str(args.count)) + 3}}  {example["name"]:<{example_width}}  '
                          f'{ENGINES[target]:<{browser_width}}  load {load_ms:>6} ms  '
                          f'PSS {statistics.median(samples) / 1024:>8.2f} MiB', flush=True)
    summary = []
    rows = []
    for example in examples:
        for target in selected:
            group = [x for x in results if x['target'] == target and x['example'] == example['name']]
            medians = [statistics.median(x['pss_kib']) for x in group]
            stats = distribution(medians)
            samples = [value for run in group for value in run['pss_kib']]
            load = distribution([run['load_ms'] for run in group])
            summary.append({'example': example['name'], 'url': example['url'], 'target': target,
                            'load_ms': load, 'run_median_pss_kib': stats,
                            'sample_min_pss_kib': min(samples), 'sample_max_pss_kib': max(samples)})
            fmt = lambda value: f'{value / 1024:.2f}'
            quartiles = (f'[{fmt(stats["q1"])}, {fmt(stats["q3"])}]' if 'q1' in stats else '-')
            rows.append([example['name'], ENGINES[target], str(len(group)), f'{load["median"]:g}',
                         fmt(stats['median']), quartiles, fmt(stats['min']), fmt(stats['max']),
                         str(stats['outliers']) if 'outliers' in stats else '-'])
    header = ['Example', 'Browser', 'Runs', 'Load ms', 'PSS median', 'Q1–Q3', 'Min', 'Max', 'Outliers']
    widths = [max(len(row[i]) for row in [header, *rows]) for i in range(len(header))]
    def line(row):
        return '  '.join(v.ljust(widths[i]) if i < 2 else v.rjust(widths[i]) for i, v in enumerate(row))
    print('\nPSS distribution by run; Q1–Q3 and outliers require 5 runs.')
    print(line(header))
    print('  '.join('-' * width for width in widths))
    previous = None
    for row in rows:
        if previous is not None and row[0] != previous:
            print('  '.join('-' * width for width in widths))
        print(line(row))
        previous = row[0]
    print('\nLoad ms: median from navigation request to readyState=complete response.')
    print('PSS: MiB, sampled after load and settling.')
    if args.report:
        Path(args.report).write_text(json.dumps({'examples': examples, 'count': args.count, 'samples': args.samples,
                                                'interval_s': args.interval, 'settle_s': args.settle,
                                                'summary': summary, 'results': results}, indent=2) + '\n')
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, RuntimeError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
