#!/usr/bin/env python3
"""Tambal header WiiCompiled: akses memori guest langsung (RAM satu blok host, dasarnya di register x28).

Selain RAM ber-cache (register perangkat keras, FIFO GX, locked cache) tetap lewat jalur "Slow" di runtime/memory.cpp.
Bagian memori datar diambil dari Basara2-Switch.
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


# Semua thread guest berbagi satu CpuContext dan hanya satu yang berjalan pada satu waktu, jadi variabel ini
# tidak perlu per-thread. Di Switch setiap akses thread_local lewat __emutls_get_address (~11% CPU).
sub(inc / "cpu_context.h", r"inline thread_local CpuContext\* g_currentCpuContext", "inline CpuContext* g_currentCpuContext")
sub(inc / "exec_guard.h", r"inline thread_local uint32_t g_currentTranslatedExecutionAddress",
    "inline uint32_t g_currentTranslatedExecutionAddress")
sub(inc / "dispatch.h", r"inline thread_local IndirectResolvedDispatchMemoEntry", "inline IndirectResolvedDispatchMemoEntry")

def isi(path, tanda, badan, ke=0):
    """Ganti badan fungsi yang diawali teks `tanda` (tepat sampai sebelum kurung kurawalnya)."""
    t = path.read_text()
    a = -1
    for _ in range(ke + 1):
        a = t.find(tanda, a + 1)
        if a < 0:
            sys.exit(f"patch_wc: {path.name}: '{tanda}' tidak ada")
    b = t.index("{", a + len(tanda))
    if t[a + len(tanda):b].strip():
        sys.exit(f"patch_wc: {path.name}: '{tanda}' bukan awal badan fungsi")
    n, z = 0, b
    while True:
        n += {"{": 1, "}": -1}.get(t[z], 0)
        z += 1
        if not n:
            break
    path.write_text(t[:b] + "{\n" + badan.strip("\n") + "\n}" + t[z:])


# ---------------- memori datar ----------------
# RAM game (0x80000000-0x93FFFFFF) diletakkan menyambung di satu blok host, jadi alamat host = dasar + alamat game.
# `dasar` ditaruh di register x28 (Switch) sehingga tidak perlu dibaca dari memori. Selain RAM ber-cache (register
# perangkat keras, FIFO GX, locked cache, alamat fisik) lewat jalur "Slow" runtime/memory.cpp seperti sebelumnya:
# satu perbandingan bertanda, tanpa membaca tabel. func_8022F310 (penjadwal) dikompilasi dengan RFF_LAMBAT: semua
# bacaannya lewat jalur "Slow", karena loop idle game terdeteksi di sana.
flat = inc / "flat_memory.h"
sub(flat, r"#define MKW_FLAT_GUEST_BASE .*\n", "#define MKW_FLAT_GUEST_BASE (g_rffDasar)\n")
sub(flat, r"(?=namespace GuestFlat \{\n)", """#if defined(__SWITCH__)
register uint8_t* g_rffDasar asm("x28");   // -ffixed-x28; diisi di awal tiap thread game (guest.cpp)
#else
extern uint8_t* g_rffDasar;
#endif
inline bool rff_ram(uint32_t a) {
#ifdef RFF_LAMBAT
    return false;
#else
    // 0x80000000-0xBFFFFFFF saja; penunjuk rusak (misalnya 0x40000042) harus sampai ke jalur lambat, bukan menghentikan game
    return static_cast<int32_t>(a) < static_cast<int32_t>(0xC0000000u);
#endif
}

