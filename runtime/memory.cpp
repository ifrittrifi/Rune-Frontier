// Memori guest: MEM1 24 MB, MEM2 64 MB, locked cache 16 KB. Akses ke MEM1/MEM2 memakai jalur cepat
// kode hasil rekompilasi (tabel bias per 1 MB); sisanya lewat jalur "Slow" di sini.
// Tulisan ke 0xCC008000 diteruskan ke pengurai GX.
#include "guest_abi/memory_access.h"
#include "guest_abi/exec_guard.h"
#include "host.h"
#include <cstdio>
#include <cstring>
#ifdef __SWITCH__
#include <malloc.h>
#else
#include <sys/mman.h>
#endif

// MEM1 dan MEM2 di satu blok host dengan jarak yang sama seperti di Wii, sehingga alamat host = dasar + alamat game
// (tools/patch_wc.py). Celah di antaranya tidak dipakai.
constexpr uint32_t MEM1_N = 0x01800000, MEM2_N = 0x04000000, BLOK_N = 0x10000000 + MEM2_N;
uint8_t *g_rffBlokDasar;   // = blok - 0x80000000; disalin ke register x28 di awal tiap thread game (guest.cpp)
#ifndef __SWITCH__
uint8_t *g_rffDasar;
#endif
namespace RecompMod { std::atomic<uint8_t> g_executableWriteGuardPages[kExecutableWriteGuardPageCount]{}; }

namespace {
uint8_t *mem1, *mem2;
uint8_t lcache[0x4000] __attribute__((aligned(64)));
uint64_t mmio_reads, mmio_writes, bad;
uint32_t last_mmio, idle_reads;

// isi tabel bias: alamat host = (bias - 1) + alamat guest. Halaman terakhir tiap wilayah dibiarkan nol
// karena akses di ujungnya bisa melewati batas; wilayah itu tetap lewat jalur "Slow" yang memeriksa
void map_fast(uint32_t base, uint8_t *host, uint32_t size) {
    for (uint32_t off = 0; off + MemoryInline::kPageSize < size; off += MemoryInline::kPageSize) {
        const uint32_t page = (base + off) >> MemoryInline::kPageShift;
        const uintptr_t bias = reinterpret_cast<uintptr_t>(host) - base + 1;
        MemoryInline::g_fullPageBias[page] = bias;
        MemoryInline::g_fullReadablePageBias[page] = bias;
        MemoryInline::g_fullWritablePageBias[page] = bias;
    }
}
uint8_t *ptr(uint32_t a, uint32_t len) {
    if (a >= 0xE0000000u) return (a - 0xE0000000u) + uint64_t(len) <= sizeof lcache ? lcache + (a - 0xE0000000u) : nullptr;
    uint32_t seg = a >> 28, off = a & 0x0FFFFFFF;
    if ((seg == 0x0 || seg == 0x8 || seg == 0xC) && off + uint64_t(len) <= MEM1_N) return mem1 + off;
    if ((seg == 0x1 || seg == 0x9 || seg == 0xD) && off + uint64_t(len) <= MEM2_N) return mem2 + off;
    return nullptr;
}
void bad_access(const char *what, uint32_t a) {
    if (bad < 50) host_log("[mem] %s di luar RAM: 0x%08X", what, a);
    if (++bad > 100000) { host_log("[mem] terlalu banyak akses salah, berhenti"); host_guest_halt(); }
}
template <class T> T swap(T v) {
    if constexpr (sizeof(T) == 2) return __builtin_bswap16(v);
    else if constexpr (sizeof(T) == 4) return __builtin_bswap32(v);
    else if constexpr (sizeof(T) == 8) return __builtin_bswap64(v);
    else return v;
}
template <class T> T rd(uint32_t a) {
    if (uint8_t *p = ptr(a, sizeof(T))) {
        T v;
        std::memcpy(&v, p, sizeof(T));
        // loop idle penjadwal: RunQueueBits (0x80571510) dibaca terus dan tetap nol
        if (sizeof(T) == 4 && a == 0x80571510u && !v) {
            if (++idle_reads > 64) { idle_reads = 0; guest_idle_tick(); std::memcpy(&v, p, sizeof(T)); }
        } else
            idle_reads = 0;
        return swap(v);
    }
    if (MemoryInline::IsMmioAddress(a)) {
        last_mmio = a;
        if (mmio_reads++ < 200) host_log("[mmio] baca 0x%08X", a);
        return 0;
    }
    bad_access("baca", a);
    return 0;
}
template <class T> void wr(uint32_t a, T v) {
    T be = swap(v);
    if (a == 0xCC008000u) { gx_write(reinterpret_cast<const uint8_t *>(&be), sizeof(T)); return; }
    if (uint8_t *p = ptr(a, sizeof(T))) { std::memcpy(p, &be, sizeof(T)); return; }
    if (MemoryInline::IsGpuFifoAddress(a)) { gx_write(reinterpret_cast<const uint8_t *>(&be), sizeof(T)); return; }
    if (MemoryInline::IsMmioAddress(a)) {
        last_mmio = a;
        if (mmio_writes++ < 200) host_log("[mmio] tulis 0x%08X = 0x%llX", a, (unsigned long long)v);
        return;
    }
    bad_access("tulis", a);
}
float bits_f(uint32_t b) { float f; std::memcpy(&f, &b, 4); return f; }
double bits_d(uint64_t b) { double d; std::memcpy(&d, &b, 8); return d; }
}  // namespace

