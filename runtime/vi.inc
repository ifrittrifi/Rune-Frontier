// Sinyal layar (retrace 60 Hz). Tidak ada interupsi, jadi disuntikkan saat penjadwal game menganggur:
// SelectThread memasang konteks idle (OSSetCurrentContext) lalu menunggu sampai ada thread yang siap.
// Disertakan dari guest.cpp.
#include <unistd.h>
extern "C" void __real_func_80227F20(CpuContext *);   // OSSetCurrentContext

static void vi_idle(CpuContext *c) {
    const uint32_t sda = 0x80578640u;
    for (int n = 0; !MemoryInline::Read32Slow(sda - 28976); n++) {   // RunQueueBits
        usleep(16000);
        const uint32_t count = MemoryInline::Read32Slow(sda - 28404) + 1;
        MemoryInline::Write32Slow(sda - 28404, count);
        g_retrace++;
        ios_reply(c, MemoryInline::Read32Slow(sda - 28448), count, 0);   // callback pre-retrace
        ios_reply(c, MemoryInline::Read32Slow(sda - 28452), count, 0);   // callback post-retrace
        ios_reply(c, 0x802300D0u, sda - 28440, 0);                       // OSWakeupThread(antrean VI)
        if (n == 600) host_log("[vi] semua thread menunggu sesuatu selain layar");
    }
}
extern "C" void __wrap_func_80227F20(CpuContext *c) {
    const bool idle = c->lr == 0x8022F458u;
    __real_func_80227F20(c);
    if (idle) vi_idle(c);
}
