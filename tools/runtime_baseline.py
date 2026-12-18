"""按同一构建的 CTest 发现清单核对 JUnit，记录可复查的单组基线。"""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import xml.etree.ElementTree as ET


def digest(path):
    """逐块读取实际文件，避免将缺失或空制品计入证据。"""
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(chunk)
        if not stream.tell():
            raise ValueError(f"空制品 {path.name}")
    return sha.hexdigest()


def verify(suite, names, required):
    """所有发现项均为必测，额外点名的用例即使漏注册也要报错。"""
    cases = suite.findall("testcase")
    found = set(names)
    actual = [case.get("name") for case in cases]
    if suite.tag != "testsuite" or not found or not all(found) or len(found) != len(names):
        raise ValueError("缺少有效的 CTest 发现集合或名称重复")
    if set(required) - found:
        raise ValueError(f"必测项未入选 {sorted(set(required) - found)}")
    if len(actual) != len(found) or set(actual) != found or int(suite.get("tests", "-1")) != len(actual):
        raise ValueError("JUnit 与发现清单不匹配，检查重复、漏跑或额外用例")
    for case in cases:
        skipped = case.find("skipped")
        if skipped is not None:
            reason = skipped.get("message") or skipped.text or "未说明"
            raise ValueError(f"{case.get('name')} 跳过，原因 {reason}")
        if case.get("status") != "run" or case.find("failure") is not None or case.find("error") is not None:
            raise ValueError(f"{case.get('name')} 未通过，请复核原始 JUnit")
    if any(int(suite.get(key, "0")) for key in ("failures", "errors", "disabled", "skipped")):
        raise ValueError("JUnit 汇总中有失败、错误、禁用或跳过项")
    seconds = float(suite.attrib["time"])
    if not math.isfinite(seconds) or seconds < 0 or not suite.get("timestamp"):
        raise ValueError("缺少有效运行时间")
    return {"timestamp": suite.attrib["timestamp"], "seconds": seconds, "passed": len(actual),
            "skipped": [], "tests": actual}


def integration(source, path, revision, contract):
    """核对 test-platform-sources.ps1 的实际四仓提交及同目录的三份归档。"""
    record = json.loads(path.read_text(encoding="utf-8-sig"))
    bundles = source / "app/plugin_workbench/bundles/default-plugins.json"
    plugins = json.loads(bundles.read_text(encoding="utf-8"))["plugins"]
    archives = {item["role"]: item["archive"] for item in plugins}
    roles = [item["role"] for item in record["plugins"]]
    if record["platformCommit"] != revision or record["workbenchContract"] != contract:
        raise ValueError("联调提交或工作台契约不符")
    if not roles or sorted(roles) != sorted(archives):
        raise ValueError("联调平台提交或预装角色不符")
    verified = []
    for item in record["plugins"]:
        archive = path.parent / "packages" / archives[item["role"]]
        if not re.fullmatch(r"(?:[a-f0-9]{40}|[a-f0-9]{64})", item["commit"]) or digest(archive) != item["sha256"]:
            raise ValueError(f"{archive.name} 提交或包摘要不符")
        verified.append({key: item[key] for key in ("role", "commit", "sha256")})
    return {"platformCommit": revision, "workbenchContract": contract, "plugins": verified}


def source_versions(source):
    """用同一份 CMake 声明核对构建与离线证据的版本。"""
    declarations = (source / "CMakeLists.txt").read_text(encoding="utf-8")
    return dict(re.findall(r"^set\(PLUGIN_RUNTIME_(SDK_VERSION|BUNDLE_CONTRACT) ([0-9.]+)\)", declarations, re.M))


