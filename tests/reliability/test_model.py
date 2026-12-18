"""故意提供破损回执，保证进程或轨迹失败不会计为成功。"""
import subprocess
import unittest
from unittest.mock import patch

from tools.check_lifecycle_model import attempt, compare, generate, reduce_case


class ModelTests(unittest.TestCase):
    """验证种子、进程失败分类、重放和反例缩减。"""

    def test_seeds(self):
        corpus = [generate(i, 1000) for i in range(1, 101)]
        self.assertEqual(len(set(corpus)), 100)
        self.assertEqual(corpus[0][:200], generate(1, 200))
        for sequence in corpus:
            self.assertEqual(len(sequence), 1000)
            self.assertEqual(set(sequence), set("miIpPwWufrs"))

    def test_reduce(self):
        result = reduce_case("mipfrwPWrfsm", lambda s: "fr" in s)
        self.assertEqual(result, "fr")
        self.assertEqual(reduce_case("mipf", lambda s: True, budget=0), "mipf")

    @patch("tools.check_lifecycle_model.subprocess.Popen")
    def test_exit(self, popen):
        process = popen.return_value.__enter__.return_value
        for code, error, expected in [
            (-11, b"", "exit=-11"),
            (1, b"check=advanced.hasValue()", "check=advanced.hasValue()"),
            (0, b"", "incomplete"),
        ]:
            process.returncode = code
            process.communicate.return_value = b"1 m", error
            self.assertEqual(attempt("model", "m", 1)[0], expected)

    @patch("tools.check_lifecycle_model.subprocess.Popen", side_effect=PermissionError(13, "blocked"))
    def test_launch(self, _):
        self.assertEqual(compare("model", "m", 1)[0], "launch=13")

    @patch("tools.check_lifecycle_model.subprocess.Popen")
    def test_timeout(self, popen):
        process = popen.return_value.__enter__.return_value
        process.communicate.side_effect = [subprocess.TimeoutExpired("model", 1), (b"1 m", b"")]
        self.assertEqual(attempt("model", "m", 1)[0], "timeout")
        process.kill.assert_called_once()

    @patch("tools.check_lifecycle_model.attempt")
    def test_replay(self, run):
        first = ("", 3, b"state=0", b"")
        run.side_effect = [first, ("", 4, b"state=1", b"")]
        self.assertEqual(compare("model", "m", 1)[0], "replay mismatch")
        run.side_effect = [first, ("", 4, b"state=0", b"")]
        self.assertFalse(compare("model", "m", 1)[0])
