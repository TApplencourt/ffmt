"""Render verified application results. Only a full main CI artifact can supply a baseline."""

import csv
import json
import math
import os
import re

from figures import DEVICES, LABELS, PRIVATE, REG, figures
from native import FIELDS, require
from run import KERNELS, TARGETS, summarize

# Bump when the workload or units change incompatibly.
SCHEMA = 2
METRICS = ["compile_seconds", *FIELDS[1:]]


def baseline(path, keys):
    if not path.exists():
        return {}, "No previous successful full main artifact available."
    try:
        data = json.loads(path.read_text())
        require(data["schema"] == SCHEMA and data["branch"] == "main", "Wrong source")
        require(re.fullmatch("[0-9a-f]{40}", data["commit"]), "Wrong commit")
        job, pipeline = int(data["job"]), int(data["pipeline"])
        require(
            job > 0 and 0 < pipeline < int(os.getenv("CI_PIPELINE_ID", pipeline + 1)), "Not earlier"
        )
        values = data["values"]
        require(isinstance(values, dict) and values.keys() == keys, "Wrong coverage")
        for v in values.values():
            require(
                v is None or (type(v) in (int, float) and math.isfinite(v) and v >= 0), "Bad metric"
            )
        return values, f"Compared with main `{data['commit']}`, pipeline {pipeline}, job {job}."
    except (OSError, ValueError, TypeError, KeyError, OverflowError, RecursionError):
        return {}, "Previous artifact incompatible or incomplete. No historical comparison."


def control(v):
    return v[0] + "P" if v in ("IF", "EF", "MF") else None


def delta(value, base):
    return None if value is None or base is None else value - base


def table(path, rows):
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)


def comparisons(out, commit, times, native, old):
    resources = []
    for key, value in native.items():
        i, k, v, f = key
        resources.append(
            {
                "commit": commit,
                "id": i,
                "kernel": k,
                "variant": v,
                "field": f,
                "value": value,
                "delta_N": delta(value, native[i, k, "N", f]),
                "delta_printf": delta(value, native.get((i, k, control(v), f))),
                "previous": old[key],
                "delta_previous": delta(value, old[key]),
            }
        )
    table(out / "resource-comparison.csv", resources)
    timings = []
    for key, (med, lo, hi) in times.items():
        i, k, v, m, scope, measure = key
        timings.append(
            {
                "commit": commit,
                "id": i,
                "kernel": k,
                "variant": v,
                "m": m,
                "scope": scope,
                "measure": measure,
                "median": med,
                "minimum": lo,
                "maximum": hi,
                "previous": old[key],
                "change_percent": 100 * (med / old[key] - 1) if old[key] else None,
            }
        )
    table(out / "timing-comparison.csv", timings)


