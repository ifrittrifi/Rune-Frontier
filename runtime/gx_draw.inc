// Sisi CPU: vertex GX -> transformasi -> daftar segitiga per frame untuk GPU. Disertakan dari gx.cpp.
uint32_t xf[0x1060], bpreg[256], bp_mask = 0xFFFFFF, matidx, arr_base[16], arr_stride[16];
uint16_t tlut[1024 * 16];
GxFrame g_build, g_ready;      // sedang disusun (thread guest) / siap diambil thread tampilan
bool g_has_ready;
volatile uint32_t g_jarak_us = 16667;
pthread_mutex_t front_lock = PTHREAD_MUTEX_INITIALIZER;

float xff(uint32_t a) { float f; memcpy(&f, &xf[a], 4); return f; }
uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return r | (g << 8) | (b << 16) | (a << 24); }
const uint8_t *phys(uint32_t a, uint32_t len) { return guest_ptr(0x80000000u | (a & 0x1FFFFFFF), len); }

void xf_write(uint32_t a, uint32_t v) {
    if (a < 0x1060) xf[a] = v;
    if (a == 0x1018) matidx = v;
    if (a >= 0x1000) g_susunan++;
}
void xf_indexed(int array, uint32_t cmd) {
    const uint32_t index = cmd >> 16, len = ((cmd >> 12) & 0xF) + 1, at = cmd & 0xFFF;
    const uint8_t *p = phys(arr_base[array] + index * arr_stride[array], len * 4);
    for (uint32_t i = 0; p && i < len; i++) xf_write(at + i, be32(p + 4 * i));
}
void load_tlut(uint32_t data) {
    const uint32_t at = (data & 0x3FF) * 16, count = ((data >> 10) & 0x7FF) * 16;
    const uint8_t *p = phys((bpreg[0x64] & 0xFFFFFF) << 5, count * 2);
    for (uint32_t i = 0; p && i < count && at + i < 1024 * 16; i++) tlut[at + i] = be16(p + 2 * i);
}

