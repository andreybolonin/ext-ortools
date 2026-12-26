--TEST--
Validate the baseline, retain it on timeout and bypass search at a proven lower bound
--FILE--
<?php
require __DIR__.'/../examples/warm_start.php';
$jobs = [[[0, 3]], [[1, 2]]];
$rows = [[1, 0, 1, 3, 5], [0, 0, 0, 0, 3]];
$s = new OrTools\CpSolver();
$s->setTimeLimit(1e-12);
$plan = improveSchedule($jobs, $rows, $s, false);
var_dump($plan['tasks'] === $rows);
$plan = improveSchedule($jobs, $rows, new OrTools\CpSolver());
var_dump($plan['makespan'], improveSchedule($jobs, $plan['tasks'], $s)['status']);
foreach ([
    [$jobs, [$rows[0]]],
    [$jobs, [...$rows, $rows[0]]],
    [[[[0, 3]], [[0, 2]]], [[0, 0, 0, 0, 3], [1, 0, 0, 1, 3]]],
    [[[[0, 3], [1, 2]]], [[0, 0, 0, 0, 3], [0, 1, 1, 1, 3]]],
] as [$input, $invalid]) {
    try { improveSchedule($input, $invalid, $s); }
    catch (InvalidArgumentException $e) { echo "invalid\n"; }
}
?>
--EXPECT--
bool(true)
int(3)
string(13) "BOUND_MATCHED"
invalid
invalid
invalid
invalid
