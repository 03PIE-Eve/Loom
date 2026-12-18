"""核对普通 CTest 基线的完整性与四仓制品身份，沿用源码 CI 的 Python 测试入口。"""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import xml.etree.ElementTree as ET

from tools.runtime_baseline import digest, integration, verify


class BaselineTests(unittest.TestCase):
    """预期清单来自独立发现，不能从待核对的 JUnit 推断。"""

    def setUp(self):
        """保留两个不同的用例，验证顺序变化不影响核对。"""
        self.suite = ET.fromstring(
            '<testsuite tests="2" time="0.4" timestamp="2026-12-17T17:00:00">'
            '<testcase name="a" status="run"/><testcase name="b" status="run"/></testsuite>'
        )

    def test_complete(self):
        """保留实际运行清单和计数。"""
        result = verify(self.suite, ["b", "a"], ["a"])
        self.assertEqual(result["tests"], ["a", "b"])
        self.assertEqual(result["passed"], 2)
        self.assertEqual(result["seconds"], 0.4)

    def test_coverage(self):
        """拒绝空组、漏注册、额外或缺失测试以及重复名称。"""
        with self.assertRaises(ValueError):
            verify(ET.Element("testsuite", tests="0"), [], [])
        for names in (["a"], ["a", "b", "c"], ["a", "a", "b"]):
            with self.subTest(names=names), self.assertRaises(ValueError):
                verify(self.suite, names, [])
        with self.assertRaisesRegex(ValueError, "missing"):
            verify(self.suite, ["a", "b"], ["missing"])
        self.suite[1].set("name", "a")
        with self.assertRaises(ValueError):
            verify(self.suite, ["a", "b"], [])

    def test_status(self):
        """用例和汇总都必须通过，跳过时显示 CTest 原因。"""
        for tag in ("failure", "error", "skipped"):
            node = ET.SubElement(self.suite[0], tag, message="disabled")
            reason = "disabled" if tag == "skipped" else "未通过"
            with self.subTest(tag=tag), self.assertRaisesRegex(ValueError, reason):
                verify(self.suite, ["a", "b"], [])
            self.suite[0].remove(node)
        self.suite.set("failures", "1")
        with self.assertRaises(ValueError):
            verify(self.suite, ["a", "b"], [])
        self.suite.set("failures", "0")
        self.suite[1].set("status", "notrun")
        with self.assertRaises(ValueError):
            verify(self.suite, ["a", "b"], [])

    def test_sources(self):
        """按清单复算包摘要，拒绝替换归档、短提交、重复角色及错误宿主。"""
        with TemporaryDirectory() as directory:
            root = Path(directory)
            bundle = root / "app/plugin_workbench/bundles/default-plugins.json"
            bundle.parent.mkdir(parents=True)
            bundle.write_text(json.dumps({"plugins": [{"role": "desktop", "archive": "desktop.pluginpkg"}]}))
            package = root / "packages/desktop.pluginpkg"
            package.parent.mkdir()
            package.write_bytes(b"desktop")
            entry = {"role": "desktop", "commit": "a" * 40, "sha256": digest(package)}
            sources = root / "sources.json"
            record = {"platformCommit": "b" * 64, "workbenchContract": "8", "plugins": [entry]}
            sources.write_text(json.dumps(record))
            self.assertEqual(integration(root, sources, "b" * 64, "8"), record)
            with self.assertRaises(ValueError):
                integration(root, sources, "c" * 64, "8")
            with self.assertRaises(ValueError):
                integration(root, sources, "b" * 64, "9")
            for plugins in ([], [entry, entry], [dict(entry, commit="1234")]):
                sources.write_text(json.dumps(dict(record, plugins=plugins)))
                with self.assertRaises(ValueError):
                    integration(root, sources, "b" * 64, "8")
            sources.write_text(json.dumps(record))
            package.write_bytes(b"changed")
            with self.assertRaises(ValueError):
                integration(root, sources, "b" * 64, "8")
