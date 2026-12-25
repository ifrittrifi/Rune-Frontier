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
    for (int n = 0; n < 8; n++) {
        const uint32_t a = rd(head);
        if (!a || !waktu) return;
        { static uint32_t last; if (a != last) { last = a; static int m; if (m++ < 30) host_log("[nt] kepala alarm 0x%08X handler 0x%08X periode=%u", a, rd(a), rd(a + 28)); } }
        const CpuContext saved = *c;
        waktu->rawCpuInvoker(c);
        const int64_t now = static_cast<int64_t>(static_cast<uint64_t>(c->gpr[3]) << 32 | c->gpr[4]);
        *c = saved;
        if (static_cast<int64_t>(static_cast<uint64_t>(rd(a + 8)) << 32 | rd(a + 12)) > now) return;
        const uint32_t next = rd(a + 20), handler = rd(a);
        wr(head, next);
        if (next) wr(next + 16, 0);
        else wr(tail, 0);
        wr(a, 0);
        if ((rd(a + 24) | rd(a + 28)) && sisip) {   // berkala: dijadwalkan lagi
            c->gpr[3] = a;
            c->gpr[5] = c->gpr[6] = 0;
            c->gpr[7] = handler;
            sisip->rawCpuInvoker(c);
            *c = saved;
        }
        { static int m; if (m++ < 30) host_log("[nt] alarm 0x%08X handler 0x%08X", a, handler); }
        ios_reply(c, handler, a, rd(0x800000D4u));   // handler(alarm, konteks)
    }
}
