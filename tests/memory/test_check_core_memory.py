"""用最小 CTest 结果检查故障保留规则，不依赖运行器上恰好存在某个泄漏。"""

import unittest
import xml.etree.ElementTree as ET

from tools.check_core_memory import verify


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
        verify(self.suite, ["normal", "fault"], EXPECTED)

    def test_complete(self):
        """嵌套分配栈中的相同符号不重复统计为控制块。"""
        self.audit()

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
