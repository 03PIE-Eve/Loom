"""复核 M3-09 候选清单。输出待签核项，禁止据此自动发布。"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
import zipfile

from runtime_baseline import digest, integration

ROOT = Path(__file__).resolve().parents[1]
PLAN = ROOT / "docs/plugin-runtime-1.0.md"
OPTIONAL = {"M2-07", "M2-08", "M2-09"}


def pending(plan):
    """要求每项任务和两条断言各出现一次，防止删除必做项后误判为完成。"""
    sections = re.split(r"^### (M\d-\d\d)\s+", plan, flags=re.M)[1:]
    expected = [f"M{i}-{j:02d}" for i, count in enumerate((3, 9, 9, 9)) for j in range(1, count + 1)]
    if sorted(sections[::2]) != expected:
        raise ValueError("计划中的任务缺失、重复或范围已改变")
    remaining = []
    for task, section in zip(sections[::2], sections[1::2]):
        category = "候选" if task in OPTIONAL else "必做"
        checks = re.findall(r"^- \[([ x])\] \*\*验收 ([AB])\*\*", section, re.M)
        if not re.search("^" + category + r"\s+·", section, re.M) or [key for _, key in checks] != ["A", "B"]:
            raise ValueError(f"{task} 分类或验收断言不完整")
        if task not in OPTIONAL:
            remaining += [f"{task} {key}" for mark, key in checks if mark != "x"]
    return remaining


def one(pattern, content):
    """按生成文件声明核对唯一取值，不执行包内脚本。"""
    matches = re.findall(pattern, content, re.M)
    if len(matches) != 1:
        raise ValueError(f"声明缺失或重复 {pattern}")
    return matches[0]


def declaration(content, key):
    """读取安装包 CMake 配置中的显式常量。"""
    return one(rf'^set\({key} "([^"\r\n]+)"\)\r?$', content)


def check_templates(read, version):
    """确保每个独立工程锁定本包 SDK，且请求的目标没有退化。"""
    for project, components in (("templates/desktop", "DesktopSdk"), ("templates/qt-ui-plugin", "QtUiPluginSdk"),
                                ("examples/runtime", "Core Testing")):
        path = f"share/PluginRuntime/{project}/CMakeLists.txt"
        request = one(r"^find_package\(PluginRuntime (.+)\)\r?$", read(path))
        if request != f"{version} EXACT CONFIG REQUIRED COMPONENTS {components}":
            raise ValueError(f"{project} 的 SDK 版本或组件不符")


def headers(archive):
    """核对公开头和单独导出的测试头，私有工作台头不计入 SDK。"""
    files = {}
    for source, prefix in (("sdk/include", "include"), ("sdk/testing/include", "include/PluginRuntimeTesting")):
        for path in (ROOT / source).rglob("*"):
            if path.suffix in (".h", ".hpp"):
                files[prefix + "/" + path.relative_to(ROOT / source).as_posix()] = digest(path)
    actual = {name: hashlib.sha256(archive.read(name)).hexdigest() for name in archive.namelist()
              if name.startswith("include/") and name.endswith((".h", ".hpp"))}
    if files != actual:
        raise ValueError("安装头文件与当前源码不符")
    return dict(sorted(actual.items()))


def inspect_sdk(path, sha256):
    """验证外部指定的归档摘要，并将版本、导出目标和二进制绑定到同一份 ZIP。"""
    if digest(path) != sha256:
        raise ValueError("SDK ZIP 摘要不符")
    root = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    sdk = one(r"^set\(PLUGIN_RUNTIME_SDK_VERSION ([\d.]+)\)", root)
    host = one(r"^project\(PluginRuntime VERSION ([\d.]+) ", root)
    contract = one(r"^set\(PLUGIN_RUNTIME_BUNDLE_CONTRACT (\d+)\)", root)
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if len({name.casefold() for name in names}) != len(names):
            raise ValueError("SDK ZIP 包含重复成员")

        def read(name):
            return archive.read(name).decode("utf-8-sig")

        base = "lib/cmake/PluginRuntime/"
        config = read(base + "PluginRuntimeConfig.cmake")
        release = read(base + "WorkbenchHostReleaseContract.cmake")
        workbench = "lib/cmake/WorkbenchHost/"
        if (declaration(config, "PluginRuntime_VERSION") != sdk
                or declaration(read(base + "PluginRuntimeConfigVersion.cmake"), "PACKAGE_VERSION") != sdk
                or declaration(release, "WorkbenchHost_VERSION") != host
                or declaration(release, "WorkbenchHost_BUNDLE_CONTRACT") != contract
                or declaration(read(workbench + "WorkbenchHostConfigVersion.cmake"), "PACKAGE_VERSION") != host
                or one(r"^find_dependency\(PluginRuntime ([\d.]+) EXACT ", read(workbench + "WorkbenchHostConfig.cmake")) != sdk):
            raise ValueError("SDK、宿主版本或工作台契约不符")
        check_templates(read, sdk)
        targets = []
        for name in names:
            if name.startswith("lib/cmake/") and name.endswith("Targets.cmake"):
                targets.extend(re.findall(r"^add_library\((\S+) \w+ IMPORTED\)", read(name), re.M))
        public = sorted(name for name in targets if name.startswith("PluginRuntime::"))
        expected = ("Core", "DesktopSdk", "Qt", "QtPluginSdk", "QtUiPluginSdk", "Testing", "Ui")
        if public != ["PluginRuntime::" + target for target in expected]:
            raise ValueError("导出目标集合不符")
        abi = read("include/plugin_runtime_abi/plugin.h")
        tools = json.loads(read("sdk-build.json"))["vcToolsVersion"]
        compiler = declaration(config, "PluginRuntime_SDK_COMPILER_VERSION")
        if (tools != "14.44.35207" or not re.fullmatch(r"19\.44\.\d+\.\d+", compiler)
                or declaration(config, "PluginRuntime_SDK_RUNTIME") != "MultiThreadedDLL"
                or declaration(config, "PluginRuntime_SDK_CONFIGURATION") != "Release"):
            raise ValueError("工具链与候选支持矩阵不符")
        return {"sdk": sdk, "product": host, "contract": contract, "sha256": sha256,
                "vcToolsVersion": tools, "compiler": compiler, "targets": sorted(targets),
                "abi": ".".join(one(rf"^#define PLUGIN_RUNTIME_ABI_{key} UINT32_C\((\d+)\)", abi)
                                for key in ("MAJOR", "MINOR")),
                "headers": headers(archive),
                "dll": {key: hashlib.sha256(archive.read(f"bin/plugin_runtime_{key}.dll")).hexdigest()
                        for key in ("core", "qt", "ui")}}


def verified_sources(sdk, sources, commit, role_products):
    """按本次构建各角色实际锁定的工作台版本核对归档及联调凭据。"""
    if not re.fullmatch(r"[a-f0-9]{40}(?:[a-f0-9]{24})?", commit):
        raise ValueError("须提供完整的 Loom 提交号")
    inputs = integration(ROOT, sources, commit, sdk["contract"])
    receipt = json.loads(sources.with_name("integration.json").read_text(encoding="utf-8"))
    if receipt["sdkSha256"] != sdk["sha256"] or any(receipt[key] != value for key, value in inputs.items()):
        raise ValueError("四仓回执与 SDK 或角色输入不一致")
    defaults = json.loads((ROOT / "app/plugin_workbench/bundles/default-plugins.json").read_text(encoding="utf-8"))
    for item in defaults["plugins"]:
        with zipfile.ZipFile(sources.parent / "packages" / item["archive"]) as package:
            if package.namelist().count("package.json") != 1:
                raise ValueError("插件描述文件缺失或重复")
            desc = json.loads(package.read("package.json"))
            if (desc["formatVersion"] != 2 or desc["repository"] != item["repository"]
                    or desc["workbench"]["version"] != role_products.get(item["role"], sdk["product"])
                    or desc["workbench"]["contract"] != sdk["contract"]):
                raise ValueError(f"{item['role']} 与本次构建使用的 SDK 不匹配")
    return inputs


def review(sdk, sources, commit):
    """同源发行核对始终要求所有角色与当前工作台版本完全一致。"""
    inputs = verified_sources(sdk, sources, commit, {})
    missing = pending(PLAN.read_text(encoding="utf-8"))
    blockers = [item for item in missing if not item.startswith("M3-09 ")]
    if sdk["sdk"] != "1.0.0":
        blockers.append("SDK 尚非 1.0.0")
    return {"decision": "hold" if blockers else "manual-review", "blockers": blockers, "unchecked": missing,
            "planSha256": digest(PLAN), "integrationSha256": digest(sources.with_name("integration.json")),
            "sdk": sdk, "sources": inputs}


def main():
    """生成审查清单。仅在显式请求核查前置条件时对待补证项返回非零。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--sha256", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--sources", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--require-prerequisites", action="store_true")
    args = parser.parse_args()
    report = review(inspect_sdk(args.sdk, args.sha256), args.sources, args.commit)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(report["decision"], *report["blockers"])
    if args.require_prerequisites and report["blockers"]:
        raise SystemExit(1)


if __name__ == "__main__":
    # Windows CI 捕获输出时可能默认 cp1252，报告和终端使用同一编码。
    sys.stdout.reconfigure(encoding="utf-8")
    main()