""")
sub(flat, r"#if defined\(MKW_GUEST_FLAT_FIXED_PAGE_SIZE\)\n(.*\n)#else\n(?:.*\n)*?#endif\n", lambda m: m.group(1))
sub(flat, r"#define MKW_GUEST_FLAT_FIXED_PAGE_SIZE 1\n", "")
sub(flat, r"kFlatFoldsDisplacement = false", "kFlatFoldsDisplacement = true")

pol = inc / "flat_write_policy.h"
sub(pol, r"inline constexpr bool FlatWriteSpanNeedsPolicy", "inline bool FlatWriteSpanNeedsPolicy")
isi(pol, "FlatWriteSpanNeedsPolicy(uint32_t address, uint32_t length)", "    (void)length;\n    return !rff_ram(address);")
sub(pol, r"inline constexpr bool PsqPairWindowNeedsPolicy", "inline bool PsqPairWindowNeedsPolicy")
isi(pol, "PsqPairWindowNeedsPolicy(uint32_t base)", "    return !rff_ram(base);")
sub(flat, r'#include "guest_abi/flat_write_policy.h"\n', "")
sub(flat, r"\Z", '\n#include "guest_abi/flat_write_policy.h"\n')

mem = inc / "memory_access.h"
sub(mem, r"kFlatMmioReadsTrap = true", "kFlatMmioReadsTrap = false")
isi(mem, "FlatWriteNeedsPolicy(uint32_t address)", "    return !rff_ram(address);")
sub(mem, r"constexpr bool FlatDispMayWriteMmio", "bool FlatDispMayWriteMmio")
isi(mem, "FlatDispMayWriteMmio(uint32_t base)", "    return !rff_ram(base);")
isi(mem, "bool needsRead, bool needsWrite)", """    (void)needsRead; (void)needsWrite;
    const uint32_t guestStart = base + static_cast<uint32_t>(minOffset);
    if (length == 0 || length > kPageSize || !rff_ram(guestStart)) [[unlikely]] return nullptr;
    uint8_t* host = MKW_FLAT_GUEST_BASE + guestStart;
    __builtin_assume(host != nullptr);
    return host;""")
isi(mem, "ResolveStackRangeHost(uint32_t address, uint32_t length)", """    (void)length;
    uint8_t* host = MKW_FLAT_GUEST_BASE + address;   // tumpukan selalu di RAM
    __builtin_assume(host != nullptr);
    return host;""")


def ukuran(baca, alamat, host):
    b = [f"    if (rff_ram({alamat[0]})) [[likely]] {{", f"        const uint8_t* p = {host};", "        T v; std::memcpy(&v, p, sizeof(T)); return MaybeByteSwap(v);", "    }"] if baca else \
        [f"    const T v = MaybeByteSwap(value); std::memcpy({host}, &v, sizeof(T));"]
    if baca:
        for n, bit in ((1, 8), (2, 16), (4, 32), (8, 64)):
            b.append(f"    if constexpr (sizeof(T) == {n}) return static_cast<T>(Read{bit}Slow({alamat[1]}));")
    return "\n".join(b)


# tulis: pemanggilnya sudah memeriksa rff_ram (FlatWriteNeedsPolicy), atau alamatnya pasti RAM (FlatWriteRam*)
isi(mem, "T FlatLoad(uint32_t address)", ukuran(True, ("address", "address"), "MKW_FLAT_GUEST_BASE + address"))
isi(mem, "void FlatStore(uint32_t address, T value)", ukuran(False, None, "MKW_FLAT_GUEST_BASE + address"))
isi(mem, "T FlatLoadD(uint32_t base)", ukuran(True, ("base", "FlatDispAddress<D>(base)"), "FlatDispHost<D>(base)"))
isi(mem, "void FlatStoreD(uint32_t base, T value)", ukuran(False, None, "FlatDispHost<D>(base)"))
isi(mem, "FlatZero32(uint32_t address)", """    const uint32_t aligned = address & ~31u;
    if (rff_ram(aligned)) [[likely]] { std::memset(MKW_FLAT_GUEST_BASE + aligned, 0, 32u); return; }
    WriteZero32Slow(aligned);""")
isi(mem, "bool TryReadGuestScalar(uint32_t address, T& outValue)", """    if (!rff_ram(address)) [[unlikely]] return false;
    T value; std::memcpy(&value, MKW_FLAT_GUEST_BASE + address, sizeof(T));
    outValue = MaybeByteSwap(value);
    return true;""")
for n in ("TryWriteGuestScalarCoarse", "TryWriteGuestScalar", "TryWriteStackScalarCoarse"):
    isi(mem, f"bool {n}(uint32_t address, T value)", """    if (!rff_ram(address)) [[unlikely]] return false;
    const T swapped = MaybeByteSwap(value);
    std::memcpy(MKW_FLAT_GUEST_BASE + address, &swapped, sizeof(T));
    return true;""")
isi(mem, "TryGetPointerCoarse(uint32_t address, uint8_t*& pointer)", """    pointer = MKW_FLAT_GUEST_BASE + address;
    return rff_ram(address);""")
# baca lewat r1 (tumpukan, selalu di RAM): tanpa pemeriksaan. Dipasang oleh tools/panggil_langsung.py
sub(mem, r"(template <int32_t D> MKW_MEMORY_FORCE_INLINE uint8_t FlatRead8D\(uint32_t base\) \{)", lambda m: """template <typename T, int32_t D> MKW_MEMORY_FORCE_INLINE T FlatLoadRamD(uint32_t base) {
    T v; std::memcpy(&v, FlatDispHost<D>(base), sizeof(T)); return MaybeByteSwap(v);
}
template <int32_t D> MKW_MEMORY_FORCE_INLINE uint8_t FlatReadRam8D(uint32_t base) { return FlatLoadRamD<uint8_t, D>(base); }
template <int32_t D> MKW_MEMORY_FORCE_INLINE uint16_t FlatReadRam16D(uint32_t base) { return FlatLoadRamD<uint16_t, D>(base); }
template <int32_t D> MKW_MEMORY_FORCE_INLINE uint32_t FlatReadRam32D(uint32_t base) { return FlatLoadRamD<uint32_t, D>(base); }
template <int32_t D> MKW_MEMORY_FORCE_INLINE double FlatReadRamFloat32D(uint32_t base) { return PpcWidenSingleBitsInline(FlatReadRam32D<D>(base)); }
template <int32_t D> MKW_MEMORY_FORCE_INLINE double FlatReadRamFloat32D(uint32_t base, float& shadow) { return PpcWidenSingleBitsInline(FlatReadRam32D<D>(base), shadow); }
template <int32_t D> MKW_MEMORY_FORCE_INLINE double FlatReadRamFloat64D(uint32_t base) { return PpcBitCastToDoubleInline(FlatLoadRamD<uint64_t, D>(base)); }

