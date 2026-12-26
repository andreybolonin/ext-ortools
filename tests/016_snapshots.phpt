--TEST--
A complete hint yields a usable incumbent and callbacks can retain independent snapshots
--FILE--
<?php
require __DIR__.'/../examples/job_shop.php';
[$m, $finish, $tasks] = buildJobShop(sampleJobs());
$vars = [];
foreach ($tasks as [, , , $a, $b]) {
    $vars[] = $a;
    $vars[] = $b;
}
$m->addHints($vars, [0, 3, 3, 5, 5, 7, 3, 5, 7, 8, 9, 13, 5, 9, 9, 12]);
$m->addHint($finish, 13);
$seen = [];
$s = new OrTools\CpSolver();
$result = $s->solve($m, function ($current) use ($m, $finish, &$seen) {
    if (!$seen) {
        $m->clearHints();
        $m->addEquality($finish, 1);
    }
    $seen[] = $current;
});
var_dump($result->value($finish), $s->solve($m)->status());
unset($m, $result, $s);
var_dump($seen[0]->value($finish) <= 13, end($seen)->value($finish));
?>
--EXPECT--
int(11)
string(10) "INFEASIBLE"
bool(true)
int(11)
