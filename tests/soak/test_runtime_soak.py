"""仅验证验收器的判定逻辑。临时目录中的合成数据不作为 Windows 长稳证据。"""

import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import runtime_soak as soak


def fixture(root, smoke=False, *, stress=False):
    """生成声明为测试输入的最小文件树和逐分钟记录，允许单独破坏任意一项。"""
    files = {}

    def put(key, name, body=None):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(body or key, encoding="utf-8")
        files[key] = soak.digest(path)

    put("probe", "runtime/plugin_runtime_soak_probe.exe")
    put("workbench", "runtime/workbench.exe")
    instances = {"mk.editor": [1, 1], "mk.exporter": [2, 1]}
    modules, bundles = {}, []
    for index, item in enumerate(soak.DEFAULTS, 3):
        role, module = item["role"], item["moduleId"]
        instances[item["pluginId"]] = [index, 1]
        package = root / "runtime/system/packages" / item["archive"]
        package.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(item["library"], module)
        files[role] = soak.digest(package)
        put(module, f"runtime/system/{role}/{item['library']}")
        modules[module] = [index, files[module]]
        bundles.append({"role": role, "archive": item["archive"], "sha256": files[role]})
    if not smoke and not stress:
        files["installer"] = "a" * 64
        put("verification", "verification.json", json.dumps({
            "formatVersion": 3, "tag": "v2.2.0", "workbenchContract": "9", "commit": "a" * 40, "installerSmoke": "passed",
            "installer": {"sha256": files["installer"]}, "pluginLock": {"formatVersion": 2, "bundles": bundles}}))

    common = {"pid": 7, "started": (62_135_596_800_000 + 99_000) * 10_000, "files": files}
    run = dict(common, monitor=77, version=1, platform="windows-x64", smoke=smoke)
    (root / "workspace").mkdir()
    rows = []
    for tick in range(4 if smoke else (301 if stress else 1501)):
        draft = b"unsaved" + b"+" * tick
        cycle = tick if smoke else (0 if tick % 10 else tick // 10)
        if cycle:
            role = soak.ROTATION[(cycle - 1) % 3]
            instances[soak.ROLES[role]["pluginId"]] = [10 + cycle, 1]
            (root / f"workspace/export-{cycle}.txt").write_bytes(draft)
        elapsed = 200 + tick * (1000 if smoke else 60_000)
        host = {"tick": tick, "elapsedMs": elapsed, "smoke": smoke, "pid": 7, "round": cycle,
                "windows": 1, "objects": 20, "leases": 8, "bindings": 6, "log": tick + 1, "cursor": (tick if smoke else tick // 10) + 3,
                "instances": instances.copy(), "modules": modules, "draft": hashlib.sha256(draft).hexdigest()}
        rows.append(dict(common, elapsedMs=elapsed + 1000, wallMs=elapsed + 100_000, privateBytes=2**28,
                         handles=30, threads=8, host=host))
    end = dict(common, elapsedMs=elapsed + 1500, wallMs=elapsed + 100_500, exitCode=0,
               host={"pid": 7, "smoke": smoke, "closed": True})
    if stress:
        run["stress"] = True
        for row in rows + [end]:
            row["host"]["stress"] = True
    return run, rows, end


def write(root, run, rows, end):
    """重算时间序列摘要，确保反例触发的是业务约束。"""
    (root / "run.json").write_text(json.dumps(run), encoding="utf-8")
    path = root / "samples.jsonl"
    path.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8")
    end["samplesSha256"] = soak.digest(path)
    (root / "exit.json").write_text(json.dumps(end), encoding="utf-8")


class SoakReview(unittest.TestCase):
    """缩短时长、错身份、伪成功、增长和缺失记录都须明确失败。"""

    def test_dll_from_another_build(self):
        """归档锁未变，运行树和每次加载的摘要均已更新，仍须拒绝混用。"""
        for smoke in (True, False):
            with self.subTest(smoke=smoke), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                run, rows, end = fixture(root, smoke)
                item = soak.ROLES["desktop"]
                library = root / "runtime/system/desktop" / item["library"]
                library.write_bytes(library.read_bytes().upper())
                module = item["moduleId"]
                run["files"][module] = soak.digest(library)
                rows[0]["host"]["modules"][module][1] = run["files"][module]
                write(root, run, rows, end)
                with self.assertRaisesRegex(ValueError, "DLL 内容不符 desktop"):
                    soak.verify(root, smoke)

    def test_role_preflight(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            fixture(root, smoke=True)
            runtime = root / "runtime"
            paths = soak.check_roles_on_disk(runtime)
            package = paths["runtime-logs"]
            item = soak.ROLES["runtime-logs"]
            name = item["library"]
            for entries in ([], [name, name.upper()], [name, "./" + name]):
                with self.subTest(entries=entries):
                    with zipfile.ZipFile(package, "w") as archive:
                        for entry in entries:
                            archive.writestr(entry, item["moduleId"])
                    with self.assertRaisesRegex(ValueError, "缺失或不唯一"):
                        soak.check_roles_on_disk(runtime)
            with zipfile.ZipFile(package, "w") as archive:
                archive.writestr(name + "_.extra", item["moduleId"])
            # ZipInfo.filename 会在零字节处截断，原始名称仍须精确匹配。
            package.write_bytes(package.read_bytes().replace(b"_.extra", b"\0.extra"))
            with self.assertRaisesRegex(ValueError, "缺失或不唯一"):
                soak.check_roles_on_disk(runtime)
            with zipfile.ZipFile(package, "w") as archive:
                archive.writestr(name, b"")
            with self.assertRaisesRegex(ValueError, "DLL 大小不符"):
                soak.check_roles_on_disk(runtime)
            package.write_bytes(b"broken")
            with self.assertRaisesRegex(ValueError, "角色归档损坏"):
                soak.check_roles_on_disk(runtime)

    def test_smoke_is_separate(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root, smoke=True)
            write(root, run, rows, end)
            self.assertEqual(soak.verify(root, True)["measuredMinutes"], 0)
            with self.assertRaises(ValueError):
                soak.verify(root)

            rows[1]["elapsedMs"] += 100_000
            write(root, run, rows, end)
            with self.assertRaisesRegex(ValueError, "心跳超时"):
                soak.verify(root, True)

    def test_five_hour_run(self):
        """三个时钟均须走满五小时，且不能充抵正式计量。"""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root, stress=True)
            write(root, run, rows, end)
            result = soak.verify(root, stress=True)
            self.assertEqual((result["mode"], result["stressMinutes"], result["stressExports"]), ("stress", 300, 30))
            self.assertEqual((result["measuredMinutes"], result["measuredExports"]), (0, 0))
            self.assertEqual(len(result["resources"]["threads"]["medians"]), 4)
            for smoke in (False, True):
                with self.assertRaises(ValueError):
                    soak.verify(root, smoke)
            for item in (rows[-1], end):
                item["host"]["stress"] = False
                write(root, run, rows, end)
                with self.assertRaisesRegex(ValueError, "模式"):
                    soak.verify(root, stress=True)
                item["host"]["stress"] = True
            for key in ("elapsedMs", "wallMs"):
                rows[0][key] += 1
                write(root, run, rows, end)
                with self.assertRaisesRegex(ValueError, "5 小时"):
                    soak.verify(root, stress=True)
                rows[0][key] -= 1
            rows[61]["host"]["instances"] = {}
            write(root, run, rows, end)
            with self.assertRaisesRegex(ValueError, "实例缺失"):
                soak.verify(root, stress=True)

    def test_failure_report(self):
        """资源失败须返回非零、保留各项门槛与关联分钟，不得覆盖旧结论。"""
        for stress in (True, False):
            with self.subTest(stress=stress), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                report = root / "review.json"
                run, rows, end = fixture(root, stress=stress)
                for tick, row in enumerate(rows):
                    # 仅桌面重挂时增加私有字节。句柄首末超限，线程稳定。
                    row["privateBytes"] += (tick + 20) // 30 * 4096
                window = 60 if stress else 120
                for row in rows[-window:]:
                    row["handles"] += 12
                write(root, run, rows, end)
                cmd = [sys.executable, "-O", soak.__file__, str(root), "--report", str(report)]
                if stress:
                    cmd.append("--stress")
                failure = subprocess.run(cmd, capture_output=True)
                self.assertEqual(failure.returncode, 1)
                rejected = json.loads(report.read_bytes())
                self.assertEqual(rejected["status"], "failed")
                self.assertEqual(rejected["violations"], ["privateBytes 持续增长", "handles 增量超限"])
                self.assertEqual(rejected["measuredMinutes"], 0)
                self.assertEqual(rejected["measuredExports"], 0)
                self.assertEqual(rejected["resources"]["threads"]["delta"], 0)
                changes = rejected["privateBytesByMinute"]
                self.assertEqual(changes["desktop"]["sum"], (8 if stress else 48) * 4096)
                self.assertEqual(changes["noRotation"]["sum"], 0)
                for row in rows:
                    row.update(privateBytes=2**28, handles=30)
                write(root, run, rows, end)
                self.assertEqual(subprocess.run(cmd, capture_output=True).returncode, 1)
                self.assertEqual(json.loads(report.read_bytes()), rejected)
                report.unlink()
                passed = subprocess.run(cmd, capture_output=True, check=True)
                self.assertEqual(json.loads(passed.stdout), json.loads(report.read_bytes()))
                self.assertEqual(json.loads(passed.stdout)["status"], "passed")

    def test_unstable_checkpoints(self):
        """静止点与趋势同时失败时保留全部证据。无效的业务账本仍须优先拒绝。"""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root)
            rows[200]["host"]["objects"] -= 1
            rows[1010]["host"]["objects"] += 1
            for row in rows[-120:]:
                row["handles"] += 16
                row["threads"] += 7
            write(root, run, rows, end)
            path = root / "report.json"
            cmd = [sys.executable, "-O", soak.__file__, str(root), "--report", str(path)]
            self.assertEqual(subprocess.run(cmd, capture_output=True).returncode, 1)
            report = json.loads(path.read_bytes())
            self.assertEqual(report["status"], "failed")
            self.assertEqual((report["measuredMinutes"], report["measuredExports"]), (0, 0))
            self.assertEqual(report["samplesSha256"], end["samplesSha256"])
            self.assertEqual(report["violations"], [
                "静止点与预热清单不符 20 objects 20 -> 19（runtime-logs，第 200 分钟）",
                "静止点与预热清单不符 101 objects 20 -> 21（runtime-logs，第 1010 分钟）",
                "handles 增量超限", "threads 增量超限"])
            self.assertEqual(report["resources"]["threads"]["medians"], [8] * 11 + [15])
            self.assertEqual(report["resources"]["handles"]["delta"], 16)
            (root / "workspace/export-150.txt").write_bytes(b"wrong draft")
            with self.assertRaisesRegex(ValueError, "导出内容错误 150"):
                soak.verify(root)

    def test_stress_single_checkpoint(self):
        """单个静止点偏差也拒绝强化档，即使四个资源窗口相同。"""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root, stress=True)
            rows[90]["host"]["leases"] += 1
            write(root, run, rows, end)
            with self.assertRaises(soak.ResourceFailure) as error:
                soak.verify(root, stress=True)
            report = error.exception.report
            self.assertEqual(report["violations"], [
                "静止点与预热清单不符 9 leases 8 -> 9（workspace-extensions，第 90 分钟）"])
            self.assertEqual(report["resources"]["handles"]["medians"], [30] * 4)
            self.assertEqual((report["measuredMinutes"], report["measuredExports"]), (0, 0))

    def test_identity(self):
        """重新计算文件摘要也不能把别的契约、错型版本或错位的启动时刻改成有效输入。"""
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root)
            for value in (True, 1.0):
                write(root, dict(run, version=value), rows, end)
                with self.assertRaisesRegex(ValueError, "无效计数"):
                    soak.verify(root)
            write(root, run, rows, end)
            for which in ("elapsedMs", "wallMs"):
                for item in rows + [end]:
                    item[which] += 200_000
                write(root, run, rows, end)
                with self.assertRaisesRegex(ValueError, "首个心跳"):
                    soak.verify(root)
                for item in rows + [end]:
                    item[which] -= 200_000
            report = root / "verification.json"
            changed = dict(json.loads(report.read_bytes()), workbenchContract="8")
            report.write_text(json.dumps(changed), encoding="utf-8")
            run["files"]["verification"] = soak.digest(report)
            write(root, run, rows, end)
            with self.assertRaisesRegex(ValueError, "工作台契约"):
                soak.verify(root)

    def test_trace(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            run, rows, end = fixture(root)
            write(root, run, rows, end)
            review = soak.verify(root)
            self.assertEqual((review["measuredMinutes"], review["measuredExports"]), (1440, 144))
            with self.assertRaises(ValueError):
                soak.verify(root, True)
            for name, corrupt in {
                "skip": lambda r: r.pop(402),
                "duplicate": lambda r: r.__setitem__(402, r[401]),
                "pid": lambda r: r[200]["host"].update(pid=17),
                "restart": lambda r: r[209].update(started=10000),
                "clock": lambda r: r[140].update(wallMs=r[139]["wallMs"] + 1),
                "warmup": lambda r: r[60].update(elapsedMs=r[60]["elapsedMs"] - 14000),
                "short": lambda r: r[-1]["host"].update(elapsedMs=r[-1]["host"]["elapsedMs"] - 1),
                "swap": lambda r: r[440].update(files={**run["files"], "desktop": "0" * 64}),
                "edit": lambda r: r[500]["host"].update(draft="0" * 64),
                "receipt": lambda r: r[90]["host"].update(round=8),
                "oldRole": lambda r: r[70]["host"].update(instances=r[69]["host"]["instances"]),
                "worker": lambda r: r[360]["host"]["instances"].update({"mk.editor": [801, 1]}),
                "sequence": lambda r: r[700]["host"].update(log=1),
                "generation": lambda r: r[100]["host"].update(modules={}),
                "QObject": lambda r: r[80]["host"].update(objects=21),
                "lease": lambda r: r[270]["host"].update(leases=9),
                "bool": lambda r: r[1].update(threads=True),
            }.items():
                with self.subTest(name=name):
                    altered = copy.deepcopy(rows)
                    corrupt(altered)
                    write(root, run, altered, end)
                    with self.assertRaises(ValueError):
                        soak.verify(root)
            for bad in (dict(end, exitCode=9), dict(end, host={**end["host"], "closed": False})):
                write(root, run, rows, bad)
                with self.assertRaises(ValueError):
                    soak.verify(root)
            write(root, run, rows, end)
            (root / "workspace/export-144.txt").write_bytes(b"missing edits")
            with self.assertRaisesRegex(ValueError, "导出内容"):
                soak.verify(root)
            (root / "runtime/workbench.exe").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "制品摘要"):
                soak.verify(root)

    def test_limits_and_strict_json(self):
        for body in ('{"count":NaN}', '{"count":0,"count":1}'):
            with self.assertRaises(ValueError):
                soak.decode(body)
        for initial in (128 * 2**20, 500 * 2**20):
            base = {"privateBytes": initial, "handles": 55, "threads": 10}
            limits = {"privateBytes": max(32 * 2**20, initial // 10), "handles": 10, "threads": 2}
            for key, delta in limits.items():
                with self.subTest(metric=key, baseline=initial):
                    late = {**base, key: base[key] + delta}
                    rows = [base] * 1320 + [late] * 120
                    soak.growth(rows)
                    late[key] += 1
                    with self.assertRaisesRegex(ValueError, "超限"):
                        soak.growth(rows)
            with self.assertRaisesRegex(ValueError, "持续增长"):
                soak.growth([{**base, "privateBytes": initial + i} for i in range(1440)])


if __name__ == "__main__":
    unittest.main()
