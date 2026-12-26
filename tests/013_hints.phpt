--TEST--
Scalar and batch hints are optional, replaceable, domain checked and scoped to one model
--FILE--
<?php
$m = new OrTools\CpModel();
$x = $m->newIntVar(-2, 5);
$b = $m->newBoolVar();
$foreign = (new OrTools\CpModel())->newBoolVar();
$m->addHint(variable: $x, value: -1);
$m->addHints(variables: [$x, $b, $b], values: [0, 0, 1]);
$m->addEquality($x, 5);
$m->addEquality($b, 0);
$s = new OrTools\CpSolver();
$r = $s->solve($m);
var_dump($r->values([$b, $x, $x]) === [0, 5, 5]);
$m->clearHints();
$m->addHints([$b, $x], [0, 5]);
foreach ([
    fn() => $m->addHint($b, 2),
    fn() => $m->addHint($x, -3),
    fn() => $m->addHints([$x, $foreign], [0, 1]),
    fn() => $m->addHints([$b], []),
    fn() => $m->addHints([$x], [1.5]),
    fn() => $m->addHints([1 => $x], [1]),
    fn() => $r->values([$foreign]),
    fn() => $r->values([1]),
] as $run) {
    try { $run(); echo "unexpected success\n"; }
    catch (Throwable $e) { echo get_class($e), PHP_EOL; }
}
var_dump($s->solve($m)->values([$x, $b]) === [5, 0]);
?>
--EXPECT--
bool(true)
ValueError
ValueError
ValueError
ValueError
TypeError
ValueError
ValueError
TypeError
bool(true)
