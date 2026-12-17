"""Build and validate GPU application kernels. Full mode also collects timings and native resources."""

import argparse
import csv
import itertools
import json
import math
import os
import platform
import random
import re
import shlex
import statistics
import subprocess
import tempfile
import time
from pathlib import Path

import native
from native import dump, require, sha
from validate import validate_run

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
KERNELS = ("warpx_boris", "mfem_jacobi", "quda_gauge", "dftfe_density", "lammps_snap")
TARGETS = {
    "201": ("a100", "cuda", 1, ["-Xcuda-ptxas", "-v"]),
    "305": ("mi300x", "hip", 2, ["-Rpass-analysis=kernel-resource-usage"]),
    "103": ("chiatta", "sycl", 3, []),
}
METHODS = "NPF"
CASES = "IDEM"
COUNTS = (0, 1, 32)
SEED = 42
N = 262144
BLOCK = 256


def device(ident):
    configs = json.loads((ROOT / "test/configs.json").read_text())
    row = next(c for c in configs if c["id"] == ident)
    require(
        row["ci"] == "jlse:" + TARGETS[ident][0] and row.get("goal", "test") == "test",
        "ID mapping changed",
    )
    return row["device"]


def schedule(ident, mode, kernels):
    rng = random.Random(f"{SEED}/{ident}/format/all-kernels-v1")
    pairs = "IEM" if mode == "full" else "M"
    orders = {}
    for key in itertools.product(kernels, pairs, COUNTS):
        bits = [0, 0, 1, 1]
        rng.shuffle(bits)
        orders[key] = bits + [rng.randrange(2)]
    plan = []
    for r in range(5 if mode == "full" else 1):
        for k in rng.sample(list(kernels), len(kernels)):
            blocks = [[("N", 0)]]
            if mode == "full":
                blocks.append([("DF", m) for m in COUNTS])
            for case, m in itertools.product(pairs, COUNTS):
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


def environment(ident, mode, kernels):
    compiler = shlex.split(os.environ["CXX"])
    flags = shlex.split(os.environ["FFMT_FLAGS"])
    require(all(f in flags for f in ("-O2", "-std=c++20", "-fno-fast-math")), "Setup flags changed")
    fmt = Path(os.environ["FMT_DIR"]).resolve()
    pin = re.search(r"(?m)^FMT_REF\s*\?=\s*(\w+)", (ROOT / "Makefile.id").read_text())[1]
    if mode == "full":
        require(
            output("git", "-c", f"safe.directory={fmt}", "-C", fmt, "rev-parse", "HEAD") == pin,
            "Wrong fmt pin",
        )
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
        "mode": mode,
        "kernels": list(kernels),
        "commit": output("git", "rev-parse", "HEAD"),
        "header_sha256": sha(ROOT / "include/ffmt/base.hpp"),
        "fmt": pin if mode == "full" else None,
        "compiler": compiler,
        "version": output(*compiler, "--version").splitlines()[0],
        "flags": flags,
        "link": shlex.split(os.getenv("FFMT_LDFLAGS", "")),
        "device": device(ident),
        "node": platform.node(),
        "job": os.getenv("COBALT_JOBID"),
        "seed": SEED,
        "n": N,
        "block": BLOCK,
        "warmups": 5 if mode == "full" else 0,
        "timed": 30 if mode == "full" else 1,
    }


def invoke(cmd, folder):
    dump(folder / "command.json", cmd)
    with (folder / "stdout").open("wb") as stdout, (folder / "stderr").open("wb") as stderr:
        start = time.perf_counter()
        subprocess.run(cmd, stdout=stdout, stderr=stderr, cwd=folder, check=True, timeout=600)
        elapsed = time.perf_counter() - start
    return elapsed


