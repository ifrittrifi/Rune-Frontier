// Antarmuka C antara kode guest (clang) dan sisi Switch (devkitA64 GCC).
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void host_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
/* Menghentikan thread guest setelah kesalahan fatal; tidak pernah kembali. */
void host_guest_halt(void) __attribute__((noreturn));
const uint8_t *guest_ptr(uint32_t addr, uint32_t len);   /* NULL bila di luar RAM */
int guest_load_dol(const char *path);
int guest_load_fst(const char *fstPath, const char *gameDir);   /* sesudah load_dol */
void guest_run(void);
void guest_idle_tick(void);                               /* retrace saat penjadwal menganggur */
void guest_status(void);                                  /* tulis posisi terakhir ke log */

/* pengukur waktu (mikrodetik, akumulasi): gambar GX, salin ke layar, baca disc, menunggu retrace */
enum { PERF_DRAW, PERF_SHOW, PERF_DISC, PERF_WAIT, PERF_N };
extern uint64_t g_perf[PERF_N];
uint64_t host_us(void);

void gx_write(const uint8_t *data, uint32_t len);         /* byte FIFO, urutan big-endian */
typedef struct {
    uint64_t bytes, draws, vertices, xf_loads, bp_loads, cp_loads, display_lists, frames, errors;
    uint32_t clear_rgba;                                  /* 0xRRGGBBAA dari BP 0x4F/0x50 */
} GxStats;
void gx_get_stats(GxStats *out);
void gx_reset(void);
/* Frame terakhir (RGBA, 640 x maks 528). Kembali 1 bila ada frame baru sejak *seen. */
#define GX_WIDTH 640
#define GX_HEIGHT 528
int gx_get_frame(uint32_t *rgba, int *width, int *height, uint64_t *seen);
#ifdef __cplusplus
}
#endif
