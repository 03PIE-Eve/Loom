"""执行完整的 Linux Core 检测，核对故障路径的保留量，保存 CTest 原始失败证据。"""

import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PRESET = "core-gcc-sanitize"
REPORT = re.compile(
    r"=+\n==\d+==ERROR: LeakSanitizer: detected memory leaks\n\n"
    r"(.+)\n\nSUMMARY: AddressSanitizer: (\d+) byte\(s\) leaked in (\d+) allocation\(s\)\.",
    re.DOTALL,
)
GROUP = re.compile(r"(Direct|Indirect) leak of (\d+) byte\(s\) in (\d+) object\(s\) allocated from:")


def measure(output, owner):
    """只接受完整的单份泄漏报告，按栈复算汇总并确认约定的控制块确有分配。"""
    match = REPORT.fullmatch(output.strip())
    if not match:
        raise ValueError("缺少完整的 LSan 报告或出现其他输出")
    body, total, count = match.groups()
    size = objects = direct = controls = 0
    for group in body.split("\n\n"):
        header, *frames = group.splitlines()
        allocation = GROUP.fullmatch(header)
        if not allocation or not frames or not all(re.match(r"\s*#\d+ ", frame) for frame in frames):
            raise ValueError("分配栈缺失或混入其他错误")
        kind, amount, number = allocation.groups()
        size += int(amount)
        objects += int(number)
        if kind == "Direct":
            direct += int(number)
        # GCC 的第 0 帧是分配入口。后续构造函数可能再分配对象，只计紧邻入口的控制块。
        if len(frames) > 1 and "_Sp_counted_ptr_inplace<" in frames[1] and f"::{owner}," in frames[1]:
            controls += int(number)
    if (size, objects) != (int(total), int(count)) or not controls:
        raise ValueError(f"汇总与分配栈不符或未见 {owner} 分配")
    return {"owner": owner, "controls": controls, "direct": direct, "objects": objects, "bytes": size}


def verify(suite, names, expected):
    """逐项核对实际执行集合，拒绝跳过、超时、额外失败和已知场景的增减。"""
    cases = suite.findall("testcase")
    discovered = set(names)
    if len(cases) != len(discovered) or len(names) != len(discovered) or {c.get("name") for c in cases} != discovered:
        raise ValueError("CTest 发现的用例与实际执行集合不同")
    if not expected or not expected.keys() <= discovered:
        raise ValueError("缺少待核对的故障用例")
    failures = []
    for case in cases:
        name = case.get("name")
        output = case.findtext("system-out", "")
        status = case.get("status")
        if case.find("skipped") is not None or case.find("error") is not None:
            failures.append(f"{name} 未正常执行")
            continue
        if name not in expected:
            diagnostic = "Sanitizer:" in output or "runtime error:" in output
            if status != "run" or case.find("failure") is not None or diagnostic:
                failures.append(f"{name} 出现计划外失败或内存诊断")
            continue
        failure = case.find("failure")
        if status != "fail" or failure is None or failure.get("message") != "Failed":
            failures.append(f"{name} 未按预期产生退出报告，状态为 {status}")
            continue
        try:
            actual = measure(output, expected[name]["owner"])
        except ValueError as error:
            failures.append(f"{name} {error}")
            continue
        if actual != expected[name]:
            failures.append(f"{name} 预期 {expected[name]}，实测 {actual}")
    if failures:
        raise ValueError("\n".join(failures))


def main():
    """在仓库根目录运行同一预设的发现和测试，保留原始日志供逐栈审查。"""
    folder = ROOT / "build" / PRESET / "Testing" / "Memory"
    folder.mkdir(parents=True, exist_ok=True)
    expected = json.loads((ROOT / "tests/memory/retained.json").read_text(encoding="utf-8"))
    ctest = ["ctest", "--preset", PRESET]
    listing = subprocess.check_output([*ctest, "--show-only=json-v1"], cwd=ROOT)
    names = [item["name"] for item in json.loads(listing)["tests"]]
    report = folder / "ctest.xml"
    report.unlink(missing_ok=True)
    with (folder / "ctest.log").open("wb") as log:
        result = subprocess.run([*ctest, "--output-junit", report], cwd=ROOT, stdout=log, stderr=subprocess.STDOUT)
    print(f"CTest 退出码 {result.returncode}，原始证据保存在 {folder}")
    if result.returncode not in (0, 8) or not report.exists():
        raise ValueError("CTest 执行异常")
    verify(ET.parse(report).getroot(), names, expected)
    print(f"退出时无报告 {len(names) - len(expected)} 项，故障保留与基准相符 {len(expected)} 项")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
