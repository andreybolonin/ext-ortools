--TEST--
Objective metrics follow the response snapshot for either optimization direction
--FILE--
<?php
$s = new OrTools\CpSolver();
$m = new OrTools\CpModel();
$x = $m->newIntVar(-10, 0);
$plain = $s->solve($m);
$m->minimize($x);
$min = $s->solve($m);
$m->maximize($x);
$max = $s->solve($m);
$m->addEquality($x, 1);
$impossible = $s->solve($m);
unset($m, $s);
foreach ([$plain, $min, $max, $impossible] as $r) {
    if ($r->wallTime() < 0 || $r->numBranches() < 0 || $r->numConflicts() < 0) {
        throw new Exception('Invalid solver statistics');
    }
    echo $r->status(), PHP_EOL;
    var_dump($r->objectiveValue(), $r->bestObjectiveBound(), $r->absoluteGap(), $r->relativeGap());
}
?>
--EXPECT--
OPTIMAL
NULL
NULL
NULL
NULL
OPTIMAL
float(-10)
float(-10)
float(0)
float(0)
OPTIMAL
float(0)
float(0)
float(0)
float(0)
INFEASIBLE
NULL
NULL
NULL
NULL