def identify_build(source, preset):
    """从构建目录还原编译器和配置，拒绝把其他工作树的缓存当作本次构建。"""
    build = source / "build" / preset
    path = build / "CMakeCache.txt"
    cache = dict(re.findall(r"^(\w+):\w+=(.*)$", path.read_text(encoding="utf-8"), re.M))
    if Path(cache["CMAKE_HOME_DIRECTORY"]).resolve() != source:
        raise ValueError("CMake 缓存的源码目录不匹配")
    version = ".".join(cache[f"CMAKE_CACHE_{part}_VERSION"] for part in ("MAJOR", "MINOR", "PATCH"))
    versions = source_versions(source)
    result = {"cmake": version, "generator": cache["CMAKE_GENERATOR"],
              "configuration": cache["CMAKE_BUILD_TYPE"], "product": cache["CMAKE_PROJECT_VERSION"],
              "sdk": versions["SDK_VERSION"], "workbenchContract": versions["BUNDLE_CONTRACT"],
              "cacheSha256": digest(path)}
    for lang in ("C", "CXX"):
        info = build / "CMakeFiles" / version / f"CMake{lang}Compiler.cmake"
        fields = dict(re.findall(r'^set\((\w+) "([^"]*)"\)', info.read_text(encoding="utf-8"), re.M))
        key = f"CMAKE_{lang}_COMPILER"
        compiler = Path(fields[key])
        result[lang] = {"id": fields[key + "_ID"], "version": fields[key + "_VERSION"],
                        "name": compiler.name, "sha256": digest(compiler)}
    return result, cache["CMAKE_CTEST_COMMAND"]


def machine():
    """保留操作系统和机器规格，省略主机名及用户目录。"""
    result = {"os": platform.system(), "release": platform.release(), "arch": platform.machine(),
              "logicalCpus": os.cpu_count(), "cpu": platform.processor()}
    if sys.platform.startswith("linux"):
        cpu = Path("/proc/cpuinfo").read_text(encoding="utf-8")
        model = re.search(r"^model name\s*:\s*(.*)$", cpu, re.M)
        if model:
            result["cpu"] = model.group(1)
        result["memoryBytes"] = os.sysconf("SC_PHYS_PAGES") * os.sysconf("SC_PAGE_SIZE")
    return result


def collect(args):
    """从现有 JUnit 导入一组普通 CTest 结果，内存故障报告另由专用工具审核。"""
    source = args.source.resolve()
    build, ctest = identify_build(source, args.preset)
    filters = []
    if args.regex:
        filters.extend(["-R", args.regex])
    if args.label:
        filters.extend(["-L", args.label])
    cmd = [ctest, "--preset", args.preset, *filters, "--show-only=json-v1"]
    tests = json.loads(subprocess.check_output(cmd, cwd=source))["tests"]
    xml = args.junit.read_bytes()
    run = verify(ET.fromstring(xml), [test["name"] for test in tests], args.require)
    executables = {}
    for test in tests:
        if not test.get("command"):
            raise ValueError(f"{test['name']} 无可用测试程序")
        binary = Path(test["command"][0])
        if binary not in executables:
            executables[binary] = digest(binary)
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=source, text=True).strip()
    dirty = subprocess.check_output(["git", "status", "--porcelain"], cwd=source)
    report = {
        "taskId": "M0-02", "revision": revision, "dirty": bool(dirty), "machine": machine(),
        "toolchain": build, "preset": args.preset, "filters": filters, "required": args.require,
        "junit": {"name": args.junit.name, "sha256": hashlib.sha256(xml).hexdigest()}, "run": run,
        "executables": [{"name": item.name, "sha256": sha} for item, sha in executables.items()],
        "artifacts": [{"name": file.name, "sha256": digest(file)} for file in args.artifact],
        "review": "pending",
    }
    if args.sources:
        if args.junit.resolve() != args.sources.resolve().with_name("platform.xml"):
            raise ValueError("四仓联调要求同一次运行的 platform.xml")
        report["integration"] = integration(source, args.sources, revision, build["workbenchContract"])
    return report


def main():
    """每次使用独立报告路径，保留原始输入及上次结果。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--preset", required=True)
    parser.add_argument("--junit", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=Path("baseline.json"))
    parser.add_argument("-R", "--regex")
    parser.add_argument("-L", "--label")
    parser.add_argument("--require", action="append", default=[], help="额外确认必须发现并通过的测试名")
    parser.add_argument("--artifact", action="append", type=Path, default=[], help="本次使用的其他制品")
    parser.add_argument("--sources", type=Path, help="四仓联调生成的 sources.json")
    args = parser.parse_args()
    try:
        report = collect(args)
        with args.output.open("x", encoding="utf-8") as target:
            json.dump(report, target, indent=2, ensure_ascii=False)
            target.write("\n")
        print(f"{args.preset} 通过 {report['run']['passed']} 项，报告 {args.output}")
    except (OSError, ValueError, KeyError, TypeError, ET.ParseError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    # Windows CI 重定向日志时可能沿用本地代码页，中文结果和路径统一按 UTF-8 输出。
    if not sys.stdout.isatty():
        sys.stdout.reconfigure(encoding="utf-8")
    main()
