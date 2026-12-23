"""离线复核同一宿主的采样、制品和导出。冒烟、强化与正式计量共用断言，但证据不能互换。"""

import argparse
import hashlib
import json
from pathlib import Path
import posixpath
import re
from statistics import median
import zipfile
import zlib

from runtime_baseline import digest, source_versions


ROOT = Path(__file__).resolve().parents[1]
DEFAULTS = json.loads((ROOT / "app/plugin_workbench/bundles/default-plugins.json").read_bytes())["plugins"]
ROLES = {item["role"]: item for item in DEFAULTS}
ROTATION = ("desktop", "runtime-logs", "workspace-extensions")
STABLE = ("windows", "objects", "leases", "bindings")
METRICS = ("privateBytes", "handles", "threads")
MINUTE = 60_000
WARMUP = 60
MEASURE = 24 * 60
STRESS = 4 * 60


def require(condition, message):
    """校验不能随 Python 优化开关失效。"""
    if not condition:
        raise ValueError(message)


def decode(text):
    """证据中的重复字段或非有限数不能按末值覆盖。"""
    def unique(pairs):
        record = dict(pairs)
        require(len(pairs) == len(record), "重复字段")
        return record

    def invalid(value):
        raise ValueError(f"非法数字 {value}")

    data = json.loads(text, object_pairs_hook=unique, parse_constant=invalid)
    require(type(data) is dict, "记录必须是对象")
    return data


def integer(value, minimum=1):
    """拒绝字符串、布尔值、分数和缺失的计数。"""
    require(type(value) is int and value >= minimum, "无效计数")
    return value


def check_roles_on_disk(runtime):
    """逐块核对安装副本和包内唯一的同名 DLL，返回本次检查的归档及库路径。"""
    paths = {}
    for role, item in ROLES.items():
        name = item["library"]
        package = runtime / "system/packages" / item["archive"]
        installed = runtime / "system" / role / name
        try:
            with zipfile.ZipFile(package) as archive:
                matches = [entry for entry in archive.infolist()
                           if posixpath.normpath(entry.filename.replace("\\", "/")).casefold() == name.casefold()]
                require(len(matches) == 1 and matches[0].orig_filename == name, f"包内 DLL 缺失或不唯一 {role}")
                require(matches[0].file_size == installed.stat().st_size > 0, f"DLL 大小不符 {role}")
                with archive.open(matches[0]) as packed, installed.open("rb") as live:
                    for block in iter(lambda: packed.read(1024 * 1024), b""):
                        require(live.read(len(block)) == block, f"DLL 内容不符 {role}")
                    require(not live.read(1), f"DLL 大小不符 {role}")
        except (zipfile.BadZipFile, RuntimeError, EOFError, zlib.error) as error:
            raise ValueError(f"角色归档损坏或不可读 {role}") from error
        paths[role] = package
        paths[item["moduleId"]] = installed
    return paths


def artifacts(root, files, source):
    """以锁定的三角色为准，重算留存的运行树、归档、库和候选验收报告摘要。"""
    runtime = root / "runtime"
    paths = check_roles_on_disk(runtime)
    paths.update(probe=runtime / "plugin_runtime_soak_probe.exe", workbench=runtime / "workbench.exe")
    required = set(paths) if source else set(paths) | {"installer", "verification"}
    require(set(files) == required, "制品集合不完整")
    for key, path in paths.items():
        require(digest(path) == files[key], f"制品摘要不符 {key}")
    if source:
        return
    path = root / "verification.json"
    require(digest(path) == files["verification"], "候选报告已更改")
    report = decode(path.read_text(encoding="utf-8-sig"))
    require(report["workbenchContract"] == source_versions(ROOT)["BUNDLE_CONTRACT"], "候选工作台契约不符")
    require(integer(report["formatVersion"]) == 3 and report["installerSmoke"] == "passed"
            and re.fullmatch("[0-9a-f]{40}|[0-9a-f]{64}", report["commit"])
            and re.fullmatch(r"v\d+\.\d+\.\d+", report["tag"]), "无效候选")
    require(re.fullmatch("[0-9a-f]{64}", files["installer"])
            and files["installer"] == report["installer"]["sha256"], "安装器不符")
    bundles = report["pluginLock"]["bundles"]
    require(integer(report["pluginLock"]["formatVersion"]) == 2 and len(bundles) == len(DEFAULTS), "角色锁不完整")
    for pin, item in zip(bundles, DEFAULTS):
        require(pin["archive"] == item["archive"] and pin["role"] == item["role"]
                and pin["sha256"] == files[item["role"]], "归档与候选锁不符")


