"""Time the application programs of one id.

    test/run_id.sh 201 application-full

Makefile.id builds every kernel and variant with the id's setup, writes
results/id-<id>/config.txt (application=, the programs and the record
counts), then runs this script in the same environment. It runs those
binaries in five shuffled rounds and writes results/id-<id>/application-full/.
Raw per-process output stays in build/id-<id>/application/full/, outside the
artifact. Correctness alone is the smoke runs of the test goal, judged by
test/check_id.py; registers and memory are test/resource_usage.py's.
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
import tempfile
from pathlib import Path

from validate import validate_run

ROOT = Path(__file__).resolve().parents[2]
SEED = 42
# No warm-up: a process's time is its fastest launch, the overhead without
# the first launch's module load and JIT. lammps_snap gets 200 launches: on
# A100 it runs at discrete clock levels that switch within a process (7.3 to
# 10 ms), and 30 launches did not always reach the fast one.
WARMUPS, TIMED = 0, 30
# APP_ROUNDS: fewer rounds for a quick look; each process costs ~1 s of GPU
# context and host file whatever its launches.
ROUNDS = int(os.environ.get("APP_ROUNDS", "5"))
TIMED_KERNEL = {"lammps_snap": 200}


def timed(kernel):
    return TIMED_KERNEL.get(kernel, TIMED)


# 16x the smoke runs' 262144: at 262144 the MI300X grid (4096 waves) fills at
# most ~42% of its 304 CUs x 32 wave slots, and occupancy could not matter.
WORK_ITEMS = 4194304
# Makefile.id's APP_FORMAT_CASE: I, D, E and M. printf and ffmt print the same
# bytes for I and E; D and M compare printf's %.17g with ffmt's shortest {}.
CASES, SAME_RECORDS = "IDEM", "IE"
# The most records once more, one per wavefront (driver.cpp's stride): the
# printing work items of an application are rarely contiguous, and printing
# costs per wavefront that prints.
SPREAD = 64


def conditions(counts):
    """(records, stride) of the P and F processes."""
    return [(m, 1) for m in counts] + [(max(counts), SPREAD)]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def device(ident):
    """What the id's tests run on: its row of test/configs.json."""
    configs = json.loads((ROOT / "test/configs.json").read_text())
    return next(c for c in configs if c["id"] == ident)["device"]


def schedule(ident, kernels, counts):
    rng = random.Random(f"{SEED}/{ident}/format/all-kernels-v3")
    orders = {}
    for key in itertools.product(kernels, CASES, conditions(counts)):
        bits = [0, 0, 1, 1]
        rng.shuffle(bits)
        orders[key] = bits + [rng.randrange(2)]
    plan = []
    for r in range(ROUNDS):
        for k in rng.sample(list(kernels), len(kernels)):
            blocks = [[("N", (0, 1))]]
            for case, c in itertools.product(CASES, conditions(counts)):
                pair = [(case + "P", c), (case + "F", c)]
                if orders[k, case, c][r]:
                    pair.reverse()
                blocks.append(pair)
            rng.shuffle(blocks)
            for variant, (m, s) in itertools.chain.from_iterable(blocks):
                plan.append(
                    {
                        "seq": len(plan) + 1,
                        "round": r + 1,
                        "kernel": k,
                        "variant": variant,
                        "m": m,
                        "stride": s,
                    }
                )
    return plan


def environment(ident, logs):
    """The build's own record (Makefile.id's config.txt), plus the run's."""
    config = (logs / "config.txt").read_text()
    fields = dict(re.findall(r"(?m)^(commit|fmt|application)=(.*)$", config))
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
    names, _, emits = fields["application"].partition(" emits=")
    names = names.split()
    meta = {
        "id": ident,
        "commit": fields["commit"],
        "fmt": pinned,
        "version": config.splitlines()[1],
        "flags": os.environ["FFMT_FLAGS"].split(),
        "device": device(ident),
        "node": platform.node(),
        "job": os.getenv("COBALT_JOBID"),
        "kernels": list(dict.fromkeys(name.split("-")[0] for name in names)),
        "counts": [int(m) for m in emits.split()],
        "seed": SEED,
        "warmups": WARMUPS,
        "timed": TIMED,
        "timed_kernel": TIMED_KERNEL,
        "rounds": ROUNDS,
        "work_items": WORK_ITEMS,
    }
    return meta, names


def builds_of(bins, logs, names):
    """Makefile.id's builds: every one must have succeeded."""
    status = {}
    for line in (logs / "application.log").read_text().splitlines():
        code, step, name = line.split()
        status[step, name] = int(code)
    for name in names:
        require(status.get(("build", name)) == 0, f"{name} did not build ({name}.build.log)")
        kernel, variant = name.split("-")
        seconds = float((bins / f"{name}.seconds").read_text())
        yield {"kernel": kernel, "variant": variant, "compile_seconds": seconds}


