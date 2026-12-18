"""Unit tests of test/check_id.py, on results written by hand."""

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
EMPTY = {"failed_to_compile": [], "failed_to_run_correctly": [], "compiled_but_not_run": []}


def config(commit="abc", goal="test", fmt="f00"):
    return f"commit={commit}\ngoal={goal}\nfmt={fmt} pinned=f00\n"


def tap(count, not_ok=(), stop_in=None):
    """A binary's TAP log: `count` tests, the run dying in test `stop_in`."""
    lines = ["# device: gpu", f"1..{count}"]
    for n in range(1, count + 1):
        lines.append(f"# start {n}")
        if n == stop_in:
            break
        lines.append(f"{'not ok' if n in not_ok else 'ok'} {n} - x")
    return "\n".join(lines) + "\n"


class CheckIdTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        (self.root / "test").mkdir()
        shutil.copy(REPO / "test/check_id.py", self.root / "test")
        self.logs = self.root / "results/id-001"
        self.logs.mkdir(parents=True)
        self.configure()
        (self.root / "test/tests.json").write_text(json.dumps({"a": 3, "b": 2}))
        # A complete run where everything passes.
        self.write("config.txt", config())
        self.write("tests.log", "0 build a\n0 build b\n0 run a\n0 run b\n")
        self.write("a.run.log", tap(3))
        self.write("b.run.log", tap(2))
        self.write(
            "negative.log",
            "0 syntax accept_valid\n0 fmt accept_valid\n0 ffmt accept_valid\n"
            "0 syntax reject_x\n1 fmt reject_x\n1 ffmt reject_x\n",
        )
        self.write("extra.log", "0 build readme\n0 run readme\n")

    def configure(self, **states):
        row = {"id": "001", "notes": "synthetic", "previous_main_commit": "N/A", **EMPTY, **states}
        (self.root / "test/configs.json").write_text(json.dumps([row]))

    def write(self, name, contents):
        (self.logs / name).write_text(contents)

    def check(self, *args):
        return subprocess.run(
            [sys.executable, "test/check_id.py", "001", *args],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=False,
        )

    def row(self):
        return json.loads((self.root / "test/configs.json").read_text())[0]

    def commit(self):
        """Makes the root a git repository whose first commit is origin/main,
        commits test/ on top of it, as an accept needs, and returns that commit."""
        git = lambda *args: subprocess.run(
            [
                "git",
                "-c",
                "user.name=t",
                "-c",
                "user.email=t@t",
                "-c",
                "commit.gpgsign=false",
                *args,
            ],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=True,
        ).stdout.strip()
        if not (self.root / ".git").exists():
            git("init", "-q")
            git("add", "test")
            git("commit", "-q", "-m", "main")
            git("update-ref", "refs/remotes/origin/main", "HEAD")
        git("add", "test")
        git("commit", "-q", "--allow-empty", "-m", "x")
        return git("rev-parse", "HEAD")

    def main(self):
        return subprocess.run(
            ["git", "rev-parse", "origin/main"],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=True,
        ).stdout.strip()

    def test_all_pass(self):
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("PASS — results match config", result.stdout)
        self.assertIn("unexpected state differences: 0", result.stdout)
        self.assertIn("✅ 001", (self.logs / "summary.md").read_text())

    def test_negative_rejections_are_matching_passes(self):
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn("PASS — results match config", result.stdout)
        self.assertNotIn("negative:reject_x", result.stdout)

    def test_mixed_state_mismatches_preserve_ids_and_counts(self):
        self.configure(
            failed_to_compile=["a:1"], failed_to_run_correctly=["b:1"], compiled_but_not_run=["b:2"]
        )
        self.write("tests.log", "0 build a\n0 build b\n0 run a\n88 run b\n")
        self.write("b.run.log", tap(2, not_ok=[2]))
        result = self.check()
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn("a:1: expected failed_to_compile, got passed", result.stdout)
        self.assertIn("b:1: expected failed_to_run_correctly, got passed", result.stdout)
        self.assertIn(
            "b:2: expected compiled_but_not_run, got failed_to_run_correctly", result.stdout
        )
        self.assertIn(
            "matched expected states: 0 failed_to_compile, 0 failed_to_run_correctly, 0 compiled_but_not_run",
            result.stdout,
        )
        self.assertIn("unexpected state differences: 3", result.stdout)
        table = self.check("--table")
        self.assertEqual(table.returncode, 1)
        self.assertIn("1 IDs — 0 PASS, 1 FAIL, 0 incomplete", table.stdout)

    def test_unexpected_failure_and_unexpected_pass(self):
        self.write("tests.log", "0 build a\n0 build b\n88 run a\n0 run b\n")
        self.write("a.run.log", tap(3, not_ok=[2]))
        result = self.check()
        self.assertEqual(result.returncode, 1)
        self.assertIn("a:2: expected passed, got failed_to_run_correctly", result.stdout)
        self.configure(failed_to_run_correctly=["a:2"])
        self.assertEqual(self.check().returncode, 0)
        self.configure(failed_to_run_correctly=["a:2", "b:1"])
        self.assertIn("b:1: expected failed_to_run_correctly, got passed", self.check().stdout)

    def test_file_that_does_not_build(self):
        self.write("tests.log", "1 build a\n0 build b\n0 run b\n")
        self.assertIn("a:1-3: expected passed, got failed_to_compile", self.check().stdout)
        self.configure(failed_to_compile=["a:1-3"])
        self.assertEqual(self.check().returncode, 0)

    def test_config_lists_ranges_of_tests(self):
        self.write("tests.log", "0 build a\n0 build b\n88 run a\n88 run b\n")
        self.write("a.run.log", tap(3, not_ok=[1, 3]))
        self.write("b.run.log", tap(2, not_ok=[1, 2]))
        self.configure(failed_to_run_correctly=["a:1,3", "b:1-2"])
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.configure(failed_to_run_correctly=["a:1-3", "b:1-2"])
        self.assertIn("a:2: expected failed_to_run_correctly, got passed", self.check().stdout)

    def test_crash_names_its_test_and_those_not_run(self):
        self.write("tests.log", "0 build a\n0 build b\n139 run a\n0 run b\n")
        self.write("a.run.log", tap(3, stop_in=2))
        result = self.check()
        self.assertIn("a:2: expected passed, got failed_to_run_correctly", result.stdout)
        self.assertIn("a:3: expected passed, got compiled_but_not_run", result.stdout)
        self.configure(failed_to_run_correctly=["a:2"], compiled_but_not_run=["a:3"])
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn(
            "matched expected states: 0 failed_to_compile, 1 failed_to_run_correctly, 1 compiled_but_not_run",
            result.stdout,
        )
        self.assertIn("unexpected state differences: 0", result.stdout)

    def test_incomplete_artifact_is_not_an_unexpected_pass(self):
        self.configure(failed_to_run_correctly=["a:2"])
        (self.logs / "a.run.log").unlink()
        result = self.check()
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn("no results/id-001/a.run.log", result.stdout)
        self.assertIn("unexpected state differences: 0", result.stdout)
        self.assertNotIn("a:2: expected failed_to_run_correctly, got passed", result.stdout)

    def test_what_no_state_can_express_always_fails(self):
        for name, contents, message in [
            ("tests.log", "0 build a\n0 build b\n0 run b\n", "a did not finish"),
            (
                "tests.log",
                "0 build a\n0 build b\n1 run a\n0 run b\n",
                "a: exit status 1 after test 3 of 3",
            ),
            # The device pass ran fewer tests than the plan says.
            (
                "a.run.log",
                tap(3).replace("# start 3\nok 3 - x\n", ""),
                "a: exit status 0 after test 2 of 3",
            ),
            ("a.run.log", "", "a: exit status 0 before its first test"),
            ("a.run.log", tap(4), "a holds 4 tests, test/tests.json says 3"),
            (
                "negative.log",
                "0 syntax reject_x\n1 fmt reject_x\n0 ffmt reject_x\n",
                "negative:reject_x: ffmt accepts what {fmt} rejects",
            ),
            ("config.txt", "", "no goal"),
            ("config.txt", config(fmt="bad"), "the reference is {fmt} bad, not the pinned f00"),
        ]:
            with self.subTest(message):
                saved = (self.logs / name).read_text()
                self.write(name, contents)
                result = self.check()
                self.assertEqual(result.returncode, 1)
                self.assertIn(message, result.stdout)
                self.write(name, saved)
        (self.logs / "tests.log").unlink()
        self.assertIn("tests.log: that step did not run", self.check().stdout)

    def test_extra_and_negative_control_have_states(self):
        self.write("extra.log", "0 build readme\n1 run readme\n1 build other\n")
        self.write(
            "negative.log",
            "0 syntax accept_valid\n0 fmt accept_valid\n1 ffmt accept_valid\n"
            "0 syntax reject_x\n1 fmt reject_x\n0 ffmt reject_x\n",
        )
        result = self.check()
        self.assertIn("extra:readme: expected passed, got failed_to_run_correctly", result.stdout)
        self.assertIn("extra:other: expected passed, got failed_to_compile", result.stdout)
        self.assertIn(
            "negative:accept_valid: expected passed, got failed_to_compile", result.stdout
        )
        self.assertNotIn("reject_x", result.stdout)

    def application_run(self, name, m, records=None, kernel=None, device="gpu"):
        """The logs of one smoke run of test/application/driver.cpp."""
        records = [f"APP id={i}\n" for i in range(m)] if records is None else records
        folder = self.logs / "application"
        folder.mkdir(exist_ok=True)
        dev = {
            "kind": "device",
            "device": device,
            "kernel": kernel or name.split("-")[0],
            "emit": m,
        }
        trial = {
            "kind": "trial",
            "trial": 0,
            "expected_records": [f"APP id={i}\n" for i in range(m)],
        }
        (folder / f"{name}-m{m}.stderr").write_text(
            f"APP_JSON {json.dumps(dev)}\nAPP_JSON {json.dumps(trial)}\n"
        )
        (folder / f"{name}-m{m}.stdout").write_text(
            "APP_BEGIN 0\n" + "".join(records) + "APP_END 0\n"
        )

    def test_application_programs_have_states(self):
        (self.root / "test/application").mkdir()
        shutil.copy(REPO / "test/application/validate.py", self.root / "test/application")
        self.write("config.txt", config() + "application=k-N k-MF k-MP q-MF emits=0 2\n")
        self.write(
            "application.log",
            "0 build k-N\n0 build k-MF\n0 build k-MP\n1 build q-MF\n"
            "0 run k-N-m0\n0 run k-MF-m0\n0 run k-MF-m2\n0 run k-MP-m0\n0 run k-MP-m2\n",
        )
        self.application_run("k-N", 0)
        self.application_run("k-MF", 0)
        self.application_run("k-MF", 2)
        self.application_run("k-MP", 0)
        self.application_run("k-MP", 2, records=["APP id=1\n", "APP id=0\n"])
        self.configure(failed_to_compile=["application:q-MF"])
        result = self.check()
        self.assertEqual(result.returncode, 0, result.stdout)
        # Records in another order pass; another record does not.
        self.application_run("k-MP", 2, records=["APP id=0\n", "APP id=0\n"])
        result = self.check()
        self.assertIn(
            "application:k-MP: expected passed, got failed_to_run_correctly", result.stdout
        )
        self.assertIn("k-MP-m2: Trial 0: diagnostic text differs", result.stdout)
        # A run that did not happen is an interrupted run, not a state.
        self.write("application.log", "0 build k-N\n0 build k-MF\n0 build k-MP\n1 build q-MF\n")
        self.assertIn("application:k-N did not finish", self.check().stdout)
        # So is a program that was not built.
        self.write("application.log", "")
        self.assertIn("application:k-N was not built", self.check().stdout)

    def test_build_only_run_checks_only_what_it_built(self):
        self.write("config.txt", config(goal="build"))
        self.write("tests.log", "1 build a\n0 build b\n")
        self.configure(failed_to_compile=["a:1", "a:2", "a:3"], failed_to_run_correctly=["b:1"])
        self.assertEqual(self.check().returncode, 0)

    def test_accept_rewrites_the_row_and_the_counts(self):
        commit = self.commit()
        self.write("config.txt", config(commit=commit))
        self.write("tests.log", "0 build a\n1 build b\n139 run a\n")
        self.write("a.run.log", tap(4, not_ok=[1], stop_in=3))
        result = self.check("--accept-and-update-config")
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(
            self.row(),
            {
                "id": "001",
                "notes": "synthetic",
                "previous_main_commit": self.main(),
                "device": "gpu",
                "failed_to_compile": ["b:1-2"],
                "failed_to_run_correctly": ["a:1,3"],
                "compiled_but_not_run": ["a:4"],
            },
        )
        self.assertEqual(json.loads((self.root / "test/tests.json").read_text()), {"a": 4, "b": 2})
        self.assertEqual(self.check().returncode, 0)

    def test_all_checks_every_id_that_has_results(self):
        rows = [
            {"id": i, "notes": "", "previous_main_commit": "N/A", **EMPTY}
            for i in ("001", "002", "003")
        ]
        (self.root / "test/configs.json").write_text(json.dumps(rows))
        shutil.copytree(self.logs, self.root / "results/id-003")
        (self.root / "results/id-003.old").mkdir()  # not an id: ignored
        shutil.copytree(self.logs, self.root / "results/id-7")  # not 3 digits: ignored
        result = subprocess.run(
            [sys.executable, "test/check_id.py", "--all"],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(
            [line.split()[1] for line in result.stdout.splitlines() if line.startswith("id ")],
            ["001", "003"],
        )

    def test_an_id_without_a_row_is_an_error_not_a_traceback(self):
        result = subprocess.run(
            [sys.executable, "test/check_id.py", "001", "007"],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(result.returncode, 2)
        self.assertIn("no row in test/configs.json for id 007", result.stderr)
        self.assertNotIn("Traceback", result.stderr)

    def test_another_device_is_a_problem(self):
        self.configure(device="gpu")
        self.assertEqual(self.check().returncode, 0)
        self.configure(device="another gpu")
        self.assertIn("ran on gpu, expected another gpu", self.check().stdout)

    def test_list_prints_the_ids_of_a_ci_job(self):
        rows = [
            {"id": f"{i:03d}", "notes": "", "previous_main_commit": "N/A", **EMPTY, **extra}
            for i, extra in enumerate(
                [{"ci": "jlse:a100"}, {"ci": "jlse:a100-extended"}, {"ci": "github:x"}, {}]
            )
        ]
        (self.root / "test/configs.json").write_text(json.dumps(rows))
        run = lambda where: subprocess.run(
            [sys.executable, "test/check_id.py", "--list", where],
            cwd=self.root,
            capture_output=True,
            text=True,
            check=True,
        ).stdout.split()
        self.assertEqual(run("jlse:a100"), ["000"])
        self.assertEqual(run("jlse:"), ["000", "001"])
        self.assertEqual(run("github:"), ["002"])

    def test_table_shows_every_id_checked_or_not(self):
        self.configure()
        rows = [
            {"id": i, "notes": f"config {i}", "previous_main_commit": "N/A", **EMPTY}
            for i in ("001", "002")
        ]
        (self.root / "test/configs.json").write_text(json.dumps(rows))
        self.assertEqual(self.check().returncode, 0)
        result = self.check("--table")
        self.assertEqual(result.returncode, 0)
        self.assertIn("1 IDs — 1 PASS, 0 FAIL, 0 incomplete", result.stdout)
        self.assertIn("| ✅ 001 | config 001 | PASS — results match config", result.stdout)
        self.assertIn("matched expected states: 0 failed_to_compile", result.stdout)
        self.assertIn("Raw TAP `not ok` lines describe observed failures", result.stdout)
        self.assertIn("Negative compile rejections are passing behavior", result.stdout)
        result = self.check("002", "--table")
        self.assertEqual(result.returncode, 1)
        self.assertIn("2 IDs — 1 PASS, 0 FAIL, 1 incomplete", result.stdout)
        self.assertIn("| ⚠️ 002 | config 002 | no result", result.stdout)

    def test_accept_refuses_uncommitted_results_and_problems(self):
        self.write("a.run.log", tap(3, not_ok=[1]))
        self.write("tests.log", "0 build a\n0 build b\n88 run a\n0 run b\n")
        self.write("config.txt", config(commit="abc-dirty"))
        self.assertIn("uncommitted changes", self.check("--accept-and-update-config").stdout)
        self.write("config.txt", config(commit=self.commit()))
        self.write("tests.log", "0 build a\n0 build b\n88 run a\n")
        self.assertIn("not accepted", self.check("--accept-and-update-config").stdout)
        self.assertEqual(self.row()["failed_to_run_correctly"], [])

    def test_accept_needs_results_of_this_tree(self):
        accept = lambda: self.check("--accept-and-update-config")
        # A commit this clone does not have, such as a CI's merge commit.
        self.commit()
        self.write("config.txt", config(commit="1d53f164f790164338ea585e4b8c6c8fb6941c3d"))
        self.assertIn("which is not in this clone", accept().stdout)
        # An older commit, of which only the files an accept writes changed.
        tested = self.commit()
        self.configure(device="gpu")
        (self.root / "test/tests.json").write_text(json.dumps({"a": 3, "b": 2}, indent=2))
        self.commit()
        self.write("config.txt", config(commit=tested))
        result = accept()
        self.assertEqual(result.returncode, 0, result.stdout)
        # An older commit with another test file, committed or not.
        (self.root / "test/check_id.py").write_text(
            (self.root / "test/check_id.py").read_text() + "\n"
        )
        self.assertIn("this checkout differs from it", accept().stdout)
        self.commit()
        self.assertIn("this checkout differs from it", accept().stdout)
        # A clone without origin/main.
        self.write("config.txt", config(commit=self.commit()))
        subprocess.run(
            ["git", "update-ref", "-d", "refs/remotes/origin/main"], cwd=self.root, check=True
        )
        self.assertIn("origin/main shares no commit", accept().stdout)


if __name__ == "__main__":
    unittest.main()
