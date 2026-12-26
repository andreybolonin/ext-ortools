# ext-ortools

Unofficial native PHP bindings for [Google OR-Tools](https://github.com/google/or-tools).
This experimental extension runs CP-SAT in the PHP process. Its first use case is
job shop scheduling. Given a route for each job and one machine per operation,
find the earliest time at which every job can finish.

## Install with PIE

Use [PIE](https://php.github.io/pie/) with 64-bit PHP 8.4 or later, matching
development headers and a C++17 compiler. Install the native OR-Tools library
first. Keep it installed while using the extension.

On macOS with Homebrew:

```sh
brew install or-tools
pie install andreybolonin/ext-ortools
php --ri ortools
```

On Linux, unpack the [OR-Tools 9.15 C++ SDK](https://github.com/google/or-tools/releases/tag/v9.15)
for your distribution and architecture into a permanent location. For example,
if /opt/ortools contains include/ and lib/, run:

```sh
pie install andreybolonin/ext-ortools
php --ri ortools
```

Configure checks an explicit `--with-ortools=/path/to/sdk` first, then
`ORTOOLS_ROOT`, Homebrew, /usr/local, /usr and /opt/ortools.
If PIE targets a different PHP version, pass `--with-php-config="$(command -v php-config)"`
for the intended installation. To check a build without installing, use
`pie build andreybolonin/ext-ortools`.

The [Packagist package](https://packagist.org/packages/andreybolonin/ext-ortools)
provides the PHP extension named `ortools`. Applications using Composer can
require `"ext-ortools": "^0.5"` to check that the module is loaded.

## Build and test manually

Use 64-bit PHP 8.4+ with matching development headers, phpize, Autoconf, Make
and a C++17 compiler. Download the [OR-Tools 9.15 C++ archive](https://github.com/google/or-tools/releases/tag/v9.15)
for your OS and architecture. Extract it and set SDK to the absolute directory
containing include/ and lib/. Keep that directory available at runtime.
The [Linux workflow](.github/workflows/test.yml) includes the complete Ubuntu 24.04 setup.

```sh
export SDK=/absolute/path/to/ortools
phpize
./configure --with-ortools="$SDK"
make -j2
# On Linux, make the SDK shared libraries available to PHP.
export LD_LIBRARY_PATH="$SDK/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
php -n -d extension="$PWD/modules/ortools.so" examples/job_shop.php
NO_INTERACTION=1 REPORT_EXIT_STATUS=1 make test TESTS=tests
```

The example schedules eight operations on three machines. The optimal makespan is
11 minutes. Several schedules may achieve it. See [the full model](examples/job_shop.php)
and [Google's job shop example](https://developers.google.com/optimization/scheduling/job_shop).
Run examples/benchmark.php with the same extension flag to measure model construction,
search and result extraction over ten runs after warmup.

## Two operations on one machine

```php
<?php

use OrTools\CpModel;
use OrTools\CpSolver;

$model = new CpModel();
$finish = $model->newIntVar(0, 10);
$machine = [];
foreach ([3, 5] as $duration) {
    $start = $model->newIntVar(0, 10);
    $end = $model->newIntVar(0, 10);
    $machine[] = $model->newIntervalVar($start, $duration, $end);
    $model->addGreaterOrEqual($finish, $end);
}
$model->addNoOverlap($machine);
$model->minimize($finish);

$solver = new CpSolver();
$solver->setTimeLimit(2.0);
$result = $solver->solve($model);
echo $result->status(), PHP_EOL;
if ($result->hasSolution()) {
    echo $result->value($finish), PHP_EOL; // 8 at optimality
}
```

## Flexible scheduling

[Run the flexible job shop example](examples/flexible_job_shop.php) with the same
extension flag. Machine A needs three minutes but is occupied until minute four.
Machine B takes five minutes and can start at minute one. The optimal choice is
B, finishing at minute six. Both alternatives share start and end variables.

```php
$a = $model->newBoolVar();
$b = $model->newBoolVar();
$model->addExactlyOne([$a, $b]);
$fast = $model->newOptionalIntervalVar($start, 3, $end, $a);
$slow = $model->newOptionalIntervalVar($start, 5, $end, $b);
$model->addGreaterOrEqual($start, 1)->onlyEnforceIf($b);
```

An absent interval imposes no timing equation and uses no resources. Always
check its presence variable before interpreting the endpoints. Read a Boolean
with `$result->value($b)` to get 0 or 1.

| CpModel method | Meaning |
| --- | --- |
| `linearExpr([$x, $b], [3, -2], 5)` | Build an immutable LinearExpr for 3x − 2b + 5. Empty coefficients give unit weights. |
| `addEquality($left, $right)`, `addLessOrEqual(...)`, `addGreaterOrEqual(...)` | Compare two integer constants, IntVar, BoolVar or LinearExpr operands. Each returns a Constraint. |
| `addMaxEquality($finish, $ends)` | Set an IntVar to the maximum of a nonempty array of operands. |
| `addCumulative($intervals, $demands, $capacity)` | Limit the total simultaneous demand. Pass equally sized lists with nonnegative integer demands and a nonnegative integer capacity. |
| `minimize($expr)`, `maximize($expr)` | Set the objective using any of the comparison operand types. A new objective replaces the previous one. |

Use `Constraint::onlyEnforceIf($literal)` on a linear comparison while the
model is alive. Repeated calls require all supplied literals to be true.
This is a one-way implication. A false literal leaves the comparison unrestricted.
In 0.2 the return type of `addGreaterOrEqual()` changes from void to Constraint.
Existing callers that ignore the return value can continue unchanged.

## Search controls and solution quality

Version 0.3 requires 64-bit PHP 8.4 or newer. PHP 8.3 users can install
`pie install andreybolonin/ext-ortools:0.2.0`.

```php
$solver = new OrTools\CpSolver();
$solver->setTimeLimit(30.0);
$solver->setNumWorkers(4);
$solver->setRandomSeed(42);
$solver->setRelativeGapLimit(0.01);
$result = $solver->solve($model);

if ($result->relativeGap() !== null) {
    printf("Objective %.2f, bound %.2f, gap %.2f (%.2f%%)\n",
        $result->objectiveValue(), $result->bestObjectiveBound(),
        $result->absoluteGap(), 100 * $result->relativeGap());
}
printf("%.3f seconds, %d branches, %d conflicts\n",
    $result->wallTime(), $result->numBranches(), $result->numConflicts());
```

- Settings persist across solves on the same solver. The default is one search
  worker. Zero lets CP-SAT choose. Each PHP process has its own search workers,
  so account for concurrent requests when choosing a count. A fixed signed
  32-bit seed cannot guarantee repeatable parallel search.
- The [relative gap limit](https://github.com/google/or-tools/blob/v9.15/ortools/sat/sat_parameters.proto)
  defaults to zero. A finite, nonnegative fraction such as 0.01 allows a 1% gap.
  CP-SAT may report OPTIMAL when this tolerance is met. Check the actual gap
  before claiming an exact optimum. A time limit can return FEASIBLE sooner.
- For a minimization the bound is a lower bound. For a maximization it is an
  upper bound. The absolute gap is the distance between the incumbent objective
  and this bound. The relative gap divides it by `max(1, abs(objective))`.
  Adding a constant to the objective can change this ratio. Both values and
  both gaps are nullable floats and return null for a model without an objective
  or a response without a solution. Large integers above 2^53 can lose precision
  in these metrics. Use `value()` for exact integer variable values.
- Wall time is measured by CP-SAT in seconds. In parallel search, branch and
  conflict counters describe the first subsolver, as specified by the
  [response protocol](https://github.com/google/or-tools/blob/v9.15/ortools/sat/cp_model.proto).

Run [solver_stats.php](examples/solver_stats.php) to compare a 20% tolerance
with exact search on the same job shop. A 12-minute schedule with a bound of
10 minutes has a 16.67% gap. The exact minimum is 11 minutes. The first
schedule found may vary with the solver version and search configuration.

## Warm starts and intermediate solutions

The [warm start example](examples/warm_start.php) accepts a list of existing
operations, checks route order and machine availability, and keeps the original
plan unless a verified candidate finishes earlier. If the busiest machine
or longest route already proves the minimum, it returns immediately. It models
fixed machines with positive integer durations. Do not apply it to a schedule
with calendars, setups or other constraints absent from this model.

```php
$model = new OrTools\CpModel();
$x = $model->newIntVar(0, 100);
$y = $model->newIntVar(0, 100);
$model->addGreaterOrEqual($model->linearExpr([$x, $y]), 30);
$model->minimize($x);
$model->addHints([$x, $y], [10, 20]);

$solver = new OrTools\CpSolver();
$solver->setMaxDeterministicTime(1.0);
$result = $solver->solve($model, onSolution: function ($current) use ($solver, $x, $y) {
    [$a, $b] = $current->values([$x, $y]);
    if ($a <= 5) {
        $solver->stopSearch();
    }
});
if ($result->hasSolution()) {
    var_dump($result->values([$x, $y]), $result->deterministicTime());
}
```

- Use `addHint($variable, $value)` for a single integer or Boolean variable.
  `addHints()` takes equal length lists and validates the whole batch before
  applying it. Values must be integers in each variable's domain (0 or 1 for
  Booleans). The last hint for a variable wins. Use `clearHints()` to reset.
  Hints guide search. They do not enforce a constraint or guarantee a solution.
- `values()` returns a list in iteration order. A solution callback receives a
  separate response snapshot. It requires exactly one worker and copies the
  model before solving so changes take effect only on the next solve. Avoid
  retaining large numbers of snapshots. A callback exception stops the search
  and propagates to the caller. Reusing the active solver recursively is an error.
- `stopSearch()` requests a cooperative stop after the current callback returns.
  Outside an observed solve it has no effect. It cannot interrupt a long phase
  before the first solution. A solve without a callback still supports parallel
  search and avoids the observer copy.
- Deterministic time measures CP-SAT work in solver units. It is independent of
  wall-clock seconds. Both limits apply when configured. Neither guarantees a
  hard deadline. See the [paired trials](benchmarks/README.md#warm-starts-in-v050).

## Semantics and limits

- All times in a model use the same integer unit. Bounds are inclusive.
  Each present interval enforces start + duration = end. To require a particular
  order, constrain the next start to be greater than or equal to the previous end.
- A variable belongs to one model. Each response is a snapshot and only accepts
  integer variables present at solve time. Native objects cannot be cloned or serialized.
- OPTIMAL and FEASIBLE both provide values.
  INFEASIBLE, UNKNOWN and MODEL_INVALID have no readable solution.
- Solving blocks the calling PHP worker. The search defaults
  to a 30-second solver limit. The limit excludes PHP model building and result extraction.
  Native allocations can exceed the memory reported by PHP.
- This prototype supports fixed durations, optional intervals and a single
  integer objective. Routing and continuous linear programming are outside
  the current scope. The PHP API can change before a stable release.

## Benchmarks

See the [job shop comparison](benchmarks/README.md) for PHP, Python and C++
measurements from 100 to 100,000 operations, raw data and reproduction steps.

## License

The binding is [MIT licensed](LICENSE). OR-Tools is an external dependency
under [Apache 2.0](https://github.com/google/or-tools/blob/v9.15/LICENSE).
The SDK and its dependencies are distributed separately.
