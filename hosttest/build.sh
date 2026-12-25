#!/usr/bin/env bash
# Build the host harness around the unmodified core in ngp/.
#   hosttest/build.sh         ngp_host, with AddressSanitizer and UBSan
#   hosttest/build.sh fast    ngp_host_fast, optimised, for long runs and timing
#   TRACE=1                   log undefined instructions, odd jumps and system calls
set -euo pipefail
cd "$(dirname "$0")/.."   # repo root

flags=(-Wall -Wextra -Wno-unused-parameter -fno-strict-aliasing -I ngp)
[ -n "${TRACE:-}" ] && flags+=(-DNGP_TRACE)
out=hosttest/ngp_host
if [ "${1:-}" = fast ]; then
  out=hosttest/ngp_host_fast
  flags+=(-O2)
else
  flags+=(-O1 -g -fsanitize=address,undefined -fno-sanitize=shift -fno-omit-frame-pointer)
fi
# The Z80 core is third-party code: no warnings for it
cc "${flags[@]}" -w -c ngp/z80/z80.c -o "$out.z80.o"
cc "${flags[@]}" ngp/*.c hosttest/host_main.c "$out.z80.o" -lm -o "$out"
rm -f "$out.z80.o"
echo "built $out"
