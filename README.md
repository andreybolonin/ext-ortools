# ext-ortools

Unofficial native PHP bindings for [Google OR-Tools](https://github.com/google/or-tools).
This experimental extension runs CP-SAT in the PHP process. Its first use case is
job shop scheduling. Given a route for each job and one machine per operation,
find the earliest time at which every job can finish.

## Build and test

Use 64-bit PHP 8.3+ with matching development headers, phpize, Autoconf, Make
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

## Semantics and limits

- All times in a model use the same integer unit. Bounds are inclusive.
  Each interval enforces start + duration = end. To require a particular
  order, constrain the next start to be greater than or equal to the previous end.
- A variable belongs to one model. Each response is a snapshot and only accepts
  integer variables present at solve time. Native objects cannot be cloned or serialized.
- OPTIMAL and FEASIBLE both provide values. Only OPTIMAL proves the minimum.
  INFEASIBLE, UNKNOWN and MODEL_INVALID have no readable solution.
- Solving blocks the calling PHP worker. The search uses one worker and defaults
  to a 30-second solver limit. The limit excludes PHP model building and result extraction.
  Native allocations can exceed the memory reported by PHP.
- This prototype supports fixed durations, mandatory intervals and a single
  integer objective. Routing, linear solver APIs and optional intervals are outside
  the current scope. The PHP API can change before a stable release.

## License

The binding is [MIT licensed](LICENSE). OR-Tools is an external dependency
under [Apache 2.0](https://github.com/google/or-tools/blob/v9.15/LICENSE).
The SDK and its dependencies are distributed separately.
