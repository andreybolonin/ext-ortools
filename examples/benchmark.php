<?php

declare(strict_types=1);

require __DIR__.'/job_shop.php';

// Include model construction, search and extraction in each timed run.
foreach ([1, 4, 10] as $copies) {
    $jobs = array_merge(...array_fill(0, $copies, sampleJobs()));
    $times = [];
    for ($i = 0; $i <= 10; ++$i) {
        $begin = hrtime(true);
        $plan = schedule($jobs, 0.5);
        $elapsed = (hrtime(true) - $begin) / 1e6;
        if ($i > 0) {
            $times[] = $elapsed;
        }
    }
    sort($times);
    printf("%d jobs, %d operations, %s, makespan %d min, median %.3f ms\n",
        count($jobs), count($plan['tasks']), $plan['status'], $plan['makespan'],
        ($times[4] + $times[5]) / 2);
}
