"""固定单核校准测量噪声，核对调度工作量，按同一口径交替比较两版探针。"""

import argparse
import csv
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import statistics
import subprocess


# 基线各工况依次为实例、租约、绑定、初始队列、启动步数、关闭步数、服务调用。
BASELINE = [("plain", n, 0, 0, n, 3 * n, 6 * n, 0) for n in (2 ** i for i in range(13))]
BASELINE += [("chain", 32, 31, 32, 32, 158, 223, 1000),
             ("fanout", 257, 256, 257, 257, 1283, 1798, 1000),
             ("diamond", 256, 256, 256, 256, 1216, 1792, 1000)]
COUNTERS = "instances leases bindings initial_queue start_steps close_steps calls".split()
TIMINGS = ("mount_ns", "start_ns", "close_ns", "calls_ns")
FEATURE_COUNTERS = "operations steps evaluations callbacks events".split()
# 每次生命周期批次正好增加一次调度，普通更新和原位更新均只改动一个实例。
FEATURES = {
    "off": [("emit", 1000, 0, 0, 0, 1000), ("mount", 64, 192, 64, 0, 0),
            ("restart", 64, 512, 64, 0, 0), ("in_place", 64, 0, 0, 0, 0)],
    "on": [("emit", 1000, 0, 0, 8000, 1000), ("mount", 64, 195, 64, 3, 192),
           ("restart", 64, 704, 64, 192, 192), ("in_place", 64, 64, 0, 64, 64)],
}


def machine(cpu):
    """保留 Linux 采样区间的核占用与 cgroup 计数，供复核调度抢占和配额限制。"""
    stat = Path("/sys/fs/cgroup/cpu.stat")
    quota = stat.with_name("cpu.max")
    return {
        "utc": datetime.now(timezone.utc).isoformat(),
        "load": os.getloadavg(),
        "cpu_ticks": next(line for line in Path("/proc/stat").read_text().splitlines() if line.startswith(f"cpu{cpu} ")),
        "cgroup": stat.read_text() if stat.exists() else None,
        "quota": quota.read_text().strip() if quota.exists() else None,
    }


def read_probe(path, mode):
    """先验证独立进程的完整工况和计数，耗时另作判定。"""
    raw = subprocess.check_output([path, mode] if mode else [path], text=True, timeout=120)
    reader = csv.DictReader(raw.splitlines())
    rows = list(reader)
    fields = FEATURE_COUNTERS if mode else COUNTERS
    columns = (["shape", *fields, "elapsed_ns"] if mode else
               ["round", "shape", *fields[:-1], "mount_ns", "start_ns", "calls", "calls_ns", "close_ns"])
    if reader.fieldnames != columns or any(None in row or None in row.values() for row in rows):
        raise ValueError("探针输出列不符")
    expected = FEATURES[mode] if mode else BASELINE
    actual = [(row["shape"], *(int(row[k]) for k in fields)) for row in rows]
    if actual != expected:
        raise ValueError(f"{path} {mode} 工况或工作量与预期不符 {actual}")
    for row in rows:
        if not mode and row["round"] != "1":
            raise ValueError("每个进程只应执行一个完整轮次")
        for metric in (("elapsed_ns",) if mode else TIMINGS):
            value = int(row[metric])
            if metric == "calls_ns" and row["calls"] == "0":
                if value != 0:
                    raise ValueError("没有服务调用时不得记入耗时")
            elif value <= 0:
                raise ValueError("计时值无效")
    return rows


