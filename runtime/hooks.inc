// SCGetAspectRatio: 1 = 16:9, 0 = 4:3
SKIP(80274FF8, "SCGetAspectRatio", c->gpr[3] = rff_layar_lebar() ? 1 : 0)
TRACE(802261EC, "OSExceptionInit")
TRACE(802270D4, "OSInitAlloc")
TRACE(8022C320, "__OSInterruptInit")
TRACE(8022ED50, "__OSThreadInit")
// perpindahan thread (lihat threads.inc)
extern "C" void __real_func_8022F550(CpuContext *);
SKIP(8022F550, "OSCreateThread", (thread_forget(c->gpr[3]), __real_func_8022F550(c)))
extern "C" void __wrap_func_80227F88(CpuContext *c) { thread_save_context(c); }
extern "C" void __wrap_func_80228008(CpuContext *c) { thread_load_context(c); }
TRACE(8022FFE4, "OSSleepThread")
// catat nama file yang diminta game, lalu jalankan fungsi aslinya
extern "C" void __real_func_802348DC(CpuContext *);
SKIP(802348DC, "DVDOpen", (host_log("[dvd] open \"%s\"", guest_str(c->gpr[3]).c_str()), __real_func_802348DC(c)))
SKIP(80234DB8, "DVDReadAsyncPrio", dvd_read_async(c))
SKIP(80234EA0, "DVDReadPrio", c->gpr[3] = dvd_read(c->gpr[3], c->gpr[4], c->gpr[5], c->gpr[6]))
TRACE(8024DAA8, "GXInit")
extern "C" void __real_func_80251768(CpuContext *);
SKIP(80251768, "GXCopyDisp", (__real_func_80251768(c), gx_flush()))
// belum ada interupsi GPU: dilewati agar tidak menunggu selamanya
TRACE(8023E1C8, "VIWaitForRetrace")   // tidur sampai retrace (vi.inc)
SKIP(80250534, "GXDrawDone", gx_draw_done())
// DSP belum ada: inisialisasi chip suara menunggu register yang tidak pernah berubah
SKIP(80227464, "__OSInitAudioSystem", (void)0)
// IOS
SKIP(8026F5F8, "IOS_Open", c->gpr[3] = ios_open_path(c->gpr[3]))
SKIP(8026F4E0, "IOS_OpenAsync", ios_open_async(c))
SKIP(8026F7D8, "IOS_Close", ios_close(c, false))
SKIP(8026F718, "IOS_CloseAsync", ios_close(c, true))
SKIP(8026FEA8, "IOS_Ioctl", ios_ioctl(c))
SKIP(8026FD70, "IOS_IoctlAsync", ios_ioctl_async(c))
SKIP(802701F8, "IOS_Ioctlv", ios_ioctlv(c))
SKIP(80270114, "IOS_IoctlvAsync", ios_ioctlv_async(c))
SKIP(8026F880, "IOS_ReadAsync", ios_rw(c, true, false))
SKIP(8026F980, "IOS_Read", ios_rw(c, false, false))
SKIP(8026FA88, "IOS_WriteAsync", ios_rw(c, true, true))
SKIP(8026FB88, "IOS_Write", ios_rw(c, false, true))
SKIP(8026FC90, "IOS_SeekAsync", ios_seek_async(c))
// Wii Remote belum ada: inisialisasi Bluetooth ini menunggu perangkat yang tidak pernah siap
SKIP(8028CD14, "WUD_tunggu_bluetooth", c->gpr[3] = 0)
// penghitung sampel audio (AI) tidak berjalan: kalibrasinya dilewati
SKIP(80242F80, "__AI_SRC_INIT", (void)0)
// DSP tidak ada: tugas DSP milik AX tidak dimulai, pencampurannya dikerjakan ax.inc
SKIP(80244D88, "__AXOutInitDSP", (void)0)
// Kontrol gamepad (pad.inc): Classic Controller selalu terpasang di Wii Remote 1
SKIP(8027A174, "WPADProbe", wpad_probe(c))
SKIP(802BA63C, "KPADRead", kpad_read(c))
// Video THP belum bisa diputar (di Switch pemutarnya macet di layar hitam), jadi dilewati:
// "mulai" langsung berhasil tanpa membuka apa pun, dan status 1 berarti video sudah selesai
// (adegan video di 0x80060B98 baru keluar bila status == 1; status 0 membuatnya terus menunggu).
SKIP(80209B60, "film_mulai_dilewati", c->gpr[3] = 1)
SKIP(80209BBC, "film_status", c->gpr[3] = 1)
// Pemutar video layar penuh (opening_a.thp dan lainnya). Di Switch game berhenti total setelah video
// pembuka dilewati dengan tombol, jadi seluruh pemutarannya ditiadakan; pembungkusnya tetap berjalan.
SKIP(800F23FC, "video_layar_penuh_dilewati", (void)0)
// game menunggu pemuatan selesai dengan berputar di tempat: antar callback disc dari sana
extern "C" void __real_func_80037910(CpuContext *);
SKIP(80037910, "DVDGetDriveStatus", (dvd_deliver(c), __real_func_80037910(c)))
extern "C" void __real_func_801E5D2C(CpuContext *);
SKIP(801E5D2C, "cek_antrean_muat", (dvd_deliver(c), __real_func_801E5D2C(c)))
// awal pekerjaan muat: callback disc ditahan sampai game selesai mencatatnya (lihat dvd.inc)
extern "C" void __real_func_801E5F70(CpuContext *);
SKIP(801E5F70, "mulai_muat", (g_dvdDefer++, __real_func_801E5F70(c), g_dvdDefer--))
// sesudah NEW GAME, game berputar di 0x80138A94 menunggu pekerjaan muat. Pemeriksaannya (801E5D18) sudah
// menyatu di dalam kode pemanggil hasil terjemahan, jadi callback disc diantar di ujung fungsi yang
// memulai pekerjaan itu (801E5B50): di titik ini pekerjaannya sudah tercatat
extern "C" void __real_func_801E5B50(CpuContext *);
SKIP(801E5B50, "kerjakan_muat", (__real_func_801E5B50(c), [](CpuContext *x) { while (dvd_deliver(x)) {} }(c)))
// Pemuatan sumber daya (800A6048) menandai "masih dimuat" SESUDAH memulai pembacaan, dan callback selesai
// menghapus tanda itu. Callback seketika jadi mendahului tandanya: gambar wajah dialog dianggap dimuat
// selamanya, dialog tidak muncul, dan adegan macet. Antar callback sesudah fungsinya selesai.
extern "C" void __real_func_800A6048(CpuContext *);
SKIP(800A6048, "muat_sumber", ([](CpuContext *x) {
    g_dvdDefer++; __real_func_800A6048(x); g_dvdDefer--;
    if (!g_dvdDefer) { const uint32_t r = x->gpr[3]; while (dvd_deliver(x)) {} x->gpr[3] = r; }
}(c)))
extern "C" void __real_func_80209B60(CpuContext *);
SKIP(80209B60, "n80209B60", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_80209B60(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 80209B60(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
extern "C" void __real_func_8011A668(CpuContext *);
SKIP(8011A668, "n8011A668", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_8011A668(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 8011A668(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
extern "C" void __real_func_80038970(CpuContext *);
SKIP(80038970, "n80038970", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_80038970(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 80038970(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
extern "C" void __real_func_80052E18(CpuContext *);
SKIP(80052E18, "n80052E18", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_80052E18(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 80052E18(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
extern "C" void __real_func_8003874C(CpuContext *);
SKIP(8003874C, "n8003874C", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_8003874C(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 8003874C(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
extern "C" void __real_func_800384FC(CpuContext *);
SKIP(800384FC, "n800384FC", ([](CpuContext *c){ const uint32_t r3 = c->gpr[3]; __real_func_800384FC(c); static int n; static uint32_t lalu = ~0u; if (n < 12 && c->gpr[3] != lalu) { n++; lalu = c->gpr[3]; host_log("[nt] 800384FC(0x%X) -> 0x%X adegan=%u retrace=%llu", r3, c->gpr[3], MemoryInline::Read32Slow(0x805706E0u), (unsigned long long)g_retrace); } }(c)))
