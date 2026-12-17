#!/bin/bash
# Use the same toolchain and runtime selection as test/run_id.sh.
set -eo pipefail
cd "$(dirname "$0")/../.."
case ${1:-} in
  201|305|103) ;;
  *) echo 'usage: test/application/run.sh 201|305|103 smoke|full [kernel]' >&2; exit 64 ;;
esac
args=("$@")
source "test/setup/setup_$1.sh"
umask 077
export FMT_DIR=${FMT_DIR:-/vast/projects/intel_anl_shared/ffmt-ci/releases/20261110-r1/third_party/fmt-main}
export APP_WORK=${APP_WORK:-/vast/projects/intel_anl_shared/ffmt-ci/ci/$(id -un)/application}
mkdir -p "$APP_WORK"
exec "${PYTHON:-/usr/bin/python3.12}" -B test/application/run.py "${args[@]}"
