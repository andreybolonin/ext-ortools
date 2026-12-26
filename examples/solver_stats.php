<?php

declare(strict_types=1);

use OrTools\CpSolver;

require __DIR__.'/job_shop.php';

$jobs = sampleJobs();
[$model] = buildJobShop($jobs);
$solver = new CpSolver();
$solver->setTimeLimit(5.0);
$solver->setRandomSeed(42);

foreach ([[1, 0.2], [1, 0.0], [4, 0.0]] as [$workers, $limit]) {
    $solver->setNumWorkers($workers);
    $solver->setRelativeGapLimit($limit);
    $result = $solver->solve($model);
    printf("Workers %d, limit %.1f%%, %s, %.3f ms, %d branches, %d conflicts\n",
        $workers, 100 * $limit, $result->status(), $result->wallTime() * 1000,
        $result->numBranches(), $result->numConflicts());
    if ($result->hasSolution()) {
        printf("  Makespan %.0f min, lower bound %.0f min, gap %.0f min (%.2f%%)\n",
            $result->objectiveValue(), $result->bestObjectiveBound(),
            $result->absoluteGap(), 100 * $result->relativeGap());
    }
}
