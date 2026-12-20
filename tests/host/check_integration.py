"""核对同轮安装 SDK、四仓来源、真实工作台回执和完整驻留容量记录。"""

import argparse
import json
from pathlib import Path
import re
import sys
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from runtime_baseline import digest, integration, verify


def one(pattern, text):
    """拒绝缺失、截断和同一窗口重复出现的回执。"""
    matches = re.findall(pattern, text)
    if len(matches) != 1:
        raise ValueError(f"预期唯一记录 {pattern}，实际 {len(matches)} 条")
    return matches[0]


def capacity(log):
    """同一进程须完成同镜像循环、拒绝超额装载和关闭后清零实例。"""
    phases = re.findall(r"MK-A08 (cycle-1|cycle-1000|overflow|limit|closed) ", log)
    if phases != ["cycle-1", "cycle-1000", "overflow", "limit", "closed"]:
        raise ValueError("驻留容量回执不完整或顺序异常")
    pids = set()
    for phase, counts in (
        ("cycle-1", "version=1 generations=1 retired=0 failed=0 instances=0"),
        ("cycle-1000", "version=1 generations=1 retired=0 failed=0 instances=0"),
        ("limit", "version=63 generations=64 retired=62 failed=1 instances=1"),
        ("closed", "version=63 generations=64 retired=62 failed=1 instances=0"),
    ):
        pids.add(one(rf"MK-A08 {phase} pid=([1-9]\d*) {counts}\b", log))
    one(r"MK-A08 overflow module\.catalog\b", log)
    if len(pids) != 1:
        raise ValueError("同镜像循环与槽位边界必须在同一进程验证")
    return int(pids.pop())


def workbench(logs):
    """核对业务包实际激活顺序、导出和重开，以及后台实例跨越 100 轮角色重挂。"""
    live = logs["host.live_update"]
    writer, document = one(r"M3-06 live pid=([1-9]\d*) document=(\d+/\d+) activations=11111232 "
                           r"edits=4 exportBytes=16 version=2\.0\.0\b", live)
    reader = one(r"M3-06 reopened pid=([1-9]\d*) provider=\d+ version=2\.0\.0\b", live)
    if live.index("M3-06 live ") >= live.index("M3-06 reopened "):
        raise ValueError("重开进程的记录先于首次激活")
    if writer == reader:
        raise ValueError("冷重开的 PID 与首轮相同")
    desktop, worker = one(r"M3-06 roles pid=([1-9]\d*) cycles=100 worker=(\d+/\d+) activations=1 revision=\d+",
                          logs["platform.desktop_lifecycle"])
    return {"writerPid": int(writer), "readerPid": int(reader), "document": document,
            "desktopPid": int(desktop), "worker": worker}


def check(args):
    """按候选提交和实际 SDK 契约核对归档，并拒绝重复、缺失、失败或跳过的用例。"""
    with zipfile.ZipFile(args.sdk) as archive:
        contract = archive.read("lib/cmake/PluginRuntime/WorkbenchHostReleaseContract.cmake").decode()
    version = one(r'set\(WorkbenchHost_BUNDLE_CONTRACT "([1-9]\d*)"\)', contract)
    result = integration(ROOT, args.sources, args.commit, version)
    if {item["role"]: item["commit"] for item in result["plugins"]} != args.plugins:
        raise ValueError("角色提交与候选清单不一致")
    result["sdkSha256"] = digest(args.sdk)
    result["junit"] = {}
    reports = {
        "desktop": ["p3.workbench_history", "p3.overview_appFolders", "p3.overview_folderReadback",
                    "p3.workbench_extension_catalog", "p3.workbench_folder_updates",
                    "p3.workbench_folder_lifecycle", "p3.workbench_folder_lifecycle_hidpi"],
        "workspace-extensions": ["extensions.workspace_online", "extensions.linked_install",
                                 "extensions.single_lifecycle", "extensions.offline_catalog"],
        "runtime-logs": ["logging.l5_retention"],
        "platform": ["host.live_update", "platform.host_workspace", "platform.host_suite", "platform.desktop_lifecycle"],
        "capacity": ["mk_a.qt_capacity"],
    }
    for name, required in reports.items():
        path = args.capacity if name == "capacity" else args.sources.with_name(name + ".xml")
        suite = ET.parse(path).getroot()
        names = [case.get("name") for case in suite.findall("testcase")]
        verified = verify(suite, names, required)
        result["junit"][name] = {"passed": verified["passed"], "sha256": digest(path)}
        logs = {case.get("name"): case.findtext("system-out", "") for case in suite.findall("testcase")}
        if name == "capacity":
            result["capacityPid"] = capacity(logs["mk_a.qt_capacity"])
        if name == "platform":
            result["workbench"] = workbench(logs)
    return result


def main():
    """为同轮联调目录生成可随原始 XML 和角色包一起归档的核验结果。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sources", type=Path, required=True, help="联调目录的 sources.json")
    parser.add_argument("--capacity", type=Path, required=True, help="未截断的 sdk-capacity.xml")
    parser.add_argument("--sdk", type=Path, required=True, help="本轮构建的 SDK ZIP")
    parser.add_argument("--commit", required=True, help="Loom 完整提交")
    parser.add_argument("--plugins", type=json.loads, required=True, help="角色与提交的 JSON 映射")
    args = parser.parse_args()
    report = args.sources.with_name("integration.json")
    report.write_text(json.dumps(check(args), indent=2) + "\n", encoding="utf-8")
    print(report)


if __name__ == "__main__":
    main()
