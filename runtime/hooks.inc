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
TRACE(80251768, "GXCopyDisp")
// belum ada interupsi GPU: dilewati agar tidak menunggu selamanya
TRACE(8023E1C8, "VIWaitForRetrace")   // tidur sampai retrace (vi.inc)
SKIP(80250534, "GXDrawDone", (void)0)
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
// DSP belum ada: AXInit menunggu kotak surat DSP selamanya (suara menyusul)
SKIP(80243144, "AXInit", (void)0)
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
// belum ada suara (AXInit dilewati), jadi daftar voice kosong: alokasi voice mengambil "voice" dari
// daftar kosong lalu menimpa ingatan acak. Jawab saja tidak ada voice yang tersedia.
SKIP(8030E018, "alokasi_voice_tanpa_suara", c->gpr[3] = 0)
// sesudah NEW GAME, game berputar di 0x80138A94 menunggu pekerjaan muat tanpa memanggil apa pun yang
// lain, jadi callback disc yang diantrekan harus diantar dari pemeriksaannya sendiri
extern "C" void __real_func_801E5D18(CpuContext *);
SKIP(801E5D18, "tunggu_muat", (dvd_deliver(c), __real_func_801E5D18(c)))