// ---------------- tekstur ----------------
uint32_t c565(uint32_t v) {
    const uint32_t r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    return rgba((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2), 255);
}
uint32_t c5a3(uint32_t v) {
    if (v & 0x8000) return rgba(((v >> 10) & 31) * 255 / 31, ((v >> 5) & 31) * 255 / 31, (v & 31) * 255 / 31, 255);
    return rgba(((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, ((v >> 12) & 7) * 255 / 7);
}
struct Texture { uint32_t addr; int w, h; std::vector<uint32_t> px; };

bool decode(Texture &t, uint32_t fmt, uint32_t tlutreg) {
    int bw = 4, bh = 4, bpp = 16;
    if (fmt == 0 || fmt == 8) { bw = 8; bh = 8; bpp = 4; }
    else if (fmt == 1 || fmt == 2 || fmt == 9) { bw = 8; bpp = 8; }
    else if (fmt == 6) bpp = 32;
    else if (fmt == 14) { bw = 8; bh = 8; bpp = 4; }
    else if (fmt == 7 || (fmt > 10 && fmt != 14)) return false;
    const int across = (t.w + bw - 1) / bw, down = (t.h + bh - 1) / bh, bytes = bw * bh * bpp / 8;
    const uint8_t *src = phys(t.addr, uint32_t(across * down * bytes));
    if (!src) return false;
    t.px.assign(size_t(t.w) * t.h, 0);
    const uint32_t tl = (tlutreg & 0x3FF) * 16, tlfmt = (tlutreg >> 10) & 3;
    auto lut = [&](uint32_t i) {
        const uint32_t v = tlut[(tl + i) % (1024 * 16)];
        return tlfmt == 0 ? rgba(v & 255, v & 255, v & 255, v >> 8) : tlfmt == 1 ? c565(v) : c5a3(v);
    };
    auto put = [&](int x, int y, uint32_t c) { if (x < t.w && y < t.h) t.px[size_t(y) * t.w + x] = c; };
    for (int by = 0; by < down; by++)
        for (int bx = 0; bx < across; bx++, src += bytes) {
            const int ox = bx * bw, oy = by * bh;
            if (fmt == 14) {   // CMPR: empat blok DXT1 4x4
                for (int s = 0; s < 4; s++) {
                    const uint8_t *b = src + 8 * s;
                    const uint32_t a = be16(b), c = be16(b + 2), bits = be32(b + 4);
                    uint32_t col[4] = {c565(a), c565(c), 0, 0};
                    for (int k = 0; k < 24; k += 8) {
                        const uint32_t p = (col[0] >> k) & 255, q = (col[1] >> k) & 255;
                        col[2] |= (a > c ? (2 * p + q) / 3 : (p + q) / 2) << k;
                        col[3] |= (a > c ? (p + 2 * q) / 3 : (p + q) / 2) << k;
                    }
                    col[2] |= 0xFF000000u;
                    if (a > c) col[3] |= 0xFF000000u;
                    for (int i = 0; i < 16; i++) put(ox + (s & 1) * 4 + i % 4, oy + (s >> 1) * 4 + i / 4, col[(bits >> (30 - 2 * i)) & 3]);
                }
                continue;
            }
            for (int i = 0; i < bw * bh; i++) {
                uint32_t c, v;
                if (bpp == 4) { v = (i & 1) ? src[i / 2] & 15 : src[i / 2] >> 4; c = fmt == 0 ? rgba(v * 17, v * 17, v * 17, v * 17) : lut(v); }
                else if (bpp == 8) {
                    v = src[i];
                    c = fmt == 1 ? rgba(v, v, v, v) : fmt == 2 ? rgba((v & 15) * 17, (v & 15) * 17, (v & 15) * 17, (v >> 4) * 17) : lut(v);
                } else if (bpp == 32) c = rgba(src[2 * i + 1], src[32 + 2 * i], src[32 + 2 * i + 1], src[2 * i]);
                else {
                    v = be16(src + 2 * i);
                    c = fmt == 3 ? rgba(v & 255, v & 255, v & 255, v >> 8) : fmt == 4 ? c565(v) : fmt == 5 ? c5a3(v) : lut(v & 0x3FFF);
                }
                put(ox + i % bw, oy + i / bw, c);
            }
        }
    return true;
}
// Cache tekstur: di-decode ulang (dan diunggah ulang ke GPU) hanya bila isi sumbernya berubah.
struct Cached { uint64_t hash = 0; uint32_t checked = 0; std::shared_ptr<const GxTexture> tex; };
std::map<uint64_t, Cached> textures;
uint32_t frame_no = 1;
uint64_t next_id = 1;

// Sidik isi tekstur, dihitung ulang tiap frame untuk semua tekstur yang dipakai. Empat jalur terpisah agar
// CPU bisa mengerjakannya berbarengan (rantai tunggal menunggu tiap perkalian selesai).
uint64_t hash_bytes(uint64_t h, const uint8_t *p, size_t n) {
#ifdef __ARM_FEATURE_CRC32
    // instruksi CRC32 Cortex-A57 sekitar tiga kali lebih cepat daripada perkalian 64 bit
    if (n >= 32) {
        uint32_t a = uint32_t(h), b = uint32_t(h >> 32), c = a + 1, d = b + 1;
        for (; n >= 32; p += 32, n -= 32) {
            uint64_t v[4]; memcpy(v, p, 32);
            a = __crc32cd(a, v[0]); b = __crc32cd(b, v[1]); c = __crc32cd(c, v[2]); d = __crc32cd(d, v[3]);
        }
        h = ((uint64_t(a) << 32 | b) * 0x100000001B3ull) ^ (uint64_t(c) << 32 | d);
    }
#endif
    if (n >= 32) {
        uint64_t a = h, b = h + 1, c = h + 2, d = h + 3;
        for (; n >= 32; p += 32, n -= 32) {
            uint64_t v[4]; memcpy(v, p, 32);
            a = (a ^ v[0]) * 0x100000001B3ull; a ^= a >> 29;
            b = (b ^ v[1]) * 0x100000001B3ull; b ^= b >> 29;
            c = (c ^ v[2]) * 0x100000001B3ull; c ^= c >> 29;
            d = (d ^ v[3]) * 0x100000001B3ull; d ^= d >> 29;
        }
        h = ((((a * 0x100000001B3ull) ^ b) * 0x100000001B3ull ^ c) * 0x100000001B3ull) ^ d;
    }
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; memcpy(&v, p, 8); h = (h ^ v) * 0x100000001B3ull; h ^= h >> 29; }
    for (; n; p++, n--) h = (h ^ *p) * 0x100000001B3ull;
    return h;
}
// gambar berurutan biasanya memakai tekstur yang sama: tidak perlu mencari di map lagi
uint64_t last_key;
Cached *last_tex;
std::shared_ptr<const GxTexture> texture(uint32_t map) {
    const uint32_t hi = map & 3, bank = map & 4 ? 0x20 : 0;
    const uint32_t info = bpreg[0x88 + bank + hi], addr = (bpreg[0x94 + bank + hi] & 0xFFFFFF) << 5;
    const uint32_t fmt = (info >> 20) & 15, tl = bpreg[0x98 + bank + hi];
    const bool indexed = fmt == 8 || fmt == 9 || fmt == 10;
    const uint64_t key = (uint64_t(addr) << 32) ^ (info & 0xFFFFFF) ^ (indexed ? uint64_t(tl & 0xFFFFF) << 24 : 0);
    if (last_tex && key == last_key && last_tex->checked == frame_no) return last_tex->tex;
    Cached &c = textures[key];
    last_key = key;
    last_tex = &c;
    if (c.checked == frame_no) return c.tex;
    c.checked = frame_no;
    Texture t{addr, int(info & 0x3FF) + 1, int((info >> 10) & 0x3FF) + 1, {}};
    const uint32_t bits = (fmt == 0 || fmt == 8 || fmt == 14) ? 4 : (fmt == 1 || fmt == 2 || fmt == 9) ? 8 : fmt == 6 ? 32 : 16;
    const uint32_t bytes = uint32_t((t.w + 7) / 8 * 8) * uint32_t((t.h + 7) / 8 * 8) * bits / 8;
    const uint8_t *src = phys(addr, bytes);
    uint64_t h = src ? hash_bytes(0xCBF29CE484222325ull, src, bytes) : 0;
    if (indexed) {
        const uint32_t at = (tl & 0x3FF) * 16, n = fmt == 8 ? 16 : fmt == 9 ? 256 : 16384;
        h = hash_bytes(h, reinterpret_cast<const uint8_t *>(tlut + at % (1024 * 16)), 2 * std::min<uint32_t>(n, 1024 * 16 - at % (1024 * 16)));
    }
    if (c.tex && h == c.hash) return c.tex;
    c.hash = h;
    c.tex.reset();
    if (decode(t, fmt, tl)) c.tex = std::make_shared<const GxTexture>(GxTexture{next_id++, t.w, t.h, std::move(t.px)});
    return c.tex;
}

// Salinan EFB ke tekstur (bayangan, efek layar, latar menu). Memori guest tidak diisi: GPU menyalin ke gambarnya
// sendiri, dan tekstur di alamat itu memakai gambar tersebut selama memorinya belum dipakai untuk hal lain.
struct Salinan { uint64_t cap; std::shared_ptr<const GxTexture> tex; unsigned frame; };
std::map<uint32_t, Salinan> efb_copies;                                  // alamat -> salinan terakhir
std::map<std::pair<uint64_t, uint32_t>, std::shared_ptr<const GxTexture>> gambar_salin;   // gambar GPU dipakai ulang
uint64_t efb_stamp(uint32_t addr) {
    const uint8_t *p = phys(addr, 4096);
    return p ? hash_bytes(0xCBF29CE484222325ull, p, 4096) : 0;
}
const Salinan *salinan_di(uint32_t map) {
    const uint32_t addr = (bpreg[0x94 + (map & 3) + (map & 4 ? 0x20 : 0)] & 0xFFFFFF) << 5;
    const auto it = efb_copies.find(addr);
    if (it == efb_copies.end()) return nullptr;
    if (it->second.cap == efb_stamp(addr)) return &it->second;
    efb_copies.erase(it);   // memorinya sudah dipakai untuk tekstur lain
    return nullptr;
}
void efb_salin(uint32_t perintah, unsigned frame, uint32_t rgba_hapus) {
    const uint32_t addr = (bpreg[0x4B] & 0xFFFFFF) << 5;
    const uint32_t x = bpreg[0x49] & 0x3FF, y = (bpreg[0x49] >> 10) & 0x3FF;
    uint32_t w = (bpreg[0x4A] & 0x3FF) + 1, h = ((bpreg[0x4A] >> 10) & 0x3FF) + 1;
    if (x >= GX_WIDTH || y >= GX_HEIGHT) return;
    w = std::min(w, uint32_t(GX_WIDTH) - x);
    h = std::min(h, uint32_t(GX_HEIGHT) - y);
    const uint32_t tpf = (perintah >> 3) & 15, fmt = (tpf >> 1) | ((tpf & 1) << 3);
    const uint32_t setengah = (perintah >> 9) & 1, tw = std::max(w >> setengah, 1u), th = std::max(h >> setengah, 1u);
    const uint32_t efb = bpreg[0x43] & 7;   // 0 = RGB8 (tanpa alfa), 1 = RGBA6, 3 = Z24
    uint8_t mode = SALIN_RGBA;
    if ((perintah & (1u << 15)) && fmt <= 3) mode = fmt <= 1 ? SALIN_GGGG : SALIN_RRRA;   // salinan kecerahan: hijau sebagai pendekatan
    else if (fmt == 0 || fmt == 1 || fmt == 8) mode = SALIN_RRRR;
    else if (fmt == 2 || fmt == 3) mode = SALIN_RRRA;
    else if (fmt == 4) mode = SALIN_RGB1;
    else if (fmt == 7) mode = SALIN_AAAA;
    else if (fmt == 9) mode = SALIN_GGGG;
    else if (fmt == 10) mode = SALIN_BBBB;
    if (mode == SALIN_RGBA && efb != 1) mode = SALIN_RGB1;
    Salinan &c = efb_copies[addr];
    const bool sekali = !c.tex || frame - c.frame > 1;
    std::shared_ptr<const GxTexture> tujuan;
    if (efb != 3) {   // salinan kedalaman belum dibuat: gambar yang memakainya dilewati
        if (gambar_salin.size() > 64) gambar_salin.clear();
        auto &g = gambar_salin[{(uint64_t(addr) << 32) | (tw << 16) | th, mode}];
        if (!g) g = std::make_shared<const GxTexture>(GxTexture{next_id++, int(tw), int(th), {}, mode});
        tujuan = g;
    }
    c = Salinan{efb_stamp(addr), tujuan, frame};
    const bool hapus = perintah & (1u << 11);
    if (!tujuan && !hapus) return;
    g_build.salinan.push_back({uint32_t(g_build.batches.size()), std::move(tujuan), uint16_t(x), uint16_t(y), uint16_t(w), uint16_t(h),
                               uint8_t(hapus), uint8_t(sekali), rgba_hapus, float(bpreg[0x51] & 0xFFFFFF) / 16777215.0f});
}

// Masker alfa: atlas daun dll. berupa CMPR tanpa alfa, transparansinya ada di tekstur kedua (I4/I8)
// yang dikalikan di tahap TEV berikutnya (alfa = APREV * TEXA). Renderer hanya memakai satu tekstur,
// jadi keduanya digabung di sini selama koordinat teksturnya berasal dari sumber yang sama.
std::map<std::pair<uint64_t, uint64_t>, std::shared_ptr<const GxTexture>> masked;
std::shared_ptr<const GxTexture> alpha_mask(std::shared_ptr<const GxTexture> base, uint32_t coord) {
    const uint32_t stages = ((bpreg[0x00] >> 10) & 15) + 1;
    for (uint32_t s = 1; base && s < stages; s++) {
        const uint32_t ref = bpreg[0x28 + s / 2] >> ((s & 1) * 12), c = (ref >> 3) & 7;
        const uint32_t env = bpreg[0xC1 + 2 * s];
        const bool mul = ((env >> 13) & 7) == 7 && ((env >> 10) & 7) == 0 && ((env >> 7) & 7) == 4 && ((env >> 4) & 7) == 7;
        if (!(ref & 0x40) || !mul || c == coord) continue;
        if (((xf[0x1040 + c] >> 7) & 31) != ((xf[0x1040 + coord] >> 7) & 31)) continue;
        const std::shared_ptr<const GxTexture> m = texture(ref & 7);
        if (!m) continue;
        if (masked.size() > 256) masked.clear();
        auto &out = masked[{base->id, m->id}];
        if (!out) {
            std::vector<uint32_t> px = base->px;
            for (int y = 0; y < base->h; y++)
                for (int x = 0; x < base->w; x++) {
                    uint32_t &p = px[size_t(y) * base->w + x];
                    const uint32_t a = (p >> 24) * (m->px[size_t(y * m->h / base->h) * m->w + x * m->w / base->w] >> 24) / 255;
                    p = (p & 0xFFFFFF) | (a << 24);
                }
            out = std::make_shared<const GxTexture>(GxTexture{next_id++, base->w, base->h, std::move(px)});
        }
        return out;
    }
    return base;
}

// ---------------- vertex ----------------
struct Vtx { GxVertex g; bool ok; };

inline float component(const uint8_t *p, uint32_t fmt, float s) {
    switch (fmt) {
    case 0: return p[0] * s;
    case 1: return int8_t(p[0]) * s;
    case 2: return be16(p) * s;
    case 3: return int16_t(be16(p)) * s;
    default: { const uint32_t v = be32(p); float f; memcpy(&f, &v, 4); return f; }
    }
}
uint32_t color_value(const uint8_t *p, uint32_t fmt) {
    switch (fmt) {
    case 0: return c565(be16(p));
    case 1: case 2: return rgba(p[0], p[1], p[2], 255);
    case 3: { const uint32_t v = be16(p); return rgba((v >> 12) * 17, ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17); }
    case 4: { const uint32_t v = (p[0] << 16) | (p[1] << 8) | p[2];
              return rgba((v >> 18) * 255 / 63, ((v >> 12) & 63) * 255 / 63, ((v >> 6) & 63) * 255 / 63, (v & 63) * 255 / 63); }
    default: return rgba(p[0], p[1], p[2], p[3]);
    }
}
// Susunan vertex sama untuk semua vertex dalam satu perintah gambar, jadi dihitung sekali:
// letak tiap atribut, format, skala, dan register proyeksi.
struct Attr { uint32_t mode, at, fmt, n, step; float scale; int array; uint32_t size; const uint8_t *base; uint32_t limit, stride; };
struct Plan { bool mtx_direct, ortho, material, tm_ada; uint32_t mtx, mtx_cached, material_color; int tm_byte; Attr pos, col, uv; float m[12], proj[6], vp[5], tm[8]; };

void plan_vertex(Plan &pl, uint32_t f, uint32_t texwant) {
    const uint32_t a = vat_a[f], b = vat_b[f], cg = vat_c[f];
    pl = Plan{};
    pl.mtx_direct = vcd_lo & 1;
    pl.mtx = matidx & 63;
    pl.mtx_cached = ~0u;
    uint32_t at = 0;
    for (int i = 0; i < 9; i++) at += (vcd_lo >> i) & 1;
    const uint32_t pm = (vcd_lo >> 9) & 3, pf = (a >> 1) & 7, pn = (a & 1) ? 3 : 2;
    pl.pos = {pm, at, pf, pn, comp_bytes(pf), 1.0f / float(1u << ((a >> 4) & 31)), 0, comp_bytes(pf) * pn};
    at += attr(pm, pl.pos.size);
    const uint32_t nm = (vcd_lo >> 11) & 3, nbt = (a >> 9) & 1;
    if (nm == 1) at += comp_bytes((a >> 10) & 7) * (nbt ? 9 : 3);
    else if (nm) at += (nm == 2 ? 1 : 2) * ((nbt && (a >> 31)) ? 3 : 1);
    for (int i = 0; i < 2; i++) {
        const uint32_t m = (vcd_lo >> (13 + 2 * i)) & 3, cf = (a >> (14 + 4 * i)) & 7;
        if (i == 0) pl.col = {m, at, cf, 1, 0, 0, 2, color_bytes(cf)};
        at += attr(m, color_bytes(cf));
    }
    const uint32_t cnt[8] = {(a >> 21) & 1, b & 1, (b >> 9) & 1, (b >> 18) & 1, (b >> 27) & 1, (cg >> 5) & 1, (cg >> 14) & 1, (cg >> 23) & 1};
    const uint32_t fmt[8] = {(a >> 22) & 7, (b >> 1) & 7, (b >> 10) & 7, (b >> 19) & 7, (b >> 28) & 7, (cg >> 6) & 7, (cg >> 15) & 7, (cg >> 24) & 7};
    const uint32_t frac[8] = {(a >> 25) & 31, (b >> 4) & 31, (b >> 13) & 31, (b >> 22) & 31, cg & 31, (cg >> 9) & 31, (cg >> 18) & 31, (cg >> 27) & 31};
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t m = (vcd_hi >> (2 * i)) & 3, n = cnt[i] ? 2 : 1, size = comp_bytes(fmt[i]) * n;
        if (i == texwant) pl.uv = {m, at, fmt[i], n, comp_bytes(fmt[i]), 1.0f / float(1u << frac[i]), int(4 + i), size};
        at += attr(m, size);
    }
    for (Attr *x : {&pl.pos, &pl.col, &pl.uv}) {
        if (x->mode < 2) continue;
        const uint32_t at_ram = arr_base[x->array] & 0x1FFFFFFF;
        x->limit = at_ram < 0x01800000u ? 0x01800000u - at_ram : at_ram >= 0x10000000u && at_ram < 0x14000000u ? 0x14000000u - at_ram : 0;
        x->base = x->limit ? phys(at_ram, 1) : nullptr;
        if (!x->base) x->limit = 0;
        x->stride = arr_stride[x->array];
    }
    pl.ortho = xf[0x1026] & 1;
    for (int i = 0; i < 6; i++) pl.proj[i] = xff(0x1020 + i);
    for (int i = 0; i < 2; i++) pl.vp[i] = xff(0x101A + i);
    for (int i = 0; i < 2; i++) pl.vp[2 + i] = xff(0x101D + i);
    pl.material = !(xf[0x100E] & 1) && xf[0x1009];
    pl.material_color = __builtin_bswap32(xf[0x100C]);
}
// Matriks tekstur 2x4 (XF texgen): dipakai tata letak 2D untuk mengulang/menggeser tekstur (mis. garis putus-putus).
// Hanya texgen biasa bersumber koordinat tekstur; pemetaan lingkungan dan proyeksi 3x4 belum ada.
void muat_matriks(Plan &pl, uint32_t idx) {
    for (int i = 0; i < 8; i++) pl.tm[i] = xff((idx * 4 + i) & 0xFF);
    const float *t = pl.tm;
    const bool satuan = t[0] == 1 && t[1] == 0 && t[2] + t[3] == 0 && t[4] == 0 && t[5] == 1 && t[6] + t[7] == 0;
    const bool kosong = t[0] == 0 && t[1] == 0 && t[4] == 0 && t[5] == 0;
    pl.tm_ada = !satuan && !kosong;
}
void matriks_tekstur(Plan &pl, uint32_t coord) {
    pl.tm_ada = false;
    pl.tm_byte = -1;
    const uint32_t gen = xf[0x1040 + coord];
    if ((gen & 2) || ((gen >> 4) & 7) || ((gen >> 7) & 31) < 5) return;
    if ((vcd_lo >> (1 + coord)) & 1) {   // indeks matriks per vertex
        int at = 0;
        for (uint32_t i = 0; i <= coord; i++) at += (vcd_lo >> i) & 1;
        pl.tm_byte = at;
        return;
    }
    muat_matriks(pl, coord < 4 ? (matidx >> (6 + 6 * coord)) & 63 : (xf[0x1019] >> (6 * (coord - 4))) & 63);
}
// data atribut: langsung di aliran, atau lewat array berindeks
inline const uint8_t *attribute(const uint8_t *v, const Attr &a) {
    const uint8_t *p = v + a.at;
    if (a.mode == 1) return p;
    const uint32_t index = a.mode == 3 ? be16(p) : *p;
    const uint32_t off = index * a.stride;
    return off + a.size <= a.limit ? a.base + off : nullptr;
}

