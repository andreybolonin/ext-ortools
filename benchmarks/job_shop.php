<?php

declare(strict_types=1);

use OrTools\CpModel;
use OrTools\CpSolver;

$reading = hrtime(true);
[$count, $machines, $steps, $horizon] = fscanf(STDIN, '%d %d %d %d');
$ids = $durations = [];
for ($i = 0; $i < $count; ++$i) {
    [$ids[], $durations[]] = fscanf(STDIN, '%d %d');
}
$hinted = ($argv[1] ?? null) === '--hinted';
if ($hinted) {
    $from = $to = [];
    for ($i = 0; $i < $count; ++$i) {
        [$from[], $to[]] = fscanf(STDIN, '%d %d');
    }
}
$start = hrtime(true);
$model = new CpModel();
$finish = $model->newIntVar(0, $horizon);
$busy = array_fill(0, $machines, []);
$starts = $ends = [];
for ($i = 0; $i < $count; ++$i) {
    $machine = $ids[$i];
    $duration = $durations[$i];
    $a = $starts[] = $model->newIntVar(0, $horizon);
    $b = $ends[] = $model->newIntVar(0, $horizon);
    $busy[$machine][] = $model->newIntervalVar($a, $duration, $b);
    if ($i % $steps) {
        $model->addGreaterOrEqual($a, $ends[$i - 1]);
    }
    if (($i + 1) % $steps === 0) {
        $model->addGreaterOrEqual($finish, $b);
    }
}
foreach ($busy as $intervals) {
    if ($intervals) {
        $model->addNoOverlap($intervals);
    }
}
$model->minimize($finish);
if ($hinted) {
    $model->addHints($starts, $from);
    $model->addHints($ends, $to);
    $model->addHint($finish, max($to));
}
$solver = new CpSolver();
$solver->setNumWorkers(1);
$solver->setRandomSeed(42);
$solver->setTimeLimit((float) $argv[$argc - 1]);
$built = hrtime(true);
$result = $solver->solve($model);
$solved = hrtime(true);
printf("%.9f %.9f %.9f %s", ($start - $reading) / 1e9, ($built - $start) / 1e9, ($solved - $built) / 1e9, $result->status());
if (!$result->hasSolution()) {
    echo PHP_EOL;
    exit;
}
printf(" %d %d\n", $result->value($finish), $result->bestObjectiveBound());
foreach ($starts as $i => $a) {
    printf("%d %d\n", $result->value($a), $result->value($ends[$i]));
}
