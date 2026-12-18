#!/bin/bash
# Build and run the ffmt tests for one id of test/configs.json.
#
#   test/run_id.sh 201        build and run id 201
#   test/run_id.sh 201 build  build only
#
# Sources test/setup/setup_<id>.sh, so its modules and exports are in
# place, then runs Makefile.id, which reads CXX, FFMT_FLAGS and the rest
# from the environment.
cd "$(dirname "$0")/.." || exit 1

# Read the arguments before sourcing: the setup scripts run `set --` for
# setvars.sh, which clears them.
ID=${1:?usage: test/run_id.sh <id> [test|build]}
GOAL=${2:-test}

SETUP=test/setup/setup_$ID.sh
if [ ! -f "$SETUP" ]; then
  echo "test/run_id.sh: no $SETUP" >&2
  exit 1
fi
source "$SETUP"

# The logs test/check_id.py reads are written anew by every run: remove
# them first, so that an interrupted run cannot pass for a complete one with
# what an earlier run left. mkdir: results/ may be gone while build/ stays.
mkdir -p "results/id-$ID"
rm -f "results/id-$ID"/{config.txt,tests.log,negative.log,extra.log,application.log,summary.md} "results/id-$ID"/*.run.log
rm -rf "results/id-$ID/application"

# -j: the compiles are independent targets. Programs that use the GPU
# still run one at a time; Makefile.id orders them. --keep-going: one
# target that fails must not stop the others from leaving their logs.
# getconf, not nproc: macOS has no nproc. At most 32: more only starves
# the compilers (ROCm 10's ld.lld failed to create threads at -j128 on a
# JLSE login node).
JOBS=$(getconf _NPROCESSORS_ONLN)
[ "$JOBS" -gt 32 ] && JOBS=32
exec make --keep-going -j"$JOBS" -f Makefile.id id="$ID" "$GOAL"