def check_process(meta, cell, folder):
    warm = meta["warmups"]
    dev, rows = validate_run(
        folder / "stdout", folder / "stderr", warm + timed(cell["kernel"]), cell["m"]
    )
    require(dev["device"] == meta["device"], f"Wrong device {dev['device']} for {cell}")
    for row in rows:
        for metric in ("wall_ms", "device_ms"):
            require(math.isfinite(row[metric]) and row[metric] > 0, "Invalid duration")
    require(len({r["records_sha256"] for r in rows}) == 1, "Inconsistent records")
    return dict(
        **cell,
        runtime=dev["runtime_version"],
        max_scaled_error=max(r["max_scaled_error"] for r in rows),
        records_sha256=rows[0]["records_sha256"],
        **{metric: min(r[metric] for r in rows[warm:]) for metric in ("wall_ms", "device_ms")},
    )


def coverage(rows, names, counts):
    want = {
        (r, k, v, m, s)
        for r in range(1, ROUNDS + 1)
        for k, v in (name.split("-") for name in names)
        for m, s in ([(0, 1)] if v == "N" else conditions(counts))
    }
    got = {(x["round"], x["kernel"], x["variant"], x["m"], x["stride"]): x for x in rows}
    require(
        len(rows) == len(got) and got.keys() == want, "Incomplete or duplicate application matrix"
    )
    for (r, k, v, m, s), row in got.items():
        if v.endswith("P") and v[0] in SAME_RECORDS:
            require(
                row["records_sha256"] == got[r, k, v[0] + "F", m, s]["records_sha256"],
                "P/F record mismatch",
            )
    return got


def summarize(got):
    for k, v, m, s in sorted({key[1:] for key in got}):
        for metric in ("wall_ms", "device_ms"):
            values = [got[r, k, v, m, s][metric] for r in range(1, ROUNDS + 1)]
            comparisons = {"absolute": values}
            bases = ["N"] if v != "N" else []
            if v.endswith("F"):
                bases.append(v[0] + "P")
            if v == "DF":
                bases.append("EF")
            for b in bases:
                comparisons[v + "/" + b] = [
                    x / got[(r, k, b, 0, 1) if b == "N" else (r, k, b, m, s)][metric]
                    for r, x in enumerate(values, 1)
                ]
            # The kernels take microseconds: what ffmt adds to the printf a
            # user would write reads better as time than as a ratio.
            if v.endswith("F"):
                b = v[0] + "P"
                comparisons[v + "-" + b] = [
                    x - got[r, k, b, m, s][metric] for r, x in enumerate(values, 1)
                ]
            for name, series in comparisons.items():
                yield {
                    "kernel": k,
                    "variant": v,
                    "m": m,
                    "stride": s,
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


def main(ident):
    logs, bins = ROOT / f"results/id-{ident}", ROOT / f"build/id-{ident}/application"
    out, work = logs / "application-full", bins / "full"
    shutil.rmtree(out, ignore_errors=True)
    shutil.rmtree(work, ignore_errors=True)
    meta, names = environment(ident, logs)
    builds = list(builds_of(bins, logs, names))
    rows = []
    # One input and host reference per kernel (driver.cpp), on the node's
    # own disk: quda_gauge's is 115 MB, and build/ may be on NFS.
    with tempfile.TemporaryDirectory(prefix=f"ffmt-application-{ident}-") as host:
        for cell in schedule(ident, meta["kernels"], meta["counts"]):
            folder = work / str(cell["seq"])
            folder.mkdir(parents=True)
            print("Run", cell, flush=True)
            program = bins / f"{cell['kernel']}-{cell['variant']}"
            with (folder / "stdout").open("wb") as stdout, (folder / "stderr").open("wb") as stderr:
                subprocess.run(
                    [
                        program,
                        str(cell["m"]),
                        str(WARMUPS),
                        str(timed(cell["kernel"])),
                        str(WORK_ITEMS),
                        Path(host) / cell["kernel"],
                        str(cell["stride"]),
                    ],
                    stdout=stdout,
                    stderr=stderr,
                    cwd=folder,
                    check=True,
                    timeout=600,
                )
            rows.append(check_process(meta, cell, folder))
    got = coverage(rows, names, meta["counts"])
    out.mkdir(parents=True)
    write(out, "timings.csv", summarize(got), meta)
    write(out, "builds.csv", builds, meta)
    write(out, "validation.csv", rows, meta)
    (out / "verified.json").write_text(json.dumps(dict(**meta, processes=len(rows)), indent=2))
    print(f"PASS application/{ident} full: {len(rows)} processes")


if __name__ == "__main__":
    main(*sys.argv[1:])
