# Job shop benchmark

This synthetic workload compares three bindings to OR-Tools CP-SAT 9.15.6755.
Each job has ten ordered operations on ten distinct machines sampled from twenty.
Processing times are uniform integers from 1 to 60 minutes. Each machine
handles one operation at a time. The objective is the last completion time
(makespan). There are no shift calendars, changeovers, release dates, alternative
routes or material constraints. These results do not predict factory throughput.

## Reproduce

On macOS or Linux, first build [ext-ortools](../README.md#build-and-test-manually)
with the official C++ SDK. Use the same SDK for the C++ runner. From this directory:

```sh
export ORTOOLS_ROOT=/absolute/path/to/ortools
python3.13 -m venv /tmp/ortools-bench
. /tmp/ortools-bench/bin/activate
pip install --only-binary=:all: -r requirements.txt
sh build.sh
python -m unittest
python run.py --sizes 100 --runs 1
python run.py > /tmp/measurements.csv
python summarize.py < /tmp/measurements.csv
python reference.py
```

The runner uses ../modules/ortools.so by default. Override ORTOOLS_SO to use
another local build. Use `--languages php cpp`, `--sizes 100 1000`, `--runs 3`
and `--seconds 5` to change the matrix. Use the same parameters for comparisons.
Allow several minutes and enough RAM for the native solver. PHP runs without
php.ini and with the PHP allocator limit disabled in each benchmark subprocess.

## Method

The parent generates the input once per size with Python seed 42. Larger
instances extend the smaller ones. All three programs read the same file,
create the same variables, precedence and no-overlap constraints in the same
order, and minimize one integer variable. Each search uses one worker, seed 42,
zero relative tolerance and a five-second solver limit by default.

Each trial launches a new process. The first language rotates each round.
Read time covers parsing, model time includes solver configuration, and solve
time covers the public solve call. Process time also includes startup, imports,
printing the solution and shutdown. It excludes input generation and independent
validation in the parent. Peak RSS from wait4 includes the runtime, native
libraries and solver. The parent converts bytes on macOS and KiB on Linux to MiB.
Every schedule is checked for operation count, duration, route order, machine
overlap and makespan. An invalid or infeasible model fails the run. UNKNOWN
leaves solution metrics blank. The solver limit can be exceeded during cleanup.

The reference in [reference.py](reference.py) independently dispatches the next
operation of the earliest ready job, appending it to its machine. The maximum
of the longest job and the busiest machine load is a lower bound. Matching this
bound proves optimality. The benchmark never supplies this schedule or bound
to CP-SAT. Gap percentages use the solver's own bound.

## Results for v0.4.0

Apple M2, 16 GiB RAM, macOS 27.2 arm64, Apple Clang 21.0.0 (-O2),
PHP 8.6.1 and Python 3.13.18 (NumPy 2.5.5, pandas 3.1.2).
One untimed 100-operation warmup per language preceded the matrix.
Values below are medians of three trials per cell from [results.csv](results.csv).
A separate command regenerates the [reference bounds](bounds.csv).

| Operations | Limit (s) | Binding | Read ms | Model ms | Solve ms | Process ms | Peak MiB | Status | Makespan min | Gap % |
|---:|---:|:---|---:|---:|---:|---:|---:|:---|:---|:---|
| 100 | 5.0 | cpp | 0.138 | 0.084 | 22.137 | 114.240 | 27.550 | 3 × OPTIMAL | 441 | 0.0 |
| 100 | 5.0 | php | 0.025 | 0.119 | 22.035 | 182.818 | 47.000 | 3 × OPTIMAL | 441 | 0.0 |
| 100 | 5.0 | python | 0.063 | 1.034 | 22.783 | 371.860 | 92.110 | 3 × OPTIMAL | 441 | 0.0 |
| 1000 | 5.0 | cpp | 1.284 | 0.512 | 233.133 | 327.414 | 43.940 | 3 × OPTIMAL | 1872 | 0.0 |
| 1000 | 5.0 | php | 0.133 | 0.792 | 230.003 | 392.687 | 63.530 | 3 × OPTIMAL | 1872 | 0.0 |
| 1000 | 5.0 | python | 0.404 | 7.450 | 231.123 | 581.110 | 108.940 | 3 × OPTIMAL | 1872 | 0.0 |
| 10000 | 5.0 | cpp | 12.856 | 4.114 | 5001.020 | 5113.893 | 313.890 | 3 × UNKNOWN | — | — |
| 10000 | 5.0 | php | 1.255 | 6.962 | 5000.695 | 5175.719 | 337.020 | 3 × UNKNOWN | — | — |
| 10000 | 5.0 | python | 3.876 | 69.891 | 5001.787 | 5427.282 | 385.170 | 3 × UNKNOWN | — | — |
| 100000 | 5.0 | cpp | 126.387 | 34.884 | 5008.920 | 5284.387 | 636.840 | 3 × UNKNOWN | — | — |
| 100000 | 5.0 | php | 12.803 | 72.429 | 4985.802 | 5275.399 | 683.110 | 3 × UNKNOWN | — | — |
| 100000 | 5.0 | python | 40.070 | 735.365 | 5008.478 | 6271.296 | 763.860 | 3 × UNKNOWN | — | — |

For 100,000 operations, PHP built the model in 72.4 ms versus 735.4 ms in
Python and 34.9 ms in C++. The five-second search dominated all three runs.
Process time includes differences in parsing (in particular C++ formatted
stream extraction), dynamic linking and imports. These measurements do not
establish a difference in the speed of the underlying CP-SAT solver.

| Operations | Independent lower bound (min) | Dispatch (min) | CP-SAT (min) |
|---:|---:|---:|---:|
| 100 | 355 | 552 | 441 |
| 1,000 | 1,872 | 1,908 | 1,872 |
| 10,000 | 15,940 | 15,940 | — |
| 100,000 | 155,993 | 155,993 | — |

At the two larger sizes, dispatch happened to match the lower bound. CP-SAT
returned no incumbent under the configured limit. This combination makes the
instances useful for measuring model overhead and time to first solution,
but weak for comparing the quality of competing optimization algorithms.

## Warm starts in v0.5.0

Run `python warm_start.py > /tmp/paired.csv` from this directory and pipe the
file to `python summarize.py`. The [24 trials](warm_start.csv) use the same
synthetic inputs, PHP 8.6.1, M2 and OR-Tools 9.15.6755. Each pair alternates
the starting order. Both models have the same horizon and constraints. Only
the hinted model receives the dispatch schedule, including every start, end
and the makespan. Dispatch and its validation run separately in Python.
These runs intentionally bypass the early return in the warm start example.

| Operations | Dispatch (min) | No hints (min) | Hinted (min) | Solve ms without hints | Solve ms with hints |
|---:|---:|---:|---:|---:|---:|
| 100 | 552 | 441 | 441 | 22.35 | 18.69 |
| 1,000 | 1,908 | 1,872 | 1,907 | 230.86 | 5,000.73 |
| 10,000 | 15,940 | — | 15,940 | 5,000.83 | 5,969.33 |
| 100,000 | 155,993 | — | 155,993 | 5,005.19 | 21,493.71 |

Solve times are medians of three trials. At 1,000 operations a hint led to a
worse result within the same nominal limit. At 10,000 and 100,000, CP-SAT
returned a feasible plan only with hints. Dispatch had already matched the
independent lower bound. CP-SAT did not prove that bound during the hinted
runs. Its internal gap therefore remained positive. The 100,000-operation
runs also show a substantial overrun of the configured five-second limit.
