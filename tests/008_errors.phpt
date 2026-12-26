--TEST--
Reject invalid inputs before changing the model and guard expired constraints
--FILE--
<?php
$m = new OrTools\CpModel();
$other = new OrTools\CpModel();
$x = $m->newIntVar(0, 1);
$b = $m->newBoolVar();
$foreign = $other->newBoolVar();
$i = $m->newIntervalVar($x, 1, $m->newIntVar(1, 2));
$c = $m->addEquality($x, 1);
foreach ([
    fn() => $m->newOptionalIntervalVar($x, 1, $x, $foreign),
    fn() => $m->addExactlyOne([$b, $foreign]),
    fn() => $m->addExactlyOne([$x]),
    fn() => $m->linearExpr([$x], [1, 2]),
    fn() => $m->linearExpr([$x], [1.5]),
    fn() => $m->linearExpr([$x], [PHP_INT_MIN]),
    fn() => $m->maximize($other->linearExpr([$foreign])),
    fn() => $m->addMaxEquality($x, []),
    fn() => $m->addMaxEquality($x, [$foreign]),
    fn() => $m->addCumulative([$i, $i], [2, -1], 1),
    fn() => $m->addCumulative([$i], [], 1),
    fn() => $m->addCumulative([$i], [1], -1),
    fn() => $m->addLessOrEqual($x, '1'),
    fn() => $c->onlyEnforceIf($foreign),
] as $run) {
    try { $run(); echo "unexpected success\n"; }
    catch (Throwable $e) { echo get_class($e), PHP_EOL; }
}
unset($run);
echo (new OrTools\CpSolver())->solve($m)->status(), PHP_EOL;
unset($m);
try { $c->onlyEnforceIf($b); } catch (Error $e) { echo $e->getMessage(), PHP_EOL; }
?>
--EXPECT--
ValueError
ValueError
TypeError
ValueError
TypeError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
ValueError
TypeError
ValueError
OPTIMAL
The constraint model has been released
