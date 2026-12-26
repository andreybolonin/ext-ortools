"""Generate identical job shop inputs, measure child processes and validate results."""
import argparse
import csv
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent
MACHINES, STEPS = 20, 10
COMMANDS = {
    "cpp": [str(ROOT / "job_shop")],
    "php": ["php", "-n", "-d", "memory_limit=-1", "-d",
            "extension=" + os.environ.get("ORTOOLS_SO", str(ROOT.parent / "modules/ortools.so")),
            str(ROOT / "job_shop.php")],
    "python": [sys.executable, str(ROOT / "job_shop.py")],
}


def generate(count):
    rng = random.Random(42)
    return [(m, rng.randint(1, 60)) for _ in range(count // STEPS)
            for m in rng.sample(range(MACHINES), STEPS)]


def validate(ops, output, cost, bound):
    busy = [[] for _ in range(MACHINES)]
    last = 0
    for i, (machine, duration) in enumerate(ops):
        a, b = map(int, output.readline().split())
        if a < 0 or b - a != duration or (i % STEPS and a < last):
            raise ValueError(f"Bad timing for operation {i}")
        last = b
        busy[machine].append((a, b))
    if output.read() or max(b for group in busy for _, b in group) != cost:
        raise ValueError("Invalid output length or makespan")
    if not 0 <= bound <= cost:
        raise ValueError("Invalid lower bound")
    for group in busy:
        group.sort()
        for first, second in zip(group, group[1:]):
            if first[1] > second[0]:
                raise ValueError("Machine overlap")


def measure(language, ops, source, seconds):
    source.seek(0)
    with tempfile.TemporaryFile(mode="w+") as output:
        start = time.perf_counter()
        with subprocess.Popen([*COMMANDS[language], str(seconds)], stdin=source, stdout=output) as child:
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
            if child.returncode:
                raise RuntimeError(f"{language} exited with {child.returncode}")
        elapsed = time.perf_counter() - start
        output.seek(0)
        read, build, solve, status, *solution = output.readline().split()
        rss = usage.ru_maxrss / (1024 ** 2 if sys.platform == "darwin" else 1024)
        metrics = [round(float(t) * 1000, 3) for t in (read, build, solve, elapsed)]
        if status in ("OPTIMAL", "FEASIBLE"):
            cost, bound = map(int, solution)
            validate(ops, output, cost, bound)
            gap = round(100 * (cost - bound) / cost, 4)
        elif status == "UNKNOWN" and not solution and not output.read():
            cost = bound = gap = None
        else:
            raise ValueError(f"Unexpected result: {status}")
        return [*metrics, round(rss, 2), status, cost, bound, gap]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--languages", nargs="+", choices=COMMANDS, default=list(COMMANDS))
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--seconds", type=float, default=5)
    parser.add_argument("--sizes", nargs="+", type=int, default=[100, 1000, 10000, 100000])
    args = parser.parse_args()
    if args.runs < 1 or args.seconds <= 0 or any(n <= 0 or n % STEPS for n in args.sizes):
        parser.error("Use positive limits and operation counts divisible by 10")
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow("operations,run,language,limit_s,read_ms,build_ms,solve_ms,process_ms,rss_mib,status,makespan_min,bound_min,gap_pct".split(","))
    for size in args.sizes:
        ops = generate(size)
        with tempfile.TemporaryFile(mode="w+") as source:
            print(size, MACHINES, STEPS, sum(d for _, d in ops), file=source)
            for machine, duration in ops:
                print(machine, duration, file=source)
            for i in range(args.runs):
                j = i % len(args.languages)
                for language in args.languages[j:] + args.languages[:j]:
                    writer.writerow([size, i + 1, language, args.seconds,
                                     *measure(language, ops, source, args.seconds)])
                    sys.stdout.flush()


if __name__ == "__main__":
    main()
