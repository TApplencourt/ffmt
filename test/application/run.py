"""Time the application programs of one id and collect their native resources.

    test/run_id.sh 201 application-full

Makefile.id builds every kernel and variant with the id's setup, writes
results/id-<id>/config.txt, then runs this script in the same environment.
It reads those binaries, runs them in five shuffled rounds and writes
results/id-<id>/application-full/. Raw per-process output stays in
build/id-<id>/application/full/, outside the artifact. Correctness alone is the
smoke runs of the test goal, judged by test/check_id.py.
"""

import csv
import itertools
import json
import math
import os
import platform
import random
import re
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

import native
from native import dump, require, sha
from validate import validate_run

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
# The ids whose setup sets FFMT_APPLICATION (test/test_application.py checks).
IDS = ("201", "305", "103")
KERNELS = ("warpx_boris", "mfem_jacobi", "quda_gauge", "dftfe_density", "lammps_snap")
METHODS = "NPF"
CASES = "IDEM"
COUNTS = (0, 1, 32)
SEED = 42
N = 262144
BLOCK = 256
WARMUPS, TIMED, ROUNDS = 5, 30, 5


def device(ident):
    """What the id's tests run on: its row of test/configs.json."""
    configs = json.loads((ROOT / "test/configs.json").read_text())
    return next(c for c in configs if c["id"] == ident)["device"]


def schedule(ident, kernels):
    rng = random.Random(f"{SEED}/{ident}/format/all-kernels-v1")
    orders = {}
    for key in itertools.product(kernels, "IEM", COUNTS):
        bits = [0, 0, 1, 1]
        rng.shuffle(bits)
        orders[key] = bits + [rng.randrange(2)]
    plan = []
    for r in range(ROUNDS):
        for k in rng.sample(list(kernels), len(kernels)):
            blocks = [[("N", 0)], [("DF", m) for m in COUNTS]]
            for case, m in itertools.product("IEM", COUNTS):
                pair = [(case + "P", m), (case + "F", m)]
                if orders[k, case, m][r]:
                    pair.reverse()
                blocks.append(pair)
            rng.shuffle(blocks)
            for variant, m in itertools.chain.from_iterable(blocks):
                plan.append(
                    {"seq": len(plan) + 1, "round": r + 1, "kernel": k, "variant": variant, "m": m}
                )
    return plan


def output(*cmd):
    return subprocess.check_output(cmd, text=True).strip()


def environment(ident, logs):
    """The build's own record (Makefile.id's config.txt), plus the run's."""
    config = (logs / "config.txt").read_text()
    fields = dict(re.findall(r"(?m)^(commit|fmt)=(.*)$", config))
    fmt, _, pinned = fields["fmt"].partition(" pinned=")
    require(fmt == pinned, f"The reference is {{fmt}} {fmt}, not the pin {pinned}")
    require(not fields["commit"].endswith("-dirty"), "Uncommitted changes")
    for key in (
        "IGC_ShaderDumpEnable",
        "IGC_VISAOptions",
        "CUDA_LAUNCH_BLOCKING",
        "HIP_LAUNCH_BLOCKING",
        "SYCL_PI_TRACE",
        "AMD_SERIALIZE_KERNEL",
        "ZE_ENABLE_TRACING_LAYER",
        "SYCL_DUMP_IMAGES",
    ):
        require(not os.getenv(key), "Timing override: " + key)
    return {
        "id": ident,
        "mode": "full",
        "kernels": list(KERNELS),
        "commit": fields["commit"],
        "header_sha256": sha(ROOT / "include/ffmt/base.hpp"),
        "fmt": pinned,
        "version": config.splitlines()[1],
        "flags": os.environ["FFMT_FLAGS"].split(),
        "device": device(ident),
        "node": platform.node(),
        "job": os.getenv("COBALT_JOBID"),
        "seed": SEED,
        "n": N,
        "block": BLOCK,
        "warmups": WARMUPS,
        "timed": TIMED,
    }


def invoke(cmd, folder):
    dump(folder / "command.json", cmd)
    with (folder / "stdout").open("wb") as stdout, (folder / "stderr").open("wb") as stderr:
        subprocess.run(cmd, stdout=stdout, stderr=stderr, cwd=folder, check=True, timeout=600)


def builds_of(bins, logs):
    """Makefile.id's builds: every one must have succeeded."""
    status = {}
    for line in (logs / "application.log").read_text().splitlines():
        code, step, name = line.split()
        status[step, name] = int(code)
    builds = {}
    for k, v in itertools.product(KERNELS, ("N", "MP", "MF", "IP", "IF", "EP", "EF", "DF")):
        name = f"{k}-{v}"
        require(status.get(("build", name)) == 0, f"{name} did not build ({name}.build.log)")
        builds[k, v] = {
            "kernel": k,
            "variant": v,
            "binary_sha256": sha(bins / name),
            "compile_seconds": float((bins / f"{name}.seconds").read_text()),
        }
    return builds


def collect_resources(meta, bins, work, builds):
    """One resource stage per allocation. Reuse the binaries before timing."""
    ident = meta["id"]
    collector = native.Collector(ident, HERE, work)
    if ident == "103":
        meta["slm_controls_bytes"] = collector.controls
    for (k, v), row in builds.items():
        folder = work / f"{k}-{v}"
        folder.mkdir()
        binary, log = bins / f"{k}-{v}", bins / f"{k}-{v}.build.log"
        if ident == "201":
            stats = collector.cuda(binary, folder, log)
        elif ident == "305":
            stats = collector.hip(binary, folder, log)
        else:
            stats = collector.intel(binary, folder, int(v != "N"))
        # Both <<<>>> launches omit the dynamic size. SYCL binds no local accessor.
        stats["dynamic_shared_bytes"] = 0
        row.update({key: stats.get(key) for key in native.FIELDS})
        require(row.get("registers"), "Missing native registers")


