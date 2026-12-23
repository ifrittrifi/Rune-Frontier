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
    usleep(16000);
    const uint32_t count = MemoryInline::Read32Slow(sda - 28404) + 1;
    MemoryInline::Write32Slow(sda - 28404, count);
    g_retrace++;
    ios_reply(c, MemoryInline::Read32Slow(sda - 28448), count, 0);   // callback pre-retrace
    ios_reply(c, MemoryInline::Read32Slow(sda - 28452), count, 0);   // callback post-retrace
    ios_reply(c, 0x802300D0u, sda - 28440, 0);                       // OSWakeupThread(antrean VI)
    if (MemoryInline::Read32Slow(sda - 28976)) ticks = 0;
    else if (++ticks == 600) host_log("[vi] semua thread menunggu sesuatu selain layar");
    busy = false;
}
