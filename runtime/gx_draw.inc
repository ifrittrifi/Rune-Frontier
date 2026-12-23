// Penggambar: vertex GX -> ruang layar -> rasterisasi ke EFB di memori. Disertakan dari gx.cpp.
uint32_t xf[0x1060], bpreg[256], bp_mask = 0xFFFFFF, matidx, arr_base[16], arr_stride[16];
uint16_t tlut[1024 * 16];
uint32_t efb[GX_WIDTH * GX_HEIGHT], front[GX_WIDTH * GX_HEIGHT];
float zbuf[GX_WIDTH * GX_HEIGHT];
int front_w = 640, front_h = 480;
uint64_t front_no;
pthread_mutex_t front_lock = PTHREAD_MUTEX_INITIALIZER;

float xff(uint32_t a) { float f; memcpy(&f, &xf[a], 4); return f; }
uint32_t rgba(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return r | (g << 8) | (b << 16) | (a << 24); }
const uint8_t *phys(uint32_t a, uint32_t len) { return guest_ptr(0x80000000u | (a & 0x1FFFFFFF), len); }

void xf_write(uint32_t a, uint32_t v) {
    if (a < 0x1060) xf[a] = v;
    if (a == 0x1018) matidx = v;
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
struct Texture { uint32_t addr, key; int w, h; std::vector<uint32_t> px; };
std::vector<Texture> textures;   // dikosongkan tiap frame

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
const Texture *texture(uint32_t map) {
    const uint32_t hi = map & 3, bank = map & 4 ? 0x20 : 0;
    const uint32_t info = bpreg[0x88 + bank + hi], addr = (bpreg[0x94 + bank + hi] & 0xFFFFFF) << 5;
    const uint32_t fmt = (info >> 20) & 15, key = (info & 0xFFFFFF) ^ (bpreg[0x98 + bank + hi] << 8);
    for (const Texture &t : textures)
        if (t.addr == addr && t.key == key) return t.px.empty() ? nullptr : &t;
    Texture t{addr, key, int(info & 0x3FF) + 1, int((info >> 10) & 0x3FF) + 1, {}};
    if (!decode(t, fmt, bpreg[0x98 + bank + hi])) t.px.clear();
    if (textures.size() >= 256) textures.clear();
    textures.push_back(std::move(t));
    return textures.back().px.empty() ? nullptr : &textures.back();
}

// ---------------- vertex ----------------
struct Vtx { float x, y, z, iw, u, v, c[4]; bool ok; };

float component(const uint8_t *p, uint32_t fmt, uint32_t frac) {
    const float s = 1.0f / float(1u << frac);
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
// alamat data atribut: langsung di aliran, atau lewat array berindeks. Memajukan p.
const uint8_t *attribute(const uint8_t *&p, uint32_t mode, int array, uint32_t size) {
    if (mode == 1) { const uint8_t *d = p; p += size; return d; }
    uint32_t index = *p++;
    if (mode == 3) index = (index << 8) | *p++;
    return phys(arr_base[array] + index * arr_stride[array], size);
}

Vtx vertex(const uint8_t *p, uint32_t f, uint32_t texwant) {
    const uint32_t a = vat_a[f], b = vat_b[f], cg = vat_c[f];
    uint32_t mtx = matidx & 63;
    if (vcd_lo & 1) mtx = *p++ & 63;
    for (int i = 1; i < 9; i++) p += (vcd_lo >> i) & 1;
    float pos[3] = {0, 0, 0};
    const uint32_t pm = (vcd_lo >> 9) & 3, pf = (a >> 1) & 7, pn = (a & 1) ? 3 : 2;
    if (pm) if (const uint8_t *d = attribute(p, pm, 0, comp_bytes(pf) * pn))
        for (uint32_t i = 0; i < pn; i++) pos[i] = component(d + i * comp_bytes(pf), pf, (a >> 4) & 31);
    const uint32_t nm = (vcd_lo >> 11) & 3, nbt = (a >> 9) & 1;
    if (nm == 1) p += comp_bytes((a >> 10) & 7) * (nbt ? 9 : 3);
    else if (nm) p += (nm == 2 ? 1 : 2) * ((nbt && (a >> 31)) ? 3 : 1);
    uint32_t col = 0xFFFFFFFFu;
    for (int i = 0; i < 2; i++) {
        const uint32_t m = (vcd_lo >> (13 + 2 * i)) & 3, cf = (a >> (14 + 4 * i)) & 7;
        if (!m) continue;
        const uint8_t *d = attribute(p, m, 2 + i, color_bytes(cf));
        if (d && i == 0) col = color_value(d, cf);
    }
    if (!(xf[0x100E] & 1) && xf[0x1009]) col = __builtin_bswap32(xf[0x100C]);   // warna dari register material
    const uint32_t cnt[8] = {(a >> 21) & 1, b & 1, (b >> 9) & 1, (b >> 18) & 1, (b >> 27) & 1, (cg >> 5) & 1, (cg >> 14) & 1, (cg >> 23) & 1};
    const uint32_t fmt[8] = {(a >> 22) & 7, (b >> 1) & 7, (b >> 10) & 7, (b >> 19) & 7, (b >> 28) & 7, (cg >> 6) & 7, (cg >> 15) & 7, (cg >> 24) & 7};
    const uint32_t frac[8] = {(a >> 25) & 31, (b >> 4) & 31, (b >> 13) & 31, (b >> 22) & 31, cg & 31, (cg >> 9) & 31, (cg >> 18) & 31, (cg >> 27) & 31};
    float uv[2] = {0, 0};
    for (uint32_t i = 0; i < 8; i++) {
        const uint32_t m = (vcd_hi >> (2 * i)) & 3, n = cnt[i] ? 2 : 1;
        if (!m) continue;
        const uint8_t *d = attribute(p, m, 4 + i, comp_bytes(fmt[i]) * n);
        if (d && i == texwant) for (uint32_t k = 0; k < n; k++) uv[k] = component(d + k * comp_bytes(fmt[i]), fmt[i], frac[i]);
    }
    float e[3];
    for (int r = 0; r < 3; r++) {
        const uint32_t at = (mtx * 4 + r * 4) & 0xFF;
        e[r] = xff(at) * pos[0] + xff(at + 1) * pos[1] + xff(at + 2) * pos[2] + xff(at + 3);
    }
    const bool ortho = xf[0x1026] & 1;
    const float cx = xff(0x1020) * e[0] + (ortho ? xff(0x1021) : xff(0x1021) * e[2]);
    const float cy = xff(0x1022) * e[1] + (ortho ? xff(0x1023) : xff(0x1023) * e[2]);
    const float cz = xff(0x1024) * e[2] + xff(0x1025);
    const float w = ortho ? 1.0f : -e[2];
    Vtx v{};
    v.ok = w > 1e-5f;
    if (!v.ok) return v;
    v.iw = 1.0f / w;
    v.x = cx * v.iw * xff(0x101A) + xff(0x101D) - 342.0f;
    v.y = cy * v.iw * xff(0x101B) + xff(0x101E) - 342.0f;
    v.z = cz * v.iw + 1.0f;
    v.u = uv[0]; v.v = uv[1];
    for (int i = 0; i < 4; i++) v.c[i] = float((col >> (8 * i)) & 255);
    return v;
}

// ---------------- rasterisasi ----------------
float factor(uint32_t f, const float *src, const float *dst, int i) {
    switch (f) {
    case 0: return 0;
    case 1: return 1;
    case 2: return (src[i]) / 255.f;       // dipakai untuk dst: warna sumber
    case 3: return 1 - src[i] / 255.f;
    case 4: return src[3] / 255.f;
    case 5: return 1 - src[3] / 255.f;
    case 6: return dst[3] / 255.f;
    default: return 1 - dst[3] / 255.f;
    }
}
int wrap(float t, int size, uint32_t mode) {
    int i = int(floorf(t * size));
    if (mode == 1) { i %= size; return i < 0 ? i + size : i; }
    if (mode == 2) { i %= 2 * size; if (i < 0) i += 2 * size; return i < size ? i : 2 * size - 1 - i; }
    return i < 0 ? 0 : i >= size ? size - 1 : i;
}
void triangle(const Vtx &a, const Vtx &b, const Vtx &c, const Texture *tex, uint32_t wraps) {
    if (!a.ok || !b.ok || !c.ok) return;
    const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!(fabsf(area) > 1e-6f) || !isfinite(area)) return;
    const float lx = fminf(a.x, fminf(b.x, c.x)), hx = fmaxf(a.x, fmaxf(b.x, c.x));
    const float ly = fminf(a.y, fminf(b.y, c.y)), hy = fmaxf(a.y, fmaxf(b.y, c.y));
    if (hx < 0 || hy < 0 || lx >= GX_WIDTH || ly >= GX_HEIGHT) return;
    const int x0 = int(fmaxf(lx, 0)), x1 = int(fminf(hx + 1, GX_WIDTH)), y0 = int(fmaxf(ly, 0)), y1 = int(fminf(hy + 1, GX_HEIGHT));
    const uint32_t zm = bpreg[0x40], bm = bpreg[0x41];
    const bool ztest = zm & 1, zwrite = zm & 16, blend = bm & 1;
    const uint32_t zfunc = (zm >> 1) & 7, dstf = (bm >> 5) & 7, srcf = (bm >> 8) & 7;
    const float ia = 1.0f / area;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) * ia;
            const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) * ia;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            const int at = y * GX_WIDTH + x;
            const float z = w0 * a.z + w1 * b.z + w2 * c.z;
            if (ztest) {
                const float old = zbuf[at];
                const bool pass = zfunc == 1 ? z < old : zfunc == 2 ? z == old : zfunc == 3 ? z <= old : zfunc == 4 ? z > old
                                : zfunc == 5 ? z != old : zfunc == 6 ? z >= old : zfunc == 7;
                if (!pass) continue;
            }
            const float q0 = w0 * a.iw, q1 = w1 * b.iw, q2 = w2 * c.iw, iq = 1.0f / (q0 + q1 + q2);
            float src[4];
            for (int i = 0; i < 4; i++) src[i] = (q0 * a.c[i] + q1 * b.c[i] + q2 * c.c[i]) * iq;
            if (tex) {
                const int tx = wrap((q0 * a.u + q1 * b.u + q2 * c.u) * iq, tex->w, wraps & 3);
                const int ty = wrap((q0 * a.v + q1 * b.v + q2 * c.v) * iq, tex->h, (wraps >> 2) & 3);
                const uint32_t t = tex->px[size_t(ty) * tex->w + tx];
                for (int i = 0; i < 4; i++) src[i] *= ((t >> (8 * i)) & 255) / 255.0f;
            }
            if (blend) {
                if (src[3] < 1.0f && srcf == 4 && dstf == 5) continue;
                float dst[4];
                for (int i = 0; i < 4; i++) dst[i] = float((efb[at] >> (8 * i)) & 255);
                float out[4];
                for (int i = 0; i < 4; i++) {
                    const float fs = srcf == 2 ? dst[i] / 255.f : srcf == 3 ? 1 - dst[i] / 255.f : factor(srcf, src, dst, i);
                    out[i] = fminf(src[i] * fs + dst[i] * factor(dstf, src, dst, i), 255.f);
                }
                efb[at] = rgba(uint32_t(out[0]), uint32_t(out[1]), uint32_t(out[2]), uint32_t(out[3]));
            } else
                efb[at] = rgba(uint32_t(src[0]), uint32_t(src[1]), uint32_t(src[2]), uint32_t(src[3]));
            if (ztest && zwrite) zbuf[at] = z;
        }
    }
}

