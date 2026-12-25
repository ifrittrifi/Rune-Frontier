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
// sementara: jejak pustaka NAND
extern "C" void __real_func_80271088(CpuContext *);
SKIP(80271088, "n80271088", (__real_func_80271088(c), host_log("[nt] 80271088 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271148(CpuContext *);
SKIP(80271148, "n80271148", (__real_func_80271148(c), host_log("[nt] 80271148 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802711B0(CpuContext *);
SKIP(802711B0, "n802711B0", (__real_func_802711B0(c), host_log("[nt] 802711B0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271228(CpuContext *);
SKIP(80271228, "n80271228", (__real_func_80271228(c), host_log("[nt] 80271228 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271290(CpuContext *);
SKIP(80271290, "n80271290", (__real_func_80271290(c), host_log("[nt] 80271290 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271308(CpuContext *);
SKIP(80271308, "n80271308", (__real_func_80271308(c), host_log("[nt] 80271308 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802713B8(CpuContext *);
SKIP(802713B8, "n802713B8", (__real_func_802713B8(c), host_log("[nt] 802713B8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802714E4(CpuContext *);
SKIP(802714E4, "n802714E4", (__real_func_802714E4(c), host_log("[nt] 802714E4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027155C(CpuContext *);
SKIP(8027155C, "n8027155C", (__real_func_8027155C(c), host_log("[nt] 8027155C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802715B0(CpuContext *);
SKIP(802715B0, "n802715B0", (__real_func_802715B0(c), host_log("[nt] 802715B0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027163C(CpuContext *);
SKIP(8027163C, "n8027163C", (__real_func_8027163C(c), host_log("[nt] 8027163C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271804(CpuContext *);
SKIP(80271804, "n80271804", (__real_func_80271804(c), host_log("[nt] 80271804 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271868(CpuContext *);
SKIP(80271868, "n80271868", (__real_func_80271868(c), host_log("[nt] 80271868 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802718CC(CpuContext *);
SKIP(802718CC, "n802718CC", (__real_func_802718CC(c), host_log("[nt] 802718CC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271950(CpuContext *);
SKIP(80271950, "n80271950", (__real_func_80271950(c), host_log("[nt] 80271950 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271A64(CpuContext *);
SKIP(80271A64, "n80271A64", (__real_func_80271A64(c), host_log("[nt] 80271A64 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271AF0(CpuContext *);
SKIP(80271AF0, "n80271AF0", (__real_func_80271AF0(c), host_log("[nt] 80271AF0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271B7C(CpuContext *);
SKIP(80271B7C, "n80271B7C", (__real_func_80271B7C(c), host_log("[nt] 80271B7C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271BF4(CpuContext *);
SKIP(80271BF4, "n80271BF4", (__real_func_80271BF4(c), host_log("[nt] 80271BF4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271CE4(CpuContext *);
SKIP(80271CE4, "n80271CE4", (__real_func_80271CE4(c), host_log("[nt] 80271CE4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271D50(CpuContext *);
SKIP(80271D50, "n80271D50", (__real_func_80271D50(c), host_log("[nt] 80271D50 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271E34(CpuContext *);
SKIP(80271E34, "n80271E34", (__real_func_80271E34(c), host_log("[nt] 80271E34 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271F08(CpuContext *);
SKIP(80271F08, "n80271F08", (__real_func_80271F08(c), host_log("[nt] 80271F08 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80271FDC(CpuContext *);
SKIP(80271FDC, "n80271FDC", (__real_func_80271FDC(c), host_log("[nt] 80271FDC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272118(CpuContext *);
SKIP(80272118, "n80272118", (__real_func_80272118(c), host_log("[nt] 80272118 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027214C(CpuContext *);
SKIP(8027214C, "n8027214C", (__real_func_8027214C(c), host_log("[nt] 8027214C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802721A4(CpuContext *);
SKIP(802721A4, "n802721A4", (__real_func_802721A4(c), host_log("[nt] 802721A4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802721B8(CpuContext *);
SKIP(802721B8, "n802721B8", (__real_func_802721B8(c), host_log("[nt] 802721B8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802721BC(CpuContext *);
SKIP(802721BC, "n802721BC", (__real_func_802721BC(c), host_log("[nt] 802721BC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027231C(CpuContext *);
SKIP(8027231C, "n8027231C", (__real_func_8027231C(c), host_log("[nt] 8027231C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802723E4(CpuContext *);
SKIP(802723E4, "n802723E4", (__real_func_802723E4(c), host_log("[nt] 802723E4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272510(CpuContext *);
SKIP(80272510, "n80272510", (__real_func_80272510(c), host_log("[nt] 80272510 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802725E8(CpuContext *);
SKIP(802725E8, "n802725E8", (__real_func_802725E8(c), host_log("[nt] 802725E8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027287C(CpuContext *);
SKIP(8027287C, "n8027287C", (__real_func_8027287C(c), host_log("[nt] 8027287C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027293C(CpuContext *);
SKIP(8027293C, "n8027293C", (__real_func_8027293C(c), host_log("[nt] 8027293C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802729CC(CpuContext *);
SKIP(802729CC, "n802729CC", (__real_func_802729CC(c), host_log("[nt] 802729CC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272CA0(CpuContext *);
SKIP(80272CA0, "n80272CA0", (__real_func_80272CA0(c), host_log("[nt] 80272CA0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272D60(CpuContext *);
SKIP(80272D60, "n80272D60", (__real_func_80272D60(c), host_log("[nt] 80272D60 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272D6C(CpuContext *);
SKIP(80272D6C, "n80272D6C", (__real_func_80272D6C(c), host_log("[nt] 80272D6C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272E48(CpuContext *);
SKIP(80272E48, "n80272E48", (__real_func_80272E48(c), host_log("[nt] 80272E48 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272F00(CpuContext *);
SKIP(80272F00, "n80272F00", (__real_func_80272F00(c), host_log("[nt] 80272F00 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80272FBC(CpuContext *);
SKIP(80272FBC, "n80272FBC", (__real_func_80272FBC(c), host_log("[nt] 80272FBC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802730C4(CpuContext *);
SKIP(802730C4, "n802730C4", (__real_func_802730C4(c), host_log("[nt] 802730C4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273118(CpuContext *);
SKIP(80273118, "n80273118", (__real_func_80273118(c), host_log("[nt] 80273118 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273694(CpuContext *);
SKIP(80273694, "n80273694", (__real_func_80273694(c), host_log("[nt] 80273694 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273734(CpuContext *);
SKIP(80273734, "n80273734", (__real_func_80273734(c), host_log("[nt] 80273734 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273850(CpuContext *);
SKIP(80273850, "n80273850", (__real_func_80273850(c), host_log("[nt] 80273850 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273BA8(CpuContext *);
SKIP(80273BA8, "n80273BA8", (__real_func_80273BA8(c), host_log("[nt] 80273BA8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273CE8(CpuContext *);
SKIP(80273CE8, "n80273CE8", (__real_func_80273CE8(c), host_log("[nt] 80273CE8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80273F34(CpuContext *);
SKIP(80273F34, "n80273F34", (__real_func_80273F34(c), host_log("[nt] 80273F34 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802740CC(CpuContext *);
SKIP(802740CC, "n802740CC", (__real_func_802740CC(c), host_log("[nt] 802740CC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027425C(CpuContext *);
SKIP(8027425C, "n8027425C", (__real_func_8027425C(c), host_log("[nt] 8027425C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802746D8(CpuContext *);
SKIP(802746D8, "n802746D8", (__real_func_802746D8(c), host_log("[nt] 802746D8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802747F0(CpuContext *);
SKIP(802747F0, "n802747F0", (__real_func_802747F0(c), host_log("[nt] 802747F0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802748C4(CpuContext *);
SKIP(802748C4, "n802748C4", (__real_func_802748C4(c), host_log("[nt] 802748C4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274998(CpuContext *);
SKIP(80274998, "n80274998", (__real_func_80274998(c), host_log("[nt] 80274998 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274AA4(CpuContext *);
SKIP(80274AA4, "n80274AA4", (__real_func_80274AA4(c), host_log("[nt] 80274AA4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274D00(CpuContext *);
SKIP(80274D00, "n80274D00", (__real_func_80274D00(c), host_log("[nt] 80274D00 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274D44(CpuContext *);
SKIP(80274D44, "n80274D44", (__real_func_80274D44(c), host_log("[nt] 80274D44 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274D84(CpuContext *);
SKIP(80274D84, "n80274D84", (__real_func_80274D84(c), host_log("[nt] 80274D84 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274DB4(CpuContext *);
SKIP(80274DB4, "n80274DB4", (__real_func_80274DB4(c), host_log("[nt] 80274DB4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274DFC(CpuContext *);
SKIP(80274DFC, "n80274DFC", (__real_func_80274DFC(c), host_log("[nt] 80274DFC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274E30(CpuContext *);
SKIP(80274E30, "n80274E30", (__real_func_80274E30(c), host_log("[nt] 80274E30 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274E64(CpuContext *);
SKIP(80274E64, "n80274E64", (__real_func_80274E64(c), host_log("[nt] 80274E64 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274EA8(CpuContext *);
SKIP(80274EA8, "n80274EA8", (__real_func_80274EA8(c), host_log("[nt] 80274EA8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80274EE4(CpuContext *);
SKIP(80274EE4, "n80274EE4", (__real_func_80274EE4(c), host_log("[nt] 80274EE4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027504C(CpuContext *);
SKIP(8027504C, "n8027504C", (__real_func_8027504C(c), host_log("[nt] 8027504C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802750C0(CpuContext *);
SKIP(802750C0, "n802750C0", (__real_func_802750C0(c), host_log("[nt] 802750C0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802750CC(CpuContext *);
SKIP(802750CC, "n802750CC", (__real_func_802750CC(c), host_log("[nt] 802750CC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275138(CpuContext *);
SKIP(80275138, "n80275138", (__real_func_80275138(c), host_log("[nt] 80275138 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027518C(CpuContext *);
SKIP(8027518C, "n8027518C", (__real_func_8027518C(c), host_log("[nt] 8027518C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802751E0(CpuContext *);
SKIP(802751E0, "n802751E0", (__real_func_802751E0(c), host_log("[nt] 802751E0 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275244(CpuContext *);
SKIP(80275244, "n80275244", (__real_func_80275244(c), host_log("[nt] 80275244 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275284(CpuContext *);
SKIP(80275284, "n80275284", (__real_func_80275284(c), host_log("[nt] 80275284 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275290(CpuContext *);
SKIP(80275290, "n80275290", (__real_func_80275290(c), host_log("[nt] 80275290 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027529C(CpuContext *);
SKIP(8027529C, "n8027529C", (__real_func_8027529C(c), host_log("[nt] 8027529C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802752A8(CpuContext *);
SKIP(802752A8, "n802752A8", (__real_func_802752A8(c), host_log("[nt] 802752A8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802752B4(CpuContext *);
SKIP(802752B4, "n802752B4", (__real_func_802752B4(c), host_log("[nt] 802752B4 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027531C(CpuContext *);
SKIP(8027531C, "n8027531C", (__real_func_8027531C(c), host_log("[nt] 8027531C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275370(CpuContext *);
SKIP(80275370, "n80275370", (__real_func_80275370(c), host_log("[nt] 80275370 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275378(CpuContext *);
SKIP(80275378, "n80275378", (__real_func_80275378(c), host_log("[nt] 80275378 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_802753CC(CpuContext *);
SKIP(802753CC, "n802753CC", (__real_func_802753CC(c), host_log("[nt] 802753CC -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275420(CpuContext *);
SKIP(80275420, "n80275420", (__real_func_80275420(c), host_log("[nt] 80275420 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275428(CpuContext *);
SKIP(80275428, "n80275428", (__real_func_80275428(c), host_log("[nt] 80275428 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275594(CpuContext *);
SKIP(80275594, "n80275594", (__real_func_80275594(c), host_log("[nt] 80275594 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275618(CpuContext *);
SKIP(80275618, "n80275618", (__real_func_80275618(c), host_log("[nt] 80275618 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_8027569C(CpuContext *);
SKIP(8027569C, "n8027569C", (__real_func_8027569C(c), host_log("[nt] 8027569C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275974(CpuContext *);
SKIP(80275974, "n80275974", (__real_func_80275974(c), host_log("[nt] 80275974 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275A14(CpuContext *);
SKIP(80275A14, "n80275A14", (__real_func_80275A14(c), host_log("[nt] 80275A14 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275CB8(CpuContext *);
SKIP(80275CB8, "n80275CB8", (__real_func_80275CB8(c), host_log("[nt] 80275CB8 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275D08(CpuContext *);
SKIP(80275D08, "n80275D08", (__real_func_80275D08(c), host_log("[nt] 80275D08 -> %d", (int)c->gpr[3])))
extern "C" void __real_func_80275F6C(CpuContext *);
SKIP(80275F6C, "n80275F6C", (__real_func_80275F6C(c), host_log("[nt] 80275F6C -> %d", (int)c->gpr[3])))
extern "C" void __real_func_800387D0(CpuContext *);
SKIP(800387D0, "n800387D0", (host_log("[nt] masuk 800387D0 r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_800387D0(c)))
extern "C" void __real_func_800380D4(CpuContext *);
SKIP(800380D4, "n800380D4", (host_log("[nt] masuk 800380D4 r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_800380D4(c)))
extern "C" void __real_func_800384FC(CpuContext *);
SKIP(800384FC, "n800384FC", (host_log("[nt] masuk 800384FC r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_800384FC(c)))
extern "C" void __real_func_80038630(CpuContext *);
SKIP(80038630, "n80038630", (host_log("[nt] masuk 80038630 r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_80038630(c)))
extern "C" void __real_func_8003874C(CpuContext *);
SKIP(8003874C, "n8003874C", (host_log("[nt] masuk 8003874C r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_8003874C(c)))
extern "C" void __real_func_80037B5C(CpuContext *);
SKIP(80037B5C, "n80037B5C", (host_log("[nt] masuk 80037B5C r3=0x%X perintah=%u", c->gpr[3], 1 && guest_ptr(c->gpr[3],4) ? MemoryInline::Read32Slow(c->gpr[3]) : 0u), __real_func_80037B5C(c)))
extern "C" void __real_func_802301E8(CpuContext *);
SKIP(802301E8, "n802301E8", ([](CpuContext *c){ static int m; if (m++ < 10) host_log("[nt] tidur lr=0x%X", c->lr); __real_func_802301E8(c); }(c)))
