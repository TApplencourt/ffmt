"""Fail closed on missing or stale application artifacts from the three jobs."""

import argparse
import csv
import json
import math
import os
import re
from pathlib import Path

from native import FIELDS
from run import BLOCK, KERNELS, SEED, TARGETS, N, coverage, device, output, require, summarize


def read(folder, name, ident, commit):
    with (folder / name).open() as stream:
        rows = list(csv.DictReader(stream))
    require(
        all(x["id"] == ident and x["commit"] == commit for x in rows), "Wrong artifact provenance"
    )
    return rows


def check_shared(ident, meta, row):
    # A missing optional ZeInfo property is not a measured zero.
    static = int(row["shared_bytes"])
    require(static >= 0 and int(row["dynamic_shared_bytes"]) == 0, "Invalid shared allocation")
    if ident == "103":
        require(meta["slm_controls_bytes"] == [0, 4096], "Missing SLM controls")
        require(row["zeinfo_slm_bytes"] in ("", str(static)), "Mismatched ZeInfo SLM")
    elif ident == "305":
        require(int(row["lds_runtime_bytes"]) == static, "Mismatched LDS")


def verify(folder, ident, mode, commit):
    meta = json.loads((folder / "verified.json").read_text())
    require(
        (meta["commit"], meta["id"], meta["device"], meta["mode"], meta["kernels"])
        == (commit, ident, device(ident), mode, list(KERNELS)),
        "Wrong application manifest",
    )
    warmups, timed = (5, 30) if mode == "full" else (0, 1)
    require(
        (meta["n"], meta["block"], meta["warmups"], meta["timed"], meta["seed"])
        == (N, BLOCK, warmups, timed, SEED),
        "Wrong benchmark protocol",
    )
    rows = read(folder, "validation.csv", ident, commit)
    for row in rows:
        for key in ("m", "round", "records"):
            row[key] = int(row[key])
        require(
            row["records"] == row["m"] and 0 <= float(row["max_scaled_error"]) <= 5e-12,
            "Invalid validation summary",
        )
        require(re.fullmatch(r"[0-9a-f]{64}", row["records_sha256"]), "Malformed diagnostic digest")
        for metric in ("wall_ms", "device_ms"):
            row[metric] = float(row[metric])
            require(math.isfinite(row[metric]) and row[metric] > 0, "Invalid time")
    require(len({row["runtime"] for row in rows}) == 1, "Mixed runtimes")
    got = coverage(rows, KERNELS, mode)
    builds = read(folder, "builds.csv", ident, commit)
    keys = {(row["kernel"], row["variant"]) for row in builds}
    require(
        len(rows) == meta["processes"]
        and len(builds) == len(keys) == meta["builds"]
        and keys == {(k, v) for _, k, v, _ in got},
        "Missing or duplicate builds",
    )
    if mode == "full":
        controls = {x["kernel"]: int(x["registers"]) for x in builds if x["variant"] == "N"}
        for x in builds:
            check_shared(ident, meta, x)
            require(
                all(
                    x[f] == "" or (math.isfinite(float(x[f])) and float(x[f]) >= 0)
                    for f in FIELDS[1:]
                ),
                "Malformed native metric",
            )
            require(
                int(x["registers"]) > 0
                and int(x["registers"]) - controls[x["kernel"]] == int(x["register_delta_N"])
                and math.isfinite(float(x["compile_seconds"]))
                and float(x["compile_seconds"]) > 0
                and int(x["device_text_bytes"]) > 0,
                "Invalid build measurement",
            )
        timings = read(folder, "timings.csv", ident, commit)
        for actual, expected in zip(timings, summarize(got), strict=True):
            require(
                all(actual[key] == str(value) for key, value in expected.items()),
                "Timing replay differs",
            )

    return meta, builds, got


def summarize_jobs(root, commit):
    full = {}
    failed = False
    modes = ["smoke", "full"] if os.getenv("FFMT_APPLICATION_FULL") == "true" else ["smoke"]
    for mode in modes:
        print(f"## Application {mode}\n\n| ID | " + " | ".join(KERNELS) + " |")
        print("|---" * (1 + len(KERNELS)) + "|")
        for ident in TARGETS:
            try:
                verified = verify(root / "application" / mode / ident / "all", ident, mode, commit)
                if mode == "full":
                    full[ident] = verified
            except (OSError, ValueError, KeyError, TypeError) as exc:
                failed = True
                print(f"| {ident} | " + "unverified | " * len(KERNELS))
                print(f"\n{ident} artifact check failed ({type(exc).__name__})\n")
            else:
                print(f"| {ident} | " + "pass | " * len(KERNELS))
    if full and not failed:
        from performance import generate

        for field in ("header_sha256", "fmt"):
            require(
                len({meta[field] for meta, _, _ in full.values()}) == 1, "Mixed benchmark sources"
            )
        require(all(meta["fmt"] for meta, _, _ in full.values()), "Missing fmt pin")
        generate(full, root / "application-report")
        print("\n[Full performance and resource report](application-report/REPORT.md)")
    return int(failed)


def resource_job(root, commit):
    """Consolidate the three GPU stages without allocating hardware again."""
    rows = []
    for ident in TARGETS:
        _, builds, _ = verify(root / "application/full" / ident / "all", ident, "full", commit)
        shared, residency = {
            "201": (
                "CU_FUNC_ATTRIBUTE_SHARED_SIZE_BYTES",
                "cuOccupancyMaxActiveBlocksPerMultiprocessor",
            ),
            "305": (
                "HIP_FUNC_ATTRIBUTE_SHARED_SIZE_BYTES + compiler LDS",
                "hipModuleOccupancyMaxActiveBlocksPerMultiprocessor",
            ),
            "103": (
                "zeKernelGetProperties.localMemSize",
                "ZeInfo EU thread ceiling, zero SLM only",
            ),
        }[ident]
        for row in builds:
            rows.append(
                row | {"shared_source": shared, "residency_source": residency, "group_size": BLOCK}
            )
        sizes = [int(row["shared_bytes"]) for row in builds]
        print(f"{ident}: {len(sizes)} builds, static shared {min(sizes)} to {max(sizes)} B/group")
    with (root / "application-resources.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--resources", action="store_true")
    args = parser.parse_args()
    job = resource_job if args.resources else summarize_jobs
    raise SystemExit(job(Path("results"), output("git", "rev-parse", "HEAD")))
