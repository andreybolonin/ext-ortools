import sys
from time import perf_counter

from ortools.sat.python import cp_model

reading = perf_counter()
count, machines, steps, horizon = map(int, input().split())
operations = [tuple(map(int, sys.stdin.readline().split())) for _ in range(count)]
start = perf_counter()
model = cp_model.CpModel()
finish = model.new_int_var(0, horizon, "")
busy = [[] for _ in range(machines)]
tasks = []
for i, (machine, duration) in enumerate(operations):
    a = model.new_int_var(0, horizon, "")
    b = model.new_int_var(0, horizon, "")
    busy[machine].append(model.new_interval_var(a, duration, b, ""))
    if i % steps:
        model.add(a >= tasks[-1][1])
    if (i + 1) % steps == 0:
        model.add(finish >= b)
    tasks.append((a, b))
for intervals in busy:
    if intervals:
        model.add_no_overlap(intervals)
model.minimize(finish)
solver = cp_model.CpSolver()
solver.parameters.num_workers = 1
solver.parameters.random_seed = 42
solver.parameters.max_time_in_seconds = float(sys.argv[1])
built = perf_counter()
status = solver.solve(model)
solved = perf_counter()
header = [start - reading, built - start, solved - built, solver.status_name(status)]
if status not in (cp_model.OPTIMAL, cp_model.FEASIBLE):
    print(*header)
    sys.exit()
print(*header, solver.value(finish), int(solver.best_objective_bound))
for a, b in tasks:
    print(solver.value(a), solver.value(b))
