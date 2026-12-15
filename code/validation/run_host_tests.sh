#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
cc=${CC_HOST:-cc}
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
"$cc" -D__riscv_xlen=64 -std=gnu99 -O2 -fno-builtin -Ilibs -Ikern/debug -Ikern/mm -Ikern/trap -Ikern/process -Ikern/schedule \
    validation/host_sched_test.c tools/test_lab6.c kern/schedule/default_sched.c kern/schedule/default_sched_stride.c kern/schedule/challenge_sched.c -o "$exe"
"$exe"