def build(meta, work, k, v):
    ident = meta["id"]
    _, _, backend, extra = TARGETS[ident]
    folder = work / f"{k}-{v}"
    folder.mkdir()
    binary = folder / "app"
    cmd = (
        meta["compiler"]
        + meta["flags"]
        + extra
        + [
            "-I" + str(ROOT / "include"),
            f"-DAPP_BACKEND={backend}",
            f"-DAPP_METHOD={METHODS.index(v[-1])}",
            f"-DAPP_KERNEL={KERNELS.index(k)}",
            "-DFFMT_BUFFER_SIZE=128",
            f"-DAPP_FORMAT_CASE={CASES.index(v[0]) if v != 'N' else 3}",
        ]
    )
    if v == "DF":
        cmd += ["-isystem" + str(Path(os.environ["FMT_DIR"]).resolve() / "include")]
    print("Building", k, v, flush=True)
    seconds = invoke(cmd + [str(HERE / "driver.cpp")] + meta["link"] + ["-o", str(binary)], folder)
    row = {"kernel": k, "variant": v, "binary_sha256": sha(binary), "compile_seconds": seconds}
    return row


def collect_resources(meta, work, builds):
    """One resource stage per allocation. Reuse the binaries before timing."""
    ident = meta["id"]
    collector = native.Collector(ident, HERE, work)
    if ident == "103":
        meta["slm_controls_bytes"] = collector.controls
    for (k, v), row in builds.items():
        folder = work / f"{k}-{v}"
        binary = folder / "app"
        if ident == "201":
            stats = collector.cuda(binary, folder, folder / "stderr")
        elif ident == "305":
            stats = collector.hip(binary, folder, folder / "stdout")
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
        "backend": TARGETS[meta["id"]][1],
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


def coverage(rows, kernels, mode):
    full = mode == "full"
    want = {
        (r, k, v, m)
        for r in range(1, 6 if full else 2)
        for k in kernels
        for v in ("N", "MP", "MF") + (("IP", "IF", "EP", "EF", "DF") if full else ())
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
            values = [got[r, k, v, m][metric] for r in range(1, 6)]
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
    mode, kernels = meta["mode"], meta["kernels"]
    got = coverage(rows, kernels, mode)
    out.mkdir(parents=True)
    if mode == "full":
        for (k, v), row in builds.items():
            row["register_delta_N"] = row["registers"] - builds[k, "N"]["registers"]
        write(out, "timings.csv", summarize(got), meta)
    write(out, "builds.csv", builds.values(), meta)
    write(out, "validation.csv", rows, meta)
    dump(out / "verified.json", dict(**meta, builds=len(builds), processes=len(rows)))
    for k in kernels:
        print(f"PASS application/{meta['id']}/{k} {mode}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("id", choices=TARGETS)
    parser.add_argument("mode", choices=["smoke", "full"])
    parser.add_argument("kernel", nargs="?", choices=KERNELS)
    args = parser.parse_args()
    ident, mode = args.id, args.mode
    kernels = [args.kernel] if args.kernel else list(KERNELS)
    out = ROOT / "results/application" / mode / ident / (args.kernel or "all")
    require(not out.exists(), "Use a fresh results directory: " + str(out))
    work = Path(tempfile.mkdtemp(prefix=f"{ident}-{mode}-", dir=os.environ["APP_WORK"])).resolve()
    require(not work.is_relative_to(ROOT), "Keep raw data outside checkout")
    print("Private work directory", work, flush=True)
    meta = environment(ident, mode, kernels)
    dump(work / "meta.json", meta)
    plan = schedule(ident, mode, kernels)
    dump(work / "plan.json", plan)
    builds = {
        (k, v): build(meta, work, k, v)
        for k, v in sorted({(x["kernel"], x["variant"]) for x in plan})
    }
    if mode == "full":
        print(
            f"section_start:{int(time.time())}:resources_{ident}\r\033[0KNative resources {ident}",
            flush=True,
        )
        collect_resources(meta, work, builds)
        print(f"section_end:{int(time.time())}:resources_{ident}\r\033[0K", flush=True)
    rows = []
    for cell in plan:
        folder = work / str(cell["seq"])
        folder.mkdir()
        binary = work / f"{cell['kernel']}-{cell['variant']}" / "app"
        print("Run", cell, flush=True)
        invoke(
            [
                str(binary),
                "--n",
                str(N),
                "--emit",
                str(cell["m"]),
                "--warmups",
                str(meta["warmups"]),
                "--repetitions",
                str(meta["timed"]),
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
    main()
