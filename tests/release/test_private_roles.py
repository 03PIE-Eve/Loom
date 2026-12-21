"""旧角色 SDK 仅允许匹配契约、工具链、摘要与公开头的私有安装演练。"""

import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
from check_private_roles import role_metadata, verify_roles
import runtime_release as release


class RoleTests(unittest.TestCase):
    """角色必须与各自锁定的 SDK 对应。"""

    def test_role_sdk_lock(self):
        """覆盖全部角色，拒绝重复、遗漏和未识别的角色。"""
        root = Path(__file__).resolve().parents[2]
        pins = json.loads((root / "tools/extension-sdks.json").read_text(encoding="utf-8"))
        defaults = json.loads((root / "app/plugin_workbench/bundles/default-plugins.json").read_text(encoding="utf-8"))
        with patch("check_private_roles.role_metadata", side_effect=lambda *args: {"product": args[-1]}) as verify:
            archives, products = verify_roles({}, root)
            self.assertEqual(verify.call_count, len(pins))
            self.assertEqual(products, {"runtime-logs": archives["service"]["product"],
                                        "desktop": archives["desktop"]["product"],
                                        "workspace-extensions": archives["desktop"]["product"]})
            for roles in (["desktop"], ["desktop", "runtime-logs"], ["desktop", "other"]):
                pins["desktop"]["roles"] = roles
                with self.subTest(roles=roles), patch("check_private_roles.json.loads", side_effect=[pins, defaults]):
                    with self.assertRaises(ValueError):
                        verify_roles({}, root)

    def test_same_contract_with_different_host_version(self):
        """逐项更改核验输入，避免只比较契约号就通过。"""
        with tempfile.TemporaryDirectory() as directory, patch.object(release, "ROOT", Path(directory)):
            path = Path(directory) / "roles.zip"
            with zipfile.ZipFile(path, "w") as archive:
                base = "lib/cmake/PluginRuntime/"
                archive.writestr(base + "WorkbenchHostReleaseContract.cmake",
                                 'set(WorkbenchHost_VERSION "2.2.0")\nset(WorkbenchHost_BUNDLE_CONTRACT "9")\n')
                archive.writestr(base + "PluginRuntimeConfig.cmake",
                                 'set(PluginRuntime_VERSION "1.0.0")\nset(PluginRuntime_SDK_COMPILER_VERSION "19.44")\n')
                archive.writestr("sdk-build.json", '{"vcToolsVersion":"14.44"}')
            host = {"product": "2.2.4", "sdk": "1.0.0", "contract": "9", "compiler": "19.44",
                    "vcToolsVersion": "14.44", "headers": {}}
            expected = release.digest(path)
            self.assertEqual(role_metadata(host, path, expected, "2.2.0")["product"], "2.2.0")
            with self.assertRaisesRegex(ValueError, "摘要"):
                role_metadata(host, path, "0" * 64, "2.2.0")
            with self.assertRaisesRegex(ValueError, "版本"):
                role_metadata(host, path, expected, "2.2.4")
            for field in ("compiler", "contract", "sdk", "vcToolsVersion", "headers"):
                with self.subTest(field=field), self.assertRaises(ValueError):
                    role_metadata({**host, field: "changed"}, path, expected, "2.2.0")
