import json
import sys
import tempfile
import unittest
from pathlib import Path

APP = Path(__file__).resolve().parent / "application"
sys.path.insert(0, str(APP))
import run as app
from validate import validate_run

sys.path.pop(0)
# Shaped like what Makefile.id builds (APP_KERNELS, APP_EMITS).
KERNELS = ("warpx_boris", "mfem_jacobi", "quda_gauge", "dftfe_density", "lammps_snap")
COUNTS = (0, 1, 32)
VARIANTS = ("N", "MP", "MF", "IP", "IF", "DP", "DF", "EP", "EF")


class Applications(unittest.TestCase):
    def test_configuration(self):
        root = APP.parents[1]
        ci = (root / ".gitlab-ci.yml").read_text()
        configs = {c["id"]: c for c in json.loads((root / "test/configs.json").read_text())}
        enabled = [
            p.stem.removeprefix("setup_")
            for p in (root / "test/setup").glob("setup_*.sh")
            if "\nexport FFMT_APPLICATION=" in p.read_text()
        ]
        # The JLSE ids run them, the GitHub build-only ids build them for
        # test/resource_usage.py; each JLSE job has its application-full twin.
        for ident in enabled:
            job = configs[ident]["ci"]
            if job.startswith("jlse:"):
                self.assertTrue(app.device(ident))
                self.assertEqual(configs[ident].get("goal", "test"), "test")
                job = job.removeprefix("jlse:")
                self.assertIn(
                    f"\n{job}-application-full:\n  extends: [{job}, .application-full]", ci
                )
        for header in (APP / "kernels").glob("*.hpp"):
            self.assertRegex(header.read_text(), r"https://github.com/[^ ]+/blob/[0-9a-f]{40}/")
            self.assertIn("SPDX-License-Identifier:", header.read_text())

    def test_plan(self):
        names = [f"{k}-{v}" for k in KERNELS for v in VARIANTS]
        for ident in ("103", "201", "305"):
            rows = app.schedule(ident, KERNELS, COUNTS)
            self.assertEqual(len(rows), 825)
            # The spread condition: 32 records, one per wavefront, P and F of each case.
            spread = [x for x in rows if x["stride"] == app.SPREAD]
            self.assertEqual(len(spread), 200)
            self.assertTrue(all(x["m"] == 32 and x["variant"] != "N" for x in spread))
            first = {}
            for i, x in enumerate(rows):
                x["records_sha256"] = "same"
                v = x["variant"]
                if v.endswith("P"):
                    key = x["kernel"], v[0], x["m"], x["stride"]

                    def matches(y, key=key):
                        return (y["kernel"], y["variant"], y["m"], y["stride"]) == (
                            key[0],
                            key[1] + "F",
                            key[2],
                            key[3],
                        )

                    before = i > 0 and matches(rows[i - 1])
                    self.assertTrue(before or (i + 1 < len(rows) and matches(rows[i + 1])))
                    first[key] = first.get(key, 0) + int(before)
            self.assertTrue(all(n in (2, 3) for n in first.values()))
            app.coverage(rows, names, COUNTS)
            for invalid in (rows[:-1], rows + [rows[0]]):
                with self.assertRaises(ValueError):
                    app.coverage(invalid, names, COUNTS)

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
            for variant, duration in (
                ("N", 1),
                ("DP", 1),
                ("EP", 1),
                ("EF", scientific),
                ("DF", shortest),
            ):
                got[r, "warpx_boris", variant, 0, 1] = {"wall_ms": duration, "device_ms": duration}
        ratios = [row for row in app.summarize(got) if row["measure"] == "DF/EF"]
        self.assertEqual(len(ratios), 2)
        for row in ratios:
            self.assertEqual((row["minimum"], row["median"], row["maximum"]), (0.1, 2, 2))
        differences = [row for row in app.summarize(got) if row["measure"] == "DF-DP"]
        self.assertEqual(len(differences), 2)
        for row in differences:
            self.assertEqual((row["minimum"], row["median"], row["maximum"]), (1, 5, 399))

    def test_output_disagreement(self):
        rows = app.schedule("103", ["k"], COUNTS)
        for x in rows:
            x["records_sha256"] = x["variant"]
        names = [f"k-{v}" for v in VARIANTS]
        with self.assertRaisesRegex(ValueError, "P/F record mismatch"):
            app.coverage(rows, names, COUNTS)
        # D and M: printf's %.17g and ffmt's shortest differ by design.
        for x in rows:
            x["records_sha256"] = x["variant"] if x["variant"][0] in "DM" else "same"
        app.coverage(rows, names, COUNTS)
