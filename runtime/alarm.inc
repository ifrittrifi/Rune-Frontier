// Alarm OS (OSSetAlarm, OSSleepTicks). Di Wii dibunyikan interupsi dekrementer, yang di sini tidak ada:
// antrean alarm milik SDK diperiksa saat game menganggur. Tanpa ini thread yang tidur sebentar tidak pernah
// bangun, antara lain thread penyimpan dan pemuat save. Disertakan dari guest.cpp.
// Susunan OSAlarm: +0 handler, +8 waktu bunyi, +16 sebelumnya, +20 berikutnya, +24 periode.
static void alarm_tick(CpuContext *c) {
    const uint32_t head = 0x80578640u - 29104, tail = head + 4;
    auto rd = [](uint32_t a) { return MemoryInline::Read32Slow(a); };
    auto wr = [](uint32_t a, uint32_t v) { MemoryInline::Write32Slow(a, v); };
    const TranslatedFunctionInfo *waktu = TranslatedFunctionRegistry::FindByAddressPtr(0x802302BCu);   // OSGetTime
    const TranslatedFunctionInfo *sisip = TranslatedFunctionRegistry::FindByAddressPtr(0x8022672Cu);   // InsertAlarm
    { static uint64_t last = ~0ull; const uint64_t now = static_cast<uint64_t>(rd(0x803AF118u)) << 32 | rd(0x803AF11Cu); if (now != last) { last = now; host_log("[nt] perintah=%u bendera=0x%X", static_cast<unsigned>(now >> 32), static_cast<unsigned>(now)); } }
    for (int n = 0; n < 8; n++) {
        if (!rd(head) || !waktu) return;
        const CpuContext saved = *c;
        waktu->rawCpuInvoker(c);
        const int64_t now = static_cast<int64_t>(static_cast<uint64_t>(c->gpr[3]) << 32 | c->gpr[4]);
        *c = saved;
        // Hanya alarm tidur (OSSleepTicks) dan milik kode game yang dibunyikan. Alarm driver SDK (mis. batas
        // waktu drive disc di 802354D8) dibiarkan: perangkatnya tidak ditiru, membunyikannya membuat boot macet.
        uint32_t a = rd(head);
        while (a) {
            if (static_cast<int64_t>(static_cast<uint64_t>(rd(a + 8)) << 32 | rd(a + 12)) > now) return;   // antrean terurut
            const uint32_t h = rd(a);
            if (h == 0x802301C4u || h < 0x80220000u) break;
            a = rd(a + 20);
        }
        if (!a) return;
        const uint32_t prev = rd(a + 16), next = rd(a + 20), handler = rd(a);
        if (prev) wr(prev + 20, next);
        else wr(head, next);
        if (next) wr(next + 16, prev);
        else wr(tail, prev);
        wr(a, 0);
        if ((rd(a + 24) | rd(a + 28)) && sisip) {   // berkala: dijadwalkan lagi
            c->gpr[3] = a;
            c->gpr[5] = c->gpr[6] = 0;
            c->gpr[7] = handler;
            sisip->rawCpuInvoker(c);
            *c = saved;
        }
        ios_reply(c, handler, a, rd(0x800000D4u));   // handler(alarm, konteks)
    }
}

// sementara (uji): panggil fungsi simpan lalu muat milik game, seperti layar buku harian
static uint32_t uji_panggil(CpuContext *c, uint32_t fn, uint32_t a, uint32_t b) {
    const CpuContext saved = *c;
    c->gpr[3] = a; c->gpr[4] = b;
    TranslatedFunctionRegistry::FindByAddressPtr(fn)->rawCpuInvoker(c);
    const uint32_t r = c->gpr[3];
    *c = saved;
    return r;
}
static void uji_daftar(const std::string &d) {
    DIR *h = ::opendir(d.c_str());
    if (!h) return;
    while (const dirent *e = ::readdir(h)) {
        if (e->d_name[0] == '.') continue;
        const std::string p = d + "/" + e->d_name;
        struct stat st;
        if (::stat(p.c_str(), &st)) continue;
        if (S_ISDIR(st.st_mode)) uji_daftar(p);
        else host_log("[nt] berkas %s = %ld byte", p.c_str() + g_nandRoot.size(), static_cast<long>(st.st_size));
    }
    ::closedir(h);
}
static void uji_save(CpuContext *c, uint64_t retrace) {
    static int tahap, n; static uint64_t last; static bool di_dalam;
    if (di_dalam || retrace < 4500 || retrace == last || tahap > 2) return;
    struct Jaga { bool &f; Jaga(bool &x) : f(x) { f = true; } ~Jaga() { f = false; } } jaga(di_dalam);
    last = retrace;
    const uint32_t a = 0x93FF0000u, b = 0x93FF0010u;
    if (!n) { MemoryInline::Write32Slow(a, 0xEEEEEEEEu); MemoryInline::Write32Slow(b, 0xEEEEEEEEu); host_log("[nt] MULAI %s", (tahap == 1 ? "simpan" : "muat")); }
    const uint32_t r = uji_panggil(c, tahap == 1 ? 0x8011A740u : 0x8011A668u, a, b);
    if ((r & 0xFF) || ++n > 900) {
        host_log("[nt] SELESAI %s hasil=%u a=0x%X b=0x%X panggilan=%d bendera=0x%X", (tahap == 1 ? "simpan" : "muat"), r & 0xFF,
                 MemoryInline::Read32Slow(a), MemoryInline::Read32Slow(b), n, MemoryInline::Read32Slow(0x803AF11Cu));
        uji_daftar(g_nandRoot);
        tahap++; n = 0;
    }
}
