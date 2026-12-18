"""回执解析负例，不依赖 Windows 业务制品。"""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
from check_integration import capacity, workbench


class ReceiptTests(unittest.TestCase):
    def test_capacity(self):
        rows = [
            "MK-A08 cycle-1 pid=14 version=1 generations=1 retired=0 failed=0 instances=0",
            "MK-A08 cycle-1000 pid=14 version=1 generations=1 retired=0 failed=0 instances=0",
            "MK-A08 overflow module.catalog",
            "MK-A08 limit pid=14 version=63 generations=64 retired=62 failed=1 instances=1",
            "MK-A08 closed pid=14 version=63 generations=64 retired=62 failed=1 instances=0",
        ]
        log = "\n".join(rows)
        self.assertEqual(capacity(log), 14)
        for changed in (log[:-1], log.replace("pid=14", "pid=21", 1), log.replace("retired=62", "retired=63", 1),
                        log + "\n" + rows[-1], "\n".join(reversed(rows))):
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                capacity(changed)

    def test_live_update(self):
        first = "M3-06 live pid=4 document=8/1 activations=11111232 edits=4 exportBytes=16 version=2.0.0"
        reopened = "M3-06 reopened pid=9 provider=123 version=2.0.0"
        logs = {"host.live_update": first + "\n" + reopened,
                "platform.desktop_lifecycle": "M3-06 roles pid=1 cycles=100 worker=5/1 activations=1 revision=6"}
        self.assertEqual(workbench(logs)["document"], "8/1")
        for key, before, after in (("host.live_update", "pid=9", "pid=4"), ("host.live_update", "232", "233"),
                                   ("host.live_update", "Bytes=16", "Bytes=0"),
                                   ("platform.desktop_lifecycle", "cycles=100", "cycles=99")):
            with self.subTest(before=before), self.assertRaises(ValueError):
                workbench({**logs, key: logs[key].replace(before, after)})
        with self.assertRaises(ValueError):
            workbench({**logs, "host.live_update": reopened + "\n" + first})
