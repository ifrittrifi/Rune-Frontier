// Renderer Vulkan: segitiga GX digambar GPU ke EFB 640x528, lalu di-blit ke layar.
#include "lebar.h"
#include "gpu.h"
#include "host.h"
#include "shaders.h"
#include <map>
#include <string.h>

#define FUNCS(X) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) X(vkBindImageMemory) \
    X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) X(vkMapMemory) X(vkCreateRenderPass) X(vkCreateFramebuffer) X(vkCreateShaderModule) \
    X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateGraphicsPipelines) X(vkCreateDescriptorPool) \
    X(vkAllocateDescriptorSets) X(vkFreeDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateSampler) X(vkCmdPipelineBarrier) \
    X(vkCmdCopyBufferToImage) X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) \
    X(vkCmdBindVertexBuffers) X(vkCmdPushConstants) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdDraw) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkCmdClearAttachments)

namespace {
#define DECL(n) PFN_##n n##_;
FUNCS(DECL)
#undef DECL
GpuDevice gd;
VkPhysicalDeviceMemoryProperties mem_props;
bool ready;

struct Image { VkImage image; VkDeviceMemory mem; VkImageView view; };
struct Buffer { VkBuffer buf; VkDeviceMemory mem; uint8_t *map; VkDeviceSize size; };
struct Tex { Image img; std::map<uint32_t, VkDescriptorSet> sets; uint64_t used; int w, h; };

Image color, depth;
VkRenderPass pass_clear, pass_load;
VkFramebuffer framebuffer;
VkDescriptorSetLayout set_layout;
VkPipelineLayout layout;
VkShaderModule vert, frag, frag_bayang;
VkDescriptorPool pool;
VkSampler samplers[32];
std::map<uint32_t, VkPipeline> pipelines;
std::map<uint64_t, Tex> textures;       // id 0 = putih 1x1 (tanpa tekstur)
Buffer vertex_buf[GPU_SLOTS], staging[GPU_SLOTS];
uint64_t tick;
bool have_image;
int shown_w = 640, shown_h = 480;

#define OK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { host_log("[gpu] gagal %d di baris %d", (int)r_, __LINE__); return false; } } while (0)

uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; i++)
        if ((bits >> i & 1) && (mem_props.memoryTypes[i].propertyFlags & want) == want) return i;
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; i++)
        if (bits >> i & 1) return i;
    return 0;
}
bool make_image(Image &o, int w, int h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint8_t mode = 0) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = {uint32_t(w), uint32_t(h), 1};
    ci.mipLevels = 1; ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.usage = usage;
    OK(vkCreateImage_(gd.device, &ci, nullptr, &o.image));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements_(gd.device, o.image, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    OK(vkAllocateMemory_(gd.device, &ai, nullptr, &o.mem));
    OK(vkBindImageMemory_(gd.device, o.image, o.mem, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = o.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt; vi.subresourceRange = {aspect, 0, 1, 0, 1};
    const VkComponentSwizzle R = VK_COMPONENT_SWIZZLE_R, G = VK_COMPONENT_SWIZZLE_G, B = VK_COMPONENT_SWIZZLE_B,
                             A = VK_COMPONENT_SWIZZLE_A, S = VK_COMPONENT_SWIZZLE_ONE;
    if (mode == SALIN_RGB1) vi.components = {R, G, B, S};
    else if (mode == SALIN_RRRR) vi.components = {R, R, R, R};
    else if (mode == SALIN_RRRA) vi.components = {R, R, R, A};
    else if (mode == SALIN_GGGG) vi.components = {G, G, G, G};
    else if (mode == SALIN_BBBB) vi.components = {B, B, B, B};
    else if (mode == SALIN_AAAA) vi.components = {A, A, A, A};
    OK(vkCreateImageView_(gd.device, &vi, nullptr, &o.view));
    return true;
}
// buffer host-visible yang membesar sesuai kebutuhan (slot-nya sudah tidak dipakai GPU)
bool grow(Buffer &b, VkDeviceSize need, VkBufferUsageFlags usage) {
    if (b.size >= need) return true;
    if (b.buf) { vkDestroyBuffer_(gd.device, b.buf, nullptr); vkFreeMemory_(gd.device, b.mem, nullptr); b = Buffer{}; }
    VkDeviceSize size = 1 << 20;
    while (size < need) size *= 2;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size; bi.usage = usage;
    OK(vkCreateBuffer_(gd.device, &bi, nullptr, &b.buf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements_(gd.device, b.buf, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size,
                            mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    OK(vkAllocateMemory_(gd.device, &ai, nullptr, &b.mem));
    OK(vkBindBufferMemory_(gd.device, b.buf, b.mem, 0));
    void *p;
    OK(vkMapMemory_(gd.device, b.mem, 0, VK_WHOLE_SIZE, 0, &p));
    b.map = static_cast<uint8_t *>(p);
    b.size = size;
    return true;
}
bool make_pass(VkRenderPass &out, bool clear) {
    VkAttachmentDescription at[2]{};
    at[0].format = VK_FORMAT_R8G8B8A8_UNORM;
    at[1].format = VK_FORMAT_D32_SFLOAT;
    for (auto &a : at) {
        a.samples = VK_SAMPLE_COUNT_1_BIT;
        a.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    }
    at[0].initialLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    at[0].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    at[1].initialLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    at[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference c{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, d{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1; sub.pColorAttachments = &c; sub.pDepthStencilAttachment = &d;
    VkSubpassDependency dep[2] = {
        {VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
         VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
         VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, 0}};
    VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ci.attachmentCount = 2; ci.pAttachments = at; ci.subpassCount = 1; ci.pSubpasses = &sub;
    ci.dependencyCount = 2; ci.pDependencies = dep;
    OK(vkCreateRenderPass_(gd.device, &ci, nullptr, &out));
    return true;
}
VkPipeline pipeline(uint32_t state) {
    auto it = pipelines.find(state);
    if (it != pipelines.end()) return it->second;
    VkPipelineShaderStageCreateInfo st[2]{};
    for (int i = 0; i < 2; i++) {
        st[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        st[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        st[i].module = i ? (state >> 31 ? frag_bayang : frag) : vert;
        st[i].pName = "main";
    }
    // bit 13-20: alfa terkecil yang lolos alpha test (0 = semua lolos)
    const uint32_t lolos = (state >> 13) & 255;
    const float batas = lolos ? (lolos - 0.5f) / 255.0f : 0.0f;
    const VkSpecializationMapEntry entri{0, 0, sizeof batas};
    const VkSpecializationInfo khusus{1, &entri, sizeof batas, &batas};
    st[1].pSpecializationInfo = &khusus;
    VkVertexInputBindingDescription bind{0, sizeof(GxVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attr[4] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                 {1, 0, VK_FORMAT_R32G32_SFLOAT, 16},
                                                 {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 24},
                                                 {3, 0, VK_FORMAT_R32G32_SFLOAT, 28}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = 4; vi.pVertexAttributeDescriptions = attr;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1; vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = (state >> 8) & 1;
    ds.depthWriteEnable = ds.depthTestEnable && ((state >> 9) & 1);
    ds.depthCompareOp = VkCompareOp((state >> 10) & 7);   // urutan GX sama dengan VkCompareOp
    static const VkBlendFactor src_f[8] = {VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_DST_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
    static const VkBlendFactor dst_f[8] = {VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR,
        VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA};
    VkPipelineColorBlendAttachmentState ba{};
    const bool sub = (state >> 7) & 1;
    ba.blendEnable = (state & 1) || sub;
    ba.srcColorBlendFactor = ba.srcAlphaBlendFactor = sub ? VK_BLEND_FACTOR_ONE : src_f[(state >> 1) & 7];
    ba.dstColorBlendFactor = ba.dstAlphaBlendFactor = sub ? VK_BLEND_FACTOR_ONE : dst_f[(state >> 4) & 7];
    ba.colorBlendOp = ba.alphaBlendOp = sub ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
    ba.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1; cb.pAttachments = &ba;
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount = 2; pi.pStages = st; pi.pVertexInputState = &vi; pi.pInputAssemblyState = &ia; pi.pViewportState = &vp;
    pi.pRasterizationState = &rs; pi.pMultisampleState = &ms; pi.pDepthStencilState = &ds; pi.pColorBlendState = &cb;
    pi.pDynamicState = &dy; pi.layout = layout; pi.renderPass = pass_clear;
    VkPipeline p = VK_NULL_HANDLE;
    const uint64_t t0 = host_us();
    const VkResult r = vkCreateGraphicsPipelines_(gd.device, VK_NULL_HANDLE, 1, &pi, nullptr, &p);
    host_log("[gpu] pipeline 0x%X dibuat %llu ms", state, (unsigned long long)((host_us() - t0) / 1000));
    if (r != VK_SUCCESS) { host_log("[gpu] pipeline 0x%X gagal: %d", state, (int)r); p = VK_NULL_HANDLE; }
    pipelines[state] = p;
    return p;
}
VkSampler sampler(uint32_t key) {
    VkSampler &s = samplers[key & 31];
    if (s) return s;
    const VkSamplerAddressMode mode[4] = {VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                          VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = ci.minFilter = (key & 16) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    ci.addressModeU = mode[key & 3]; ci.addressModeV = mode[(key >> 2) & 3]; ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler_(gd.device, &ci, nullptr, &s);
    return s;
}
VkDescriptorSet descriptor(Tex &t, uint32_t key) {
    auto it = t.sets.find(key);
    if (it != t.sets.end()) return it->second;
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 1, &set_layout};
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets_(gd.device, &ai, &set) != VK_SUCCESS) return VK_NULL_HANDLE;
    VkDescriptorImageInfo ii{sampler(key), t.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii;
    vkUpdateDescriptorSets_(gd.device, 1, &w, 0, nullptr);
    return t.sets[key] = set;
}
void barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
// buat tekstur yang belum ada di GPU dan rekam penyalinannya
bool upload(VkCommandBuffer cmd, unsigned slot, const GxFrame &f) {
    static const GxTexture white{0, 1, 1, {0xFFFFFFFFu}};
    std::vector<const GxTexture *> todo;
    auto want = [&](const GxTexture *t) {
        auto it = textures.find(t->id);
        if (it != textures.end()) { it->second.used = tick; return; }
        textures[t->id] = Tex{{}, {}, tick, t->w, t->h};
        todo.push_back(t);
    };
    want(&white);
    for (const GxBatch &b : f.batches)
        if (b.tex) want(b.tex.get());
    for (const GxBatch &b : f.batches)
        if (b.bayang) want(b.bayang.get());
    for (const GxSalin &c : f.salinan)
        if (c.tujuan) want(c.tujuan.get());
    VkDeviceSize total = 0;
    for (const GxTexture *t : todo) total += t->px.size() * 4;
    if (total && !grow(staging[slot], total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) return false;
    VkDeviceSize at = 0;
    for (const GxTexture *t : todo) {
        Tex &x = textures[t->id];
        if (t->salin) {   // tujuan salinan EFB: mulai dari hitam, diisi GPU
            if (!make_image(x.img, t->w * rff_resolusi(), t->h * rff_resolusi(), VK_FORMAT_R8G8B8A8_UNORM,
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, t->salin)) return false;
            barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            const VkClearColorValue nol{{0, 0, 0, 0}};
            const VkImageSubresourceRange semua{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage_(cmd, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &nol, 1, &semua);
            barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            continue;
        }
        if (!make_image(x.img, t->w, t->h, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT)) return false;
        memcpy(staging[slot].map + at, t->px.data(), t->px.size() * 4);
        barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.bufferOffset = at;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {uint32_t(t->w), uint32_t(t->h), 1};
        vkCmdCopyBufferToImage_(cmd, staging[slot].buf, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        at += t->px.size() * 4;
    }
    return true;
}
// buang tekstur yang lama tidak dipakai (pasti sudah tidak ada di command buffer yang berjalan)
void evict() {
    if (textures.size() < 256) return;
    for (auto it = textures.begin(); it != textures.end();) {
        Tex &t = it->second;
        if (it->first == 0 || tick - t.used < 120) { ++it; continue; }
        for (auto &s : t.sets) vkFreeDescriptorSets_(gd.device, pool, 1, &s.second);
        vkDestroyImageView_(gd.device, t.img.view, nullptr);
        vkDestroyImage_(gd.device, t.img.image, nullptr);
        vkFreeMemory_(gd.device, t.img.mem, nullptr);
        it = textures.erase(it);
    }
}
bool render(VkCommandBuffer cmd, unsigned slot, const GxFrame &f) {
    if (!upload(cmd, slot, f)) return false;
    const size_t bytes = f.vertices.size() * sizeof(GxVertex);
    if (bytes) {
        if (!grow(vertex_buf[slot], bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) return false;
        memcpy(vertex_buf[slot].map, f.vertices.data(), bytes);
    }
    const bool clear = f.clear || !have_image;
    VkClearValue cv[2]{};
    for (int i = 0; i < 4; i++) cv[0].color.float32[i] = float((f.clear_rgba >> (8 * i)) & 255) / 255.0f;
    cv[1].depthStencil.depth = 1.0f;
    VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    bi.renderPass = clear ? pass_clear : pass_load; bi.framebuffer = framebuffer;
    const int s = rff_resolusi();
    bi.renderArea = {{0, 0}, {uint32_t(GX_WIDTH * s), uint32_t(GX_HEIGHT * s)}};
    bi.clearValueCount = 2; bi.pClearValues = cv;
    vkCmdBeginRenderPass_(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport vp{0, 0, float(GX_WIDTH * s), float(GX_HEIGHT * s), 0, 1};
    const VkRect2D sc{{0, 0}, {uint32_t(GX_WIDTH * s), uint32_t(GX_HEIGHT * s)}};
    vkCmdSetViewport_(cmd, 0, 1, &vp);
    vkCmdSetScissor_(cmd, 0, 1, &sc);
    if (bytes) {
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers_(cmd, 0, 1, &vertex_buf[slot].buf, &zero);
    }
    const TevRumus *terpasang = nullptr;
    size_t ke = 0;
    // salinan EFB: render pass dijeda, daerahnya disalin ke tekstur, lalu dilanjutkan (dan dihapus bila diminta)
    auto salin = [&](const GxSalin &c) {
        if (c.tujuan) {
            Tex &x = textures[c.tujuan->id];
            vkCmdEndRenderPass_(cmd);
            barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageBlit g{};
            g.srcSubresource = g.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            g.srcOffsets[0] = {c.x * s, c.y * s, 0};
            g.srcOffsets[1] = {(c.x + c.w) * s, (c.y + c.h) * s, 1};
            g.dstOffsets[1] = {c.tujuan->w * s, c.tujuan->h * s, 1};
            vkCmdBlitImage_(cmd, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            1, &g, VK_FILTER_LINEAR);
            barrier(cmd, x.img.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            VkRenderPassBeginInfo lanjut = bi;
            lanjut.renderPass = pass_load;
            vkCmdBeginRenderPass_(cmd, &lanjut, VK_SUBPASS_CONTENTS_INLINE);
        }
        if (c.hapus) {
            VkClearAttachment at[2]{};
            at[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            for (int i = 0; i < 4; i++) at[0].clearValue.color.float32[i] = float((c.rgba >> (8 * i)) & 255) / 255.0f;
            at[1].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            at[1].clearValue.depthStencil.depth = c.z;
            const VkClearRect r{{{c.x * s, c.y * s}, {uint32_t(c.w * s), uint32_t(c.h * s)}}, 0, 1};
            vkCmdClearAttachments_(cmd, 2, at, 1, &r);
        }
    };
    for (size_t i = 0; i < f.batches.size(); i++) {
        while (ke < f.salinan.size() && f.salinan[ke].batch <= i) salin(f.salinan[ke++]);
        const GxBatch &b = f.batches[i];
        const VkPipeline p = pipeline(b.state | (b.bayang ? 1u << 31 : 0));
        const VkDescriptorSet set = descriptor(textures[b.tex ? b.tex->id : 0], b.tex ? b.sampler : 0);
        const VkDescriptorSet peta = b.bayang ? descriptor(textures[b.bayang->id], 16) : VK_NULL_HANDLE;
        if (!p || !set || (b.bayang && !peta)) continue;
        vkCmdBindPipeline_(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        vkCmdBindDescriptorSets_(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
        if (peta) vkCmdBindDescriptorSets_(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, 1, &peta, 0, nullptr);
        if (!terpasang || memcmp(terpasang, &b.tev, sizeof b.tev)) {
            vkCmdPushConstants_(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof b.tev, &b.tev);
            terpasang = &b.tev;
        }
        vkCmdDraw_(cmd, b.count, 1, b.first, 0);
    }
    while (ke < f.salinan.size()) salin(f.salinan[ke++]);
    vkCmdEndRenderPass_(cmd);
    have_image = true;
    shown_w = f.w; shown_h = f.h;
    return true;
}
}  // namespace

bool gpu_init(const GpuDevice &dev) {
    gd = dev;
#define LOAD(n) n##_ = (PFN_##n)gd.gdpa(gd.device, #n); if (!n##_) { host_log("[gpu] %s tidak ada", #n); return false; }
    FUNCS(LOAD)
#undef LOAD
    auto props = (PFN_vkGetPhysicalDeviceMemoryProperties)gd.gipa(gd.instance, "vkGetPhysicalDeviceMemoryProperties");
    if (!props) return false;
    props(gd.physical, &mem_props);
    if (!make_image(color, GX_WIDTH * rff_resolusi(), GX_HEIGHT * rff_resolusi(), VK_FORMAT_R8G8B8A8_UNORM,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT) ||
        !make_image(depth, GX_WIDTH * rff_resolusi(), GX_HEIGHT * rff_resolusi(), VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT) ||
        !make_pass(pass_clear, true) || !make_pass(pass_load, false)) return false;
    const VkImageView views[2] = {color.view, depth.view};
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass = pass_clear; fi.attachmentCount = 2; fi.pAttachments = views;
    fi.width = GX_WIDTH * rff_resolusi(); fi.height = GX_HEIGHT * rff_resolusi(); fi.layers = 1;
    OK(vkCreateFramebuffer_(gd.device, &fi, nullptr, &framebuffer));
    VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    si.codeSize = sizeof k_vert_spv; si.pCode = k_vert_spv;
    OK(vkCreateShaderModule_(gd.device, &si, nullptr, &vert));
    si.codeSize = sizeof k_frag_spv; si.pCode = k_frag_spv;
    OK(vkCreateShaderModule_(gd.device, &si, nullptr, &frag));
    si.codeSize = sizeof k_frag_bayang_spv; si.pCode = k_frag_bayang_spv;
    OK(vkCreateShaderModule_(gd.device, &si, nullptr, &frag_bayang));
    const VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1; li.pBindings = &b;
    OK(vkCreateDescriptorSetLayout_(gd.device, &li, nullptr, &set_layout));
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    const VkPushConstantRange pc{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(TevRumus)};
    const VkDescriptorSetLayout dua_set[2] = {set_layout, set_layout};
    pl.setLayoutCount = 2; pl.pSetLayouts = dua_set; pl.pushConstantRangeCount = 1; pl.pPushConstantRanges = &pc;
    OK(vkCreatePipelineLayout_(gd.device, &pl, nullptr, &layout));
    const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4096};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; pi.maxSets = 4096; pi.poolSizeCount = 1; pi.pPoolSizes = &ps;
    OK(vkCreateDescriptorPool_(gd.device, &pi, nullptr, &pool));
    host_log("[gpu] resolusi=%d (%dx%d)", rff_resolusi(), GX_WIDTH * rff_resolusi(), GX_HEIGHT * rff_resolusi());
    return ready = true;
}

bool gpu_record(VkCommandBuffer cmd, unsigned slot, VkImage target, VkExtent2D extent, const GxFrame *frame) {
    if (!ready) return false;
    tick++;
    if (frame) {
        evict();
        if (!render(cmd, slot % GPU_SLOTS, *frame)) return false;
    }
    if (!have_image) return false;
    const VkClearColorValue black{{0, 0, 0, 1}};
    const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage_(cmd, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
    barrier(cmd, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const int W = int(extent.width), H = int(extent.height);
    int dw = rff_layar_lebar() ? H * 16 / 9 : H * 4 / 3;
    if (dw > W) dw = W;
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {shown_w * rff_resolusi(), shown_h * rff_resolusi(), 1};
    blit.dstOffsets[0] = {(W - dw) / 2, 0, 0};
    blit.dstOffsets[1] = {(W - dw) / 2 + dw, H, 1};
    vkCmdBlitImage_(cmd, color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    1, &blit, VK_FILTER_LINEAR);
    return true;
}
