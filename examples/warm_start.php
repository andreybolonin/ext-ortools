<?php

declare(strict_types=1);

use OrTools\CpSolver;

require_once __DIR__.'/job_shop.php';

// Rows are [job, operation, machine, start, end] in integer minutes.
// This checks only the constraints in buildJobShop(), with no calendars or setups.
function checkSchedule(array $jobs, array $rows): array
{
    $times = $busy = $load = [];
    foreach ($rows as $row) {
        if (!is_array($row) || !array_is_list($row) || count($row) !== 5 || count(array_filter($row, 'is_int')) !== 5) {
            throw new InvalidArgumentException('Expected five integers per operation');
        }
        [$job, $op, $machine, $start, $end] = $row;
        if ($start < 0 || $end <= $start || isset($times[$job][$op]) ||
            ($jobs[$job][$op] ?? null) !== [$machine, $end - $start]) {
            throw new InvalidArgumentException('Invalid or duplicate operation');
        }
        $times[$job][$op] = [$start, $end];
        $busy[$machine][] = [$start, $end];
        $load[$machine] = ($load[$machine] ?? 0) + $end - $start;
    }
    if (!$jobs || !$times) {
        throw new InvalidArgumentException('Empty schedule');
    }
    $bound = max($load);
    $makespan = 0;
    foreach ($jobs as $job => $route) {
        if (!$route) {
            throw new InvalidArgumentException('Empty route');
        }
        $last = 0;
        foreach ($route as $op => $_) {
            if (!isset($times[$job][$op]) || $times[$job][$op][0] < $last) {
                throw new InvalidArgumentException('Missing or out-of-order operation');
            }
            $last = $times[$job][$op][1];
        }
        $makespan = max($makespan, $last);
        $bound = max($bound, array_sum(array_column($route, 1)));
    }
    foreach ($busy as $slots) {
        sort($slots);
        $last = 0;
        foreach ($slots as [$start, $end]) {
            if ($start < $last) {
                throw new InvalidArgumentException('Machine overlap');
            }
            $last = $end;
        }
    }

    return [$times, $makespan, $bound];
}

function improveSchedule(array $jobs, array $baseline, CpSolver $solver, bool $useHints = true): array
{
    [$times, $cost, $bound] = checkSchedule($jobs, $baseline);
    $fallback = ['tasks' => $baseline, 'makespan' => $cost, 'source' => 'baseline'];
    if ($bound === $cost) {
        return $fallback + ['status' => 'BOUND_MATCHED'];
    }

    [$model, $finish, $tasks] = buildJobShop($jobs, $cost);
    $vars = $values = [];
    foreach ($tasks as [$job, $op, , $a, $b]) {
        $vars[] = $a;
        $vars[] = $b;
        if ($useHints) {
            [$values[], $values[]] = $times[$job][$op];
        }
    }
    if ($useHints) {
        $model->addHints($vars, $values);
        $model->addHint($finish, $cost);
    }
    $result = $solver->solve($model);
    $fallback['status'] = $result->status();
    if (!$result->hasSolution() || $result->value($finish) >= $cost) {
        return $fallback;
    }
    $values = $result->values($vars);
    $rows = [];
    foreach ($tasks as $i => [$job, $op, $machine]) {
        $rows[] = [$job, $op, $machine, $values[2 * $i], $values[2 * $i + 1]];
    }
    [, $candidate] = checkSchedule($jobs, $rows);

    return ['tasks' => $rows, 'makespan' => $candidate, 'source' => 'solver', 'status' => $result->status()];
}

if (realpath($_SERVER['SCRIPT_FILENAME']) === __FILE__) {
    $baseline = [
        [0, 0, 0, 0, 3], [0, 1, 1, 3, 5], [0, 2, 2, 5, 7],
        [1, 0, 0, 3, 5], [1, 1, 2, 7, 8], [1, 2, 1, 9, 13],
        [2, 0, 1, 5, 9], [2, 1, 2, 9, 12],
    ];
    $plan = improveSchedule(sampleJobs(), $baseline, new CpSolver());
    printf("13 min -> %d min (%s)\n", $plan['makespan'], $plan['status']);
}
