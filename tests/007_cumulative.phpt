--TEST--
Cumulative capacity permits two simultaneous tasks but excludes three
--FILE--
<?php
foreach ([3, 2] as $capacity) {
    $m = new OrTools\CpModel();
    $tasks = $ends = [];
    for ($i = 0; $i < 3; ++$i) {
        $tasks[] = $m->newIntervalVar($m->newIntVar(0, 6), 2, $ends[] = $m->newIntVar(2, 6));
    }
    $m->addCumulative($tasks, [1, 1, 1], $capacity);
    $m->addMaxEquality($end = $m->newIntVar(0, 6), $ends);
    $m->minimize($end);
    var_dump((new OrTools\CpSolver())->solve($m)->value($end));
}
?>
--EXPECT--
int(2)
int(4)
