// HLE IOS (prosesor Starlet tidak ada): setiap permintaan langsung dianggap selesai.
// Callback versi async dipanggil saat itu juga. Disertakan dari guest.cpp.
static std::string guest_str(uint32_t a) {
    std::string s;
    for (const uint8_t *p; s.size() < 128 && (p = guest_ptr(a++, 1)) && *p;) s += static_cast<char>(*p);
    return s;
}
static std::vector<std::string> g_fds;   // indeks = fd

static uint32_t ios_open_path(uint32_t path) {
    g_fds.push_back(guest_str(path));
    host_log("[ios] open \"%s\" -> fd %zu", g_fds.back().c_str(), g_fds.size() - 1);
    return static_cast<uint32_t>(g_fds.size() - 1);
}
static void ios_log(const char *op, uint32_t fd, uint32_t arg) {
    static int n;
    if (n++ < 200) host_log("[ios] %s fd=%u (%s) arg=0x%X", op, fd, fd < g_fds.size() ? g_fds[fd].c_str() : "?", arg);
}
// panggil callback guest(hasil, data) lalu pulihkan register pemanggil
static void ios_reply(CpuContext *c, uint32_t cb, uint32_t result, uint32_t data) {
    if (!cb) return;
    const TranslatedFunctionInfo *f = TranslatedFunctionRegistry::FindByAddressPtr(cb);
    if (!f) { host_log("[ios] callback 0x%08X tidak ada", cb); return; }
    const CpuContext saved = *c;
    c->gpr[3] = result;
    c->gpr[4] = data;
    f->rawCpuInvoker(c);
    *c = saved;
}
static void ios_done(CpuContext *c, uint32_t cb, uint32_t result, uint32_t data) {
    ios_reply(c, cb, result, data);
    c->gpr[3] = 0;
}
static void ios_ioctl_async(CpuContext *c) {
    const uint32_t fd = c->gpr[3], cmd = c->gpr[4], cb = c->gpr[9], data = c->gpr[10];
    ios_log("ioctl_async", fd, cmd);
    // STM eventhook baru dijawab saat tombol power/reset ditekan
    if (fd < g_fds.size() && g_fds[fd] == "/dev/stm/eventhook") { c->gpr[3] = 0; return; }
    ios_done(c, cb, 0, data);
}
// Bluetooth (Wii Remote) belum ada: permintaan async ke /dev/usb tidak pernah dijawab.
// Menjawabnya seketika membuat callback meminta lagi tanpa henti.
static void ios_ioctlv_async(CpuContext *c) {
    const uint32_t fd = c->gpr[3], cb = c->gpr[8], data = c->gpr[9];
    ios_log("ioctlv_async", fd, c->gpr[4]);
    if (fd < g_fds.size() && g_fds[fd].rfind("/dev/usb/", 0) == 0) { c->gpr[3] = 0; return; }
    ios_done(c, cb, 0, data);
}
