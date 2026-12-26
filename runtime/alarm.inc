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
    { auto g = [&](uint32_t a) { return guest_ptr(a, 4) ? rd(a) : 0u; };
      static uint32_t last[6];
      const uint32_t now[6] = {g(0x805709E4u), g(0x80578640u - 31840), g(0x80578640u - 29264), g(0x803D115Cu), g(0x80571278u), g(0x803AF118u)};
      if (std::memcmp(now, last, sizeof now)) { std::memcpy(last, now, sizeof now); static int m; if (m++ < 80) host_log("[nt] layar=%u mode=%u ptr=0x%X kunci=%u save=%u perintah=%u", now[0], now[1], now[2], now[3], now[4], now[5]); } }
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
