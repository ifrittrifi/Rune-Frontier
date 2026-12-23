// Grafis: mengurai aliran perintah GX (FIFO) milik game lalu menggambar segitiganya di CPU (gx_draw.inc).
// Tahap 2: posisi + matriks, warna vertex/material, satu tekstur dikali warna, z, alpha blend.
// Belum: TEV bertingkat, pencahayaan, kabut, tekstur hasil salinan EFB, clipping penuh.
#include "host.h"
#include <algorithm>
#include <chrono>
#include <math.h>
#include <pthread.h>
#include <string.h>
#include <vector>

uint64_t g_perf[PERF_N];
extern "C" uint64_t host_us(void) {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

namespace {
std::vector<uint8_t> buf;
GxStats st{};
uint32_t vcd_lo, vcd_hi, vat_a[8], vat_b[8], vat_c[8];
uint32_t clear_ar, clear_gb;
int dl_depth;

uint32_t be16(const uint8_t *p) { return (uint32_t(p[0]) << 8) | p[1]; }
uint32_t be32(const uint8_t *p) { return (be16(p) << 16) | be16(p + 2); }

uint32_t comp_bytes(uint32_t fmt) { return fmt <= 1 ? 1 : fmt <= 3 ? 2 : 4; }   // u8,s8,u16,s16,f32
uint32_t color_bytes(uint32_t fmt) { static const uint8_t n[8] = {2, 3, 4, 2, 3, 4, 4, 4}; return n[fmt & 7]; }
// VCD: 0 = tidak ada, 1 = langsung, 2 = indeks 8 bit, 3 = indeks 16 bit
uint32_t attr(uint32_t mode, uint32_t direct) { return mode == 0 ? 0 : mode == 1 ? direct : mode == 2 ? 1 : 2; }

uint32_t vertex_size(uint32_t f) {
    uint32_t n = 0, a = vat_a[f], b = vat_b[f], c = vat_c[f];
    for (int i = 0; i < 9; i++) n += (vcd_lo >> i) & 1;                          // indeks matriks
    n += attr((vcd_lo >> 9) & 3, comp_bytes((a >> 1) & 7) * ((a & 1) ? 3 : 2));  // posisi
    uint32_t nm = (vcd_lo >> 11) & 3, nbt = (a >> 9) & 1;
    if (nm == 1) n += comp_bytes((a >> 10) & 7) * (nbt ? 9 : 3);
    else if (nm) n += (nm == 2 ? 1 : 2) * ((nbt && (a >> 31)) ? 3 : 1);
    n += attr((vcd_lo >> 13) & 3, color_bytes((a >> 14) & 7));
    n += attr((vcd_lo >> 15) & 3, color_bytes((a >> 18) & 7));
    const uint32_t cnt[8] = {(a >> 21) & 1, b & 1, (b >> 9) & 1, (b >> 18) & 1, (b >> 27) & 1, (c >> 5) & 1, (c >> 14) & 1, (c >> 23) & 1};
    const uint32_t fmt[8] = {(a >> 22) & 7, (b >> 1) & 7, (b >> 10) & 7, (b >> 19) & 7, (b >> 28) & 7, (c >> 6) & 7, (c >> 15) & 7, (c >> 24) & 7};
    for (int i = 0; i < 8; i++) n += attr((vcd_hi >> (2 * i)) & 3, comp_bytes(fmt[i]) * (cnt[i] ? 2 : 1));
    return n;
}

#include "gx_draw.inc"

void bp(uint32_t v) {
    uint32_t reg = v >> 24, data = v & 0xFFFFFF;
    st.bp_loads++;
    if (reg == 0xFE) { bp_mask = data; return; }
    data = (bpreg[reg] & ~bp_mask) | (data & bp_mask);
    bp_mask = 0xFFFFFF;
    bpreg[reg] = data;
    if (reg == 0x65) load_tlut(data);
    if (reg == 0x4F) clear_ar = data;
    else if (reg == 0x50) clear_gb = data;
    else if (reg == 0x52 && (data & (1u << 14))) {                // salin EFB ke XFB = satu frame
        uint32_t r = clear_ar & 0xFF, a = (clear_ar >> 8) & 0xFF, b = clear_gb & 0xFF, g = (clear_gb >> 8) & 0xFF;
        st.clear_rgba = (r << 24) | (g << 16) | (b << 8) | a;
        st.frames++;
        present(data);
    }
}

size_t run(const uint8_t *p, size_t len);

// Panjang satu perintah yang sudah lengkap lalu dijalankan; 0 = data belum cukup.
size_t one(const uint8_t *p, size_t len) {
    uint8_t op = p[0];
    if (op == 0x00 || op == 0x48) return 1;
    if (op == 0x08) {
        if (len < 6) return 0;
        uint8_t r = p[1]; uint32_t v = be32(p + 2);
        st.cp_loads++;
        if (r == 0x30) matidx = v; else if (r >= 0xA0 && r < 0xB0) arr_base[r - 0xA0] = v;
        else if (r >= 0xB0 && r < 0xC0) arr_stride[r - 0xB0] = v & 0xFF;
        else if (r == 0x50) vcd_lo = v; else if (r == 0x60) vcd_hi = v;
        else if (r >= 0x70 && r < 0x78) vat_a[r - 0x70] = v;
        else if (r >= 0x80 && r < 0x88) vat_b[r - 0x80] = v;
        else if (r >= 0x90 && r < 0x98) vat_c[r - 0x90] = v;
        return 6;
    }
    if (op == 0x10) {
        if (len < 5) return 0;
        size_t n = 5 + 4 * ((be16(p + 1) & 0xF) + 1);
        if (len < n) return 0;
        st.xf_loads++;
        const uint32_t at = be16(p + 3);
        for (uint32_t i = 0; i < (n - 5) / 4; i++) xf_write(at + i, be32(p + 5 + 4 * i));
        return n;
    }
    if (op == 0x20 || op == 0x28 || op == 0x30 || op == 0x38) {
        if (len < 5) return 0;
        xf_indexed(12 + (op - 0x20) / 8, be32(p + 1));
        return 5;
    }
    if (op == 0x40) {
        if (len < 9) return 0;
        uint32_t addr = be32(p + 1), size = be32(p + 5);
        st.display_lists++;
        const uint8_t *dl = guest_ptr(0x80000000u | (addr & 0x1FFFFFFF), size);
        if (!dl || dl_depth > 0) st.errors++;
        else { dl_depth++; run(dl, size); dl_depth--; }
        return 9;
    }
    if (op == 0x61) { if (len < 5) return 0; bp(be32(p + 1)); return 5; }
    if (op >= 0x80 && op < 0xC0) {
        if (len < 3) return 0;
        uint32_t count = be16(p + 1);
        size_t n = 3 + size_t(count) * vertex_size(op & 7);
        if (len < n) return 0;
        st.draws++; st.vertices += count;
        const uint64_t t0 = host_us();
        draw(op, p + 3, count, vertex_size(op & 7));
        g_perf[PERF_DRAW] += host_us() - t0;
        return n;
    }
    if (st.errors++ < 20) host_log("[gx] opcode tidak dikenal 0x%02X", op);
    return 1;
}

size_t run(const uint8_t *p, size_t len) {
    size_t at = 0;
    while (at < len) { size_t n = one(p + at, len - at); if (!n) break; at += n; }
    return at;
}
}  // namespace

extern "C" void gx_write(const uint8_t *data, uint32_t len) {
    st.bytes += len;
    buf.insert(buf.end(), data, data + len);
    // proses bertahap supaya tidak menggeser buffer di setiap byte
    if (buf.size() < 5 && !(buf.size() == 1 && (buf[0] == 0x00 || buf[0] == 0x48))) return;
    size_t used = run(buf.data(), buf.size());
    if (used) buf.erase(buf.begin(), buf.begin() + used);
    if (buf.size() > (4u << 20)) { st.errors++; buf.clear(); }   // aliran tidak sinkron
}
extern "C" void gx_get_stats(GxStats *out) { *out = st; }
extern "C" int gx_get_frame(uint32_t *out, int *w, int *h, uint64_t *seen) {
    pthread_mutex_lock(&front_lock);
    const int fresh = front_no != *seen;
    if (fresh) { *seen = front_no; *w = front_w; *h = front_h; memcpy(out, front, sizeof front); }
    pthread_mutex_unlock(&front_lock);
    return fresh;
}
extern "C" void gx_reset(void) {
    buf.clear(); st = GxStats{}; vcd_lo = vcd_hi = clear_ar = clear_gb = 0; dl_depth = 0;
    memset(vat_a, 0, sizeof vat_a); memset(vat_b, 0, sizeof vat_b); memset(vat_c, 0, sizeof vat_c);
    draw_reset();
}
