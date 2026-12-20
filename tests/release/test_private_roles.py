"""旧角色 SDK 仅允许匹配契约、工具链、摘要与公开头的私有安装演练。"""

from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host"))
from check_private_roles import role_metadata
import runtime_release as release


class RoleTests(unittest.TestCase):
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
