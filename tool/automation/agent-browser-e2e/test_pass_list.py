import tempfile
import unittest
from pathlib import Path

from run_native_e2e import read_pass_list, selected_tests, write_pass_list


class PassListTest(unittest.TestCase):
    def test_full_results_become_the_next_per_target_selection(self):
        names = ['a', 'b', 'c', 'd']
        results = [{'target': 'lwe', 'lwe_launches': [{'browser': 'Starfish/1.0'}],
                    'tests': {'a': 'ok', 'b': 'FAILED', 'c': 'timeout', 'd': 'ignored'}}]
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'pass-list.json'
            write_pass_list(path, 'revision', {'chrome': ['b']}, results)
            passes = read_pass_list(path, 'revision', full=False)
            self.assertEqual(selected_tests(names, ('lwe', 'chrome'), passes, full=False),
                             {'lwe': ['a'], 'chrome': ['b']})
            self.assertEqual(selected_tests(names, ('lwe',), passes, full=True), {'lwe': names})

    def test_missing_or_stale_baseline_requires_full_run(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'pass-list.json'
            with self.assertRaisesRegex(RuntimeError, 'Run with --full first'):
                read_pass_list(path, 'current', full=False)
            path.write_text('{"revision":"old","targets":{"lwe":["a"]}}', encoding='utf-8')
            with self.assertRaisesRegex(RuntimeError, 'another agent-browser revision'):
                read_pass_list(path, 'current', full=False)
            self.assertEqual(read_pass_list(path, 'current', full=True), {})


if __name__ == '__main__':
    unittest.main()
