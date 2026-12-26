--TEST--
Input validation, model ownership and handle lifetime
--FILE--
<?php
$a = new OrTools\CpModel();
$b = new OrTools\CpModel();
$x = $a->newIntVar(1, 3);
$y = $b->newIntVar(0, 1);
$i = $a->newIntervalVar($x, 1, $a->newIntVar(2, 4));
$s = new OrTools\CpSolver();
foreach ([
    fn() => $a->newIntVar(1, 0),
    fn() => $a->newIntVar(PHP_INT_MIN, PHP_INT_MAX),
    fn() => $a->newIntervalVar($x, -1, $x),
    fn() => $a->newIntervalVar($x, 1, $y),
    fn() => $a->addGreaterOrEqual($x, $y),
    fn() => $b->addNoOverlap([$i]),
    fn() => $b->minimize($x),
    fn() => $s->solve($a)->value($y),
    fn() => $s->setTimeLimit(0),
    fn() => $s->setTimeLimit(NAN),
    fn() => $s->setTimeLimit(INF),
    fn() => $a->addNoOverlap([$i, 1]),
    fn() => clone $x,
    fn() => serialize($a),
    fn() => new OrTools\IntervalVar(),
] as $run) {
    try { $run(); echo "unexpected success\n"; }
    catch (Throwable $e) { echo get_class($e), PHP_EOL; }
}
?>
--EXPECT--
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
TypeError
Error
Exception
Error