void draw(uint8_t op, const uint8_t *data, uint32_t count, uint32_t size) {
    const uint32_t kind = op & 0xF8;
    if (kind >= 0xA8 || count < 3 || !size) return;   // garis/titik belum digambar
    const bool textured = (bpreg[0x00] & 15) && (bpreg[0x28] & 0x40);
    const uint32_t map = bpreg[0x28] & 7, coord = (bpreg[0x28] >> 3) & 7;
    const Texture *tex = textured ? texture(map) : nullptr;
    const uint32_t wraps = bpreg[0x80 + (map & 3) + (map & 4 ? 0x20 : 0)];
    static std::vector<Vtx> v;
    v.clear();
    for (uint32_t i = 0; i < count; i++) v.push_back(vertex(data + size_t(i) * size, op & 7, coord));
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c) { triangle(v[a], v[b], v[c], tex, wraps); };
    if (kind == 0x80) for (uint32_t i = 0; i + 3 < count; i += 4) { tri(i, i + 1, i + 2); tri(i, i + 2, i + 3); }
    else if (kind == 0x90) for (uint32_t i = 0; i + 2 < count; i += 3) tri(i, i + 1, i + 2);
    else if (kind == 0x98) for (uint32_t i = 0; i + 2 < count; i++) tri(i, i + 1, i + 2);
    else if (kind == 0xA0) for (uint32_t i = 1; i + 1 < count; i++) tri(0, i, i + 1);
}

