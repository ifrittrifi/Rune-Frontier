// Simulasi boot di PC (x86-64), tanpa layar: pengganti runtime/main.cpp milik Switch.
// Pakai: sim <main.dol> [detik]. Hasil ke stdout.
#include "host.h"
#include <execinfo.h>
#include <initializer_list>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern "C" void host_log(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    putchar('\n'); fflush(stdout);
}

static void stack_dump(const char *why) {
    void *f[24];
    int n = backtrace(f, 24);
    host_log("----- %s: tumpukan panggilan", why);
    backtrace_symbols_fd(f, n, STDOUT_FILENO);
}

extern "C" void host_guest_halt(void) { stack_dump("berhenti"); fflush(stdout); _exit(0); }

static volatile sig_atomic_t g_done;
extern pthread_t g_fiberRunning;
static void on_crash(int sig) {
    host_log("[crash] sinyal %d", sig);
    stack_dump("crash");
    guest_status();
    _exit(0);
}
static void on_sample(int) { stack_dump("posisi sekarang"); guest_status(); }

static void *guest_thread(void *) {
    static char alt[1 << 17];
    stack_t ss{}; ss.ss_sp = alt; ss.ss_size = sizeof alt; sigaltstack(&ss, nullptr);
    guest_run();
    g_done = 1;
    return nullptr;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "pakai: sim <main.dol> [detik] [fst.bin folder_game]\n"); return 2; }
    int seconds = argc > 2 ? atoi(argv[2]) : 60;
    void *warm[1]; backtrace(warm, 1);   // muat libgcc sebelum dipakai di signal handler
    struct sigaction sa{};
    sa.sa_handler = on_crash; sa.sa_flags = SA_ONSTACK;
    for (int s : {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT}) sigaction(s, &sa, nullptr);
    sa.sa_handler = on_sample; sa.sa_flags = SA_ONSTACK | SA_RESTART;
    sigaction(SIGUSR1, &sa, nullptr);
    gx_reset();
    if (guest_load_dol(argv[1]) != 0) return 1;
    if (argc > 4) guest_load_fst(argv[3], argv[4]);
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 256u << 20);
    pthread_t t;
    if (pthread_create(&t, &at, guest_thread, nullptr)) { perror("thread"); return 1; }
    for (int i = 1; i <= seconds && !g_done; i++) {
        sleep(1);
        if (i % 10 == 0 && !g_done) { pthread_kill(g_fiberRunning ? g_fiberRunning : t, SIGUSR1); usleep(200000); }
    }
    static uint32_t px[GX_WIDTH * GX_HEIGHT];
    int w = 0, h = 0;
    uint64_t seen = 0;
    if (gx_get_frame(px, &w, &h, &seen)) {
        long lit = 0;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) lit += (px[y * GX_WIDTH + x] & 0xFFFFFF) != 0;
        host_log("[gx] frame terakhir %dx%d, piksel tidak hitam %.1f%%", w, h, 100.0 * lit / (w * h));
    }
    guest_status();
    host_log(g_done ? "SIMULASI: kode game selesai/kembali" : "SIMULASI: batas waktu %d detik, game masih berjalan", seconds);
    fflush(stdout);
    _exit(0);
}
