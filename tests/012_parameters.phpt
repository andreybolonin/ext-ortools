--TEST--
Reject out-of-range solver settings before converting them to native parameters
--FILE--
<?php
$s = new OrTools\CpSolver();
$s->setNumWorkers(0);
$s->setNumWorkers(1);
$s->setRandomSeed(-2147483648);
$s->setRandomSeed(2147483647);
foreach ([
    'setNumWorkers' => [-1, 10001, PHP_INT_MAX],
    'setRandomSeed' => [-2147483649, 2147483648],
    'setRelativeGapLimit' => [-0.01, NAN, INF, -INF],
] as $method => $values) {
    foreach ($values as $v) {
        try {
            $s->$method($v);
            throw new Exception('Invalid parameter accepted');
        } catch (ValueError $e) {}
    }
}
echo $s->solve(new OrTools\CpModel())->status(), PHP_EOL;
?>
--EXPECT--
OPTIMAL
