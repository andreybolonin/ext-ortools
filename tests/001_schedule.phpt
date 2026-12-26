--TEST--
Job shop minimizes the makespan while respecting every duration, route and machine
--FILE--
<?php
require __DIR__.'/../examples/job_shop.php';
$jobs = sampleJobs();
$plan = schedule($jobs);
echo $plan['status'], ' ', $plan['makespan'], ' ', count($plan['tasks']), PHP_EOL;
$busy = $next = [];
foreach ($plan['tasks'] as [$j, $i, $m, $start, $end]) {
    if ($jobs[$j][$i] !== [$m, $end - $start] || $start < ($next[$j] ?? 0)) {
        throw new Exception('Invalid operation');
    }
    for ($t = $start; $t < $end; ++$t) {
        if (isset($busy[$m][$t])) {
            throw new Exception('Overlapping operations');
        }
        $busy[$m][$t] = true;
    }
    $next[$j] = $end;
}
echo max($next), PHP_EOL;
?>
--EXPECT--
OPTIMAL 11 8
11