def check_process(meta, cell, folder):
    warm = meta["warmups"]
    k, v, m = cell["kernel"], cell["variant"], cell["m"]
    dev, rows = validate_run(folder / "stdout", folder / "stderr", warm + meta["timed"], m)
    expected = {
        "device": meta["device"],
        "kernel": k,
        "method": METHODS.index(v[-1]),
        "format_case": CASES.index(v[0]) if v != "N" else 3,
        "n": N,
        "block": BLOCK,
        "emit": m,
    }
    require(
        all(dev.get(key) == value for key, value in expected.items()),
        f"Wrong device or case {cell}",
    )
    for row in rows:
        require(
            row["warmup"] == (row["trial"] < warm) and 0 <= row["max_scaled_error"] <= 5e-12,
            "Invalid numerical validation or warmup marker",
        )
        for metric in ("wall_ms", "device_ms"):
            require(math.isfinite(row[metric]) and row[metric] > 0, "Invalid duration")
    require(len({r["records_sha256"] for r in rows}) == 1, "Inconsistent records")
    return dict(
        **cell,
        runtime=dev["runtime_version"],
        max_scaled_error=max(r["max_scaled_error"] for r in rows),
        records=m,
        records_sha256=rows[0]["records_sha256"],
        **{
            metric: statistics.median(r[metric] for r in rows[warm:])
            for metric in ("wall_ms", "device_ms")
        },
    )


def coverage(rows, kernels):
    want = {
        (r, k, v, m)
        for r in range(1, ROUNDS + 1)
        for k in kernels
        for v in ("N", "MP", "MF", "IP", "IF", "EP", "EF", "DF")
        for m in ((0,) if v == "N" else COUNTS)
    }
    got = {(x["round"], x["kernel"], x["variant"], x["m"]): x for x in rows}
    require(
        len(rows) == len(got) and got.keys() == want, "Incomplete or duplicate application matrix"
    )
    for (r, k, v, m), row in got.items():
        if v.endswith("P"):
            require(
                row["records_sha256"] == got[r, k, v[0] + "F", m]["records_sha256"],
                "P/F record mismatch",
            )
    return got


def summarize(got):
    for k, v, m in sorted({key[1:] for key in got}):
        for metric in ("wall_ms", "device_ms"):
            values = [got[r, k, v, m][metric] for r in range(1, ROUNDS + 1)]
            comparisons = {"absolute": values}
            bases = ["N"] if v != "N" else []
            if v.endswith("F"):
                bases.append("EF" if v == "DF" else v[0] + "P")
            for b in bases:
                comparisons[v + "/" + b] = [
                    x / got[r, k, b, 0 if b == "N" else m][metric] for r, x in enumerate(values, 1)
                ]
            for name, series in comparisons.items():
                yield {
                    "kernel": k,
                    "variant": v,
                    "m": m,
                    "scope": metric,
                    "measure": name,
                    "median": statistics.median(series),
                    "minimum": min(series),
                    "maximum": max(series),
                }


def write(out, name, rows, meta):
    rows = list(rows)
    with (out / name).open("x", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=["commit", "id", *rows[0]])
        writer.writeheader()
        for row in rows:
            writer.writerow(dict(commit=meta["commit"], id=meta["id"], **row))


def save_results(meta, builds, rows, out):
    got = coverage(rows, meta["kernels"])
    out.mkdir(parents=True)
    for (k, v), row in builds.items():
        row["register_delta_N"] = row["registers"] - builds[k, "N"]["registers"]
    write(out, "timings.csv", summarize(got), meta)
    write(out, "builds.csv", builds.values(), meta)
    write(out, "validation.csv", rows, meta)
    dump(out / "verified.json", dict(**meta, builds=len(builds), processes=len(rows)))
    for k in meta["kernels"]:
        print(f"PASS application/{meta['id']}/{k} full")


def main(ident):
    require(ident in IDS, f"usage: test/run_id.sh <{'|'.join(IDS)}> application-full")
    logs, bins = ROOT / f"results/id-{ident}", ROOT / f"build/id-{ident}/application"
    out = logs / "application-full"
    shutil.rmtree(out, ignore_errors=True)
    work = bins / "full"
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir()
    meta = environment(ident, logs)
    dump(work / "meta.json", meta)
    plan = schedule(ident, KERNELS)
    dump(work / "plan.json", plan)
    builds = builds_of(bins, logs)
    print(f"section_start:{int(time.time())}:resources_{ident}\r\033[0KNative resources {ident}")
    collect_resources(meta, bins, work, builds)
    print(f"section_end:{int(time.time())}:resources_{ident}\r\033[0K", flush=True)
    rows = []
    for cell in plan:
        folder = work / str(cell["seq"])
        folder.mkdir()
        print("Run", cell, flush=True)
        invoke(
            [
                str(bins / f"{cell['kernel']}-{cell['variant']}"),
                "--n",
                str(N),
                "--emit",
                str(cell["m"]),
                "--warmups",
                str(WARMUPS),
                "--repetitions",
                str(TIMED),
                "--block",
                str(BLOCK),
                "--expected-device",
                meta["device"],
            ],
            folder,
        )
        rows.append(check_process(meta, cell, folder))
    save_results(meta, builds, rows, out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) == 2 else "")