def check_roles(host, prior, files, cycle, used):
    """只允许本轮目标更换实例，旧身份不得复活，模块代次和裸库摘要保持不变。"""
    modules = host["modules"]
    require(set(modules) == {item["moduleId"] for item in DEFAULTS}, "驻留模块集合改变")
    for name, (generation, sha) in modules.items():
        integer(generation)
        require(sha == files[name], "驻留模块与实物不符")
    instances = host["instances"]
    require(set(instances) == {"mk.editor", "mk.exporter"} | {item["pluginId"] for item in DEFAULTS},
            "角色或业务实例缺失")
    changed = ROLES[ROTATION[(cycle - 1) % len(ROTATION)]]["pluginId"] if cycle else None
    if prior:
        require(modules == prior["modules"], "驻留代次改变")
        require(host["log"] > prior["log"] and host["cursor"] >= prior["cursor"] + int(bool(cycle)),
                "日志回退或角色操作没有生命周期事件")
    for name, (instance, epoch) in instances.items():
        integer(instance)
        integer(epoch)
        if prior and name != changed:
            require(instances[name] == prior["instances"][name], "非目标实例被重启")
        else:
            require(instance not in used, "重挂未产生新的实例")
            used.add(instance)


class ResourceFailure(ValueError):
    """保留全部资源读数，失败时也能复核每个窗口和超限原因。"""

    def __init__(self, violations, resources):
        super().__init__("，".join(violations))
        self.report = {"violations": violations, "resources": resources}


def growth(rows, stress=False, *, unstable=()):
    """把同角色静止点偏差和完整计量期的增长合并报告。强化档每小时一窗，正式档每两小时一窗。"""
    window = 60 if stress else 120
    require(len(rows) == (STRESS if stress else MEASURE), "计量时长不足")
    result = {}
    violations = list(unstable)
    for metric in METRICS:
        values = [median(row[metric] for row in rows[i:i + window]) for i in range(0, len(rows), window)]
        limit = {"privateBytes": max(values[0] * 0.10, 32 * 1024 * 1024), "handles": 10, "threads": 2}[metric]
        if values[-1] - values[0] > limit:
            violations.append(f"{metric} 增量超限")
        if all(a < b for a, b in zip(values, values[1:])):
            violations.append(f"{metric} 持续增长")
        result[metric] = {"medians": values, "delta": values[-1] - values[0], "limit": limit}
    if violations:
        raise ResourceFailure(violations, result)
    return result


def private_deltas(rows):
    """按轮换所在分钟分组，只说明时间上的关联。保留无轮换分钟作对照。"""
    groups = {key: [] for key in (*ROTATION, "noRotation")}
    for previous, row in zip(rows, rows[1:]):
        cycle = row["host"]["round"]
        role = ROTATION[(cycle - 1) % len(ROTATION)] if cycle else "noRotation"
        groups[role].append(row["privateBytes"] - previous["privateBytes"])
    return {key: {"count": len(values), "sum": sum(values), "median": median(values)}
            for key, values in groups.items()}


