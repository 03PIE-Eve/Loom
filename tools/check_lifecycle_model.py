"""逐种子开新进程执行生命周期模型，核对重放并保存同类反例。"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import random
import subprocess
import sys
import time


def generate(seed, steps):
    """只选有前提的动作，保留未失败就重试的拒绝路径。"""
    rng = random.Random(seed)
    parent = child = False
    available = [False, False]
    sequence = []
    for _ in range(steps):
        choices = "w" if available[0] else "p"
        choices += "W" if available[1] else "P"
        if not parent:
            choices += "mmm"
        elif not child:
            choices += "iiIIs"
        else:
            choices = choices * 3 + "uuffrrrs"
        action = rng.choice(choices)
        if action == "m":
            parent = True
        elif action in "iI":
            child = True
        elif action == "s":
            parent = child = False
        elif action in "pwPW":
            available[int(action.isupper())] = action.lower() == "p"
        sequence.append(action)
    return "".join(sequence)


def attempt(binary, sequence, timeout):
    """保留退出前输出，超时、异常退出、空跑和步数错配都不能通过。"""
    with subprocess.Popen([binary, sequence], stdout=subprocess.PIPE, stderr=subprocess.PIPE) as proc:
        try:
            trace, errors = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            proc.kill()
            trace, errors = proc.communicate()
            return "timeout", proc.pid, trace, errors
    lines = trace.splitlines()
    if proc.returncode:
        reason = errors.decode(errors="replace").strip().splitlines()
        if proc.returncode == 1 and reason and reason[0].startswith("check="):
            return reason[0], proc.pid, trace, errors
        return f"exit={proc.returncode}", proc.pid, trace, errors
    complete = f"finish steps={len(sequence)} retained=0".encode()
    if len(lines) != len(sequence) + 1 or lines[-1] != complete or any(
            not lines[i].startswith(f"{i+1} {op} ".encode()) or b" queue=" not in lines[i] for i, op in enumerate(sequence)):
        return "incomplete", proc.pid, trace, errors
    return "", proc.pid, trace, errors


def compare(binary, sequence, timeout):
    """比较两次独立执行的逐步轨迹，不把 PID 纳入可重复部分。"""
    runs = []
    for _ in range(2):
        try:
            result = attempt(binary, sequence, timeout)
        except OSError as error:
            result = (f"launch={error.errno}", None, b"", str(error).encode())
        runs.append(result)
        if result[0]:
            return result[0], runs
    if runs[0][2:] != runs[1][2:]:
        return "replay mismatch", runs
    return "", runs


def reduce_case(sequence, reproduces, budget=120):
    """在预算内分块删除，超时保留已确认的最短同类序列。"""
    deadline = time.monotonic() + budget
    parts = 2
    while len(sequence) > 1:
        size = (len(sequence) + parts - 1) // parts
        for offset in range(0, len(sequence), size):
            if time.monotonic() >= deadline:
                return sequence
            shorter = sequence[:offset] + sequence[offset + size:]
            if shorter and reproduces(shorter):
                sequence = shorter
                parts = max(2, parts - 1)
                break
        else:
            if size == 1:
                break
            parts = min(len(sequence), parts * 2)
    return sequence


def save(directory, label, sequence, reason, runs):
    """压缩轨迹并分开保留原始反例、复跑和缩减后的输出。"""
    records = []
    for index, (status, pid, trace, errors) in enumerate(runs, 1):
        name = f"{label}-{index}"
        if errors:
            (directory / (name + ".stderr")).write_bytes(errors)
        if index == 1 or trace != runs[0][2]:
            (directory / (name + ".txt.gz")).write_bytes(gzip.compress(trace, mtime=0))
        records.append(dict(pid=pid, status=status, sha256=hashlib.sha256(trace).hexdigest()))
    return dict(label=label, sequence=sequence, reason=reason, runs=records)


def main():
    """每次运行使用全新目录，在启动子进程前写入可复现的操作集。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    profiles = {"pr": (20, 200), "candidate": (100, 1000), "stress": (200, 5000)}
    parser.add_argument("--profile", choices=profiles, default="pr")
    parser.add_argument("--seed", type=int)
    parser.add_argument("--timeout", type=float, default=30)
    args = parser.parse_args()
    count, steps = profiles[args.profile]
    seeds = [args.seed] if args.seed is not None else range(1, count + 1)
    binary = args.binary.resolve(strict=True)
    directory = args.output
    directory.mkdir(parents=True, exist_ok=False)
    plan = {seed: generate(seed, steps) for seed in seeds}
    inputs = dict(binary=hashlib.sha256(binary.read_bytes()).hexdigest(), profile=args.profile,
                  timeout=args.timeout, sequences=plan)
    shared = binary.with_name("plugin_runtime_core.dll")
    if shared.exists():
        inputs["core"] = hashlib.sha256(shared.read_bytes()).hexdigest()
    (directory / "inputs.json").write_text(json.dumps(inputs, indent=2), encoding="utf-8")
    with (directory / "results.jsonl").open("x", encoding="utf-8") as stream:
        for seed, sequence in plan.items():
            reason, runs = compare(binary, sequence, args.timeout)
            row = save(directory, str(seed), sequence, reason, runs)
            print(json.dumps(row), file=stream, flush=True)
            if reason:
                print(f"seed={seed} {reason}", file=sys.stderr, flush=True)
                if reason.startswith("launch="):
                    return 1
                smaller = reduce_case(sequence, lambda s: compare(binary, s, args.timeout)[0] == reason)
                status, replay = compare(binary, smaller, args.timeout)
                row = save(directory, f"{seed}-reduced", smaller, status, replay)
                print(json.dumps(row), file=stream)
                print(f"reproduced={status == reason} sequence={smaller}", file=sys.stderr)
                return 1
    if inputs["binary"] != hashlib.sha256(binary.read_bytes()).hexdigest() or (
            "core" in inputs and inputs["core"] != hashlib.sha256(shared.read_bytes()).hexdigest()):
        print("binary changed during replay", file=sys.stderr)
        return 1
    print(f"seeds={len(plan)} steps={steps} passes=2 retained=0")
    return 0


if __name__ == "__main__":
    sys.exit(main())
