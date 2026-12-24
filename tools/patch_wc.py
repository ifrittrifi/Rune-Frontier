#!/usr/bin/env python3
"""Tambal header WiiCompiled: semua akses memori guest lewat jalur terperiksa.

Kode hasil rekompilasi punya jalur cepat (mis. FlatWriteRam* untuk stack) yang menulis
langsung ke alamat tetap. Runtime kita belum memetakan memori di sana, jadi jalur itu crash.
Pakai: patch_wc.py <dir WiiCompiled>
"""
import re
import sys
from pathlib import Path

inc = Path(sys.argv[1]) / "runtime/include/guest_abi"


def sub(path, pattern, repl, count=1):
    text = path.read_text()
    new, n = re.subn(pattern, repl, text)
    if n != count:
        sys.exit(f"patch_wc: {path.name}: '{pattern}' cocok {n} kali, harusnya {count}")
    path.write_text(new)


def by_size(prefix, addr, value=None):
    lines = []
    for size, bits in ((1, 8), (2, 16), (4, 32), (8, 64)):
        call = f"Memory::{prefix}{bits}({addr}" + (f", static_cast<uint{bits}_t>({value}))" if value else ")")
        body = f"{call}; return;" if value else f"return static_cast<T>({call});"
        lines.append(f"    if constexpr (sizeof(T) == {size}) {{ {body} }}")
    return "\n".join(lines) + "\n"


# Semua thread guest berbagi satu CpuContext dan hanya satu yang berjalan pada satu waktu, jadi variabel ini
# tidak perlu per-thread. Di Switch setiap akses thread_local lewat __emutls_get_address (~11% CPU).
sub(inc / "cpu_context.h", r"inline thread_local CpuContext\* g_currentCpuContext", "inline CpuContext* g_currentCpuContext")
sub(inc / "exec_guard.h", r"inline thread_local uint32_t g_currentTranslatedExecutionAddress",
    "inline uint32_t g_currentTranslatedExecutionAddress")
sub(inc / "dispatch.h", r"inline thread_local IndirectResolvedDispatchMemoEntry", "inline IndirectResolvedDispatchMemoEntry")

mem = inc / "memory_access.h"
for name, args, kind, addr in (
    ("FlatLoad", r"uint32_t address", "Read", "address"),
    ("FlatStore", r"uint32_t address, T value", "Write", "address"),
    ("FlatLoadD", r"uint32_t base", "Read", "FlatDispAddress<D>(base)"),
    ("FlatStoreD", r"uint32_t base, T value", "Write", "FlatDispAddress<D>(base)"),
):
    ret = "T" if kind == "Read" else "void"
    body = by_size(kind, addr, "value" if kind == "Write" else None)
    sub(mem, rf"(MKW_MEMORY_FORCE_INLINE {ret} {name}\({args}\) \{{\n)(?:.*\n)*?\}}\n",
        lambda m: m.group(1) + body + "}\n")

# x86-64 (simulasi) harus berperilaku sama dengan Switch: periksa saat jalan, bukan dilipat.
sub(inc / "flat_memory.h", r"#define MKW_GUEST_FLAT_FIXED_PAGE_SIZE 1\n", "")
print("patch_wc: ok")