namespace MemoryInline {
PageEntry g_pageTable[kPageCount];
uintptr_t g_fullPageBias[kPageCount], g_fullReadablePageBias[kPageCount], g_fullWritablePageBias[kPageCount];
const SparseWritablePageTable *g_sparseWritablePageTables[kPageCount];
uint8_t g_deferredReadCoveredPages[kPageCount];

uint8_t Read8Slow(uint32_t a) { return rd<uint8_t>(a); }
uint16_t Read16Slow(uint32_t a) { return rd<uint16_t>(a); }
uint32_t Read32Slow(uint32_t a) { return rd<uint32_t>(a); }
uint64_t Read64Slow(uint32_t a) { return rd<uint64_t>(a); }
float ReadFloat32Slow(uint32_t a) { return bits_f(rd<uint32_t>(a)); }
double ReadFloat64Slow(uint32_t a) { return bits_d(rd<uint64_t>(a)); }
void Write8Slow(uint32_t a, uint8_t v) { wr<uint8_t>(a, v); }
void Write16Slow(uint32_t a, uint16_t v) { wr<uint16_t>(a, v); }
void Write32Slow(uint32_t a, uint32_t v) { wr<uint32_t>(a, v); }
void Write64Slow(uint32_t a, uint64_t v) { wr<uint64_t>(a, v); }
void WriteFloat32Slow(uint32_t a, double v) { wr<uint32_t>(a, ConvertPpcDoubleToSingleBits(v)); }
void WriteFloat64Slow(uint32_t a, double v) { uint64_t b; std::memcpy(&b, &v, 8); wr<uint64_t>(a, b); }
template <typename T> T ReadResolvedFallback(uint32_t a) { return rd<T>(a); }
template uint8_t ReadResolvedFallback<uint8_t>(uint32_t);
template uint16_t ReadResolvedFallback<uint16_t>(uint32_t);
template uint32_t ReadResolvedFallback<uint32_t>(uint32_t);
double ReadResolvedFallbackFloat32(uint32_t a) { return bits_f(rd<uint32_t>(a)); }
double ReadResolvedFallbackFloat64(uint32_t a) { return bits_d(rd<uint64_t>(a)); }
template <typename T> void WriteResolvedFallback(uint32_t a, T v) { wr<T>(a, v); }
template void WriteResolvedFallback<uint8_t>(uint32_t, uint8_t);
template void WriteResolvedFallback<uint16_t>(uint32_t, uint16_t);
template void WriteResolvedFallback<uint32_t>(uint32_t, uint32_t);
void WriteResolvedFallbackFloat32(uint32_t a, double v) { WriteFloat32Slow(a, v); }
void WriteResolvedFallbackFloat64(uint32_t a, double v) { WriteFloat64Slow(a, v); }
bool ResolveDeferredReads(uint32_t, size_t) { return true; }
}  // namespace MemoryInline

