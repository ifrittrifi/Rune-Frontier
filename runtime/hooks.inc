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
// JANGAN melewati 80209B60/80209BBC: itu layar simpan/muat jurnal (dulu dikira pemutar video). Melewatinya
// membuat jurnal tidak pernah dimuat dan penyimpanan lewat buku harian tidak berjalan.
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
// Pesan debug game (OSReport dkk. dan penangan assert NW4R). Di Wii retail tidak tampil di mana pun, tetapi
// pemformatan printf-nya dikerjakan CPU terus-menerus dan memakan sebagian besar waktu thread game pada
// adegan berat. Tidak dicetak lagi; tiap pesan berbeda cukup dicatat sekali ke log.
static void pesan_game(const char *jenis, uint32_t fmt, uint32_t baris, uint32_t lr) {
    static uint32_t sudah[40], n;
    const uint32_t kunci = fmt ^ (baris << 20);
    for (uint32_t i = 0; i < n; i++)
        if (sudah[i] == kunci) return;
    if (n >= 40) return;
    sudah[n++] = kunci;
    std::string teks = guest_str(fmt);
    for (char &ch : teks)
        if (ch == '\n' || ch == '\r') ch = ' ';
    host_log("[game] %s baris=%u lr=0x%08X: %s", jenis, baris, lr, teks.c_str());
}
SKIP(80228554, "OSReport", pesan_game("OSReport", c->gpr[3], 0, c->lr))
SKIP(802285E0, "OSVReport", pesan_game("OSVReport", c->gpr[3], 0, c->lr))
// penangan assert: r3 = nama berkas, r4 = nomor baris, r5 = pesan
// Berkas layout yang tidak ditemukan (CMenuLayout baris 268) dicatat namanya: menunya akan rusak atau macet
static void nama_layout(CpuContext *c) {
    static uint32_t n;
    if (c->lr == 0x800FE77Cu && n++ < 8) host_log("[game] layout tidak ditemukan: \"%s\"", guest_str(c->gpr[29] + 216).c_str());
}
SKIP(802E41C0, "assert_nw4r", (nama_layout(c), pesan_game("assert berkas", c->gpr[3], c->gpr[4], c->lr), pesan_game("assert pesan", c->gpr[5], c->gpr[4], c->lr)))

// Efek gema (AXFX reverb, dipanggil pustaka suara game tiap 3 ms). Pencampur suara kita (ax.inc) tidak
// memakai keluaran aux, jadi hasilnya tidak pernah terdengar, tetapi hitungannya memakan sekitar 7% waktu
// thread game. Dilewati; fungsi asli hanya dipanggil untuk menangani tanda di +176 (keluar cepat).
extern "C" void __real_func_802482AC(CpuContext *);
extern "C" void __wrap_func_802482AC(CpuContext *c) {
    {   // sementara (uji): apakah masukan gema memang hening?
        static unsigned n, isi, tanda;
        n++;
        for (int k = 0; k < 3; k++) { const uint32_t p = MemoryInline::Read32Slow(c->gpr[3] + 4 * k);
            const uint8_t *m = p ? guest_ptr(p, 384) : nullptr; if (m) for (int i = 0; i < 384; i++) if (m[i]) { isi++; i = 384; } }
        if (MemoryInline::Read32Slow(c->gpr[4] + 176)) tanda++;
        if (n % 3000 == 1) host_log("[rinci-gema] panggilan=%u penyangga_berisi=%u tanda=%u", n, isi, tanda);
    }
    if (MemoryInline::Read32Slow(c->gpr[4] + 176)) __real_func_802482AC(c);
}

// PSMTXConcat (r5 = r3 x r4, matriks 3x4 float) versi asli: dipanggil sangat sering, dan hasil terjemahan
// paired single-nya jauh lebih mahal. Urutan operasi dan pembulatannya sama dengan instruksi aslinya.
static inline void mtx_gabung(const float *a, const float *b, float *d) {
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) {
            float h = b[j] * a[4 * i];
            h = __builtin_fmaf(b[4 + j], a[4 * i + 1], h);
            h = __builtin_fmaf(b[8 + j], a[4 * i + 2], h);
            if (j >= 2) h = __builtin_fmaf(j == 3 ? 1.0f : 0.0f, a[4 * i + 3], h);
            d[4 * i + j] = h;
        }
}
extern "C" void __real_func_802337A0(CpuContext *);
extern "C" void __wrap_func_802337A0(CpuContext *c) {
    const uint8_t *pa = guest_ptr(c->gpr[3], 48), *pb = guest_ptr(c->gpr[4], 48);
    uint8_t *pd = const_cast<uint8_t *>(guest_ptr(c->gpr[5], 48));
    if (!pa || !pb || !pd) { __real_func_802337A0(c); return; }   // di luar RAM biasa (mis. locked cache)
    uint32_t w[12]; float a[12], b[12], d[12];
    memcpy(w, pa, 48); for (int i = 0; i < 12; i++) { w[i] = __builtin_bswap32(w[i]); memcpy(&a[i], &w[i], 4); }
    memcpy(w, pb, 48); for (int i = 0; i < 12; i++) { w[i] = __builtin_bswap32(w[i]); memcpy(&b[i], &w[i], 4); }
    mtx_gabung(a, b, d);
    for (int i = 0; i < 12; i++) { memcpy(&w[i], &d[i], 4); w[i] = __builtin_bswap32(w[i]); }
    {   // sementara (uji): bandingkan dengan fungsi asli
        static unsigned n, beda;
        __real_func_802337A0(c);
        n++;
        if (memcmp(pd, w, 48)) { if (beda++ < 4) for (int i = 0; i < 12; i++) if (memcmp(pd + 4 * i, &w[i], 4)) { host_log("[rinci-mtx] beda elemen %d asli=%02X%02X%02X%02X baru=%08X", i, pd[4*i], pd[4*i+1], pd[4*i+2], pd[4*i+3], __builtin_bswap32(w[i])); break; } }
        if (n % 200000 == 1) host_log("[rinci-mtx] panggilan=%u beda=%u", n, beda);
    }
}
