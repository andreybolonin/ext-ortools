--TEST--
Gap metrics and parallel search with solver reuse
--FILE--
<?php
require __DIR__.'/../examples/job_shop.php';
[$m, $finish] = buildJobShop(sampleJobs());
$s = new OrTools\CpSolver();
$s->setRandomSeed(seed: 42);
$s->setNumWorkers(workers: 1);
$s->setRelativeGapLimit(limit: 0.20);
$early = $s->solve($m);
$s->setRelativeGapLimit(0.0);
$s->setNumWorkers(2);
$exact = $s->solve($m);
var_dump($exact->objectiveValue(), $exact->bestObjectiveBound(), $exact->relativeGap());
$cost = $early->value($finish);
$bound = $early->bestObjectiveBound();
// Different solver versions can find different incumbents before stopping.
var_dump($early->objectiveValue() === (float) $cost,
    $bound <= 11 && $cost >= 11,
    $early->absoluteGap() === $cost - $bound,
    $early->relativeGap() === ($cost - $bound) / $cost,
    $early->relativeGap() <= 0.20);
?>
--EXPECT--
float(11)
float(11)
float(0)
bool(true)
bool(true)
bool(true)
bool(true)
bool(true)
