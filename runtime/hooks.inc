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
SKIP(8026F4E0, "IOS_OpenAsync", ios_done(c, c->gpr[5], ios_open_path(c->gpr[3]), c->gpr[6]))
SKIP(8026F7D8, "IOS_Close", (ios_log("close", c->gpr[3], 0), c->gpr[3] = 0))
SKIP(8026F718, "IOS_CloseAsync", (ios_log("close_async", c->gpr[3], 0), ios_done(c, c->gpr[4], 0, c->gpr[5])))
SKIP(8026FEA8, "IOS_Ioctl", (ios_log("ioctl", c->gpr[3], c->gpr[4]), c->gpr[3] = 0))
SKIP(8026FD70, "IOS_IoctlAsync", ios_ioctl_async(c))
SKIP(802701F8, "IOS_Ioctlv", (ios_log("ioctlv", c->gpr[3], c->gpr[4]), c->gpr[3] = 0))
SKIP(80270114, "IOS_IoctlvAsync", ios_ioctlv_async(c))
SKIP(8026F880, "IOS_ReadAsync", (ios_log("read_async", c->gpr[3], c->gpr[5]), ios_done(c, c->gpr[6], 0, c->gpr[7])))
SKIP(8026FA88, "IOS_WriteAsync", (ios_log("write_async", c->gpr[3], c->gpr[5]), ios_done(c, c->gpr[6], c->gpr[5], c->gpr[7])))
SKIP(8026FC90, "IOS_SeekAsync", (ios_log("seek_async", c->gpr[3], c->gpr[4]), ios_done(c, c->gpr[6], 0, c->gpr[7])))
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
extern "C" void __real_func_803086F4(CpuContext *);
SKIP(803086F4, "dbg_803086F4", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 803086F4(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_803086F4(x);
    if (on) { n++; host_log("[j] keluar 803086F4 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_803089B4(CpuContext *);
SKIP(803089B4, "dbg_803089B4", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 803089B4(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_803089B4(x);
    if (on) { n++; host_log("[j] keluar 803089B4 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80308E0C(CpuContext *);
SKIP(80308E0C, "dbg_80308E0C", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80308E0C(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80308E0C(x);
    if (on) { n++; host_log("[j] keluar 80308E0C -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80309D30(CpuContext *);
SKIP(80309D30, "dbg_80309D30", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80309D30(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80309D30(x);
    if (on) { n++; host_log("[j] keluar 80309D30 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80309B04(CpuContext *);
SKIP(80309B04, "dbg_80309B04", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80309B04(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80309B04(x);
    if (on) { n++; host_log("[j] keluar 80309B04 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80308C14(CpuContext *);
SKIP(80308C14, "dbg_80308C14", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80308C14(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80308C14(x);
    if (on) { n++; host_log("[j] keluar 80308C14 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80307408(CpuContext *);
SKIP(80307408, "dbg_80307408", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80307408(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80307408(x);
    if (on) { n++; host_log("[j] keluar 80307408 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80307614(CpuContext *);
SKIP(80307614, "dbg_80307614", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80307614(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80307614(x);
    if (on) { n++; host_log("[j] keluar 80307614 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_803075CC(CpuContext *);
SKIP(803075CC, "dbg_803075CC", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 803075CC(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_803075CC(x);
    if (on) { n++; host_log("[j] keluar 803075CC -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80307650(CpuContext *);
SKIP(80307650, "dbg_80307650", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80307650(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80307650(x);
    if (on) { n++; host_log("[j] keluar 80307650 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_8030768C(CpuContext *);
SKIP(8030768C, "dbg_8030768C", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 8030768C(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_8030768C(x);
    if (on) { n++; host_log("[j] keluar 8030768C -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_8030781C(CpuContext *);
SKIP(8030781C, "dbg_8030781C", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 8030781C(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_8030781C(x);
    if (on) { n++; host_log("[j] keluar 8030781C -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_8030A014(CpuContext *);
SKIP(8030A014, "dbg_8030A014", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 8030A014(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_8030A014(x);
    if (on) { n++; host_log("[j] keluar 8030A014 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_803085C0(CpuContext *);
SKIP(803085C0, "dbg_803085C0", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 803085C0(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_803085C0(x);
    if (on) { n++; host_log("[j] keluar 803085C0 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_80308390(CpuContext *);
SKIP(80308390, "dbg_80308390", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 80308390(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_80308390(x);
    if (on) { n++; host_log("[j] keluar 80308390 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
extern "C" void __real_func_802F6F30(CpuContext *);
SKIP(802F6F30, "dbg_802F6F30", ([](CpuContext *x) {
    static uint32_t n; const uint32_t a = x->gpr[3], b = x->gpr[4];
    const bool on = n < 14 && g_dbgSuara && a != 0x9169422Cu;
    if (on) host_log("[j] masuk 802F6F30(%08X,%08X) h=%08X", a, b, MemoryInline::Read32Slow(0x804B9E64u));
    __real_func_802F6F30(x);
    if (on) { n++; host_log("[j] keluar 802F6F30 -> %X | %08X %08X %08X", x->gpr[3], MemoryInline::Read32Slow(a + 284), MemoryInline::Read32Slow(a + 296), MemoryInline::Read32Slow(a + 304)); }
}(c)))