def verify(root, smoke=False, *, stress=False):
    """核对进程身份、三种时钟、预热清单、业务账本、退出屏障与资源门槛。"""
    run = decode((root / "run.json").read_text(encoding="utf-8-sig"))
    require(not (smoke and stress) and integer(run["version"]) == 1 and run["platform"] == "windows-x64"
            and run["smoke"] is smoke and run.get("stress", False) is stress,
            "证据版本、平台或模式不符")
    require(integer(run["pid"]) != integer(run["monitor"]), "必须独立采样")
    # PowerShell 的 StartTime 是从公元元年开始的 UTC 100 ns 刻度。
    started_ms = integer(run["started"]) // 10_000 - 62_135_596_800_000
    files = run["files"]
    artifacts(root, files, smoke or stress)
    minutes = STRESS if stress else MEASURE
    last, every = (3, 1) if smoke else (WARMUP + minutes, 10)
    path = root / "samples.jsonl"
    rows = [decode(line) for line in path.read_text(encoding="utf-8-sig").splitlines()]
    require(len(rows) == last + 1, "采样缺失或重复")
    end = decode((root / "exit.json").read_text(encoding="utf-8-sig"))
    require(end["samplesSha256"] == digest(path), "时间序列校验失败")
    require(integer(end["exitCode"], 0) == 0 and end["host"]["closed"] is True, "退出未确认")
    clocks = []
    used = set()
    exports = set()
    unstable = []
    for tick, row in enumerate(rows + [end]):
        host = row["host"]
        require(row["files"] == files and host["smoke"] is smoke and host.get("stress", False) is stress,
                "制品或采样模式发生变化")
        require(integer(host["pid"]) == integer(row["pid"]) == run["pid"]
                and integer(row["started"]) == run["started"], "进程发生变化")
        wall, elapsed = integer(row["wallMs"]), integer(row["elapsedMs"])
        if tick == last + 1:
            require(0 <= elapsed - clocks[-1][1] <= MINUTE and 0 <= wall - clocks[-1][0] <= MINUTE,
                    "退出时间无效")
            break
        require(integer(host["tick"], 0) == tick, f"样本顺序不符 {tick}")
        now = wall, elapsed, integer(host["elapsedMs"], 0)
        if tick == 0:
            require(now[2] <= elapsed <= 100_000 and wall >= started_ms
                    and abs(wall - started_ms - elapsed) <= 15_000, "首个心跳与进程启动时刻不符")
        else:
            require(now[2] <= elapsed, f"宿主时钟领先于独立秒表 {tick}")
            require(elapsed - clocks[-1][1] <= 100_000, f"心跳超时 {tick}")
            for start, previous, current in zip(clocks[0], clocks[-1], now):
                require(current > previous, "时钟未前进")
                if not smoke:
                    require(abs(current - start - tick * MINUTE) <= 15_000
                            and abs(current - previous - MINUTE) <= 15_000, f"采样间隔异常 {tick}")
        clocks.append(now)
        for key in METRICS:
            integer(row[key])
        for key in (*STABLE, "cursor", "log"):
            integer(host[key])
        require(host["objects"] >= host["windows"], "对象计数不一致")
        cycle = 0 if tick % every else tick // every
        require(integer(host["round"], 0) == cycle, "导出轮号与时序不符")
        check_roles(host, rows[tick - 1]["host"] if tick else None, files, cycle, used)
        draft = hashlib.sha256(b"unsaved" + b"+" * tick).hexdigest()
        require(host["draft"] == draft, "编辑进度或草稿内容不符")
        if cycle:
            name = f"export-{cycle}.txt"
            exports.add(name)
            require(digest(root / "workspace" / name) == draft, f"导出内容错误 {cycle}")
            if not smoke and tick > WARMUP:
                slot = (cycle - 1) % len(ROTATION)
                reference = rows[40 + slot * 10]["host"]
                for key in STABLE:
                    if host[key] != reference[key]:
                        # 静止点偏差不影响原始记录的可读性，继续核对后续导出、时钟与退出。
                        unstable.append(f"静止点与预热清单不符 {cycle} {key} {reference[key]} -> {host[key]}"
                                        f"（{ROTATION[slot]}，第 {tick} 分钟）")
    require({p.name for p in (root / "workspace").glob("export-*")} == exports, "存在未入账的导出")
    if not smoke:
        for start, begin, finish in zip(clocks[0], clocks[WARMUP], clocks[-1]):
            require(finish - begin >= minutes * MINUTE, "预热后计量时长不足")
            if stress:
                require(finish - start >= last * MINUTE, "强化未满 5 小时")
        require(min(clocks[WARMUP][1:]) >= WARMUP * MINUTE, "预热时长不足")
    formal = not (smoke or stress)
    result = {"mode": "smoke" if smoke else ("stress" if stress else "evidence-review"),
              "pid": run["pid"], "samples": len(rows), "samplesSha256": end["samplesSha256"],
              "measuredMinutes": MEASURE if formal else 0, "measuredExports": len(exports) - 6 if formal else 0,
              "status": "passed", "resources": {}}
    if stress:
        result.update(stressMinutes=last, stressExports=len(exports))
    if not smoke:
        result["afterWarmupMs"] = {clock: finish - begin for clock, begin, finish in
                                   zip(("utc", "monitor", "host"), clocks[WARMUP], clocks[-1])}
        result["privateBytesByMinute"] = private_deltas(rows[WARMUP:])
        try:
            result["resources"] = growth(rows[WARMUP + 1:], stress, unstable=unstable)
        except ResourceFailure as error:
            error.report = {**result, **error.report, "status": "failed", "measuredMinutes": 0, "measuredExports": 0}
            raise
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("--report", type=Path, help="将通过或失败结论写入新文件，已有文件不可覆盖")
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--smoke", action="store_true", help="只核查三次停启，不计入长稳")
    modes.add_argument("--stress", action="store_true", help="单独复核五小时强化记录，不计入正式长稳")
    modes.add_argument("--check-roles", action="store_true", help="只核对安装目录内的角色包和 DLL")
    args = parser.parse_args()
    try:
        if args.check_roles:
            check_roles_on_disk(args.evidence)
            result = {"mode": "role-preflight", "roles": len(ROLES), "status": "passed"}
        else:
            result = verify(args.evidence, args.smoke, stress=args.stress)
    except (ValueError, OSError, TypeError, KeyError, IndexError) as error:
        result = error.report if isinstance(error, ResourceFailure) else {"status": "failed"}
        result["error"] = str(error)
    body = json.dumps(result, ensure_ascii=False)
    if args.report:
        try:
            with args.report.open("x", encoding="utf-8") as stream:
                print(body, file=stream)
        except OSError as error:
            parser.exit(1, f"无法保存复核报告 {error}\n")
    if result["status"] == "failed":
        parser.exit(1, f"证据无效 {result['error']}\n")
    print(body)
