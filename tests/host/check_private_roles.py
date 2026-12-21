"""私有安装演练专用。分别核对当前宿主 SDK 与已发布角色 SDK，不产生发行候选报告。"""

import argparse
import json
from pathlib import Path
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from runtime_release import declaration, digest, headers, inspect_sdk, verified_sources


def role_metadata(host, path, expected, version):
    """角色归档须匹配版本与摘要，宿主和角色必须使用相同契约、公开头与工具链。"""
    if digest(path) != expected:
        raise ValueError("角色 SDK 摘要不符")
    with zipfile.ZipFile(path) as archive:
        base = "lib/cmake/PluginRuntime/"
        bundle = archive.read(base + "WorkbenchHostReleaseContract.cmake").decode("utf-8-sig")
        config = archive.read(base + "PluginRuntimeConfig.cmake").decode("utf-8-sig")
        role = {"product": declaration(bundle, "WorkbenchHost_VERSION"),
                "contract": declaration(bundle, "WorkbenchHost_BUNDLE_CONTRACT"),
                "sdk": declaration(config, "PluginRuntime_VERSION"),
                "compiler": declaration(config, "PluginRuntime_SDK_COMPILER_VERSION"),
                "vcToolsVersion": json.loads(archive.read("sdk-build.json"))["vcToolsVersion"],
                "sha256": expected}
        same = ("contract", "sdk", "compiler", "vcToolsVersion")
        if role["product"] != version or any(role[key] != host[key] for key in same):
            raise ValueError("宿主与角色 SDK 版本、契约或工具链不符")
        if headers(archive) != host["headers"]:
            raise ValueError("宿主与角色 SDK 的公开头不符")
        return role


def verify_roles(host, directory):
    """从同一份角色锁独立验证归档。禁止角色遗漏、重复或退回使用宿主 SDK。"""
    tools = Path(__file__).resolve().parents[2] / "tools"
    pins = json.loads((tools / "extension-sdks.json").read_text(encoding="utf-8"))
    defaults = tools.parent / "app/plugin_workbench/bundles/default-plugins.json"
    expected = {item["role"] for item in json.loads(defaults.read_text(encoding="utf-8"))["plugins"]}
    archives, products = {}, {}
    for group, pin in pins.items():
        path = directory / f"{group}-sdk.zip"
        archives[group] = role_metadata(host, path, pin["sha256"], pin["version"])
        for role in pin["roles"]:
            if role in products:
                raise ValueError("重复指定角色 SDK")
            products[role] = archives[group]["product"]
    if products.keys() != expected:
        raise ValueError("角色 SDK 锁与预装清单不一致")
    return archives, products


def main():
    """复用归档、构建提交与四仓回执的严格核对，仅写独立的演练记录。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--host-sha256", required=True)
    parser.add_argument("--sources", type=Path, required=True)
    parser.add_argument("--commit", required=True)
    args = parser.parse_args()
    host = inspect_sdk(args.host, args.host_sha256)
    archives, products = verify_roles(host, args.sources.parent)
    inputs = verified_sources(host, args.sources, args.commit, products)
    record = {"purpose": "private-upgrade-only", "hostSdk": host, "roleSdks": archives,
              "products": products,
              "sources": inputs, "integrationSha256": digest(args.sources.with_name("integration.json"))}
    path = args.sources.with_name("private-sdk.json")
    path.write_text(json.dumps(record, indent=2) + "\n", encoding="utf-8")
    print("private-upgrade-only", host["product"], products, host["contract"], path)


if __name__ == "__main__":
    main()
