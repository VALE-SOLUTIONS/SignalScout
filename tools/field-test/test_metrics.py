#!/usr/bin/env python3
"""Gate test for metrics.py: python3 tools/field-test/test_metrics.py"""
import csv, io, os, sys, unittest
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from metrics import measure, read_events, read_truth, main

CAPTURE = """\
1000.000 SCOUT ALERT on kind=analog key=5806 level=2 t_us=5000000
1001.500 SCOUT ALERT say kind=analog key=5806 level=2 t_us=6500000
1003.000 SCOUT ALERT say kind=analog key=5806 level=3 t_us=8000000
some other boot chatter
1400.000 SCOUT ALERT say kind=digital key=5745 level=2 t_us=405000000
2000.000 SCOUT ALERT say kind=remote_id key=1 level=1 t_us=1005000000
4600.000 SCOUT ALERT off kind=analog key=0 level=0 t_us=3605000000
"""
TRUTH = "start,end,kind,label\n999.5,1100,analog,FPV pass\n1390,1500,remote_id,Mini 3\n3000,3100,,walk past\n"

class Metrics(unittest.TestCase):
    def setUp(self):
        self.events = read_events(io.StringIO(CAPTURE))
        self.flights = read_truth(csv.reader(io.StringIO(TRUTH)))

    def test_parse(self):
        self.assertEqual(len(self.events), 6)
        self.assertEqual(self.events[1], {"t": 1001.5, "what": "say", "kind": "analog", "level": 2})
        self.assertEqual([f["label"] for f in self.flights], ["FPV pass", "Mini 3", "walk past"])

    def test_numbers(self):
        r = measure(self.events, self.flights)
        self.assertEqual([f["time_to_alert_s"] for f in r["flights"]], [2.0, None, None])
        self.assertAlmostEqual(r["detection_rate"], 0.333)
        # The digital callout at 1400 is the wrong kind to count for the Mini 3, but a drone was up,
        # so it is no false alarm either; the Remote ID one at 2000 is outside every window.
        self.assertEqual(r["false_callouts"], 1)
        self.assertEqual(r["hours"], 1.0)   # 1000 .. 4600 s
        self.assertEqual(r["false_callouts_per_hour"], 1.0)
        self.assertEqual(r["median_time_to_alert_s"], 2.0)

    def test_grace_and_any_kind(self):
        flights = read_truth(csv.reader(io.StringIO("1990,1995\n")))
        self.assertIsNone(measure(self.events, flights, grace=4)["flights"][0]["time_to_alert_s"])
        self.assertEqual(measure(self.events, flights, grace=5)["flights"][0]["time_to_alert_s"], 10.0)

    def test_board_clock_without_host_times(self):
        events = read_events(io.StringIO("SCOUT ALERT say kind=analog key=1 level=2 t_us=7250000\n"))
        self.assertEqual(events[0]["t"], 7.25)

    def test_bad_flight(self):
        with self.assertRaises(ValueError):
            read_truth(csv.reader(io.StringIO("10,5\n")))

    def test_cli(self):
        import tempfile, contextlib
        with tempfile.TemporaryDirectory() as d:
            c, t = os.path.join(d, "c.txt"), os.path.join(d, "t.csv")
            for path, text in ((c, CAPTURE), (t, TRUTH)):
                with open(path, "w") as f: f.write(text)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(main([c, t]), 0)
            self.assertIn("False callouts: 1 in 1.0 h = 1.0 per hour", out.getvalue())

if __name__ == "__main__":
    unittest.main()
