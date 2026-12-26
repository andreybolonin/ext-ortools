import io
import unittest

from reference import reference
from run import generate, validate


class JobShopTest(unittest.TestCase):
    def setUp(self):
        self.ops = [(i, 1) for i in range(10)] * 2

    def test_reference(self):
        self.assertEqual((10, 11), reference(self.ops))
        self.assertEqual(100, len(generate(100)))
        self.assertEqual(generate(100), generate(1000)[:100])

    def test_reject_invalid_schedules(self):
        plan = [(i, i + 1) for i in range(10)] + [(i, i + 1) for i in range(1, 11)]
        for label, tasks, cost, bound in [
            ("missing", plan[:-1], 11, 10),
            ("extra", plan + [(11, 12)], 11, 10),
            ("negative", [(-1, 0)] + plan[1:], 11, 10),
            ("duration", [(0, 2)] + plan[1:], 11, 10),
            ("precedence", [(1, 2)] + plan[1:], 11, 10),
            ("machine", plan[:10] + [(0, 1)] + plan[11:], 11, 10),
            ("makespan", plan, 12, 10),
            ("bound", plan, 11, 12),
        ]:
            with self.subTest(case=label), self.assertRaises(ValueError):
                validate(self.ops, io.StringIO("".join(f"{a} {b}\n" for a, b in tasks)), cost, bound)


if __name__ == "__main__":
    unittest.main()
