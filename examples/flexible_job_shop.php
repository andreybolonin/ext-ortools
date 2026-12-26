<?php

declare(strict_types=1);

use OrTools\CpModel;
use OrTools\CpSolver;

$model = new CpModel();
// Machine A is busy for the first four minutes.
$busy = $model->newIntervalVar($model->newIntVar(0, 0), 4, $model->newIntVar(4, 4));
$start = $model->newIntVar(0, 12);
$end = $model->newIntVar(0, 12);
$a = $model->newBoolVar();
$b = $model->newBoolVar();
$model->addExactlyOne([$a, $b]);
$fast = $model->newOptionalIntervalVar($start, 3, $end, $a);
$slow = $model->newOptionalIntervalVar($start, 5, $end, $b);
$model->addNoOverlap([$busy, $fast]);

// A shared crew has two people. The setup on B requires one minute of lead time.
$model->addCumulative([$busy, $fast, $slow], [1, 2, 1], 2);
$model->addGreaterOrEqual($start, 1)->onlyEnforceIf($b);
$finish = $model->newIntVar(0, 12);
$model->addMaxEquality($finish, [4, $end]);
$model->minimize($finish);

$result = (new CpSolver())->solve($model);
if (!$result->hasSolution()) {
    throw new RuntimeException($result->status());
}
printf("%s machine=%s start=%d end=%d makespan=%d\n",
    $result->status(), $result->value($a) ? 'A' : 'B',
    $result->value($start), $result->value($end), $result->value($finish));
