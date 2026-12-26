--TEST--
A solution callback may keep snapshots, stop search and throw without poisoning subsequent solves
--FILE--
<?php
require __DIR__.'/../examples/job_shop.php';
[$m, $finish] = buildJobShop(sampleJobs());
$s = new OrTools\CpSolver();
$s->setMaxDeterministicTime(limit: 1.0);
$seen = [];
$r = $s->solve($m, onSolution: function (OrTools\CpSolverResponse $current) use ($s, $m, &$seen) {
    $seen[] = $current;
    try { $s->solve($m); } catch (Error $e) { echo $e->getMessage(), PHP_EOL; }
    $s->stopSearch();
});
var_dump(count($seen), $r->hasSolution(), $r->deterministicTime() >= 0);
try {
    $s->solve($m, static function () { throw new RuntimeException("callback failure"); });
} catch (RuntimeException $e) { echo $e->getMessage(), PHP_EOL; }
$s->stopSearch();
var_dump($s->solve($m, null)->value($finish));
foreach ([0, 2] as $workers) {
    $s->setNumWorkers($workers);
    try { $s->solve($m, fn() => null); } catch (ValueError $e) { echo "guarded\n"; }
}
foreach ([0, -1, INF, NAN] as $limit) {
    try { $s->setMaxDeterministicTime($limit); } catch (ValueError $e) { echo "invalid\n"; }
}
unset($s, $m);
var_dump($seen[0]->value($finish) >= 11);
?>
--EXPECT--
Cannot re-enter an active solver
int(1)
bool(true)
bool(true)
callback failure
int(11)
guarded
guarded
invalid
invalid
invalid
invalid
bool(true)
