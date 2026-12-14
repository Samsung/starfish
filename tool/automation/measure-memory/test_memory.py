import errno
import unittest
from unittest.mock import Mock, patch

import memory


class StableSampleTest(unittest.TestCase):
    def test_retries_incomplete_sample(self):
        process = Mock(pid=123)
        process.poll.return_value = None
        with patch.object(memory, 'tree_pss', side_effect=[
            OSError(errno.ESRCH, 'process vanished'), 1234,
        ]) as sample, patch.object(memory.time, 'sleep'):
            self.assertEqual(memory.stable_tree_pss(process), 1234)
            self.assertEqual(sample.call_count, 2)

    def test_browser_exit_fails_instead_of_returning_partial_data(self):
        process = Mock(pid=123)
        process.poll.side_effect = [None, 1]
        with patch.object(memory, 'tree_pss', side_effect=FileNotFoundError(errno.ENOENT, 'gone')):
            with self.assertRaisesRegex(RuntimeError, 'browser exited'):
                memory.stable_tree_pss(process)


if __name__ == '__main__':
    unittest.main()
