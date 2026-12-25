"""Exercise the size check against real Git blobs, not working-tree contents."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CHECK = Path(__file__).resolve().parents[1] / 'check_qqnt_size.py'


class SizeCheckTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.git('init', '-q', '-b', 'main')
        self.git('config', 'user.name', 'Fixture')
        self.git('config', 'user.email', 'fixture@example.invalid')
        self.write('qqnt/src/large.cpp', 800)
        self.write('qqnt/src/edge.hpp', 600)
        self.commit()
        self.git('switch', '-q', '-c', 'topic')

    def git(self, *args):
        subprocess.run(['git', *args], cwd=self.root, check=True)

    def write(self, name, lines):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b'\n' * (lines - 1) + b'// no trailing newline')

    def commit(self):
        self.git('add', '.')
        self.git('-c', 'commit.gpgSign=false', 'commit', '-qm', 'fixture')

    def check(self, expected, message):
        result = subprocess.run([sys.executable, str(CHECK), 'main', 'topic'],
                                cwd=self.root, capture_output=True, text=True)
        self.assertEqual(result.returncode, expected, result.stderr + result.stdout)
        self.assertIn(message, result.stdout)

    def test_limit_review_and_shrinking_legacy_file(self):
        self.write('qqnt/tools/new file.cppm', 600)
        self.write('qqnt/src/large.cpp', 750)
        self.write('other/ignored.cpp', 900)
        self.commit()
        self.check(0, 'REVIEW')
        self.check(0, 'Checked 2 changed C++ files; 0 over budget')

    def test_new_file_and_growth_across_both_limits(self):
        self.write('qqnt/tests/test_new.cpp', 601)
        self.write('qqnt/src/edge.hpp', 601)
        self.write('qqnt/src/large.cpp', 801)
        self.commit()
        self.write('qqnt/src/large.cpp', 10)
        self.check(1, '3 over budget')

    def test_rename_does_not_transfer_legacy_allowance(self):
        self.git('mv', 'qqnt/src/large.cpp', 'qqnt/src/renamed.cpp')
        self.commit()
        self.check(1, '0 -> 800')

    def test_compare_with_merge_base_not_updated_main(self):
        self.write('qqnt/src/large.cpp', 790)
        self.commit()
        self.git('switch', '-q', 'main')
        self.write('qqnt/src/large.cpp', 700)
        self.commit()
        self.check(0, '800 -> 790')


if __name__ == '__main__':
    unittest.main()