inline void vertex(Vtx &v, const uint8_t *p, Plan &pl) {
    const uint32_t mtx = pl.mtx_direct ? p[0] & 63 : pl.mtx;
    if (mtx != pl.mtx_cached) {
        pl.mtx_cached = mtx;
        for (int r = 0; r < 3; r++) memcpy(pl.m + 4 * r, &xf[(mtx * 4 + r * 4) & 0xFF], 16);
    }
    float pos[3] = {0, 0, 0};
    if (pl.pos.mode) if (const uint8_t *d = attribute(p, pl.pos))
        for (uint32_t i = 0; i < pl.pos.n; i++) pos[i] = component(d + i * pl.pos.step, pl.pos.fmt, pl.pos.scale);
    uint32_t col = 0xFFFFFFFFu;
    if (pl.col.mode) if (const uint8_t *d = attribute(p, pl.col)) col = color_value(d, pl.col.fmt);
    if (pl.material) col = pl.material_color;   // warna dari register material
    float uv[2] = {0, 0};
    if (pl.uv.mode) if (const uint8_t *d = attribute(p, pl.uv))
        for (uint32_t k = 0; k < pl.uv.n; k++) uv[k] = component(d + k * pl.uv.step, pl.uv.fmt, pl.uv.scale);
    if (pl.tm_byte >= 0) muat_matriks(pl, p[pl.tm_byte] & 63);
    if (pl.tm_ada) {
        const float s = uv[0], t = uv[1];
        uv[0] = pl.tm[0] * s + pl.tm[1] * t + pl.tm[2] + pl.tm[3];
        uv[1] = pl.tm[4] * s + pl.tm[5] * t + pl.tm[6] + pl.tm[7];
    }
    float e[3];
    for (int r = 0; r < 3; r++) e[r] = pl.m[4 * r] * pos[0] + pl.m[4 * r + 1] * pos[1] + pl.m[4 * r + 2] * pos[2] + pl.m[4 * r + 3];
    const float cx = pl.proj[0] * e[0] + (pl.ortho ? pl.proj[1] : pl.proj[1] * e[2]);
    const float cy = pl.proj[2] * e[1] + (pl.ortho ? pl.proj[3] : pl.proj[3] * e[2]);
    const float cz = pl.proj[4] * e[2] + pl.proj[5];
    const float w = pl.ortho ? 1.0f : -e[2];
    v.ok = w > 1e-5f;
    if (!v.ok) { v.g = GxVertex{}; return; }
    // koordinat layar EFB, lalu kembali ke clip space agar GPU menginterpolasi dengan perspektif
    const float iw = 1.0f / w;
    const float sx = cx * iw * pl.vp[0] + pl.vp[2] - 342.0f;
    const float sy = cy * iw * pl.vp[1] + pl.vp[3] - 342.0f;
    const float z = cz * iw + 1.0f;
    v.g.pos[0] = (sx * (1.0f / (GX_WIDTH / 2)) - 1.0f) * w;
    v.g.pos[1] = (sy * (1.0f / (GX_HEIGHT / 2)) - 1.0f) * w;
    v.g.pos[2] = z * w;
    v.g.pos[3] = w;
    v.g.uv[0] = uv[0]; v.g.uv[1] = uv[1];
    v.g.color = col;
}

