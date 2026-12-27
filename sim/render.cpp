// Gambar frame yang direkam simulasi (frameNN.bin) lewat gpu.cpp di lavapipe, simpan PPM.
// Pakai: render frame00.bin ...
#include "host.h"
#include "gpu.h"
#include <dlfcn.h>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <string>
#include <map>
extern "C" void host_log(const char*f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
#include <chrono>
uint64_t host_us(void) { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
extern "C" const uint8_t *guest_ptr(uint32_t, uint32_t){return nullptr;}
static bool load(const char*path,GxFrame&fr){
  FILE*f=fopen(path,"rb"); if(!f) return false;
  auto get=[&](void*p,size_t n){return fread(p,1,n,f)==n;};
  uint32_t h[6]; bool ok=get(h,sizeof h); if(!ok){fclose(f);return false;}
  fr.clear=h[0]; fr.clear_rgba=h[1]; fr.w=h[2]; fr.h=h[3]; fr.vertices.resize(h[4]); fr.batches.resize(h[5]);
  ok=get(fr.vertices.data(),h[4]*sizeof(GxVertex));
  std::map<uint64_t,std::shared_ptr<GxTexture>> tex;
  for(auto&b:fr.batches){
    uint32_t v[7]; if(!get(v,sizeof v)) break;
    b.first=v[0]; b.count=v[1]; b.state=v[2]; b.sampler=v[3];
    if(!get(&b.tev,sizeof b.tev)) break;
    if(v[4]){
    uint64_t id; get(&id,8); uint8_t mode=0; get(&mode,1); auto&t=tex[id];
    if(!t){ t=std::make_shared<GxTexture>(); t->id=id; t->w=v[5]; t->h=v[6]; t->salin=mode; if(!mode){ t->px.resize((size_t)v[5]*v[6]); get(t->px.data(),t->px.size()*4); } }
    b.tex=t;
    }
    uint64_t sid=0; uint32_t sv[3]={}; get(&sid,8); get(sv,sizeof sv);
    if(sid){ auto&t=tex[sid]; if(!t){ t=std::make_shared<GxTexture>(); t->id=sid; t->w=sv[0]; t->h=sv[1]; t->salin=sv[2]; } b.bayang=t; }
  }
  uint32_t ns=0; get(&ns,4); fr.salinan.resize(ns);
  for(auto&c:fr.salinan){
    uint32_t v[9]; uint64_t id; uint8_t mode; if(!(get(v,sizeof v)&&get(&c.z,4)&&get(&id,8)&&get(&mode,1))) break;
    c.batch=v[0]; c.x=v[1]; c.y=v[2]; c.w=v[3]; c.h=v[4]; c.hapus=v[5]; c.sekali=0; c.rgba=v[6];
    if(!id) continue;
    auto&t=tex[id]; if(!t){ t=std::make_shared<GxTexture>(); t->id=id; t->w=v[7]; t->h=v[8]; t->salin=mode; }
    c.tujuan=t;
  }
  fclose(f); return ok;
}
int main(int argc,char**argv){
  auto gipa=(PFN_vkGetInstanceProcAddr)dlsym(dlopen("libvulkan.so.1",RTLD_NOW),"vkGetInstanceProcAddr");
#define I(n) auto n=(PFN_##n)gipa(inst,#n);
#define CHECK(x) do{VkResult r=(x); if(r){printf("vk %d baris %d\n",r,__LINE__);return 1;}}while(0)
  VkInstance inst=VK_NULL_HANDLE;
  auto ci_=(PFN_vkCreateInstance)gipa(inst,"vkCreateInstance");
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion=VK_API_VERSION_1_1;
  VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.pApplicationInfo=&app; CHECK(ci_(&ic,nullptr,&inst));
  I(vkEnumeratePhysicalDevices) I(vkCreateDevice) I(vkGetDeviceProcAddr)
  uint32_t n=1; VkPhysicalDevice pd; vkEnumeratePhysicalDevices(inst,&n,&pd);
  float pr=1; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueCount=1; qi.pQueuePriorities=&pr;
  VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dc.queueCreateInfoCount=1; dc.pQueueCreateInfos=&qi;
  VkDevice dev; CHECK(vkCreateDevice(pd,&dc,nullptr,&dev));
#define D(n) auto n=(PFN_##n)vkGetDeviceProcAddr(dev,#n);
  D(vkGetDeviceQueue) D(vkCreateCommandPool) D(vkAllocateCommandBuffers) D(vkBeginCommandBuffer) D(vkEndCommandBuffer)
  D(vkQueueSubmit) D(vkQueueWaitIdle) D(vkCreateImage) D(vkGetImageMemoryRequirements) D(vkAllocateMemory) D(vkBindImageMemory)
  D(vkCreateBuffer) D(vkGetBufferMemoryRequirements) D(vkBindBufferMemory) D(vkMapMemory) D(vkCmdPipelineBarrier) D(vkCmdCopyImageToBuffer)
  if(!gpu_init({inst,pd,dev,gipa,vkGetDeviceProcAddr})) return 1;
  const VkExtent2D ext{1280,720};
  VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; im.imageType=VK_IMAGE_TYPE_2D; im.format=VK_FORMAT_B8G8R8A8_UNORM;
  im.extent={ext.width,ext.height,1}; im.mipLevels=1; im.arrayLayers=1; im.samples=VK_SAMPLE_COUNT_1_BIT;
  im.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VkImage target; CHECK(vkCreateImage(dev,&im,nullptr,&target));
  VkPhysicalDeviceMemoryProperties mp; ((PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst,"vkGetPhysicalDeviceMemoryProperties"))(pd,&mp);
  auto type=[&](uint32_t bits,VkMemoryPropertyFlags w){for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((bits>>i&1)&&(mp.memoryTypes[i].propertyFlags&w)==w)return i;return 0u;};
  VkMemoryRequirements mr; vkGetImageMemoryRequirements(dev,target,&mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,mr.size,type(mr.memoryTypeBits,0)};
  VkDeviceMemory m1,m2; CHECK(vkAllocateMemory(dev,&ai,nullptr,&m1)); vkBindImageMemory(dev,target,m1,0);
  VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bc.size=ext.width*ext.height*4; bc.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VkBuffer out; CHECK(vkCreateBuffer(dev,&bc,nullptr,&out)); vkGetBufferMemoryRequirements(dev,out,&mr);
  ai.allocationSize=mr.size; ai.memoryTypeIndex=type(mr.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  CHECK(vkAllocateMemory(dev,&ai,nullptr,&m2)); vkBindBufferMemory(dev,out,m2,0); uint8_t*map; vkMapMemory(dev,m2,0,VK_WHOLE_SIZE,0,(void**)&map);
  VkQueue q_; vkGetDeviceQueue(dev,0,0,&q_);
  VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VkCommandPool pool; vkCreateCommandPool(dev,&pc,nullptr,&pool);
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};
  VkCommandBuffer cmd; vkAllocateCommandBuffers(dev,&ca,&cmd);
  auto shot=[&](unsigned slot,const GxFrame*fr,const char*path){
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; vkBeginCommandBuffer(cmd,&bi);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.image=target;
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED; b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
    bool ok=gpu_record(cmd,slot,target,ext,fr);
    b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT; b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
    VkBufferImageCopy rg{}; rg.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1}; rg.imageExtent={ext.width,ext.height,1};
    vkCmdCopyImageToBuffer(cmd,target,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,out,1,&rg); vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO}; si.commandBufferCount=1; si.pCommandBuffers=&cmd;
    vkQueueSubmit(q_,1,&si,VK_NULL_HANDLE); vkQueueWaitIdle(q_);
    FILE*f=fopen(path,"wb"); fprintf(f,"P6 %u %u 255\n",ext.width,ext.height);
    for(uint32_t i=0;i<ext.width*ext.height;i++){uint8_t p[3]={map[i*4+2],map[i*4+1],map[i*4]};fwrite(p,1,3,f);} fclose(f);
    printf("%s ok=%d\n",path,ok);
  };
  for(int i=1;i<argc;i++){ GxFrame fr; if(!load(argv[i],fr)) continue;
    std::string out=std::string(argv[i])+".ppm"; shot(i&1,&fr,out.c_str()); }
}
