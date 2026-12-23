// Sisi Switch: log ke SD, thread guest, dan tampilan status lewat MesaBO2.
// Layar: biru = guest berjalan tanpa frame, merah = guest berhenti, selain itu gambar game.
// Tekan + untuk keluar. Log: sdmc:/switch/Rune-Frontier/Rune-Frontier.log
#include "host.h"
#include "gpu.h"
#include <mesabo2/mesabo2.h>
#include <switch.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static_assert(MESABO2_FRAMES_IN_FLIGHT <= GPU_SLOTS, "slot kurang");

static FILE *g_log;
static Mutex g_logLock;
static volatile int g_halted;

extern "C" void host_log(const char *fmt, ...) {
    mutexLock(&g_logLock);
    if (g_log) {
        va_list ap; va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
        fputc('\n', g_log); fflush(g_log);
    }
    mutexUnlock(&g_logLock);
}
extern "C" void host_guest_halt(void) { g_halted = 1; for (;;) svcSleepThread(1000000000ull); }

extern "C" {
alignas(16) u8 __nx_exception_stack[0x4000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);
void __libnx_exception_handler(ThreadExceptionDump *d) {
    host_log("[crash] tipe=0x%X pc=0x%lX lr=0x%lX far=0x%lX basis=%p", d->error_desc, d->pc.x, d->lr.x, d->far.x, (void *)&host_log);
    guest_status();
    svcExitProcess();
}
}

// inti 1: tidak berebut dengan thread utama (inti 0) yang menampilkan layar
static void guest_thread(void *) { guest_run(); g_halted = 1; }

int main(int, char **) {
    g_log = fopen("sdmc:/switch/Rune-Frontier/Rune-Frontier.log", "w");
    host_log("Rune Frontier: uji boot");
    MesaBo2Config cfg{};
    cfg.app_name = "Rune Factory Frontier";
    cfg.width = 1280; cfg.height = 720;
    cfg.fps_counter = 1;
    MesaBo2Context vk{};
    int err = mesabo2_init(&cfg, &vk);
    host_log("mesabo2_init=%d gpu=%s", err, err ? "-" : vk.gpu_name);

    const bool gpu = !err && gpu_init({vk.instance, vk.physical_device, vk.device, vk.gipa, vk.gdpa});
    host_log("renderer_gpu=%d format=%d", gpu, err ? 0 : (int)vk.format);
    GxFrame frame;
    uint64_t shown = 0;

    PadState pad;
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);

    Thread t;
    int started = 0;
    gx_reset();
    if (guest_load_dol("sdmc:/switch/Rune-Frontier/game/sys/main.dol") == 0) {
        guest_load_fst("sdmc:/switch/Rune-Frontier/game/sys/fst.bin", "sdmc:/switch/Rune-Frontier/game/files");
        Result rc = threadCreate(&t, guest_thread, NULL, NULL, 8 << 20, 0x2C, 1);
        if (R_SUCCEEDED(rc) && R_SUCCEEDED(threadStart(&t))) started = 1;
        else host_log("thread guest gagal: 0x%X", rc);
    }
    if (!started) g_halted = 1;

    u64 tick = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        if (++tick % 300 == 0 && tick <= 36000) {
            guest_status();
            host_log("[layar] putaran=%llu frame_game_ditampilkan=%llu", (unsigned long long)tick, (unsigned long long)shown);
        }
        if (err) { svcSleepThread(16000000); continue; }
        MesaBo2Frame f;
        if (mesabo2_begin_frame(&vk, &f) != 0) continue;
        if (g_halted) mesabo2_clear(&vk, &f, 0.5f, 0.0f, 0.0f, 1.0f);
        else {
            // CPU sudah menyiapkan daftar segitiga; di sini hanya direkam, pikselnya dikerjakan GPU
            const bool fresh = gx_take_frame(frame);
            const uint64_t t0 = host_us();
            if (!gpu_record(f.cmd, f.frame_slot, f.image, vk.extent, fresh ? &frame : nullptr))
                mesabo2_clear(&vk, &f, 0.0f, 0.0f, 0.4f, 1.0f);
            g_perf[PERF_SHOW] += host_us() - t0;
            shown += fresh;
        }
        mesabo2_end_frame(&vk, &f);
    }
    guest_status();
    if (g_log) fclose(g_log);
    svcExitProcess();   // thread guest tidak bisa dihentikan dengan aman
}