// ---------------- penyusunan daftar gambar ----------------
// Alpha test GX (BP 0xF3) diringkas jadi satu ambang "alfa >= n". Yang didukung: ALWAYS, GREATER,
// GEQUAL, NOTEQUAL 0 dengan gabungan AND/OR; bentuk lain dianggap lolos semua.
uint32_t alpha_min() {
    const uint32_t r = bpreg[0xF3];
    auto satu = [](uint32_t op, uint32_t ref) -> uint32_t {
        if (op == 6) return ref;
        if (op == 4 || (op == 5 && ref == 0)) return std::min(ref + 1, 255u);
        return 0;
    };
    const uint32_t a = satu((r >> 16) & 7, r & 255), b = satu((r >> 19) & 7, (r >> 8) & 255);
    const uint32_t logika = (r >> 22) & 3;
    return logika == 0 ? std::max(a, b) : logika == 1 ? std::min(a, b) : 0;
}

struct Bayangan { std::shared_ptr<const GxTexture> tex; uint32_t map, coord; };
bool tahap_bayangan(uint32_t tahap, uint32_t map_utama, Bayangan &b) {
    if (tahap < 2) return false;
    const uint32_t t = tahap - 1, u = bpreg[0x28 + t / 2] >> ((t & 1) * 12);
    b.map = u & 7; b.coord = (u >> 3) & 7;
    if (!(u & 0x40) || b.map == map_utama || (bpreg[0xC0 + 2 * t] & 0xF7FFFF) != 0x00F08F) return false;
    const uint32_t gen = xf[0x1040 + b.coord];
    if (((gen >> 4) & 7) || ((gen >> 7) & 31)) return false;   // hanya texgen biasa bersumber posisi
    const Salinan *s = salinan_di(b.map);
    if (!s || !s->tex) return false;
    b.tex = s->tex;
    return true;
}

