"""候选审查须能识别漏项、错配的归档和标称版本不一致的角色包。"""

import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import runtime_release as release


class ReleaseTests(unittest.TestCase):
    def test_plan(self):
        plan = release.PLAN.read_text(encoding="utf-8")
        empty = plan.replace("[x]", "[ ]")
        self.assertEqual(len(release.pending(empty)), 54)
        self.assertEqual(release.pending(plan.replace("[ ]", "[x]")), [])
        for error in (plan.replace("### M0-01", "### M0-02"), plan.replace("**验收 A**", "**验收 B**", 1),
                      plan.replace("必做　·", "候选　·", 1)):
            with self.subTest(), self.assertRaises(ValueError):
                release.pending(error)

    def test_templates(self):
        def read(path):
            targets = "Core Testing" if "examples" in path else ("DesktopSdk" if "desktop" in path else "QtUiPluginSdk")
            return f"find_package(PluginRuntime 1.0.0 EXACT CONFIG REQUIRED COMPONENTS {targets})\r\n"

        release.check_templates(read, "1.0.0")
        for change in (lambda line: line.replace("1.0.0", "0.5.0"), lambda line: line * 2,
                       lambda line: line.replace(" EXACT", ""), lambda line: line.replace(" Testing", "")):
            with self.subTest(), self.assertRaises(ValueError):
                release.check_templates(lambda name: change(read(name)), "1.0.0")

    def test_archive(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "sdk.zip"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("include/other.h", "extra")
                archive.writestr("include/Other.h", "case")
            with self.assertRaisesRegex(ValueError, "摘要"):
                release.inspect_sdk(path, "0" * 64)
            with self.assertRaisesRegex(ValueError, "重复"):
                release.inspect_sdk(path, release.digest(path))
            with zipfile.ZipFile(path) as archive, self.assertRaisesRegex(ValueError, "头文件"):
                release.headers(archive)

    def test_source_receipt(self):
        commit = "a" * 64
        sdk = {"sdk": "0.5.0", "product": "2.1.0", "contract": "8", "sha256": "b" * 64}
        defaults = release.ROOT / "app/plugin_workbench/bundles/default-plugins.json"
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "packages"
            folder.mkdir()
            inputs = {"platformCommit": commit, "workbenchContract": "8", "plugins": []}
            for item in json.loads(defaults.read_text())["plugins"]:
                path = folder / item["archive"]
                desc = {"repository": item["repository"], "formatVersion": 2,
                        "workbench": {"version": "2.1.0", "contract": "8"}}
                with zipfile.ZipFile(path, "w") as archive:
                    archive.writestr("package.json", json.dumps(desc))
                inputs["plugins"].append({"role": item["role"], "commit": commit, "sha256": release.digest(path)})
            sources = folder.parent / "sources.json"
            sources.write_text(json.dumps(inputs))
            receipt = dict(inputs, sdkSha256=sdk["sha256"])
            (folder.parent / "integration.json").write_text(json.dumps(receipt))
            self.assertEqual(release.review(sdk, sources, commit)["decision"], "hold")
            for change in ({"product": "2.1.1"}, {"sha256": "c" * 64}, {"contract": "9"}):
                with self.subTest(change=change), self.assertRaises(ValueError):
                    release.review(dict(sdk, **change), sources, commit)
            path.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "摘要"):
                release.review(sdk, sources, commit)
