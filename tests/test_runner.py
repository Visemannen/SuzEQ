"""Negative controls for the checker. All modifications happen in memory."""
import unittest
from run import ROOT, compare_audio, compare_params


class RegressionChecks(unittest.TestCase):
    def setUp(self):
        self.rows = (ROOT / "tests/reference/response.txt").read_text().splitlines()[1:]
        self.params = (ROOT / "audit/parameters.tsv").read_text().splitlines()

    def change(self, prefix, old, new):
        rows = self.rows.copy()
        idx = next(i for i, row in enumerate(rows) if row.startswith(prefix))
        self.assertIn(old, rows[idx])
        rows[idx] = rows[idx].replace(old, new)
        return rows

    def test_baseline(self):
        groups = compare_audio(self.rows, self.rows, original=True)
        self.assertEqual({name: len(lines) for name, lines in groups.items()},
                         {"shelf-nonfinite": 37, "mono-stereo": 1, "cut-6-18": 8,
                          "off-state-recall": 1, "asymmetric-dc": 2})
        compare_params(self.params, self.params)

    def test_new_invalid_audio(self):
        rows = self.change("Flat ", "bad=0/", "bad=10/")
        with self.assertRaises(ValueError):
            compare_audio(rows, self.rows)

    def test_dc_regression(self):
        for row in self.rows:
            if row.startswith("SAT 12dB char=1"):
                with self.assertRaisesRegex(ValueError, "asymmetric DC"):
                    compare_audio([row], [row])

    def test_cut_regression(self):
        for kind in ("Low", "High"):
            for slope in (0, 2):
                for point in ("@1k", "stopband"):
                    case = [r for r in self.rows if r.startswith(f"{kind}Cut slopeIndex={slope} {point}")]
                    with self.assertRaisesRegex(ValueError, "wrong cut response"):
                        compare_audio(case, case)

    def test_shelf_failure_is_fatal_in_new_builds(self):
        with self.assertRaisesRegex(ValueError, "unexpected invalid audio: type=3"):
            compare_audio(self.unchanged_rows(), self.unchanged_rows())

    def unchanged_rows(self):
        return [r for r in self.rows if "Cut slopeIndex=" not in r and "SAT 12dB char=1" not in r]

    def test_invalid_metric(self):
        rows = self.change("Flat ", "peak=0.1000000", "peak=nan")
        with self.assertRaises(ValueError):
            compare_audio(rows, self.rows)

    def test_changed_gain(self):
        rows = self.change("Bell+6 ", "rmsGain_dB=5.9999990", "rmsGain_dB=4")
        with self.assertRaises(ValueError):
            compare_audio(rows, self.rows)

    def test_missing_output(self):
        with self.assertRaises(ValueError):
            compare_audio(self.rows[:-1], self.rows)

    def test_parameter_drift(self):
        edited = self.params.copy()
        edited[1] = edited[1].replace("393616393", "123")
        with self.assertRaises(ValueError):
            compare_params(edited, self.params)

    def test_fixed_mono(self):
        rows = self.change("mono->2 ", "R=0.0000000", "R=0.1250000")
        self.assertNotIn("mono-stereo", compare_audio(rows, self.rows, original=True))

    def test_mono_routing_regression(self):
        baseline = [row for row in self.unchanged_rows() if " bad=" not in row or " bad=0/" in row]
        with self.assertRaisesRegex(ValueError, "mono should feed"):
            compare_audio(baseline, baseline)

    def test_recall_repair(self):
        rows = self.rows.copy()
        idx = next(i for i, line in enumerate(rows) if line.startswith("after off-state recall +"))
        flat = next(line for line in rows if line.startswith("Flat "))
        rows[idx] = flat.replace("Flat ", "after off-state recall + reprepare ")
        self.assertNotIn("off-state-recall", compare_audio(rows, self.rows, original=True))

    def test_recall_failure_is_fatal_in_new_builds(self):
        baseline = [row for row in self.unchanged_rows() if "mono->" not in row and
                    (" bad=" not in row or " bad=0/" in row)]
        with self.assertRaisesRegex(ValueError, "disabled band audible"):
            compare_audio(baseline, baseline)


if __name__ == "__main__":
    unittest.main()
