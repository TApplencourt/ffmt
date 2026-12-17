import json
import sys
import tempfile
import unittest
from pathlib import Path

APP = Path(__file__).resolve().parent / "application"
sys.path.insert(0, str(APP))
import performance
import report
import run as app
from validate import validate_run

sys.path.pop(0)


class Applications(unittest.TestCase):
    def test_configuration(self):
        ci = (APP.parents[1] / ".gitlab-ci.yml").read_text()
        self.assertEqual(set(app.TARGETS), {"103", "201", "305"})
        self.assertEqual(
            set(app.KERNELS),
            {"warpx_boris", "mfem_jacobi", "quda_gauge", "dftfe_density", "lammps_snap"},
        )
        for ident, (parent, *_) in app.TARGETS.items():
            self.assertTrue(app.device(ident))
            job = ci.split(f"\napplication-{ident}:\n")[1].split("\n\n")[0]
            self.assertIn(f'APP_ID: "{ident}"', job)
            self.assertIn("resource_group: " + parent, job)
        for kernel in app.KERNELS:
            header = (APP / "kernels" / (kernel + ".hpp")).read_text()
            self.assertRegex(header, r"https://github.com/[^ ]+/blob/[0-9a-f]{40}/")
            self.assertIn("SPDX-License-Identifier:", header)

    def test_plan(self):
        for ident in app.TARGETS:
            for mode, count in (("smoke", 35), ("full", 550)):
                rows = app.schedule(ident, mode, app.KERNELS)
                self.assertEqual(len(rows), count)
                first = {}
                for i, x in enumerate(rows):
                    x["records_sha256"] = "same"
                    v = x["variant"]
                    if v.endswith("P"):
                        key = x["kernel"], v[0], x["m"]

                        def matches(y, key=key):
                            return (y["kernel"], y["variant"], y["m"]) == (
                                key[0],
                                key[1] + "F",
                                key[2],
                            )

                        before = i > 0 and matches(rows[i - 1])
                        self.assertTrue(before or (i + 1 < len(rows) and matches(rows[i + 1])))
                        first[key] = first.get(key, 0) + int(before)
                if mode == "full":
                    self.assertTrue(all(n in (2, 3) for n in first.values()))
                app.coverage(rows, app.KERNELS, mode)
                for invalid in (rows[:-1], rows + [rows[0]]):
                    with self.assertRaises(ValueError):
                        app.coverage(invalid, app.KERNELS, mode)

    def test_record_integrity(self):
        with tempfile.TemporaryDirectory() as d:
            out, err = Path(d) / "out", Path(d) / "err"
            a, b = "APP id=0\n", "APP id=1\n"
            err.write_text(
                'APP_JSON {"kind":"device"}\nAPP_JSON '
                + json.dumps({"kind": "trial", "trial": 0, "expected_records": [a, b]})
                + "\n"
            )
            for records in (b + a, a + a, a, a + b + a, a + b[:-1], a + "bad\n"):
                out.write_text("APP_BEGIN 0\n" + records + "APP_END 0\n")
                if records == b + a:
                    validate_run(out, err, 1, 2)
                else:
                    with self.assertRaises(ValueError):
                        validate_run(out, err, 1, 2)

    def test_ratios_pair_within_each_round(self):
        # Ratios of medians would give 1 for DF/EF. Paired ratios give 2.
        got = {}
        for r, (shortest, scientific) in enumerate(
            [(2, 1), (4, 2), (6, 6), (10, 100), (400, 200)], 1
        ):
            for variant, duration in (("N", 1), ("EP", 1), ("EF", scientific), ("DF", shortest)):
                got[r, "warpx_boris", variant, 0] = {"wall_ms": duration, "device_ms": duration}
        ratios = [row for row in app.summarize(got) if row["measure"] == "DF/EF"]
        self.assertEqual(len(ratios), 2)
        for row in ratios:
            self.assertEqual((row["minimum"], row["median"], row["maximum"]), (0.1, 2, 2))

    def test_output_disagreement(self):
        rows = app.schedule("103", "smoke", ["warpx_boris"])
        for x in rows:
            x["records_sha256"] = x["variant"]
        with self.assertRaisesRegex(ValueError, "P/F record mismatch"):
            app.coverage(rows, ["warpx_boris"], "smoke")

    def test_controls(self):
        self.assertIsNone(performance.control("DF"))
        self.assertEqual(performance.control("MF"), "MP")
        self.assertIsNone(performance.delta(None, 0))
        self.assertEqual(performance.delta(3, 4), -1)

    def test_optional_main_baseline(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "previous.json"
            values = {"metric": 1}
            data = {
                "schema": performance.SCHEMA,
                "commit": "a" * 40,
                "job": 10,
                "pipeline": 1,
                "branch": "main",
                "values": values,
            }

            def load():
                return performance.baseline(path, values.keys())[0]

            self.assertFalse(load())
            path.write_text("{")
            self.assertFalse(load())
            path.write_text(json.dumps(data))
            self.assertEqual(load(), values)
            for invalid in (
                {"branch": "feature"},
                {"schema": 0},
                {"values": {}},
                {"values": {"metric": -1}},
                {"commit": "bad"},
                {"job": None},
            ):
                path.write_text(json.dumps(data | invalid))
                self.assertFalse(load())

    def test_shared_sources(self):
        meta = {"slm_controls_bytes": [0, 4096]}
        row = {"shared_bytes": "4096", "dynamic_shared_bytes": "0", "zeinfo_slm_bytes": ""}
        report.check_shared("103", meta, row)
        report.check_shared("103", meta, row | {"zeinfo_slm_bytes": "4096"})
        report.check_shared("305", {}, row | {"lds_runtime_bytes": "4096"})
        report.check_shared("201", {}, row | {"shared_bytes": "0"})
        for ident, change in [
            ("103", {"zeinfo_slm_bytes": "0"}),
            ("305", {"lds_runtime_bytes": "0"}),
            ("201", {"shared_bytes": ""}),
            ("103", {"dynamic_shared_bytes": "1"}),
        ]:
            with self.assertRaises(ValueError):
                report.check_shared(ident, meta, row | change)
        with self.assertRaises(ValueError):
            report.check_shared("103", {"slm_controls_bytes": [0, 0]}, row)
