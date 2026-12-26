// Penggabung warna TEV disederhanakan menjadi satu rumus per kanal: hasil = k0 + k1*T + k2*R + k3*T*R
// (T = texel tekstur, R = warna vertex). Cukup untuk tata letak 2D game (nw4r::lyt memakai register warna
// untuk mewarnai tekstur abu-abu dan mengatur transparansi). Rumus di luar bentuk itu: kembali ke T*R.
#pragma once
#include <stdint.h>

struct TevRumus { float k[4][4]; };   // k[suku][kanal RGBA]

struct TevMasukan {
    uint32_t tahap;                    // jumlah tahap
    const uint32_t *bp;                // register BP
    const uint32_t (*reg)[2];          // register E0..E7: [0] warna, [1] konstanta
    int peta;                          // tekstur yang dipakai gambar ini, -1 = tidak ada
    bool alfa_dari_abu;                // tekstur I4/I8: TEXA sama dengan TEXC
};

namespace tev_detail {
struct P { float c[4]; };              // koefisien [1, T, R, TR]
inline P tetap(float v) { return P{{v, 0, 0, 0}}; }
inline bool kali(const P &a, const P &b, P &o) {   // false = muncul T*T atau R*R
    float h[4] = {0, 0, 0, 0};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            if (a.c[i] == 0 || b.c[j] == 0) continue;
            if (i & j) return false;
            h[i | j] += a.c[i] * b.c[j];
        }
    for (int i = 0; i < 4; i++) o.c[i] = h[i];
    return true;
}
inline float s11(uint32_t v) { return float(int32_t(v << 21) >> 21) / 255.0f; }
// register warna/konstanta (0..3), kanal 0..3 = RGBA
inline float warna_reg(const uint32_t (*reg)[2], int i, int kanal, bool konstanta) {
    const uint32_t ra = reg[2 * i][konstanta], bg = reg[2 * i + 1][konstanta];
    const uint32_t v = kanal == 0 ? ra : kanal == 3 ? ra >> 12 : kanal == 2 ? bg : bg >> 12;
    return konstanta ? float(v & 255) / 255.0f : s11(v & 0x7FF);
}
inline float konstanta(const uint32_t (*reg)[2], uint32_t sel, int kanal) {
    if (sel < 8) return float(8 - sel) / 8.0f;
    if (sel >= 12 && sel < 16) return warna_reg(reg, sel - 12, kanal, true);
    if (sel >= 16 && sel < 32) return warna_reg(reg, sel & 3, (sel - 16) / 4, true);
    return 1.0f;
}
}  // namespace tev_detail

inline bool tev_hitung(const TevMasukan &m, TevRumus &o) {
    using namespace tev_detail;
    P reg[4][4];   // [PREV, C0, C1, C2][RGBA]
    for (int r = 0; r < 4; r++)
        for (int k = 0; k < 4; k++) reg[r][k] = tetap(warna_reg(m.reg, r, k, false));
    int tujuan_warna = 0, tujuan_alfa = 0;
    for (uint32_t s = 0; s < m.tahap; s++) {
        const uint32_t urut = (m.bp[0x28 + s / 2] >> ((s & 1) * 12)) & 0xFFF;
        const uint32_t ksel = m.bp[0xF6 + s / 2] >> ((s & 1) * 10);
        const bool ada_tex = (urut & 0x40) && m.peta >= 0, peta_lain = ada_tex && int(urut & 7) != m.peta;
        const bool ada_ras = ((urut >> 7) & 7) != 7;
        const uint32_t cenv = m.bp[0xC0 + 2 * s], aenv = m.bp[0xC1 + 2 * s];
        const P t = P{{0, 1, 0, 0}}, r = P{{0, 0, 1, 0}};
        // alfa dari tekstur kedua sudah digabung ke tekstur utama (alpha_mask): lewati pengaliannya
        const bool topeng = peta_lain && ((aenv >> 13) & 7) == 7 && ((aenv >> 10) & 7) == 0 &&
                            ((aenv >> 7) & 7) == 4 && ((aenv >> 4) & 7) == 7;
        P hasil[4];
        for (int k = 0; k < 4; k++) {
            const uint32_t env = k < 3 ? cenv : aenv;
            if (k == 3 && topeng) { hasil[3] = reg[0][3]; continue; }
            if (((env >> 16) & 3) == 3) return false;   // mode pembanding
            auto ambil = [&](uint32_t n, P &v) -> bool {
                if (k < 3) {
                    if (n < 8) v = reg[n / 2][(n & 1) ? 3 : k];
                    else if (n == 8 || n == 9) {
                        if (peta_lain || (n == 9 && !m.alfa_dari_abu)) return false;
                        v = ada_tex ? t : tetap(1);
                    } else if (n == 10) v = ada_ras ? r : tetap(0);
                    else if (n == 11) return false;      // RASA dipakai sebagai warna
                    else if (n == 12) v = tetap(1);
                    else if (n == 13) v = tetap(0.5f);
                    else if (n == 14) v = tetap(konstanta(m.reg, (ksel >> 4) & 31, k));
                    else v = tetap(0);
                } else {
                    if (n < 4) v = reg[n][3];
                    else if (n == 4) { if (peta_lain) return false; v = ada_tex ? t : tetap(1); }
                    else if (n == 5) v = ada_ras ? r : tetap(0);
                    else if (n == 6) v = tetap(konstanta(m.reg, (ksel >> 9) & 31, 3));
                    else v = tetap(0);
                }
                return true;
            };
            P a, b, c, d, ac, bc;
            const int geser = k < 3 ? 0 : 4, lebar = k < 3 ? 4 : 3, topeng_bit = k < 3 ? 15 : 7;
            if (!ambil((env >> (geser + 3 * lebar)) & topeng_bit, a) || !ambil((env >> (geser + 2 * lebar)) & topeng_bit, b) ||
                !ambil((env >> (geser + lebar)) & topeng_bit, c) || !ambil((env >> geser) & topeng_bit, d)) return false;
            if (!kali(a, c, ac) || !kali(b, c, bc)) return false;
            const float tanda = (env >> 18) & 1 ? -1.0f : 1.0f;
            const uint32_t bias = (env >> 16) & 3, skala = (env >> 20) & 3;
            const float kali_skala = skala == 1 ? 2.0f : skala == 2 ? 4.0f : skala == 3 ? 0.5f : 1.0f;
            for (int i = 0; i < 4; i++) hasil[k].c[i] = d.c[i] + tanda * (a.c[i] - ac.c[i] + bc.c[i]);
            hasil[k].c[0] += bias == 1 ? 0.5f : bias == 2 ? -0.5f : 0.0f;
            for (int i = 0; i < 4; i++) hasil[k].c[i] *= kali_skala;
        }
        tujuan_warna = (cenv >> 22) & 3;
        tujuan_alfa = (aenv >> 22) & 3;
        for (int k = 0; k < 3; k++) reg[tujuan_warna][k] = hasil[k];
        reg[tujuan_alfa][3] = hasil[3];
    }
    for (int k = 0; k < 4; k++) {
        const P &p = reg[k < 3 ? tujuan_warna : tujuan_alfa][k];
        for (int i = 0; i < 4; i++) o.k[i][k] = p.c[i];
    }
    return true;
}
inline TevRumus tev_kali_biasa() { return TevRumus{{{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {1, 1, 1, 1}}}; }
