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
SOURCE = re.compile(r"/((?:src|sdk|tests|examples)/[^:\s]+:\d+)")
RESOURCES = ("instances", "children", "bindings", "leases", "listeners", "dispatches", "calls", "pending", "queued")
COLUMNS = ("scenario", "round", "closed", *RESOURCES, "started", "cleaned", "received", "asan_bytes")


def measure(output, owner):
    """只接受完整的单份泄漏报告，按栈复算汇总并确认约定的控制块确有分配。"""
    match = REPORT.fullmatch(output.strip())
    if not match:
        raise ValueError("缺少完整的 LSan 报告或出现其他输出")
    body, total, count = match.groups()
    stacks = []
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
        control = len(frames) > 1 and "_Sp_counted_ptr_inplace<" in frames[1] and f"::{owner}," in frames[1]
        if control:
            controls += int(number)
        # 保留原始报告中从 1 开始的栈号。模板或系统帧缺少项目路径时回查原栈。
        locations = [site for site in SOURCE.findall("\n".join(frames))
                     if (ROOT / site.rsplit(":", 1)[0]).is_file()]
        stacks.append(dict(group=len(stacks) + 1, kind=kind, objects=int(number), bytes=int(amount),
                           control=control, origin=next(iter(locations), None),
                           test=next((site for site in locations if site.startswith(("tests/", "examples/"))), None)))
    if (size, objects) != (int(total), int(count)) or not controls:
        raise ValueError(f"汇总与分配栈不符或未见 {owner} 分配")
    return {"owner": owner, "controls": controls, "direct": direct, "objects": objects, "bytes": size}, stacks


def verify(suite, names, expected):
    """逐项核对实际执行集合，拒绝跳过、超时、额外失败和已知场景的增减。"""
    cases = suite.findall("testcase")
    discovered = set(names)
    if len(cases) != len(discovered) or len(names) != len(discovered) or {c.get("name") for c in cases} != discovered:
        raise ValueError("CTest 发现的用例与实际执行集合不同")
    if not expected or not expected.keys() <= discovered:
        raise ValueError("缺少待核对的故障用例")
    failures = []
    audit = {}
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
            actual, stacks = measure(output, expected[name]["owner"])
        except ValueError as error:
            failures.append(f"{name} {error}")
            continue
        if actual != expected[name]:
            failures.append(f"{name} 预期 {expected[name]}，实测 {actual}")
        audit[name] = dict(expected=expected[name], measured=actual, stacks=stacks)
    if failures:
        raise ValueError("\n".join(failures))
    return audit


def curves(suite):
    """拒绝缺场景、缺采样、未插桩、关闭后资源不归零和 CTest 输出截断。"""
    rows = [",".join(COLUMNS)]
    for scenario in ("update", "inject", "stop"):
        name = f"memory.{scenario}"
        matches = suite.findall(f"testcase[@name='{name}']")
        if len(matches) != 1:
            raise ValueError(f"{name} 必须恰好执行一次")
        lines = matches[0].findtext("system-out", "").strip().splitlines()
        if len(lines) != 101:
            raise ValueError(f"{name} 缺少每百轮或最终关闭读数")
        for index, line in enumerate(lines, 1):
            fields = line.split(",")
            if (len(fields) != len(COLUMNS) or fields[0] != scenario
                    or not all(field.isdecimal() for field in fields[1:])):
                raise ValueError(f"{name} 第 {index} 条采样格式错误或缺少 ASan 读数")
            row = dict(zip(COLUMNS[1:], map(int, fields[1:])))
            if (row["round"] != min(index, 100) * 100 or row["closed"] != int(index == 101)
                    or row["received"] != row["round"] or not row["asan_bytes"]):
                raise ValueError(f"{name} 第 {index} 条采样轮次或运行计数错误")
            if row["closed"] and (any(row[key] for key in RESOURCES) or row["started"] != row["cleaned"]):
                raise ValueError(f"{name} 关闭后仍有资源或回执")
            rows.append(line)
    return "\n".join(rows) + "\n"


def main():
    """在仓库根目录运行同一预设的发现和测试，保留原始日志供逐栈审查。"""
    folder = ROOT / "build" / PRESET / "Testing" / "Memory"
    folder.mkdir(parents=True, exist_ok=True)
    report = folder / "ctest.xml"
    ledger = folder / "retained-audit.json"
    resources = folder / "resources.csv"
    for path in (report, ledger, resources):
        path.unlink(missing_ok=True)
    expected = json.loads((ROOT / "tests/memory/retained.json").read_text(encoding="utf-8"))
    ctest = ["ctest", "--preset", PRESET]
    listing = subprocess.check_output([*ctest, "--show-only=json-v1"], cwd=ROOT)
    names = [item["name"] for item in json.loads(listing)["tests"]]
    with (folder / "ctest.log").open("wb") as log:
        result = subprocess.run([*ctest, "--test-output-size-passed", "65536", "--output-junit", report],
                                cwd=ROOT, stdout=log, stderr=subprocess.STDOUT)
    print(f"CTest 退出码 {result.returncode}，原始证据保存在 {folder}")
    if result.returncode not in (0, 8) or not report.exists():
        raise ValueError("CTest 执行异常")
    suite = ET.parse(report).getroot()
    audit = verify(suite, names, expected)
    ledger.write_text(json.dumps(audit, sort_keys=True, indent=2), encoding="utf-8")
    resources.write_text(curves(suite), encoding="utf-8")
    print(f"退出时无报告 {len(names) - len(expected)} 项，故障保留与基准相符 {len(expected)} 项")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
