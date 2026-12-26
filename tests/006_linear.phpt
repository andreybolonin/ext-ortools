--TEST--
Weighted integer and Boolean expressions, conditional equality and both objectives
--FILE--
<?php
$m = new OrTools\CpModel();
$x = $m->newIntVar(0, 10);
$y = $m->newIntVar(0, 10);
$b = $m->newBoolVar();
$m->addEquality($b, 0);
$c = $m->addEquality($x, 0);
$m->addEquality($m->linearExpr([$x, $y], constant: 1), 8);
$m->addLessOrEqual($m->linearExpr([$x, $y], [2, 1]), 11);
$c->onlyEnforceIf($b);
$score = $m->linearExpr([$x, $y, $b], [3, -1, 2], 5);
$z = $m->newIntVar(-10, 50);
$m->addMaxEquality($z, [$score, 1]);
$s = new OrTools\CpSolver();
$m->maximize($score);
$r = $s->solve($m);
var_dump($r->value($x), $r->value($y), $r->value($z));
$m->minimize($score);
$r = $s->solve($m);
var_dump($r->value($x), $r->value($y), $r->value($z));
?>
--EXPECT--
int(4)
int(3)
int(14)
int(0)
int(7)
int(1)
