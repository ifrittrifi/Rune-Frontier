// Daftar gambar satu frame: disusun CPU (gx.cpp), digambar GPU (gpu.cpp).
#pragma once
#include <memory>
#include <stdint.h>
#include <vector>

struct GxTexture { uint64_t id; int w, h; std::vector<uint32_t> px; };   // RGBA8, tidak berubah sesudah dibuat
struct GxVertex { float pos[4]; float uv[2]; uint32_t color; };           // pos = clip space
// state: bit0 blend, 1-3 faktor sumber, 4-6 faktor tujuan, 7 subtract, 8 z-test, 9 z-write, 10-12 fungsi z, 13-20 ambang alpha test
struct GxBatch { uint32_t first, count, state, sampler; std::shared_ptr<const GxTexture> tex; };
// sampler: bit0-1 wrap S, 2-3 wrap T (0 clamp, 1 ulang, 2 cermin), bit4 linear
struct GxFrame {
    bool clear = true;                 // hapus EFB sebelum menggambar
    uint32_t clear_rgba = 0;           // byte: R,G,B,A
    int w = 640, h = 480;              // bagian EFB yang ditampilkan
    std::vector<GxVertex> vertices;
    std::vector<GxBatch> batches;
};
// false = belum ada frame baru
bool gx_take_frame(GxFrame &out);
// rata-rata jarak antar frame yang diselesaikan game (mikrodetik)
uint32_t gx_frame_interval_us();
