--TEST--
Time limits and variable identity across consecutive models
--FILE--
<?php
$solver = new OrTools\CpSolver();
$solver->setTimeLimit(seconds: 1.0);
for ($n = 0; $n < 50; ++$n) {
    $m = new OrTools\CpModel();
    $start = $m->newIntVar(0, 0);
    $end = $m->newIntVar(0, 100);
    $i = $m->newIntervalVar($start, $n, $end);
    $m->addNoOverlap([&$i]);
    $solution = $solver->solve($m);
    if ($solution->value($end) !== $n) {
        throw new Exception('Invalid end time');
    }
    unset($m);
}
echo "ok\n";
?>
--EXPECT--
ok
