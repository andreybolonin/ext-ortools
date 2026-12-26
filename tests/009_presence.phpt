--TEST--
An absent interval leaves its endpoints free and consumes no capacity
--FILE--
<?php
$m = new OrTools\CpModel();
$x = $m->newIntVar(0, 0);
$b = $m->newBoolVar();
$other = $m->newBoolVar();
$m->addExactlyOne([$b, $other]);
$i = $m->newOptionalIntervalVar(start: $x, duration: 1, end: $x, presence: $b);
$m->addCumulative([$i], [2], 1);
$m->maximize($m->linearExpr([$b, $other], [10, 1]));
$r = (new OrTools\CpSolver())->solve($m);
var_dump($r->value($b), $r->value($other));
foreach ([
    fn() => $m->newIntervalVar($x, 1, $x, $b),
    fn() => $m->newOptionalIntervalVar($x, 1, $x),
    fn() => $m->newOptionalIntervalVar($x, 1, $x, $x),
] as $run) {
    try { $run(); } catch (Throwable $e) { echo get_class($e), PHP_EOL; }
}
?>
--EXPECT--
int(0)
int(1)
ArgumentCountError
ArgumentCountError
TypeError
