// Menampilkan frame GX lewat MesaBO2: diskalakan (rasio 4:3) ke buffer lalu disalin ke swapchain.
// Disertakan dari main.cpp.
namespace {
struct Present {
    PFN_vkCmdCopyBufferToImage copy;
    VkBuffer buf[MESABO2_FRAMES_IN_FLIGHT];
    uint32_t *map[MESABO2_FRAMES_IN_FLIGHT];
    bool ok, bgr;
} g_present;
uint32_t g_frame[GX_WIDTH * GX_HEIGHT];
int g_fw, g_fh;
uint64_t g_seen, g_drawn[MESABO2_FRAMES_IN_FLIGHT];
}

static void present_init(const MesaBo2Context &vk) {
    auto dev = [&](const char *n) { return vk.gdpa(vk.device, n); };
    auto create = (PFN_vkCreateBuffer)dev("vkCreateBuffer");
    auto reqs = (PFN_vkGetBufferMemoryRequirements)dev("vkGetBufferMemoryRequirements");
    auto alloc = (PFN_vkAllocateMemory)dev("vkAllocateMemory");
    auto bind = (PFN_vkBindBufferMemory)dev("vkBindBufferMemory");
    auto mapm = (PFN_vkMapMemory)dev("vkMapMemory");
    auto props = (PFN_vkGetPhysicalDeviceMemoryProperties)vk.gipa(vk.instance, "vkGetPhysicalDeviceMemoryProperties");
    g_present.copy = (PFN_vkCmdCopyBufferToImage)dev("vkCmdCopyBufferToImage");
    if (!create || !reqs || !alloc || !bind || !mapm || !props || !g_present.copy) return;
    VkPhysicalDeviceMemoryProperties mp;
    props(vk.physical_device, &mp);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (int i = 0; i < MESABO2_FRAMES_IN_FLIGHT; i++) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = VkDeviceSize(vk.extent.width) * vk.extent.height * 4;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        if (create(vk.device, &bi, nullptr, &g_present.buf[i]) != VK_SUCCESS) return;
        VkMemoryRequirements mr;
        reqs(vk.device, g_present.buf[i], &mr);
        uint32_t type = 0;
        while (type < mp.memoryTypeCount && !((mr.memoryTypeBits >> type & 1) && (mp.memoryTypes[type].propertyFlags & want) == want)) type++;
        if (type == mp.memoryTypeCount) return;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, type};
        VkDeviceMemory mem;
        void *ptr;
        if (alloc(vk.device, &ai, nullptr, &mem) != VK_SUCCESS || bind(vk.device, g_present.buf[i], mem, 0) != VK_SUCCESS ||
            mapm(vk.device, mem, 0, VK_WHOLE_SIZE, 0, &ptr) != VK_SUCCESS) return;
        g_present.map[i] = static_cast<uint32_t *>(ptr);
    }
    g_present.bgr = vk.format == VK_FORMAT_B8G8R8A8_UNORM || vk.format == VK_FORMAT_B8G8R8A8_SRGB;
    g_present.ok = true;
}

// false = belum ada yang bisa ditampilkan
static bool present_frame(const MesaBo2Context &vk, const MesaBo2Frame &f) {
    gx_get_frame(g_frame, &g_fw, &g_fh, &g_seen);
    if (!g_present.ok || !g_fw) return false;
    const int W = vk.extent.width, H = vk.extent.height;
    int dw = H * 4 / 3;
    if (dw > W) dw = W;
    const int left = (W - dw) / 2;
    // buffer tiap slot hanya diisi ulang bila ada frame game baru
    if (g_drawn[f.frame_slot] != g_seen) {
        g_drawn[f.frame_slot] = g_seen;
        const uint64_t t0 = host_us();
        static int sx[1920];
        for (int x = 0; x < W && x < 1920; x++) sx[x] = (x < left || x >= left + dw) ? -1 : (x - left) * g_fw / dw;
        uint32_t *out = g_present.map[f.frame_slot];
        for (int y = 0; y < H; y++, out += W) {
            const uint32_t *src = g_frame + (y * g_fh / H) * GX_WIDTH;
            for (int x = 0; x < W && x < 1920; x++) {
                uint32_t c = sx[x] < 0 ? 0 : src[sx[x]];
                if (g_present.bgr) c = (c & 0x0000FF00u) | ((c & 255) << 16) | ((c >> 16) & 255);
                out[x] = c | 0xFF000000u;
            }
        }
        g_perf[PERF_SHOW] += host_us() - t0;
    }
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {vk.extent.width, vk.extent.height, 1};
    g_present.copy(f.cmd, g_present.buf[f.frame_slot], f.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    return true;
}
