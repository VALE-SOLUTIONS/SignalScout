#!/usr/bin/env python3
"""Gate test for gen_link_profiles.py: python3 tools/control-links/test_gen_link_profiles.py

Pins the separability numbers the A26 review quotes, so a profile or tolerance change that moves
them fails here, and checks the generated Rust table is in step with rfuav_profiles.json."""
import os, sys, unittest
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_link_profiles import TARGET, all_devices, load, rust_table, separability


class Profiles(unittest.TestCase):
    def setUp(self):
        self.em = load()

    def test_counts(self):
        self.assertEqual(len(all_devices()), 37)
        self.assertEqual(len({e[0] for e in self.em}), 28)
        self.assertEqual(len(self.em), 47)

    def test_separability(self):
        for quantised in (False, True):
            devices, model, fam_ok, clash = separability(self.em, quantised)
            self.assertEqual((len(model), len(fam_ok), len(devices)), (13, 25, 28), quantised)
            self.assertEqual(sorted(set(devices) - set(fam_ok)), ["Futaba T14SG", "WFLY ET10", "WFLY ET16S"])

    def test_table_current(self):
        with open(TARGET) as f:
            self.assertEqual(f.read(), rust_table(self.em), "run gen_link_profiles.py --write")


if __name__ == "__main__":
    unittest.main()