def collect(paths, output, *, workload=False, features=False, compare=False):
    """正式采样各组预热 5 轮再交替 50 轮，工作量复核只取 3 轮。"""
    affinity = os.sched_getaffinity(0)
    if len(affinity) != 1:
        raise ValueError("请用 taskset 固定在一个可用的逻辑 CPU 上")
    cpu = next(iter(affinity))
    digests = [sha256(path.read_bytes()).hexdigest() for path in paths]
    if not compare and digests[0] != digests[1]:
        raise ValueError("同程序校准要求两个程序具有相同摘要")
    output.mkdir(parents=True, exist_ok=False)
    snapshots = [machine(cpu)]
    modes = ("off", "on") if features else ("", "")
    iterations = range(1, 4) if workload else range(-4, 51)
    metrics = ("elapsed_ns",) if features else TIMINGS
    groups = []
    with (output / "data.csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        for group in range(1, 2 if workload else 4):
            samples = {}
            for index in iterations:
                for variant, path in enumerate(paths):
                    rows = read_probe(path, modes[variant])
                    if not file.tell():
                        writer.writerow(["group", "iteration", "variant", *rows[0]])
                    label = modes[variant] or ("base", "candidate")[variant]
                    for row in rows:
                        writer.writerow([group, index, label, *row.values()])
                        if workload or index <= 0:
                            continue
                        for metric in metrics:
                            if row[metric] == "0":
                                continue
                            key = row["shape"], row["operations" if features else "instances"], metric
                            samples.setdefault(key, ([], []))[variant].append(int(row[metric]))
                    file.flush()
            groups.append(samples)
            snapshots.append(machine(cpu))
    if any(sha256(p.read_bytes()).hexdigest() != d for p, d in zip(paths, digests)):
        raise ValueError("采样期间测量程序被替换")
    meta = {"cpu": cpu, "sha256": digests if compare else digests[0], "snapshots": snapshots,
            "workload_only": workload, "features": features}
    (output / "machine.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    return groups


def exceeded(base, candidate):
    """P95 增量同时严格大于 15% 和 0.1 ms 才触发。"""
    return candidate * 100 > base * 115 and candidate - base > 100000


def summarize(groups, output, *, features=False):
    """分别复核候选变慢、反向变慢及基线自身波动，保留全部异常值。"""
    flags = []
    if len(groups) != 3 or any(len(group) != (4 if features else 51) for group in groups):
        raise ValueError("样本不完整")
    with (output / "comparison.csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(["group", "shape", "operations" if features else "instances", "metric",
                         "base_median", "base_p95", "candidate_median", "candidate_p95", "exceeded", "reverse"])
        for key in groups[0]:
            baseline, direct, reverse = [], 0, 0
            for group, samples in enumerate(groups, 1):
                left, right = samples[key]
                if len(left) != 50 or len(right) != 50:
                    raise ValueError("样本不完整")
                a, b = sorted(left)[47], sorted(right)[47]
                baseline.append(a)
                direct += exceeded(a, b)
                reverse += exceeded(b, a)
                writer.writerow([group, *key, statistics.median(left), a, statistics.median(right), b,
                                 exceeded(a, b), exceeded(b, a)])
            flags.append((direct >= 2, reverse >= 2, exceeded(min(baseline), max(baseline))))
    return tuple(sum(items) for items in zip(*flags))


def calibrate(paths, output):
    """检查同程序的正向、反向和跨组波动，任何一项超限均停止后续比较。"""
    counts = summarize(collect(paths, output), output)
    print("至少两组正向超限、至少两组反向超限、基线组间波动超限的指标数", *counts)
    if any(counts):
        raise SystemExit("同一程序测量波动过大，需要在稳定环境重新校准")


def run(base, candidate, output, *, workload=False, compare=False, features=None):
    """默认只校准。显式比较时先用同一基线复校，订阅增量另表。"""
    paths = (base.resolve(), candidate.resolve())
    if not workload and not compare:
        if features:
            raise ValueError("--features 需配合 --workload 或 --compare")
        return calibrate(paths, output)
    output.mkdir(parents=True, exist_ok=False)
    if compare:
        if paths[0] == paths[1]:
            raise ValueError("比较时请分别指定基线和候选探针")
        calibrate((paths[0], paths[0]), output / "calibration")
    primary = output / "baseline"
    groups = collect(paths, primary, workload=workload, compare=True)
    if not workload:
        direct, _, drift = summarize(groups, primary)
        if drift:
            raise SystemExit("基线自身波动超限，需重新校准")
        if direct:
            raise SystemExit(f"{direct} 项 P95 至少两组正向超限，需排查并复测")
    if features:
        extra = output / "features"
        groups = collect((features.resolve(),) * 2, extra, workload=workload, features=True)
        if not workload:
            counts = summarize(groups, extra, features=True)
            print("订阅启用的增量单列，正向、反向与无订阅跨组计数", *counts)
            if counts[2]:
                raise SystemExit("无订阅测量波动超限，需在稳定环境重测")
    print("三轮工作量核对完成，未判定耗时" if workload else "默认工况的 P95 未触发两组正向超限")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--workload", action="store_true", help="交替三轮，只核对工作量")
    mode.add_argument("--compare", action="store_true", help="同程序校准成功后交替测量两版本")
    parser.add_argument("--features", type=Path, help="另测同版事件和局部更新探针的订阅开关")
    run(**vars(parser.parse_args()))
