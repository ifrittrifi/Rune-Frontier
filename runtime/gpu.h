// Renderer Vulkan untuk daftar gambar GX. Tidak bergantung pada MesaBO2, jadi bisa diuji di PC.
#pragma once
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include "gx_frame.h"
#include <vulkan/vulkan_core.h>

struct GpuDevice {
    VkInstance instance;
    VkPhysicalDevice physical;
    VkDevice device;
    PFN_vkGetInstanceProcAddr gipa;
    PFN_vkGetDeviceProcAddr gdpa;
};
#define GPU_SLOTS 2
bool gpu_init(const GpuDevice &dev);
// Rekam ke cmd: gambar `frame` (boleh NULL bila tidak ada frame baru), lalu salin EFB ke `target`
// (layout TRANSFER_DST_OPTIMAL) dengan rasio 4:3. slot = frame in flight yang sudah selesai dipakai GPU.
// false = belum ada apa pun untuk ditampilkan.
bool gpu_record(VkCommandBuffer cmd, unsigned slot, VkImage target, VkExtent2D extent, const GxFrame *frame);
