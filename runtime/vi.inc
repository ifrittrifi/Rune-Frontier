// Sinyal layar (retrace 60 Hz). Tidak ada interupsi, jadi disuntikkan saat penjadwal game menganggur:
// loop idle di SelectThread hanya membaca RunQueueBits berulang-ulang (terdeteksi di memory.cpp).
// Disertakan dari guest.cpp.
#include <unistd.h>

extern "C" void guest_idle_tick(void) {
    static bool busy;
    static int ticks;
    if (busy) return;
    busy = true;
    CpuContext *c = &g_cpu;
    const uint32_t sda = 0x80578640u;
    // tunggu sampai jadwal retrace berikutnya (60 Hz), bukan selalu 16 ms penuh
    static uint64_t next;
    const uint64_t now = host_us();
    if (next > now) { usleep(next - now); g_perf[PERF_WAIT] += next - now; next += 16667; }
    else next = now + 16667;
    const uint32_t count = MemoryInline::Read32Slow(sda - 28404) + 1;
    MemoryInline::Write32Slow(sda - 28404, count);
    g_retrace++;
    // tiap 5 detik (maksimal 2 menit): di mana tiap thread menunggu, dan apa yang digambar
    if (g_retrace % 300 == 0 && g_retrace <= 7200) {
        thread_report(c->gpr[1]);
        g_dump_draws = 4;
    }
    ios_reply(c, MemoryInline::Read32Slow(sda - 28448), count, 0);   // callback pre-retrace
    ios_reply(c, MemoryInline::Read32Slow(sda - 28452), count, 0);   // callback post-retrace
    ios_reply(c, 0x802300D0u, sda - 28440, 0);                       // OSWakeupThread(antrean VI)
    if (MemoryInline::Read32Slow(sda - 28976)) ticks = 0;
    else if (++ticks == 600) host_log("[vi] semua thread menunggu sesuatu selain layar");
    busy = false;
}