void draw(uint8_t op, const uint8_t *data, uint32_t count, uint32_t size) {
    const uint32_t kind = op & 0xF8;
    if (kind >= 0xA8 || count < 3 || !size) return;   // garis/titik belum digambar
    // tekstur diambil dari tahap TEV pertama yang memakainya
    const uint32_t tahap = ((bpreg[0x00] >> 10) & 15) + 1;
    uint32_t urut = bpreg[0x28];
    for (uint32_t s = 0; s < tahap; s++) {
        const uint32_t u = bpreg[0x28 + s / 2] >> ((s & 1) * 12);
        if (u & 0x40) { urut = u; break; }
    }
    const bool textured = (bpreg[0x00] & 15) && (urut & 0x40);
    const uint32_t map = urut & 7, coord = (urut >> 3) & 7;
    const Salinan *salin = textured ? salinan_di(map) : nullptr;
    if (salin && !salin->tex) return;   // salinan kedalaman
    std::shared_ptr<const GxTexture> tex = salin ? salin->tex : textured ? alpha_mask(texture(map), coord) : nullptr;
    const uint32_t tm = bpreg[0x80 + (map & 3) + (map & 4 ? 0x20 : 0)];
    const uint32_t sampler = tex ? (tm & 15) | (tm & 16) : 0;
    // Dua tahap dengan tekstur berbeda, tahap kedua murni menambahkan (hasil = sebelumnya + b*T2), mis. penggabungan
    // efek cahaya: digambar dua kali, yang kedua dengan pencampuran tambah.
    const uint32_t urut2 = bpreg[0x28] >> 12, map2 = urut2 & 7, env2 = bpreg[0xC2];
    const uint32_t b2 = (env2 >> 8) & 15;
    const bool dua = tahap == 2 && textured && (bpreg[0x28] & 0x40) && (urut2 & 0x40) && map2 != map && !(bpreg[0x41] & 0x801) &&
                     (env2 & 0xF7000F) == 0 && ((env2 >> 12) & 15) == 15 && ((env2 >> 4) & 15) == 8 && (b2 == 10 || b2 == 12 || b2 == 14);
    const uint32_t zm = bpreg[0x40], bm = bpreg[0x41];
    const uint32_t state = (bm & 1) | (((bm >> 8) & 7) << 1) | (((bm >> 5) & 7) << 4) | (((bm >> 11) & 1) << 7) |
                           ((zm & 1) << 8) | (((zm >> 4) & 1) << 9) | (((zm >> 1) & 7) << 10) | (alpha_min() << 13);
    static std::vector<Vtx> v;
    // Susunan vertex hanya dihitung ulang bila registernya berubah; ribuan gambar per frame memakai susunan sama.
    static Plan plans[8];
    static uint32_t plan_versi[8], plan_coord[8];
    const uint32_t f = op & 7;
    Plan &pl = plans[f];
    if (plan_versi[f] != g_susunan || plan_coord[f] != coord) {
        plan_vertex(pl, f, coord);
        plan_versi[f] = g_susunan; plan_coord[f] = coord;
    }
    pl.mtx_cached = ~0u;   // isi matriks bisa berubah di antara dua gambar
    matriks_tekstur(pl, coord);
    Bayangan bayang;
    const bool berbayang = tahap_bayangan(tahap, map, bayang) && !(bpreg[0x41] & 0x800) &&
                           (!(bpreg[0x41] & 1) || ((bpreg[0x41] >> 5) & 7) == 5);   // buram atau campur alfa biasa
    if (v.size() < count) v.resize(count);
    for (uint32_t i = 0; i < count; i++) vertex(v[i], data + size_t(i) * size, pl);
    auto &out = g_build.vertices;
    const uint32_t first = uint32_t(out.size());
    // ruang disiapkan sekali, lalu diisi lewat penunjuk (tanpa periksa kapasitas per vertex)
    const uint32_t paling = kind == 0x80 ? count / 4 * 6 : kind == 0x90 ? count / 3 * 3 : (count - 2) * 3;
    out.resize(size_t(first) + paling * (berbayang ? 2 : 1));
    GxVertex *tulis = out.data() + first;
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c) {
        if (v[a].ok && v[b].ok && v[c].ok) { *tulis++ = v[a].g; *tulis++ = v[b].g; *tulis++ = v[c].g; }
    };
    auto susun = [&]() {
        if (kind == 0x80) for (uint32_t i = 0; i + 3 < count; i += 4) { tri(i, i + 1, i + 2); tri(i, i + 2, i + 3); }
        else if (kind == 0x90) for (uint32_t i = 0; i + 2 < count; i += 3) tri(i, i + 1, i + 2);
        else if (kind == 0x98) for (uint32_t i = 0; i + 2 < count; i++) tri(i, i + 1, i + 2);
        else if (kind == 0xA0) for (uint32_t i = 1; i + 1 < count; i++) tri(0, i, i + 1);
    };
    susun();
    const uint32_t n = uint32_t(tulis - (out.data() + first));
    uint32_t n_bayang = 0;
    if (berbayang && n) {   // salinan vertex dengan koordinat proyeksi, dilewati bila seluruhnya di luar peta bayangan
        const uint32_t c = bayang.coord;
        uint32_t baris = c < 4 ? (matidx >> (6 + 6 * c)) & 63 : (xf[0x1019] >> (6 * (c - 4))) & 63;
        float m[12], q[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        for (int i = 0; i < 12; i++) m[i] = xff((baris * 4 + i) & 0xFF);
        if (xf[0x1012] & 1) { const uint32_t pm = xf[0x1050 + c] & 63; for (int i = 0; i < 12; i++) q[i] = xff(0x500 + ((pm * 4 + i) & 0xFF)); }
        const bool proyeksi = xf[0x1040 + c] & 2;
        float u0 = 1e30f, u1 = -1e30f, t0 = 1e30f, t1 = -1e30f;
        for (uint32_t i = 0; i < count; i++) {
            float pos[3] = {0, 0, 0};
            if (pl.pos.mode) if (const uint8_t *d = attribute(data + size_t(i) * size, pl.pos))
                for (uint32_t k = 0; k < pl.pos.n; k++) pos[k] = component(d + k * pl.pos.step, pl.pos.fmt, pl.pos.scale);
            float a[3], h[3];
            for (int r = 0; r < 3; r++) a[r] = m[4 * r] * pos[0] + m[4 * r + 1] * pos[1] + m[4 * r + 2] * pos[2] + m[4 * r + 3];
            if (!proyeksi) a[2] = 1;
            for (int r = 0; r < 3; r++) h[r] = q[4 * r] * a[0] + q[4 * r + 1] * a[1] + q[4 * r + 2] * a[2] + q[4 * r + 3];
            const float iq = h[2] != 0 ? 1.0f / h[2] : 1.0f;
            v[i].g.uv[0] = h[0] * iq; v[i].g.uv[1] = h[1] * iq; v[i].g.color = 0xFFFFFFFFu;
            u0 = std::min(u0, v[i].g.uv[0]); u1 = std::max(u1, v[i].g.uv[0]);
            t0 = std::min(t0, v[i].g.uv[1]); t1 = std::max(t1, v[i].g.uv[1]);
        }
        if (u1 > 0 && u0 < 1 && t1 > 0 && t0 < 1) {
            GxVertex *awal = tulis;
            susun();
            n_bayang = uint32_t(tulis - awal);
        }
    }
    out.resize(size_t(first) + n + n_bayang);
    if (g_dump_draws > 0) {
        g_dump_draws--;
        const Vtx &a = v[0], &c = v[count > 2 ? 2 : 0];
        auto sx = [](const Vtx &q) { return q.ok ? (q.g.pos[0] / q.g.pos[3] + 1) * (GX_WIDTH / 2) : -1; };
        auto sy = [](const Vtx &q) { return q.ok ? (q.g.pos[1] / q.g.pos[3] + 1) * (GX_HEIGHT / 2) : -1; };
        host_log("[gambar] op=%02X n=%u segitiga=%u (%.0f,%.0f)-(%.0f,%.0f) warna=%08X/%08X state=%X", op, count, n / 3,
                 sx(a), sy(a), sx(c), sy(c), a.g.color, c.g.color, state);
        const uint32_t ti = bpreg[0x88 + (map & 3) + (map & 4 ? 0x20 : 0)], ta = bpreg[0x94 + (map & 3) + (map & 4 ? 0x20 : 0)];
        host_log("[gambar] tekstur=%d fmt=%u %ux%u alamat=0x%08X gen=%06X tev_order=%06X c0=%06X a0=%06X c1=%06X a1=%06X alphacmp=%06X", tex ? 1 : 0,
                 (ti >> 20) & 15, (ti & 0x3FF) + 1, ((ti >> 10) & 0x3FF) + 1, (ta & 0xFFFFFF) << 5, bpreg[0], bpreg[0x28],
                 bpreg[0xC0], bpreg[0xC1], bpreg[0xC2], bpreg[0xC3], bpreg[0xF3]);
        host_log("[gambar] tevreg=%06X %06X %06X %06X %06X %06X %06X %06X", bpreg[0xE0], bpreg[0xE1], bpreg[0xE2], bpreg[0xE3],
                 bpreg[0xE4], bpreg[0xE5], bpreg[0xE6], bpreg[0xE7]);
        const uint32_t stages = ((bpreg[0x00] >> 10) & 15) + 1;
        for (uint32_t s = 0; s < stages && s < 4; s++)
            host_log("[gambar] tahap %u warna=%06X alfa=%06X urut=%06X ksel=%06X", s, bpreg[0xC0 + 2 * s], bpreg[0xC1 + 2 * s],
                     (bpreg[0x28 + s / 2] >> ((s & 1) * 12)) & 0xFFF, bpreg[0xF6 + s / 2]);
        for (int i = 0; i < 8; i += 2)
            host_log("[gambar] reg%d warna=%06X,%06X konstanta=%06X,%06X", i / 2, tevraw[i][0], tevraw[i + 1][0], tevraw[i][1], tevraw[i + 1][1]);
    }
    if (!n || out.size() > 600000) { out.resize(first); return; }
    static TevRumus rumus;
    static uint32_t rumus_versi;
    static uint64_t rumus_tex;
    const uint32_t fmt = (bpreg[0x88 + (map & 3) + (map & 4 ? 0x20 : 0)] >> 20) & 15;
    const bool abu = fmt <= 1 || fmt == 14;
    const uint64_t kunci = (tex ? 1 + map * 2 + abu : 0) + (dua ? 64 : 0) + (berbayang ? 128 : 0);
    if (rumus_versi != g_tev_versi || rumus_tex != kunci) {
        rumus_versi = g_tev_versi;
        rumus_tex = kunci;
        const TevMasukan m{dua ? 1 : berbayang ? tahap - 1 : tahap, bpreg, tevraw, tex ? int(map) : -1, abu};
        if (!tev_hitung(m, rumus)) rumus = tev_kali_biasa();
    }
    if (st.frames == 3150 && g_build.salinan.empty()) {   // sementara (uji): gambar sebelum salinan pertama = isi peta bayangan
        static int sisa = 14; static unsigned semua, verts; semua++; verts += n;
        if (sisa > 0 && (semua % 12) == 1) {
            sisa--;
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            for (uint32_t i = first; i < first + n; i++) {
                const float x = (out[i].pos[0] / out[i].pos[3] + 1) * (GX_WIDTH / 2), y = (out[i].pos[1] / out[i].pos[3] + 1) * (GX_HEIGHT / 2);
                x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
            host_log("[peta] ke=%u kotak=(%.0f,%.0f)-(%.0f,%.0f) n=%u gen=%06X urut=%06X env=%06X,%06X,%06X,%06X blend=%06X z=%06X tex=%d warna=%08X rumus=%.2f,%.2f,%.2f/%.2f,%.2f,%.2f/%.2f,%.2f,%.2f/%.2f,%.2f,%.2f zw=%.3f,%.3f reg=%06X,%06X k=%06X,%06X ksel=%06X clear=%d %08X",
                semua, x0, y0, x1, y1, n, bpreg[0], bpreg[0x28], bpreg[0xC0], bpreg[0xC1], bpreg[0xC2], bpreg[0xC3], bm, zm, tex ? 1 : 0, n ? out[first].color : 0,
                rumus.k[0][0],rumus.k[0][1],rumus.k[0][2],rumus.k[1][0],rumus.k[1][1],rumus.k[1][2],rumus.k[2][0],rumus.k[2][1],rumus.k[2][2],rumus.k[3][0],rumus.k[3][1],rumus.k[3][2],
                n ? out[first].pos[2] / out[first].pos[3] : 0, n ? out[first].pos[3] : 0, tevraw[2][0], tevraw[3][0], tevraw[0][1], tevraw[1][1], bpreg[0xF6], g_build.clear, g_build.clear_rgba);
        }
    }
    auto &b = g_build.batches;
    // gambar sesudah salinan EFB tidak boleh disatukan dengan gambar sebelumnya
    const bool terputus = !g_build.salinan.empty() && g_build.salinan.back().batch == b.size();
    if (!terputus && !b.empty() && b.back().state == state && b.back().sampler == sampler && b.back().tex == tex &&
        !memcmp(&b.back().tev, &rumus, sizeof rumus)) b.back().count += n;
    else b.push_back({first, n, state, sampler, std::move(tex), rumus});
    if (n_bayang) {   // kalikan hasil gambar ini dengan peta bayangan
        const uint32_t kali = 1u | (2u << 1) | (state & ((1u << 8) | (7u << 10)));   // sumber*tujuan, tanpa tulis Z
        b.push_back({first + n, n_bayang, kali, 16, std::move(bayang.tex), TevRumus{{{0, 0, 0, 1}, {1, 1, 1, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}}});
    }
    if (!dua) return;
    const Salinan *salin2 = salinan_di(map2);
    if (salin2 && !salin2->tex) return;
    std::shared_ptr<const GxTexture> tex2 = salin2 ? salin2->tex : texture(map2);
    if (!tex2) return;
    static uint32_t bp2[256];   // hanya tahap kedua, tanpa suku "sebelumnya"
    bp2[0x28] = urut2;
    bp2[0xC0] = env2 | 15;
    bp2[0xC1] = (7u << 13) | (7u << 10) | (7u << 7) | (7u << 4);
    bp2[0xF6] = bpreg[0xF6] >> 10;
    TevRumus tambah;
    const TevMasukan m2{1, bp2, tevraw, int(map2), false};
    if (!tev_hitung(m2, tambah)) return;
    const uint32_t tm2 = bpreg[0x80 + (map2 & 3) + (map2 & 4 ? 0x20 : 0)];
    const uint32_t state2 = (state & ~0xFFu) | 1 | (1u << 1) | (1u << 4);   // tambah: sumber*1 + tujuan*1
    b.push_back({first, n, state2, (tm2 & 15) | (tm2 & 16), std::move(tex2), tambah});   // memakai vertex yang sama
}

void sambung(GxFrame &a, GxFrame &b) {
    const uint32_t base = uint32_t(a.vertices.size()), nb = uint32_t(a.batches.size());
    a.vertices.insert(a.vertices.end(), b.vertices.begin(), b.vertices.end());
    for (GxBatch &x : b.batches) { x.first += base; a.batches.push_back(std::move(x)); }
    for (GxSalin &x : b.salinan) { x.batch += nb; a.salinan.push_back(std::move(x)); }
    a.w = b.w; a.h = b.h;
}

void present(uint32_t copy) {
    for (const GxSalin &c : g_build.salinan) {   // sementara (uji): tampilkan peta bayangan (tengahnya) di pojok kiri
        if (!c.tujuan || c.tujuan->salin != SALIN_RRRR) continue;
        const uint32_t first = uint32_t(g_build.vertices.size());
        const float q[6][4] = {{-1, -0.2f, .4f, .4f}, {-0.4f, -0.2f, .6f, .4f}, {-0.4f, 0.6f, .6f, .6f}, {-1, -0.2f, .4f, .4f}, {-0.4f, 0.6f, .6f, .6f}, {-1, 0.6f, .4f, .6f}};
        for (auto &k : q) { GxVertex v{}; v.pos[0] = k[0]; v.pos[1] = k[1]; v.pos[3] = 1; v.uv[0] = k[2]; v.uv[1] = k[3]; v.color = 0xFFFFFFFFu; g_build.vertices.push_back(v); }
        g_build.batches.push_back({first, 6, 0, 16, c.tujuan, TevRumus{{{0, 0, 0, 1}, {1, 1, 1, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}}}});
        break;
    }
    const uint32_t br = bpreg[0x4A];
    g_build.w = std::min<int>((br & 0x3FF) + 1, GX_WIDTH);
    g_build.h = std::min<int>(((br >> 10) & 0x3FF) + 1, GX_HEIGHT);
    if (g_build.w < 16 || g_build.h < 16) { g_build.w = 640; g_build.h = 480; }
    GxFrame next;
    next.clear = copy & (1u << 11);
    next.clear_rgba = rgba(clear_ar & 255, (clear_gb >> 8) & 255, clear_gb & 255, (clear_ar >> 8) & 255);
    pthread_mutex_lock(&front_lock);
    if (g_has_ready && !g_build.clear && g_ready.vertices.size() + g_build.vertices.size() < 600000) {
        // frame sebelumnya belum diambil dan yang ini melanjutkannya: gabungkan
        sambung(g_ready, g_build);
    } else {
        // frame lama dibuang, kecuali bagian yang membuat salinan sekali jalan (mis. latar menu)
        size_t perlu = 0;
        if (g_has_ready) for (size_t i = 0; i < g_ready.salinan.size(); i++) if (g_ready.salinan[i].sekali && g_ready.salinan[i].tujuan) perlu = i + 1;
        if (perlu) {
            const uint32_t nb = g_ready.salinan[perlu - 1].batch;
            g_ready.salinan.resize(perlu);
            g_ready.batches.resize(nb);
            g_ready.vertices.resize(nb ? g_ready.batches[nb - 1].first + g_ready.batches[nb - 1].count : 0);
            g_ready.salinan.push_back({nb, nullptr, 0, 0, uint16_t(GX_WIDTH), uint16_t(GX_HEIGHT), 1, 0, g_build.clear_rgba, 1.0f});
            sambung(g_ready, g_build);
        } else
            g_ready = std::move(g_build);
    }
    g_has_ready = true;
    const size_t last = g_ready.vertices.size();
    pthread_mutex_unlock(&front_lock);
    g_build = std::move(next);
    g_build.vertices.reserve(last + last / 4);   // tanpa ini daftar dipindah berulang kali tiap frame
    frame_no++;
    {   // irama game, untuk mengatur lama tiap frame di layar (jeda panjang seperti loading diabaikan)
        static uint64_t lalu;
        const uint64_t kini = host_us(), beda = kini - lalu;
        lalu = kini;
        if (beda < 100000) g_jarak_us = uint32_t((g_jarak_us * 7ull + beda) / 8);
    }
    if (textures.size() > 1024) { textures.clear(); last_tex = nullptr; }
}
void draw_reset() {
    memset(xf, 0, sizeof xf); memset(bpreg, 0, sizeof bpreg); bp_mask = 0xFFFFFF; matidx = 0;
    memset(arr_base, 0, sizeof arr_base); memset(arr_stride, 0, sizeof arr_stride);
    g_susunan++;
    textures.clear(); last_tex = nullptr; efb_copies.clear(); gambar_salin.clear(); g_build = GxFrame{}; g_ready = GxFrame{}; g_has_ready = false;
}
