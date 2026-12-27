// Simulasi boot di PC (x86-64), tanpa layar: pengganti runtime/main.cpp milik Switch.
// Pakai: sim <main.dol> [detik]. Hasil ke stdout.
#include "host.h"
#include "gx_frame.h"
#include <execinfo.h>
#include <initializer_list>
#include <set>
#include <time.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static uint64_t g_audioIn, g_audioStart;
// keluaran suara mentah (32 kHz stereo) ke SIM_SUARA
extern "C" void host_audio(const int16_t *lr, int frames) {
    static FILE *f = getenv("SIM_SUARA") ? fopen(getenv("SIM_SUARA"), "wb") : nullptr;
    if (f) { fwrite(lr, 4, frames, f); fflush(f); }
    if (!g_audioStart) g_audioStart = host_us();
    g_audioIn += frames;
}

// pemutar tiruan: menghabiskan 32000 sampel per detik sejak sampel pertama
extern "C" int host_audio_level(void) {
    if (!g_audioStart) return 0;
    const int64_t left = (int64_t)g_audioIn - (int64_t)((host_us() - g_audioStart) * 32 / 1000);
    if (left < 0) { g_audioStart = host_us(); g_audioIn = 0; return 0; }
    return (int)left;
}

static int now_s() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int)t.tv_sec; }
static int g_start;
// SIM_TEKAN="detik:tombol,..." (tombol = bit Classic Controller, hex) ditekan selama ~1 detik
extern "C" void host_pad_get(HostPad *out) {
    *out = HostPad{};
    const int t = now_s() - g_start;
    for (const char *p = getenv("SIM_TEKAN"); p && *p;) {
        int at = 0; unsigned b = 0;
        timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        // uji: tekanan arah hanya 150 ms agar kursor bergerak satu langkah
        if (sscanf(p, "%d:%x", &at, &b) == 2 && t == at && (!(b & 0xC003) || ts.tv_nsec < 150000000)) {
            out->buttons |= b & 0xFFFF;
            // bit tambahan untuk stik kiri: kiri, kanan, atas, bawah
            if (b & 0x10000) out->lx = -1;
            if (b & 0x20000) out->lx = 1;
            if (b & 0x40000) out->ly = 1;
            if (b & 0x80000) out->ly = -1;
        }
        p = strchr(p, ',');
        if (p) p++;
    }
}
// rekam frame untuk sim/render.cpp
static void save_frame(const GxFrame &fr, int sec) {
    const char *dir = getenv("SIM_FRAME");
    if (!dir) return;
    char path[512];
    snprintf(path, sizeof path, "%s/f%03d.bin", dir, sec);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    const uint32_t h[6] = {fr.clear, fr.clear_rgba, (uint32_t)fr.w, (uint32_t)fr.h,
                           (uint32_t)fr.vertices.size(), (uint32_t)fr.batches.size()};
    fwrite(h, 1, sizeof h, f);
    fwrite(fr.vertices.data(), sizeof(GxVertex), fr.vertices.size(), f);
    std::set<uint64_t> done;
    for (const auto &b : fr.batches) {
        const GxTexture *t = b.tex.get();
        const uint32_t v[7] = {b.first, b.count, b.state, b.sampler, t != nullptr,
                               t ? (uint32_t)t->w : 0, t ? (uint32_t)t->h : 0};
        fwrite(v, 1, sizeof v, f);
        fwrite(&b.tev, 1, sizeof b.tev, f);
        if (t) {
            fwrite(&t->id, 1, 8, f);
            fwrite(&t->salin, 1, 1, f);
            if (done.insert(t->id).second) fwrite(t->px.data(), 4, t->px.size(), f);
        }
        const GxTexture *s = b.bayang.get();
        const uint64_t sid = s ? s->id : 0;
        const uint32_t sv[3] = {s ? (uint32_t)s->w : 0, s ? (uint32_t)s->h : 0, s ? (uint32_t)s->salin : 0};
        fwrite(&sid, 1, 8, f); fwrite(sv, 1, sizeof sv, f);
    }
    const uint32_t ns = (uint32_t)fr.salinan.size();
    fwrite(&ns, 1, 4, f);
    for (const auto &c : fr.salinan) {
        const uint64_t id = c.tujuan ? c.tujuan->id : 0;
        const uint32_t v[9] = {c.batch, c.x, c.y, c.w, c.h, c.hapus, c.rgba,
                               c.tujuan ? (uint32_t)c.tujuan->w : 0, c.tujuan ? (uint32_t)c.tujuan->h : 0};
        const uint8_t mode = c.tujuan ? c.tujuan->salin : 0;
        fwrite(v, 1, sizeof v, f); fwrite(&c.z, 1, 4, f); fwrite(&id, 1, 8, f); fwrite(&mode, 1, 1, f);
    }
    fclose(f);
}
static volatile sig_atomic_t g_done;
extern "C" int __llvm_profile_write_file(void) __attribute__((weak));   // ada hanya saat merekam profil PGO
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
    g_start = now_s();
    pthread_t t;
    if (pthread_create(&t, &at, guest_thread, nullptr)) { perror("thread"); return 1; }
    for (int i = 1; i <= seconds && !g_done; i++) {
        sleep(1);
        if (i % 4 == 0) { GxFrame shot; if (gx_take_frame(shot)) save_frame(shot, i); }
        if (i % 10 == 0 && !g_done) { pthread_kill(g_fiberRunning ? g_fiberRunning : t, SIGUSR1); usleep(200000); }
    }
    GxFrame fr;
    if (gx_take_frame(fr)) host_log("[gx] frame terakhir %dx%d, vertex=%zu batch=%zu", fr.w, fr.h, fr.vertices.size(), fr.batches.size());
    guest_status();
    host_log(g_done ? "SIMULASI: kode game selesai/kembali" : "SIMULASI: batas waktu %d detik, game masih berjalan", seconds);
    fflush(stdout);
    if (__llvm_profile_write_file) __llvm_profile_write_file();
    _exit(0);
}