def device_page(meta, runtime, note, times, builds, native, old):
    i, commit = meta["id"], meta["commit"]
    page = [
        f"# {DEVICES[i]} · {commit}",
        note,
        (
            f"Node `{meta['node']}`, device `{meta['device']}`, runtime `{runtime}`. "
            f"Compiler `{meta['version']}`, flags `{' '.join(meta['flags'])}`. Host fmt `{meta['fmt']}`."
        ),
        (
            "N disables diagnostics. I prints the index, E scientific, D shortest and M multiple fields. "
            "P uses printf and F uses ffmt. Times in ms show the median [minimum, maximum] of five process medians, 30 launches each after five warm-ups. "
            "Ratios pair ffmt with printf within rounds. Shortest uses scientific ffmt as its denominator. Changes from main are signed, positive time changes indicate slowdowns."
        ),
        (
            f"Registers in {REG[i]}, private memory in {PRIVATE[i]}. Spill columns give CUDA store/load bytes, HIP SGPR/VGPR counts or Intel spill bytes. "
            "Shared memory is static bytes per group. Dynamic allocation is zero. CUDA and HIP use module occupancy at 256 threads. Intel shows the EU thread ceiling only when SLM is zero. Dashes mean unavailable."
        ),
    ]
    page.append(
        {
            "201": "Static shared from CUDA function attributes.",
            "305": "LDS from compiler remarks checked against HIP function attributes.",
            "103": "Static SLM from Level Zero localMemSize before argument binding. Zero and 4096 B controls passed. Missing ZeInfo values remain blank in the CSV.",
        }[i]
    )
    spills = {
        "201": ["spill_stores_bytes", "spill_loads_bytes"],
        "305": ["spill_sgpr_count", "spill_vgpr_count"],
        "103": ["spill_bytes"],
    }
    page = ["\n\n".join(page)]
    for k in KERNELS:
        page.extend(
            [
                f"\n## {LABELS[k]}\n",
                "| Build | Compile s | Reg | Δ reg N | Δ reg printf | Δ reg main | Private | Spills | Shared B | Δ N | Δ printf | Δ main | Text B | Occupancy |\n|---|"
                + "---:|" * 13,
            ]
        )
        for (device, kernel, v), row in builds.items():
            if (device, kernel) != (i, k):
                continue
            key = i, k, v, "registers"
            reg = native[key]
            fields = [v, f"{float(row['compile_seconds']):.3f}", row["registers"]]
            for base in (
                native[i, k, "N", "registers"],
                native.get((i, k, control(v), "registers")),
                old[key],
            ):
                fields.append(f"{reg - base:+g}" if base is not None else "—")
            shared = native[i, k, v, "shared_bytes"]
            shared_deltas = [
                f"{shared - base:+g}" if base is not None else "—"
                for base in (
                    native[i, k, "N", "shared_bytes"],
                    native.get((i, k, control(v), "shared_bytes")),
                    old[i, k, v, "shared_bytes"],
                )
            ]
            fields.extend(
                [
                    row["private_bytes"],
                    "/".join(row[f] or "—" for f in spills[i]),
                    row["shared_bytes"],
                    *shared_deltas,
                    row["device_text_bytes"],
                    row["theoretical_occupancy_fraction"],
                ]
            )
            page.append("| " + " | ".join(f or "—" for f in fields) + " |")
        page.append(
            "\n| Build | Records | Wall | Δ main | Ratio | Device | Δ main | Ratio |\n|---|"
            + "---:|" * 7
        )
        for device, kernel, v, m, scope, measure in times:
            if (device, kernel, scope, measure) != (i, k, "wall_ms", "absolute"):
                continue
            cells = [v, str(m)]
            for metric in ("wall_ms", "device_ms"):
                key = i, k, v, m, metric, "absolute"
                med, lo, hi = times[key]
                cells.extend(
                    [
                        f"{med:.4g} [{lo:.4g}, {hi:.4g}]",
                        f"{100 * (med / old[key] - 1):+.1f}%" if old[key] else "—",
                    ]
                )
                pair = times.get((i, k, v, m, metric, v + "/" + (control(v) or "EF")))
                cells.append("{:.3f} [{:.3f}, {:.3f}]".format(*pair) if pair else "—")
            page.append("| " + " | ".join(cells) + " |")
    return "\n".join(page) + "\n"


def generate(full, out):
    out.mkdir(exist_ok=True)
    commit = next(iter(full.values()))[0]["commit"]
    times = {}
    builds = {}
    for i, (_, rows, got) in full.items():
        for x in summarize(got):
            times[i, x["kernel"], x["variant"], x["m"], x["scope"], x["measure"]] = tuple(
                x[f] for f in ("median", "minimum", "maximum")
            )
        for row in rows:
            builds[i, row["kernel"], row["variant"]] = row
    figures(out, times, builds)
    native = {
        (i, k, v, f): float(row[f]) if row[f] else None
        for (i, k, v), row in builds.items()
        for f in METRICS
    }
    values = {key: t[0] for key, t in times.items()} | native
    flat = {"/".join(map(str, key)): value for key, value in values.items()}
    previous, note = baseline(out.parent / "previous.json", flat.keys())
    old = {key: previous.get("/".join(map(str, key))) for key in values}

    comparisons(out, commit, times, native, old)
    for i, (meta, _, got) in full.items():
        runtime = next(iter(got.values()))["runtime"]
        (out / f"{i}.md").write_text(device_page(meta, runtime, note, times, builds, native, old))
    report = [
        "# GPU application regressions",
        f"Commit `{commit}`. {note}",
        "All smoke and full checks passed. Each cell covers 3 smoke and 8 full builds, 7 smoke and 110 full processes. Select a device for absolute timings and native resources.",
        "| Device | "
        + " | ".join(LABELS.values())
        + " |\n|---|"
        + "---|" * len(KERNELS)
        + "\n"
        + "\n".join(
            f"| [{DEVICES[i]} ({i})]({i}.md) |" + " pass |" * len(KERNELS) for i in TARGETS
        ),
        "![Paired times](performance.png)\n\n![Native allocation](resources.png)\n\n![Shared and residency](residency.png)",
        (
            "Ranges span five rounds. Ratios below one favor ffmt. Performance and resource changes are informational. "
            "See [timing changes](timing-comparison.csv) and [resource changes](resource-comparison.csv) for all controls and signed differences. Blank means unavailable."
        ),
    ]
    (out / "REPORT.md").write_text("\n\n".join(report) + "\n")
    (out / "metrics.json").write_text(
        json.dumps(
            {
                "schema": SCHEMA,
                "commit": commit,
                "branch": os.getenv("CI_COMMIT_BRANCH"),
                "job": os.getenv("CI_JOB_ID"),
                "pipeline": os.getenv("CI_PIPELINE_ID"),
                "values": flat,
            }
        )
        + "\n"
    )