""" + m.group(1))
psq = inc.parent / "isa/ppc_isa_quantized.h"
isi(psq, "PpcTryGetPsqReadableHostInline(uint32_t addr)", """    if (!rff_ram(addr)) [[unlikely]] return nullptr;
    const uint8_t* host = MKW_FLAT_GUEST_BASE + addr;
    __builtin_assume(host != nullptr);
    return host;""")
isi(psq, "PpcTryGetPsqWritableHostInline(uint32_t addr)", """    if (!rff_ram(addr)) [[unlikely]] return nullptr;
    uint8_t* host = MKW_FLAT_GUEST_BASE + addr;
    __builtin_assume(host != nullptr);
    return host;""")
isi(psq, "PpcTryGetPsqFlatHostInline(uint32_t addr)", """    if (!rff_ram(addr)) [[unlikely]] return nullptr;
    uint8_t* host = MKW_FLAT_GUEST_BASE + addr;
    __builtin_assume(host != nullptr);
    return host;""")
isi(psq, "PpcTryGetPsqFlatWritableHostInline(uint32_t addr)", "    return PpcTryGetPsqFlatHostInline<Size>(addr);")
isi(psq, "PpcLoadPairPsqFloatDInline(uint32_t addr)", """    if (!rff_ram(addr)) [[unlikely]] return PpcLoadPairPsqFloatFastInline(addr);
    return PpcLoadPairPsqFloatFromHostInline(MemoryInline::FlatDispHost<D>(addr - static_cast<uint32_t>(D)));""")

print("patch_wc: ok")
