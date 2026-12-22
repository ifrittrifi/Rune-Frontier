#!/usr/bin/env bash
# Kompilasi semua fungsi hasil rekompilasi untuk AArch64.
# Pakai: compile_recomp.sh <dir_functions> <dir_include_runtime> <dir_out> <dir_cache>
# INCREMENTAL=1: objek di cache dipakai ulang bila isi sumber + header + flag + compiler sama.
set -euo pipefail
SRC=$1 INC=$2 OUT=$3 CACHE=$4
CXX=${CXX:-/opt/devkitpro/devkitA64/bin/aarch64-none-elf-g++}
AR=${AR:-/opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc-ar}
ARCH=${ARCH:--march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D__SWITCH__}
FLAGS="$ARCH -std=gnu++17 -O2 -fno-fast-math -ffp-contract=off -fno-strict-aliasing -w -I$INC -I$SRC"
BUDGET=${BUDGET:-19200}
INCREMENTAL=${INCREMENTAL:-0}
mkdir -p "$OUT/obj" "$OUT/log" "$CACHE"
GLOBAL=$( { "$CXX" --version | head -1; echo "$ARCH -O2"; sha256sum "$0" | cut -d' ' -f1
  cd "$INC" && find . -type f -print0 | sort -z | xargs -0 sha256sum; cd "$SRC" && find . -name '*.h' -print0 | sort -z | xargs -0 -r sha256sum; } | sha256sum | cut -d' ' -f1)
# precompiled header: mempercepat ribuan file yang memakai header yang sama
if [ -f "$INC/guest_abi/guest_abi.h" ]; then
  mkdir -p "$OUT/pch/guest_abi"
  if $CXX $FLAGS -x c++-header "$INC/guest_abi/guest_abi.h" -o "$OUT/pch/guest_abi/guest_abi.h.gch" 2> "$OUT/log/pch.log"; then
    FLAGS="-I$OUT/pch $FLAGS -include guest_abi/guest_abi.h"
  else echo "header utama gagal dikompilasi:"; head -n 30 "$OUT/log/pch.log"; cp "$OUT/log/pch.log" "$OUT/report.txt"; exit 1; fi
fi
export CXX FLAGS OUT CACHE GLOBAL INCREMENTAL
one() {
  f=$1; n=$(basename "$f" .cpp)
  k=$( { echo "$GLOBAL"; cat "$f"; } | sha256sum | cut -d' ' -f1)
  if [ "$INCREMENTAL" = 1 ] && [ -f "$CACHE/$k.o" ]; then cp "$CACHE/$k.o" "$OUT/obj/$n.o"; echo "$n" >> "$OUT/reused.txt"; return 0; fi
  if $CXX $FLAGS -c "$f" -o "$OUT/obj/$n.o" 2> "$OUT/log/$n.log"; then
    cp "$OUT/obj/$n.o" "$CACHE/$k.o"; rm -f "$OUT/log/$n.log"
  else echo "$n" >> "$OUT/failed.txt"; fi
}
export -f one
: > "$OUT/failed.txt"; : > "$OUT/reused.txt"
total=$(find "$SRC" -name '*.cpp' | wc -l)
[ "$total" -gt 0 ] || { echo "tidak ada file .cpp di $SRC"; exit 1; }
rc=0
find "$SRC" -name '*.cpp' -print0 | sort -z | timeout "$BUDGET" xargs -0 -P"$(nproc)" -I{} bash -c 'one "$1"' _ {} || rc=$?
done_n=$(find "$OUT/obj" -name '*.o' | wc -l); failed=$(wc -l < "$OUT/failed.txt")
{
  echo "summary total=$total ok=$done_n gagal=$failed dari_cache=$(wc -l < "$OUT/reused.txt")"
  [ "$rc" = 124 ] && echo "summary batas waktu habis; jalankan no-cache-build untuk melanjutkan"
  head -n 10 "$OUT/failed.txt" | while read -r n; do echo "===== $n"; grep -m5 -A3 'error' "$OUT/log/$n.log" || head -n 15 "$OUT/log/$n.log"; done
} | tee "$OUT/report.txt"
[ "$done_n" = "$total" ] || exit 1
find "$OUT/obj" -name '*.o' | sort > "$OUT/objects.rsp"
"$AR" rcs "$OUT/librff_recomp.a" "@$OUT/objects.rsp"
ls -lh "$OUT/librff_recomp.a"
