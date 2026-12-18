"""用固定的进程输出验证工作量检查、校准门槛和跨版本结论，不采集真实时钟。"""

import csv
import io
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import calibrate


def probe(value, mode=None):
    """构造一轮探针输出，仅改变第一个工况的耗时。"""
    out = io.StringIO()
    writer = csv.writer(out)
    if mode:
        writer.writerow(["shape", *calibrate.FEATURE_COUNTERS, "elapsed_ns"])
        for row in calibrate.FEATURES[mode]:
            writer.writerow([*row, value])
    else:
        writer.writerow(["round", "shape", *calibrate.COUNTERS[:-1], "mount_ns", "start_ns",
                         "calls", "calls_ns", "close_ns"])
        for row in calibrate.BASELINE:
            writer.writerow([1, *row[:-1], value if row[1] == 1 else 1, 1, row[-1], int(row[-1] != 0), 1])
    return out.getvalue()


class Comparison(unittest.TestCase):
    """模拟单核和探针静态摘要，验证采样顺序及失败后的输出。"""

    def setUp(self):
        """独立目录避免误用上一轮的报告。"""
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.left = self.folder / "left"
        self.right = self.folder / "right"
        self.left.write_text("base")
        self.right.write_text("candidate")
        self.output = self.folder / "out"
        self.enterContext(patch.object(calibrate.os, "sched_getaffinity", return_value={2}, create=True))
        self.enterContext(patch.object(calibrate, "machine", return_value={}))
        self.measure = self.enterContext(patch.object(calibrate.subprocess, "check_output"))

    def test_limits(self):
        """恰好 15% 或恰好 0.1 ms 都不触发。"""
        self.assertFalse(calibrate.exceeded(1000000, 1150000))
        self.assertFalse(calibrate.exceeded(100, 100100))
        self.assertTrue(calibrate.exceeded(1000000, 1150001))
        self.assertTrue(calibrate.exceeded(100, 100101))

    def test_workload(self):
        """只比较三轮计数，不能产生正式分位数。"""
        self.measure.side_effect = [probe(1), probe(2000000)] * 3 + [probe(1, "off"), probe(1, "on")] * 3
        calibrate.run(self.left, self.right, self.output, workload=True, features=self.right)
        for name, rows in (("baseline", 96), ("features", 24)):
            folder = self.output / name
            self.assertEqual(len((folder / "data.csv").read_text().splitlines()), rows + 1)
            self.assertFalse((folder / "comparison.csv").exists())

    def test_damaged_probe(self):
        """无论损坏发生在预热、正式测量还是对照侧，都不能忽略。"""
        damaged = probe(1).replace("4096,12288,24576", "4096,12288,24575")
        for raw, mode in [("", ""), (damaged, ""), (probe(1, "off"), "on")]:
            self.measure.return_value = raw
            with self.assertRaises(ValueError):
                calibrate.read_probe(self.left, mode)

    def test_subscription_cost(self):
        """订阅增量独立成表，不能按跨版本退化拒绝。"""
        self.measure.side_effect = [probe(1)] * 660 + [probe(1, "off"), probe(2000000, "on")] * 165
        calibrate.run(self.left, self.right, self.output, compare=True, features=self.right)
        with (self.output / "features/comparison.csv").open() as file:
            self.assertEqual(sum(row["exceeded"] == "True" for row in csv.DictReader(file)), 12)

    def test_noise_blocks_candidate(self):
        """同程序不稳时，候选路径绝不能执行。"""
        self.measure.side_effect = [probe(1000000), probe(1150001)] * 165
        with self.assertRaisesRegex(SystemExit, "校准"):
            calibrate.run(self.left, self.right, self.output, compare=True)
        self.assertTrue((self.output / "calibration/comparison.csv").is_file())
        self.assertFalse((self.output / "baseline").exists())
        self.assertTrue(all(call.args[0] == [self.left] for call in self.measure.call_args_list))

    def test_two_group_rule(self):
        """首组超限应继续复测，同一指标至少两组超限才阻止比较通过。"""
        normal, slow = probe(1000000), probe(1150001)
        for hits in (1, 2):
            self.measure.side_effect = ([normal] * 330 + [normal, slow] * (55 * hits)
                                        + [normal] * (110 * (3 - hits)))
            out = self.output / str(hits)
            if hits == 1:
                calibrate.run(self.left, self.right, out, compare=True)
            else:
                with self.assertRaisesRegex(SystemExit, "1 项 P95"):
                    calibrate.run(self.left, self.right, out, compare=True)
            with (out / "baseline/comparison.csv").open() as file:
                self.assertEqual(sum(row["exceeded"] == "True" for row in csv.DictReader(file)), hits)


if __name__ == "__main__":
    unittest.main()
