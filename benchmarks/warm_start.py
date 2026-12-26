"""Paired cold and hinted solves with the same model and five-second search limit."""
import csv
import sys
import tempfile
from time import perf_counter

from reference import dispatch
from run import COMMANDS, MACHINES, STEPS, generate, measure


def main():
    COMMANDS["hinted"] = [*COMMANDS["php"], "--hinted"]
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow("operations,run,language,limit_s,dispatch_check_ms,lower_min,initial_min,read_ms,build_ms,solve_ms,process_ms,rss_mib,status,makespan_min,bound_min,gap_pct".split(","))
    for n in (100, 1000, 10000, 100000):
        ops = generate(n)
        for i in range(3):
            start = perf_counter()
            lower, cost, times = dispatch(ops)
            elapsed = round((perf_counter() - start) * 1000, 3)
            with tempfile.TemporaryFile(mode="w+") as source:
                print(n, MACHINES, STEPS, sum(d for _, d in ops), file=source)
                for machine, duration in ops:
                    print(machine, duration, file=source)
                for a, b in times:
                    print(a, b, file=source)
                for mode in (["hinted", "php"] if i % 2 else ["php", "hinted"]):
                    metrics = measure(mode, ops, source, 5)
                    writer.writerow([n, i + 1, mode, 5, elapsed, lower, cost, *metrics])
                    sys.stdout.flush()


if __name__ == "__main__":
    main()