void clear_efb() {
    const uint32_t c = rgba(clear_ar & 255, (clear_gb >> 8) & 255, clear_gb & 255, (clear_ar >> 8) & 255);
    std::fill(efb, efb + GX_WIDTH * GX_HEIGHT, c);
    std::fill(zbuf, zbuf + GX_WIDTH * GX_HEIGHT, 1.0f);
}
void present(uint32_t copy) {
    const uint32_t br = bpreg[0x4A];
    pthread_mutex_lock(&front_lock);
    front_w = std::min<int>((br & 0x3FF) + 1, GX_WIDTH);
    front_h = std::min<int>(((br >> 10) & 0x3FF) + 1, GX_HEIGHT);
    if (front_w < 16 || front_h < 16) { front_w = 640; front_h = 480; }
    memcpy(front, efb, sizeof front);
    front_no++;
    pthread_mutex_unlock(&front_lock);
    if (copy & (1u << 11)) clear_efb();
    textures.clear();
}
void draw_reset() {
    memset(xf, 0, sizeof xf); memset(bpreg, 0, sizeof bpreg); bp_mask = 0xFFFFFF; matidx = 0;
    memset(arr_base, 0, sizeof arr_base); memset(arr_stride, 0, sizeof arr_stride);
    textures.clear(); front_no = 0; clear_efb();
}
