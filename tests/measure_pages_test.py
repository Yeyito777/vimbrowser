#!/usr/bin/env python3
"""scripts/measure-engine-pages.py reports times only from an idle machine."""
import importlib.util
from pathlib import Path
import unittest
from unittest import mock

spec = importlib.util.spec_from_file_location(
    "measure_pages", Path(__file__).resolve().parents[1] / "scripts/measure-engine-pages.py")
pages = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pages)


def run(ms, instructions):
    return {"load_ms": ms, "cpu_ms": 2 * ms, "instructions": instructions, "heap_js_kib": 600}


SAMPLES = [[run(50, 1000), run(54, 1000)], [run(65, 990), run(65, 990)]]


class MeasurePagesTest(unittest.TestCase):
    def test_idle(self):
        report = pages.summary(SAMPLES, [0.01, 0.02, 0.01])
        self.assertEqual(report["ratio"], [{"load_ms": 1.25, "cpu_ms": 1.25,
                                            "instructions": 0.99, "heap_js_kib": 1}])
        self.assertEqual(report["samples"], SAMPLES)

    def test_busy_once(self):
        report = pages.summary(SAMPLES, [0.01, 0.5, 0.01])
        self.assertEqual(report["busy"], 0.5)
        self.assertEqual(report["ratio"], [{"instructions": 0.99, "heap_js_kib": 1}])
        for part in ("builds", "samples"):
            self.assertNotIn("_ms", str(report[part]))

    def test_share(self):
        #        user nice system idle iowait irq softirq steal guest guest_nice
        reads = ["cpu  100 100 100 1000 100 0 0 0 50 0\ncpu0 1 1 1 1\n",
                 "cpu  110 120 105 1150 110 1 2 2 60 0\ncpu0 1 1 1 1\n"]
        with mock.patch.object(pages.Path, "read_text", side_effect=reads):
            self.assertAlmostEqual(pages.busy(0), 40 / 200)


if __name__ == "__main__":
    unittest.main()
