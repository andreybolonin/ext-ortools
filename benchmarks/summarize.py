"""Summarize repeated trials without combining status or quality across runs."""
import csv
from collections import Counter
from itertools import groupby
from statistics import median
import sys


def key(row):
    return int(row["operations"]), float(row["limit_s"]), row["language"]


def summarize(rows):
    print("| Operations | Limit (s) | Binding | Read ms | Model ms | Solve ms | Process ms | Peak MiB | Status | Makespan min | Gap % |")
    print("|---:|---:|:---|---:|---:|---:|---:|---:|:---|:---|:---|")
    for (count, seconds, language), group in groupby(sorted(rows, key=key), key=key):
        trials = list(group)
        metrics = [median(float(r[name]) for r in trials)
                   for name in ("read_ms", "build_ms", "solve_ms", "process_ms", "rss_mib")]
        statuses = Counter(r["status"] for r in trials)
        status = ", ".join(f"{n} × {s}" for s, n in statuses.items())
        quality = [", ".join(sorted({r[name] or "—" for r in trials}))
                   for name in ("makespan_min", "gap_pct")]
        print("|", count, "|", seconds, "|", language, "|",
              *[f"{v:.3f} |" for v in metrics], status, "|", quality[0], "|", quality[1], "|")


if __name__ == "__main__":
    summarize(csv.DictReader(sys.stdin))
