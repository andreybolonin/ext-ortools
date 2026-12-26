--TEST--
A slower alternative finishes sooner when the fast machine is busy
--FILE--
<?php
require __DIR__.'/../examples/flexible_job_shop.php';
var_dump($result->value($a), $result->value($b));
?>
--EXPECT--
OPTIMAL machine=B start=1 end=6 makespan=6
int(0)
int(1)
