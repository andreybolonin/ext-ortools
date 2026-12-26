<?php

declare(strict_types=1);

use OrTools\CpModel;
use OrTools\CpSolver;

// Each operation is [machine, duration in minutes]. Operations in a job run in order.
function sampleJobs(): array
{
    return [
        [[0, 3], [1, 2], [2, 2]],
        [[0, 2], [2, 1], [1, 4]],
        [[1, 4], [2, 3]],
    ];
}

function buildJobShop(array $jobs, ?int $upperBound = null): array
{
    $model = new CpModel();
    $horizon = 0;
    foreach ($jobs as $job) {
        $horizon += array_sum(array_column($job, 1));
    }

    $horizon = $upperBound ?? $horizon;
    $finish = $model->newIntVar(0, $horizon);
    $machines = $tasks = [];
    foreach ($jobs as $j => $job) {
        $previous = null;
        foreach ($job as $i => [$machine, $duration]) {
            $start = $model->newIntVar(0, $horizon);
            $end = $model->newIntVar(0, $horizon);
            $machines[$machine][] = $model->newIntervalVar($start, $duration, $end);
            if ($previous !== null) {
                $model->addGreaterOrEqual($start, $previous);
            }
            $tasks[] = [$j, $i, $machine, $start, $end];
            $previous = $end;
        }
        $model->addGreaterOrEqual($finish, $previous);
    }
    foreach ($machines as $intervals) {
        $model->addNoOverlap($intervals);
    }
    $model->minimize($finish);

    return [$model, $finish, $tasks];
}

function schedule(array $jobs, float $seconds = 5.0): array
{
    [$model, $finish, $tasks] = buildJobShop($jobs);
    $solver = new CpSolver();
    $solver->setTimeLimit($seconds);
    $solution = $solver->solve($model);
    if (!$solution->hasSolution()) {
        throw new RuntimeException('No schedule available ('.$solution->status().')');
    }

    $rows = [];
    foreach ($tasks as [$j, $i, $machine, $start, $end]) {
        $rows[] = [$j, $i, $machine, $solution->value($start), $solution->value($end)];
    }

    return ['status' => $solution->status(), 'makespan' => $solution->value($finish), 'tasks' => $rows];
}

if (realpath($_SERVER['SCRIPT_FILENAME']) === __FILE__) {
    $plan = schedule(sampleJobs());
    printf("%s, makespan %d minutes\n", $plan['status'], $plan['makespan']);
    echo "Job  Step  Machine  Start  End\n";
    foreach ($plan['tasks'] as $row) {
        printf("%3d  %4d  %7d  %5d  %3d\n", ...$row);
    }
}
