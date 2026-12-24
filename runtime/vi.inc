// Sinyal layar (retrace 60 Hz). Tidak ada interupsi, jadi disuntikkan saat penjadwal game menganggur:
// loop idle di SelectThread hanya membaca RunQueueBits berulang-ulang (terdeteksi di memory.cpp).
// Disertakan dari guest.cpp.
#include <unistd.h>

// keadaan pengelola adegan game (variabel relatif r13), untuk mencari apa yang ditunggu
static void scene_report() {
    auto rd = [](uint32_t a) -> uint32_t { return guest_ptr(a, 4) ? MemoryInline::Read32Slow(a) : 0; };
    const uint32_t obj = rd(0x8057110Cu), vt = obj ? rd(obj) : 0;
    host_log("[adegan] nomor=%u objek=0x%08X vtabel=0x%08X siap=%u gerbang_dvd=%u gerbang=%u", rd(0x805706E0u), obj, vt,
             rd(0x80571110u), rd(0x80570FC4u), rd(0x80571270u));
    if (!obj) return;
    host_log("[adegan] metode %08X %08X %08X %08X %08X %08X", rd(vt + 8), rd(vt + 12), rd(vt + 16), rd(vt + 20), rd(vt + 24), rd(vt + 28));
    for (uint32_t at = 0; at < 0x60; at += 0x20)
        host_log("[adegan] +%02X: %08X %08X %08X %08X %08X %08X %08X %08X", at, rd(obj + at), rd(obj + at + 4), rd(obj + at + 8),
                 rd(obj + at + 12), rd(obj + at + 16), rd(obj + at + 20), rd(obj + at + 24), rd(obj + at + 28));
}

extern "C" void guest_idle_tick(void) {
    static bool busy;
    static int ticks;
    if (busy) return;
    busy = true;
    CpuContext *c = &g_cpu;
    static uint64_t next;
    // antar callback disc dulu; bila jadwal retrace belum tiba, tidak perlu menunggu
    int delivered = 0;
    while (delivered < 8 && dvd_deliver(c)) delivered++;
    if (delivered && host_us() < next) { busy = false; return; }
    const uint32_t sda = 0x80578640u;
    uint64_t now = host_us();
    // Tidak ada interupsi, jadi retrace yang jatuh tempo saat game sibuk menghitung baru bisa diantar di
    // sini. Utang retrace disimpan (maksimal 4): tanpa ini tiap frame berat masih menunggu satu retrace
    // penuh lagi (15 fps tepat padahal hitungannya ~50 ms) dan jam game berjalan setengah kecepatan.
    static int ax_budget = 4;   // frame suara yang boleh mendahului retrace yang sudah terlambat
    const bool need_audio = ax_ready() && host_audio_level() < 3200;
    if (!next) next = now;
    if (now < next) {
        // suara mengikuti pemutarnya: frame AX dibuat selama cadangan belum 100 ms. Satu panggilan
        // hanya satu frame, agar thread suara yang dibangunkan sempat bekerja sebelum frame berikutnya
        if (need_audio) { ax_frame(c); busy = false; return; }
        const uint64_t until = std::min<uint64_t>(next, now + 2000);
        usleep(until - now);
        g_perf[PERF_WAIT] += until - now;
        if (until != next) { busy = false; return; }
    } else {
        if (need_audio && ax_budget > 0) { ax_budget--; ax_frame(c); busy = false; return; }
        if (now > next + 4 * 16667) next = now - 4 * 16667;
    }
    ax_budget = 4;
    next += 16667;
    gx_flush();   // jangan sampai sisa frame tertahan di penampung
    const uint32_t count = MemoryInline::Read32Slow(sda - 28404) + 1;
    MemoryInline::Write32Slow(sda - 28404, count);
    g_retrace++;
    // catat tiap pergantian adegan
    static uint32_t scene = 0xFFFFFFFFu;
    if (guest_ptr(0x805706E0u, 4) && MemoryInline::Read32Slow(0x805706E0u) != scene) {
        scene = MemoryInline::Read32Slow(0x805706E0u);
        host_log("[adegan] pindah ke nomor %u pada retrace %llu", scene, (unsigned long long)g_retrace);
    }
    // tiap 5 detik (maksimal 2 menit): di mana tiap thread menunggu, dan apa yang digambar
    if (g_retrace % 300 == 0 && g_retrace <= 7200) {
        thread_report(c->gpr[1]);
        g_dump_draws = 4;
        scene_report();
    }
    ios_reply(c, MemoryInline::Read32Slow(sda - 28448), count, 0);   // callback pre-retrace
    ios_reply(c, MemoryInline::Read32Slow(sda - 28452), count, 0);   // callback post-retrace
    ios_reply(c, 0x802300D0u, sda - 28440, 0);                       // OSWakeupThread(antrean VI)
    if (MemoryInline::Read32Slow(sda - 28976)) ticks = 0;
    else if (++ticks == 600) host_log("[vi] semua thread menunggu sesuatu selain layar");
    busy = false;
}
