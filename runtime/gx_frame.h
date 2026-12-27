// Daftar gambar satu frame: disusun CPU (gx.cpp), digambar GPU (gpu.cpp).
#pragma once
#include "tev.h"
#include <memory>
#include <stdint.h>
#include <vector>

struct GxTexture { uint64_t id; int w, h; std::vector<uint32_t> px; uint8_t salin = 0; };   // RGBA8, tidak berubah sesudah dibuat
// salin != 0: tujuan salinan EFB (px kosong, isinya disalin GPU). Nilainya menentukan susunan kanal yang dibaca.
enum { SALIN_RGBA = 1, SALIN_RGB1, SALIN_RRRR, SALIN_RRRA, SALIN_GGGG, SALIN_BBBB, SALIN_AAAA };
struct GxVertex { float pos[4]; float uv[2]; uint32_t color; float uv2[2]; };   // pos = clip space, uv2 = peta bayangan
// Daftar vertex diperbesar lalu langsung diisi penuh: mengenolkannya dulu (bawaan vector) membuang bandwidth memori.
template <class T> struct TanpaNol : std::allocator<T> {
    template <class U> struct rebind { using other = TanpaNol<U>; };
    TanpaNol() = default;
    template <class U> TanpaNol(const TanpaNol<U> &) noexcept {}
    template <class U> void construct(U *p) { ::new (static_cast<void *>(p)) U; }
    template <class U, class... A> void construct(U *p, A &&...a) { ::new (static_cast<void *>(p)) U(static_cast<A &&>(a)...); }
};
// state: bit0 blend, 1-3 faktor sumber, 4-6 faktor tujuan, 7 subtract, 8 z-test, 9 z-write, 10-12 fungsi z, 13-20 ambang alpha test
struct GxBatch { uint32_t first, count, state, sampler; std::shared_ptr<const GxTexture> tex; TevRumus tev;
                 std::shared_ptr<const GxTexture> bayang; };   // bila ada: warna dikalikan peta ini (koordinat uv2)
// sampler: bit0-1 wrap S, 2-3 wrap T (0 clamp, 1 ulang, 2 cermin), bit4 linear
// Sebelum gambar ke-`batch`: salin daerah EFB (x,y,w,h) ke `tujuan` (bila ada), lalu hapus daerah itu (bila diminta).
struct GxSalin { uint32_t batch; std::shared_ptr<const GxTexture> tujuan; uint16_t x, y, w, h; uint8_t hapus, sekali; uint32_t rgba; float z; };
struct GxFrame {
    std::vector<GxSalin> salinan;
    bool clear = true;                 // hapus EFB sebelum menggambar
    uint32_t clear_rgba = 0;           // byte: R,G,B,A
    int w = 640, h = 480;              // bagian EFB yang ditampilkan
    std::vector<GxVertex, TanpaNol<GxVertex>> vertices;
    std::vector<GxBatch> batches;
};
// false = belum ada frame baru
bool gx_take_frame(GxFrame &out);
// rata-rata jarak antar frame yang diselesaikan game (mikrodetik)
uint32_t gx_frame_interval_us();
