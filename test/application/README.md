# GPU application regressions

Five GPU computations, each with live numerical outputs and a diagnostic
print, built and run by the ordinary id machinery: an id whose setup sets
`FFMT_APPLICATION` (today 201, 305 and 103) builds every program with its
own flags in `Makefile.id`, runs the smoke variants in its test goal, and
`test/check_id.py` judges each program as `application:<kernel>-<variant>`,
a state like any test's in `test/configs.json`. They are not `test_*.cpp`
files, and nothing else about the ids changes.

The GitHub build-only ids 108 (icpx AOT for PVC), 208 (Clang CUDA sm_80) and
310 (HIP gfx942) set `FFMT_APPLICATION` too: their build goal builds the
smoke variants, and [test/resource_usage.py](../resource_usage.py) measures
each program as one more file, so the GitHub resource gate compares their
registers, private memory, spills and shared memory base → head like any
test file's.

## Run

The smoke runs are part of the id's test goal, so the ordinary commands run
them, inside an allocation of the id's queue:

```sh
test/run_id.sh 201
python3 test/check_id.py 201
```

Full mode builds all nine variants of each kernel, then
[run.py](run.py) times them:

```sh
test/run_id.sh 201 application-full
```

On GitLab the jobs a100, mi300x and chiatta run the smoke runs with the
other tests. Set **FFMT_APPLICATION_FULL=true** in a pipeline for one
more allocation per queue (`<job>-application-full`). Timings have no
regression thresholds; a missing or incorrect run fails the job.

## Protocol and columns

Each kernel uses double-precision work items in groups of 256: 262144 in
the smoke runs, 4194304 in the full runs, a grid that fills each GPU (at
262144 the MI300X grid fills at most ~42% of its wave slots). C++20,
-O2 -fno-fast-math and FFMT_BUFFER_SIZE=128. The no-print N control runs
once per round. Each P (native) or F (ffmt) executable uses one runtime
predicate for m=0,1,32 after computation and before stores: the work
items 0 to m-1, in one wavefront, and once more for m=32 the work items 0,
64, 128, ..., one per wavefront (the `stride` column), as the printing work
items of an application are rarely contiguous. I prints the
index, `%d` and `{}`. D prints the index and one value, printf's `%.17g`
and ffmt's shortest `{}`. E prints the index and one value with six
scientific fractional digits, `%.6e` and `{:.6e}`. M prints the index and
two or three computed fields, `%.17g` and `{}`. See `diagnostic_index` and
`APP_MULTI` in each [kernel](kernels/) for the selected outputs. The
reference of each printf record is the host's snprintf, and that of each
ffmt record the pinned {fmt} on the host, both from the GPU's own result.
P and F print the same bytes for I and E, not for D and M. Record order may
vary. Every byte, including the newline, must match. The first launch checks every stored value against the host
calculation with error at most 5e-12 times max(1, absolute reference).

Smoke runs N, MP and MF with one launch per condition; a program passes when
every launch exits 0 and prints exactly the records it expects. Full runs one process per
program, which runs each of its conditions (N: one, P and F: four) in each of
five rounds, in turn: one GPU context and host file for them all. Each
condition performs 30 launches (lammps_snap 200: on A100 its clock levels
switch within a process), without warm-up, and its time is the fastest one.
Wall time includes submission through synchronization and stdout flush to
a regular file. Device events are separate. Copies and validation are
outside the timed interval. The first process of each kernel writes
the input and the host reference to a file, which the others read. Compare runs from similar nodes and runtimes.
The records of D and M can differ in length between P and F.

Smoke leaves its logs in results/id-ID/application/ (each program's build
log and each launch's stdout and stderr) and its status lines in
application.log. Full mode writes these files to
results/id-ID/application-full/, the full job's artifact; raw per-process
output stays in build/id-ID/application/full/.

* verified.json records toolchain, device, programs, seed, allocation and commit.
* validation.csv records one process per row, numerical and record checks,
  and minimum wall and device milliseconds.
* timings.csv gives median, minimum and maximum across five rounds.
  Absolute values are in ms. Ratios are dimensionless and computed within
  each round, including DF/EF and method/N at the same kernel, and so are
  the differences F-P (ffmt minus printf, in ms).
* builds.csv gives the wall compile/link seconds Makefile.id measured.

Timing changes compare independent five-round medians. Check the absolute
values, ranges, compiler and node before attributing changes to ffmt.

## Maintaining the kernels

Each header records upstream source links pinned to commits, copyright,
license and adaptations. Keep notices and [license files](LICENSES/) with
these standalone tests. They are separate from the public headers. No
upstream application checkout or patch step is required. When changing
a kernel, keep the reference computation, selected outputs, diagnostics
and licenses in sync and run both modes on each target. A new kernel is one
more header in [kernels/](kernels/), with its `State`, and its name in
`APP_KERNELS` (Makefile.id).
