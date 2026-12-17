# GPU application regressions

The suite uses the existing three-digit toolchain IDs. It has separate
GitLab jobs and artifacts. The ordinary RUN cases, host builds, build-only
GPU checks, resource gates and accepted failures are unchanged.

| Job | Parent ID / queue | Native tool |
|---|---|---|
| application-201 | 201 / gpu_a100 | Clang CUDA sm_80, ptxas, cuobjdump and CUDA occupancy API |
| application-305 | 305 / gpu_amd_mi300x | HIP gfx942, resource remarks and embedded AMD ELF |
| application-103 | 103 / chiatta | DPC++ SYCL Level Zero, final IGC assembly and ZeInfo |

## Run on JLSE

From the repository root **inside the matching allocation**, choose a command.
Use a fresh checkout or move the previous result leaf aside before repeating.
The selector is one of warpx_boris, mfem_jacobi, quda_gauge, dftfe_density
and lammps_snap. Omitting it selects all five.

```sh
test/application/run.sh 201 smoke warpx_boris
test/application/run.sh 201 smoke
test/application/run.sh 201 full
```

For all GPUs, submit once per target from the login node. Run this loop
with mode=smoke first, then with mode=full for the performance report.
Full mode rebuilds the smoke variants alongside the other configurations.

```sh
mode=full
mkdir -p "$HOME/logs"
for pair in 201:gpu_a100 305:gpu_amd_mi300x 103:chiatta; do
  qsub --cwd="$HOME/logs" -n 1 -t 2:00:00 -q "${pair#*:}" \
    "$PWD/test/application/run.sh" "${pair%:*}" "$mode"
done
```

The wrapper loads test/setup/setup_ID.sh. On JLSE the default FMT_DIR
points to the shared checkout pinned in Makefile.id. Full runs verify its
HEAD. Override FMT_DIR with an absolute path to a clean checkout of that pin.
APP_WORK may name a private absolute directory outside the checkout for raw
evidence. Keep the printed directory
for failures, including the per-command stdout, stderr and command.json.

The three jobs always require smoke. Set **FFMT_APPLICATION_FULL=true** in
a web or scheduled GitLab pipeline for additional full runs. Measurement
values have no regression thresholds. Missing data and incorrect results
fail. The summary job checks downloaded artifacts at
the measured commit. Replay from the root after collecting all three jobs
with `python3.12 test/application/report.py`, setting the same variable if
both modes are present. It checks coverage, numerical errors, paired
output, register deltas and round-based timings.

## Protocol and columns

Each kernel uses 262144 double-precision work items in groups of 256, C++20,
-O2 -fno-fast-math and FFMT_BUFFER_SIZE=128. The no-print N control runs
once per round. Each P (native) or F (ffmt) executable uses one runtime
predicate for m=0,1,32 after computation and before stores. M prints multiple
computed fields. I prints the index. E prints the index and one value
with six scientific fractional digits. DF checks shortest output against
host fmt and parses it back to the GPU double bits. See `diagnostic_index`
and `emit_multi` in each [kernel](kernels/) for the selected outputs. There
is no matching shortest printf case. Record order may vary. Every byte,
including the newline, must match. Each launch checks every stored value against the host
calculation with error at most 5e-12 times max(1, absolute reference).

Smoke runs N, MP and MF with one launch per condition. Full runs 22 conditions
per kernel in each of five shuffled rounds. Matched pairs are adjacent with
2/3 or 3/2 order balance. Each process performs five warm-ups then 30 launches.
Wall time includes submission through synchronization and stdout flush to
a regular file. Device events are separate. Copies, validation and native
resource captures are outside the timed interval. Compare runs from similar
nodes and runtimes. The shortest and scientific records can differ in length.

Only the following files under results/application/MODE/ID/SELECTION are
application artifacts. The all-kernel selection is named all.

* verified.json records toolchain, device, seed, allocation and commit.
* validation.csv records one process per row, numerical and record checks,
  and median wall and device milliseconds. Smoke durations include startup
  effects and should not be used for benchmarking.
* timings.csv (full) gives median, minimum and maximum across five rounds.
  Absolute values are in ms. Ratios are dimensionless and computed within
  each round, including DF/EF and method/N at the same kernel.
* builds.csv gives binary hashes and single wall compile/link seconds.
  Full mode includes native metrics. register_delta_N subtracts the same
  kernel's N. Device text sums executable sections. Theoretical occupancy
  is a resource limit estimate, never measured occupancy.

Blank metrics mean unavailable, never inferred zero. A100 reports registers
per thread, local and stack bytes per thread, ptxas spill load/store bytes,
static shared bytes per block and resident blocks per SM. AMD reports VGPRs,
secondary SGPRs and AGPRs, scratch bytes/lane, SGPR and VGPR spill counts and
LDS bytes/block. Its fraction uses compiler waves_per_simd divided by eight
and may omit LDS limits. Intel reports used GRFs per SIMD hardware thread
from the assembly matching final program bytes. The GRF budget, SIMD width
and EU thread count are separate. The fraction uses EU threads divided by
eight. Optional ZeInfo private_size, spill_size and slm_size are bytes only
when present. Other backends' allocation fields and unavailable breakdowns
are left blank.

## Read a report

The default application-smoke-summary job produces application-summary.md.
For full pipelines application-summary also writes application-report/REPORT.md,
device tables, comparison CSVs and PNG/PDF figures. Local replay of full runs
requires gnuplot with pngcairo and pdfcairo. The GPU jobs upload only the
listed summaries. Keep raw logs and binaries outside the checkout.

The full job looks for metrics.json from a previous successful main pipeline
with an application-summary job. The report identifies its commit, pipeline
and job. An absent, expired or incompatible artifact leaves historical
comparisons blank. For offline replay place the selected main artifact at
results/previous.json. Keep measurements out of Git. Bump SCHEMA in
performance.py when workloads, protocol or units cease to be comparable.

Resource differences subtract N, the matching native build where available,
or the previous run. Timing changes compare independent five-round medians.
Positive changes indicate longer times. Check the absolute values, ranges,
compiler and node before attributing changes to ffmt.

## Maintaining the kernels

Each header records upstream source links pinned to commits, copyright,
license and adaptations. Keep notices and [license files](LICENSES/) with
these standalone tests. They are separate from the public headers. No
upstream application checkout or patch step is required. When changing
a kernel, keep the reference computation, selected outputs, diagnostics
and licenses in sync and run both modes on each target.
