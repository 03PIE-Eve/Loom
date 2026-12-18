"""固定单核校准运行噪声，按 1.0 计划复核同一测量程序的三组 P95。"""

import argparse
import csv
from datetime import datetime, timezone
from hashlib import sha256
import json
import os
from pathlib import Path
import statistics
import subprocess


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


def collect(paths, output):
    """每版每组独立预热 5 轮后保留 50 轮，每次启动独立进程，退出失败即中止。"""
    affinity = os.sched_getaffinity(0)
    if len(affinity) != 1:
        raise ValueError("请用 taskset 固定在一个可用的逻辑 CPU 上")
    cpu = next(iter(affinity))
    digest = sha256(paths[0].read_bytes()).hexdigest()
    if digest != sha256(paths[1].read_bytes()).hexdigest():
        raise ValueError("本工具只校准测量噪声，两个程序必须具有相同摘要")
    output.mkdir(parents=True, exist_ok=False)
    snapshots = [machine(cpu)]
    expected = None
    shapes = [("plain", 2 ** i) for i in range(13)] + [("chain", 32), ("fanout", 257), ("diamond", 256)]
    groups = []
    with (output / "data.csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        for group in range(1, 4):
            samples = {}
            for index in range(-4, 51):
                for variant, path in enumerate(paths):
                    raw = subprocess.check_output([path], text=True, timeout=120)
                    rows = list(csv.DictReader(raw.splitlines()))
                    fields = "shape instances leases bindings initial_queue start_steps close_steps calls".split()
                    counts = [tuple(row[k] for k in fields) for row in rows]
                    if [(row["shape"], int(row["instances"])) for row in rows] != shapes:
                        raise ValueError("测量图形或实例数不符")
                    if expected is None:
                        expected = counts
                        writer.writerow(["group", "iteration", "variant", *rows[0]])
                    if counts != expected or counts[12][4:7] != ("4096", "12288", "24576"):
                        raise ValueError("测量工况或调度量不一致")
                    for row in rows:
                        writer.writerow([group, index, ("base", "candidate")[variant], *row.values()])
                        if index <= 0:
                            continue
                        for metric in ("mount_ns", "start_ns", "close_ns", "calls_ns"):
                            if metric == "calls_ns" and row["calls"] == "0":
                                continue
                            key = row["shape"], row["instances"], metric
                            value = int(row[metric])
                            if value <= 0:
                                raise ValueError("计时值无效")
                            samples.setdefault(key, ([], []))[variant].append(value)
                    file.flush()
            groups.append(samples)
            snapshots.append(machine(cpu))
    if any(sha256(p.read_bytes()).hexdigest() != digest for p in paths):
        raise ValueError("采样期间测量程序被替换")
    meta = {"cpu": cpu, "sha256": digest, "snapshots": snapshots}
    (output / "machine.json").write_text(json.dumps(meta, indent=2), encoding="utf-8")
    return groups


def exceeded(base, candidate):
    """P95 增量同时严格大于 15% 和 0.1 ms 才触发。"""
    return candidate * 100 > base * 115 and candidate - base > 100000


def summarize(groups, output):
    """分别复核候选变慢、同程序反向变慢及基线自身波动，保留全部异常值。"""
    flags = []
    with (output / "comparison.csv").open("w", newline="", encoding="utf-8") as file:
        writer = csv.writer(file)
        writer.writerow(["group", "shape", "instances", "metric", "base_median", "base_p95",
                         "candidate_median", "candidate_p95", "exceeded", "reverse"])
        for key in groups[0]:
            baseline, direct, reverse = [], 0, 0
            for group, samples in enumerate(groups, 1):
                left, right = samples[key]
                if len(samples) != 51 or len(left) != 50 or len(right) != 50:
                    raise ValueError("样本不完整")
                a, b = sorted(left)[47], sorted(right)[47]
                baseline.append(a)
                direct += exceeded(a, b)
                reverse += exceeded(b, a)
                writer.writerow([group, *key, statistics.median(left), a, statistics.median(right), b,
                                 exceeded(a, b), exceeded(b, a)])
            flags.append((direct >= 2, reverse >= 2, exceeded(min(baseline), max(baseline))))
    return tuple(sum(items) for items in zip(*flags))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("base", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    groups = collect((args.base.resolve(), args.candidate.resolve()), args.output)
    counts = summarize(groups, args.output)
    print("至少两组正向超限、至少两组反向超限、基线组间波动超限的指标数", *counts)
    if any(counts):
        raise SystemExit("同一程序测量波动过大，需要在稳定环境重新校准")
