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

# Akses "resolved" (beberapa field lewat satu pointer) dan paired-single meminta pointer host. Dalam mode
# terperiksa aslinya selalu memberi null, sehingga SEMUA akses itu jatuh ke jalur paling lambat. Beri pointer
# dari tabel bias bila seluruh rentang ada di satu potongan RAM; selain itu (MMIO, FIFO GX, tepi wilayah)
# tetap null. Tabel "readable" dipakai juga untuk tulis: penjadwal game diarahkan ke tabel kosong di sana.
sub(mem, r"(?=// Flat form: guest_flat_memory)",
    "MKW_MEMORY_FORCE_INLINE uint8_t* RffHost(uint32_t start, uint32_t length) {\n"
    "    const uintptr_t bias = g_fullReadablePageBias[start >> kPageShift];\n"
    "    if (bias == 0 || g_fullReadablePageBias[(start + length - 1u) >> kPageShift] != bias) [[unlikely]]\n"
    "        return nullptr;\n"
    "    return reinterpret_cast<uint8_t*>((bias - 1u) + start);\n"
    "}\n\n")
sub(mem, r"if \(GuestFlat::RequiresCheckedAccess\(\)\) \{\n(?:\s*//.*\n)*\s*\(void\)needsWrite;\n\s*return nullptr;\n\s*\}",
    "if (GuestFlat::RequiresCheckedAccess()) { (void)needsWrite; return RffHost(guestStart, length); }")
sub(mem, r"if \(GuestFlat::RequiresCheckedAccess\(\) \|\| length == 0 \|\| length > window\) return nullptr;",
    "if (length == 0 || length > window) return nullptr;\n"
    "    if (GuestFlat::RequiresCheckedAccess()) return RffHost(address, length);")
sub(mem, r"if \(GuestFlat::RequiresCheckedAccess\(\) \|\| PsqPairWindowNeedsPolicy<D>\(base\)\) \[\[unlikely\]\]",
    "if (GuestFlat::RequiresCheckedAccess()) return RffHost(address, 8);\n"
    "    if (PsqPairWindowNeedsPolicy<D>(base)) [[unlikely]]")
# salinan cepat lewat alamat flat tetap: alamat itu tidak dipetakan di sini
sub(mem, r"(?=    if \(!g_fullReadablePageBias\[from >> kPageShift\] \|\|)",
    "    if (GuestFlat::RequiresCheckedAccess()) return;\n")
psq = inc.parent / "isa/ppc_isa_quantized.h"
for name, size in (("FlatHost", "Size"), ("ReadableHost", "8"), ("WritableHost", "8")):
    sub(psq, rf"(PpcTryGetPsq{name}Inline\(uint32_t addr\)\n\{{(?:.*\n)*?\s*if \(GuestFlat::RequiresCheckedAccess\(\)\) \[\[unlikely\]\]\n\s*)return nullptr;",
        lambda m: m.group(1) + f"return MemoryInline::RffHost(addr, {size});")

# x86-64 (simulasi) harus berperilaku sama dengan Switch: periksa saat jalan, bukan dilipat.
sub(inc / "flat_memory.h", r"#define MKW_GUEST_FLAT_FIXED_PAGE_SIZE 1\n", "")
# Tulisan ke FIFO GX (0xCC008000) lewat pointer jatuh ke jalur dingin berlapis (ColdWrite -> FlatWrite ->
# Memory::Write -> Write*Slow -> gx_write). Jutaan kali per detik di adegan berat: kirim langsung ke pengurai.
sub(mem, r"(?=template <typename T>\nMKW_MEMORY_FORCE_INLINE void WriteResolved\()",
    lambda m: 'extern "C" void gx_write(const uint8_t* data, uint32_t len);\n'
    "template <typename T>\n"
    "MKW_MEMORY_FORCE_INLINE bool RffFifo(uint32_t address, T value) {\n"
    "    if constexpr (sizeof(T) <= 4) {\n"
    "        if (address == 0xCC008000u) {\n"
    "            const T be = MaybeByteSwap(value);\n"
    "            gx_write(reinterpret_cast<const uint8_t*>(&be), sizeof(T));\n"
    "            return true;\n"
    "        }\n"
    "    }\n"
    "    return false;\n"
    "}\n\n")
sub(mem, r"\[\[unlikely\]\] ColdWrite<WriteResolvedFallback<T>>\(address, value\);",
    "if (RffFifo(address, value)) return;\n    [[unlikely]] ColdWrite<WriteResolvedFallback<T>>(address, value);")
sub(mem, r"(if \(WriteResolvedScalar\(r, o, bits\)\) return;\n)(    \[\[unlikely\]\] (?:ColdWrite<)?WriteResolvedFallbackFloat32)",
    lambda m: m.group(1) + "    if (RffFifo(a, bits)) return;\n" + m.group(2), count=4)
# Semua tulis biasa (stfs/stw/sth dengan offset) lewat ColdWrite -> FlatWrite* karena mode terperiksa selalu aktif
# di sini: satu panggilan tambahan per tulis, dan tulisan FIFO masih menempuh jalur panjang. Buat langsung.
for name in ("16", "32", "Float32", "Float32Native", "Float32KnownSingle", "Float32Shadow"):
    bits = {"16": "value", "32": "value"}.get(name, {
        "Float32": "ConvertPpcDoubleToSingleBits(value)", "Float32Native": "PpcBitCastToU32Inline(value)",
        "Float32KnownSingle": "ConvertPpcKnownSingleToSingleBits(value)",
        "Float32Shadow": "ConvertPpcShadowedSingleToSingleBits(value, shadow)"}.get(name))
    sub(mem, rf"(MKW_MEMORY_FORCE_INLINE void FlatWrite{name}\(uint32_t address[^)]*\) \{{\n)",
        lambda m: m.group(1) + f"    if (RffFifo(address, {bits})) return;\n")
for name, extra in (("8", ""), ("16", ""), ("32", ""), ("Float32", ""), ("Float32Native", ""),
                    ("Float32KnownSingle", ""), ("Float32Shadow", ", shadow"), ("Float64", "")):
    sub(mem, rf"(void FlatWrite{name}D\(uint32_t base[^)]*\) \{{\n)",
        lambda m: m.group(1) + f"    if (GuestFlat::RequiresCheckedAccess()) return FlatWrite{name}(FlatDispAddress<D>(base), value{extra});\n")
print("patch_wc: ok")
