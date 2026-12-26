--TEST--
Repeated solves preserve earlier results and reject infeasible value reads
--FILE--
<?php
$m = new OrTools\CpModel();
$x = $m->newIntVar(lower: -7, upper: 10);
$m->minimize($x);
$s = new OrTools\CpSolver();
$first = $s->solve($m);
$y = $m->newIntVar(11, 11);
$m->addGreaterOrEqual($x, $y);
$second = $s->solve($m);
echo $second->status(), PHP_EOL;
var_dump($second->hasSolution());
try { $second->value($x); } catch (Error $e) { echo $e->getMessage(), PHP_EOL; }
try { $first->value($y); } catch (ValueError $e) { echo $e->getMessage(), PHP_EOL; }
unset($s, $m);
var_dump($first->value($x));
?>
--EXPECT--
INFEASIBLE
bool(false)
No feasible solution available
Variable was not part of this solve
int(-7)