// dipakai ppc_helpers.cpp (dcbz)
#include "memory.h"
uint8_t *Memory::GetPointer(uint32_t a, size_t len) {
    uint8_t *p = ptr(a, static_cast<uint32_t>(len));
    if (!p) throw 1;
    return p;
}

extern "C" const uint8_t *guest_ptr(uint32_t a, uint32_t len) { return ptr(a, len); }
extern "C" void guest_mmio_status(void) {
    host_log("[status] mmio baca=%llu tulis=%llu terakhir=0x%08X akses_salah=%llu",
             (unsigned long long)mmio_reads, (unsigned long long)mmio_writes, last_mmio, (unsigned long long)bad);
}

static bool siapkan_blok() {
#ifdef __SWITCH__
    // rata 2 MB: kernel bisa memetakannya dengan halaman besar
    uint8_t *blok = static_cast<uint8_t *>(memalign(2u << 20, BLOK_N));
#else
    void *v = mmap(nullptr, BLOK_N, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    uint8_t *blok = v == MAP_FAILED ? nullptr : static_cast<uint8_t *>(v);
#endif
    if (!blok) { host_log("memori kurang: perlu %u MB. Buka lewat game (tahan R), bukan lewat album", BLOK_N >> 20); return false; }
    mem1 = blok; mem2 = blok + 0x10000000;
    std::memset(mem1, 0, MEM1_N); std::memset(mem2, 0, MEM2_N);
    g_rffBlokDasar = reinterpret_cast<uint8_t *>(reinterpret_cast<uintptr_t>(blok) - 0x80000000u);
#ifndef __SWITCH__
    g_rffDasar = g_rffBlokDasar;
#endif
    return true;
}

extern "C" int guest_load_dol(const char *path) {
    if (!siapkan_blok()) return 4;
    for (uint32_t base : {0x00000000u, 0x80000000u, 0xC0000000u}) map_fast(base, mem1, MEM1_N);
    for (uint32_t base : {0x10000000u, 0x90000000u, 0xD0000000u}) map_fast(base, mem2, MEM2_N);
    FILE *f = std::fopen(path, "rb");
    if (!f) { host_log("tidak bisa membuka %s", path); return 1; }
    uint8_t h[0x100];
    if (std::fread(h, 1, sizeof h, f) != sizeof h) { std::fclose(f); return 2; }
    auto be = [&](int o) { uint32_t v; std::memcpy(&v, h + o, 4); return __builtin_bswap32(v); };
    // BSS dinolkan dulu: rentangnya bisa menimpa section data kecil
    if (uint8_t *p = ptr(be(0xD8), be(0xDC))) std::memset(p, 0, be(0xDC));
    for (int i = 0; i < 18; i++) {
        uint32_t off = be(i * 4), addr = be(0x48 + i * 4), size = be(0x90 + i * 4);
        if (!size) continue;
        uint8_t *p = ptr(addr, size);
        if (!p || std::fseek(f, off, SEEK_SET) || std::fread(p, 1, size, f) != size) { std::fclose(f); host_log("section %d rusak", i); return 3; }
    }
    std::fclose(f);
    // variabel low-memory yang biasanya diisi apploader/IOS
    struct { uint32_t a, v; } init[] = {
        {0x80000020, 0x0D15EA5E}, {0x80000024, 1}, {0x80000028, 0x01800000}, {0x8000002C, 0x00000023},
        {0x80000034, 0x817FEC60}, {0x800000F0, 0x01800000}, {0x800000F8, 243000000}, {0x800000FC, 729000000},
        {0x80003100, 0x01800000}, {0x80003104, 0x01800000}, {0x80003118, 0x04000000}, {0x8000311C, 0x04000000},
        {0x80003120, 0x93400000}, {0x80003124, 0x90000800}, {0x80003128, 0x933E0000},
        {0x80003130, 0x933E0000}, {0x80003134, 0x93400000}, {0x80003138, 0x00000011}};
    for (auto &e : init) wr<uint32_t>(e.a, e.v);
    return 0;
}
