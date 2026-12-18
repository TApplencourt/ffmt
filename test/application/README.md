# GPU application regressions

Five GPU computations, each with live numerical outputs and a diagnostic
print, built and run by the ordinary id machinery: an id whose setup sets
`FFMT_APPLICATION` (today 201, 305 and 103) builds every program with its
own flags in `Makefile.id`, runs the smoke variants in its test goal, and
`test/check_id.py` judges each program as `application:<kernel>-<variant>`,
a state like any test's in `test/configs.json`. They are not `test_*.cpp`
files, and nothing else about the ids changes.

| Id / job | Native resource tool (full mode) |
|---|---|
| 201 / a100 | Clang CUDA sm_80, ptxas, cuobjdump and CUDA occupancy API |
| 305 / mi300x | HIP gfx942, resource remarks and embedded AMD ELF |
| 103 / chiatta | DPC++ SYCL Level Zero, final IGC assembly and ZeInfo |

## Run

The smoke runs are part of the id's test goal, so the ordinary commands run
them, inside an allocation of the id's queue:

```sh
test/run_id.sh 201
python3 test/check_id.py 201
```

Full mode builds all eight variants of each kernel, then
[run.py](run.py) times them and collects their native resources:

```sh
test/run_id.sh 201 application-full
```

On GitLab the jobs a100, mi300x and chiatta run the smoke runs with the
other tests. Set **FFMT_APPLICATION_FULL=true** in a web or scheduled
pipeline for one more allocation per queue (`<job>-application-full`) and
the `application-summary` report. Measurement values have no regression
thresholds; missing data and incorrect results fail that report.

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

Smoke runs N, MP and MF with one launch per condition; a program passes when
every launch exits 0 and prints exactly the records it expects. Full runs 22 conditions
per kernel in each of five shuffled rounds. Matched pairs are adjacent with
2/3 or 3/2 order balance. Each process performs five warm-ups then 30 launches.
Wall time includes submission through synchronization and stdout flush to
a regular file. Device events are separate. Copies, validation and native
resource captures are outside the timed interval. Compare runs from similar
nodes and runtimes. The shortest and scientific records can differ in length.

Smoke leaves its logs in results/id-ID/application/ (each program's build
log and each launch's stdout and stderr) and its status lines in
application.log. Full mode writes these files to
results/id-ID/application-full/, the full job's artifact; raw per-process
output stays in build/id-ID/application/full/.

* verified.json records toolchain, device, seed, allocation and commit.
* validation.csv records one process per row, numerical and record checks,
  and median wall and device milliseconds.
* timings.csv gives median, minimum and maximum across five rounds.
  Absolute values are in ms. Ratios are dimensionless and computed within
  each round, including DF/EF and method/N at the same kernel.
* builds.csv gives binary hashes, the wall compile/link seconds Makefile.id
  measured, and native metrics. register_delta_N subtracts the same
  kernel's N. Device text sums executable sections. Theoretical occupancy
  is a resource limit estimate, never measured occupancy.

Blank metrics mean unavailable, never inferred zero. Registers, private
memory, spills and shared memory are read by the parsers of
[test/resource_usage.py](../resource_usage.py), so they mean what the GitHub
resource gate means. A100 reports registers per thread, local and stack
bytes per thread, ptxas spill load/store bytes, static shared bytes per
block and resident blocks per SM. AMD reports VGPRs + AGPRs (AGPRs and
secondary SGPRs also separately), scratch bytes/lane, SGPR and VGPR spill
counts and LDS bytes/block. Its fraction uses active blocks per CU times 256
divided by maximum threads per CU. Intel reports the GRFs used by the
instructions of the assembly matching final program bytes. The GRF budget,
SIMD width and EU thread count are separate. The fraction uses EU threads
divided by eight. Private, spill and SLM bytes come from ZeInfo. Other
backends' allocation fields and unavailable breakdowns are left blank.

## Read a report

The smoke results are rows of the jlse-summary table, like every id's.
For full pipelines application-summary writes application-summary.md,
application-report/REPORT.md, device tables, comparison CSVs, PNG/PDF
figures and application-resources.csv. Local replay requires gnuplot with
pngcairo and pdfcairo: put the three full jobs' artifacts in results/ at
their measured commit and run `python3.12 test/application/report.py`.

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
and licenses in sync and run both modes on each target. A new kernel is one
more name in `APP_KERNELS` (Makefile.id), `KERNELS` (run.py) and formats.hpp.

### Shared memory and residency

Full mode has a named native resource stage for each ID between compilation
and timing. It reuses that allocation and the same images. The
`application-summary` job verifies and combines all 120 builds into
`results/application-resources.csv`.

`shared_bytes` is static memory per block or work-group. The launch contract
makes `dynamic_shared_bytes` zero for these programs. CUDA and HIP request
no dynamic bytes and SYCL binds no local accessor. Update this field and
the occupancy calls together if that changes. Private memory, stack and
spills are separate. Empty optional fields indicate missing measurements.

* CUDA reads the cubin function's shared-size attribute. The driver occupancy
  API uses the same function, 256 threads and zero dynamic bytes.
* HIP compares compiler LDS remarks with the module function attribute
  (`lds_runtime_bytes`) in the extracted gfx942 image. The module occupancy
  API includes LDS limits. Keep compiler waves/SIMD as a separate quantity.
* Intel requires the Level Zero development headers and loader on the GPU
  node. The helper loads the final native JIT module and calls
  `zeKernelGetProperties` before setting any arguments. It checks
  `localMemSize` against `zeinfo_slm_bytes` when reported. Each full job
  first executes a zero control and a 4096-byte group-local exchange with
  a barrier and checked cross-lane results. The EU thread fraction is only
  a ceiling. Leave it blank for nonzero SLM without a validated residency
  model.

The residency figure compares the three multi-field controls. Device pages
show static bytes and differences from N, printf and the previous compatible
main run. The comparison CSV covers every field and variant, including zero
baselines where percentages would be undefined. Schema 3 separates the
shared register definitions from older measurements.
