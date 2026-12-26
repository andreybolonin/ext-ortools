"""Independent, deterministic bounds for the job shop instances."""
import csv
import heapq
import io
import sys

from run import MACHINES, STEPS, generate, validate


def dispatch(ops):
    # Dispatch jobs in order of readiness. Append each task to its machine.
    ready = [(0, i) for i in range(0, len(ops), STEPS)]
    free = [0] * MACHINES
    load = [0] * MACHINES
    times = [None] * len(ops)
    while ready:
        release, i = heapq.heappop(ready)
        machine, duration = ops[i]
        start = max(release, free[machine])
        end = start + duration
        times[i] = start, end
        free[machine] = end
        load[machine] += duration
        if (i + 1) % STEPS:
            heapq.heappush(ready, (end, i + 1))

    longest = max(sum(d for _, d in ops[i:i + STEPS]) for i in range(0, len(ops), STEPS))
    lower = max(longest, max(load))
    cost = max(free)
    validate(ops, io.StringIO("".join(f"{a} {b}\n" for a, b in times)), cost, lower)
    return lower, cost, times


def reference(ops):
    return dispatch(ops)[:2]


if __name__ == "__main__":
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["operations", "lower_bound_min", "dispatch_min"])
    for n in (100, 1000, 10000, 100000):
        writer.writerow([n, *reference(generate(n))])
