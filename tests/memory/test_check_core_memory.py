"""用最小 CTest 结果检查故障保留规则，不依赖运行器上恰好存在某个泄漏。"""

import unittest
import xml.etree.ElementTree as ET

from tools.check_core_memory import curves, verify


REPORT = """=================================================================
==123==ERROR: LeakSanitizer: detected memory leaks

Direct leak of 64 byte(s) in 1 object(s) allocated from:
    #0 0x1 in operator new
    #1 0x2 in std::_Sp_counted_ptr_inplace<plugin_runtime::SessionControl, std::allocator<void>>

Indirect leak of 32 byte(s) in 2 object(s) allocated from:
    #0 0x1 in operator new
    #1 0x3 in std::allocator
    #2 0x4 in std::_Sp_counted_ptr_inplace<plugin_runtime::SessionControl, std::allocator<void>>

SUMMARY: AddressSanitizer: 96 byte(s) leaked in 3 allocation(s).
"""
EXPECTED = {"fault": {"owner": "SessionControl", "controls": 1, "direct": 1, "objects": 3, "bytes": 96}}


class MemoryAuditTests(unittest.TestCase):
    """正常路径必须干净，故障路径仍须检查所有分配和退出原因。"""

    def setUp(self):
        """构造正常退出与已核查故障各一项。"""
        self.suite = ET.Element("testsuite")
        self.clean = ET.SubElement(self.suite, "testcase", name="normal", status="run")
        self.fault = ET.SubElement(self.suite, "testcase", name="fault", status="fail")
        ET.SubElement(self.fault, "failure", message="Failed")
        self.output = ET.SubElement(self.fault, "system-out")
        self.output.text = REPORT

    def audit(self):
        """使用固定发现集合，避免待检结果自行决定预期覆盖范围。"""
        return verify(self.suite, ["normal", "fault"], EXPECTED)

    def test_complete(self):
        """嵌套分配栈中的相同符号不重复统计为控制块。"""
        self.output.text = REPORT.replace("operator new\n", "operator new ../../src/libsanitizer/asan/asan.cpp:95\n")
        self.output.text = self.output.text.replace("std::allocator\n", "std::allocator /work/src/core/instance.cpp:13\n")
        entry = self.audit()["fault"]
        self.assertEqual(entry["expected"], entry["measured"])
        first, second = entry["stacks"]
        self.assertEqual((first["group"], first["kind"], first["control"]), (1, "Direct", True))
        self.assertEqual((second["group"], second["control"], second["origin"]), (2, False, "src/core/instance.cpp:13"))

    def test_changed_fault(self):
        """核对直接泄漏、总量、实际所有者、输出截断及断言或其他诊断。"""
        for output in (
            REPORT.replace("Direct leak", "Indirect leak"),
            REPORT.replace("32 byte", "33 byte").replace("96 byte", "97 byte"),
            REPORT.replace("SessionControl", "OtherControl"),
            REPORT.replace("3 allocation", "4 allocation"),
            REPORT.split("SUMMARY")[0],
            "check failed at line 38\n" + REPORT,
            REPORT + "runtime error: invalid load",
            REPORT + REPORT,
        ):
            with self.subTest(output=output), self.assertRaises(ValueError):
                self.output.text = output
                self.audit()

    def test_unexpected_diagnostic(self):
        """正常进程出现诊断时即使退出码为零也拒绝。"""
        ET.SubElement(self.clean, "system-out").text = REPORT
        with self.assertRaises(ValueError):
            self.audit()

    def test_unconfirmed_fault(self):
        """已知用例的意外通过或超时均须重新核查。"""
        self.fault.remove(self.fault.find("failure"))
        self.fault.set("status", "run")
        self.output.text = ""
        with self.assertRaises(ValueError):
            self.audit()
        self.fault.set("status", "fail")
        self.output.text = REPORT
        ET.SubElement(self.fault, "failure", message="Timeout")
        with self.assertRaises(ValueError):
            self.audit()

    def test_skipped(self):
        """普通测试跳过时也需要报错。"""
        ET.SubElement(self.clean, "skipped")
        with self.assertRaises(ValueError):
            self.audit()

    def test_incomplete_suite(self):
        """缺少或重复正常用例也不能获得完整回归结论。"""
        self.suite.remove(self.clean)
        with self.assertRaises(ValueError):
            self.audit()
        self.suite.append(self.fault)
        with self.assertRaises(ValueError):
            self.audit()


class ResourceCurveTests(unittest.TestCase):
    """验证三组进程的采样覆盖，以及最终关闭与运行中的正常保留是否能正确区分。"""

    def setUp(self):
        """每百轮一行，最终另有一次完全关闭后的读数。"""
        self.suite = ET.Element("testsuite")
        for mode in ("update", "inject", "stop"):
            case = ET.SubElement(self.suite, "testcase", name=f"memory.{mode}", status="run")
            rows = []
            for step in range(100, 10001, 100):
                live = int(mode == "update")
                root = int(mode != "stop")
                rows.append(f"{mode},{step},0,{root},0,{1+live},{live},{live},0,0,0,0,{step+live},{step},{step},65536")
            count = 10000 + live
            rows.append(f"{mode},10000,1,0,0,0,0,0,0,0,0,0,{count},{count},10000,65000")
            self.output = ET.SubElement(case, "system-out")
            self.output.text = "\n".join(rows)

    def test_complete(self):
        """每个场景保留原始轮次顺序。"""
        self.assertEqual(len(curves(self.suite).splitlines()), 304)

    def test_invalid(self):
        """拒绝截断、错序、缺少分配器数据、关闭后监听残留或整组漏跑。"""
        source = self.output.text
        for invalid in (source[:-100], source.replace("stop,100,", "stop,200,"),
                        source.replace("65536", "-"), source.replace("1,0,0,0,0,0,0,0,0,0,", "1,0,0,0,0,1,0,0,0,0,")):
            self.output.text = invalid
            with self.assertRaises(ValueError):
                curves(self.suite)
        self.output.text = source
        self.suite.remove(self.suite[0])
        with self.assertRaises(ValueError):
            curves(self.suite)
