// Uji renderer di PC (lavapipe): kirim perintah GX buatan, gambar lewat gpu.cpp, simpan PPM.
// g++ -std=gnu++17 -Iruntime sim/gputest.cpp runtime/gx.cpp runtime/gpu.cpp -ldl -lpthread
#include "host.h"
#include "gpu.h"
#include <dlfcn.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cstdarg>
static uint8_t ram[1<<20];
extern "C" void host_log(const char*f,...){va_list a;va_start(a,f);vprintf(f,a);puts("");va_end(a);}
#include <chrono>
uint64_t host_us(void) { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
extern "C" const uint8_t *guest_ptr(uint32_t a, uint32_t n){uint32_t o=a&0x1FFFFFFF; return o+n<=sizeof ram?ram+o:nullptr;}
static std::vector<uint8_t> s;
static void u8(int v){s.push_back(v);} static void u16(int v){u8(v>>8);u8(v);} static void u32(uint32_t v){u16(v>>16);u16(v);}
static void f32(float f){uint32_t v;memcpy(&v,&f,4);u32(v);}
static void bp(int r,uint32_t v){u8(0x61);u32((r<<24)|v);} static void cp(int r,uint32_t v){u8(8);u8(r);u32(v);}
static void xfm(int at,std::vector<float> v){u8(0x10);u16(v.size()-1);u16(at);for(float f:v)f32(f);}
static void send(){for(size_t i=0;i<s.size();i++)gx_write(&s[i],1);s.clear();}
int main(){
  gx_reset();
  // tekstur RGB5A3 8x8 kotak-kotak di 0x1000
  for(int b=0;b<4;b++)for(int i=0;i<16;i++){int x=(b&1)*4+i%4,y=(b>>1)*4+i/4;int c=((x^y)&1)?0xFFFF:(0x8000|(31<<10));ram[0x1000+b*32+i*2]=c>>8;ram[0x1000+b*32+i*2+1]=c;}
  xfm(0,{1,0,0,0, 0,1,0,0, 0,0,1,0});
  xfm(0x101A,{320,-240,16777215,342+320,342+240,16777215});
  xfm(0x1020,{2.f/640,-1, -2.f/480,1, -0.5f,-0.5f}); u8(0x10);u16(0);u16(0x1026);u32(1);
  u8(0x10);u16(0);u16(0x100E);u32(1);
  bp(0x4A,(479<<10)|639); bp(0x41,(4<<8)|(5<<5)|1|0x18); bp(0x40,0x17);
  // kuad berwarna: posisi f32 xyz, warna rgba8
  cp(0x50,(1<<9)|(1<<13)); cp(0x60,0); cp(0x70,1|(4<<1)|(5<<14));
  auto q=[&](float x,float y,uint32_t c){f32(x);f32(y);f32(0);u32(c);};
  u8(0x80);u16(4); q(20,20,0xFF0000FF);q(300,20,0x00FF00FF);q(300,200,0x0000FFFF);q(20,200,0xFFFFFFFF);
  // kuad bertekstur
  bp(0x00,1); bp(0x28,0x40); bp(0x88,7|(7<<10)|(5<<20)); bp(0x94,0x1000>>5); bp(0x80,1|(1<<2));
  cp(0x50,(1<<9)|(1<<13)); cp(0x60,1); cp(0x70,1|(4<<1)|(5<<14)|(1<<21)|(4<<22));
  auto t=[&](float x,float y,float u,float v){f32(x);f32(y);f32(0);u32(0xFFFFFFFF);f32(u);f32(v);};
  u8(0x98);u16(4); t(340,100,0,0);t(600,100,2,0);t(340,400,0,2);t(600,400,2,2);
  bp(0x4F,(255<<8)|0); bp(0x50,0); bp(0x52,(1<<14)|(1<<11)); send();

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
  GxFrame fr; bool fresh=gx_take_frame(fr);
  printf("frame=%d vertex=%zu batch=%zu\n",fresh,fr.vertices.size(),fr.batches.size());
  shot(0,&fr,"/tmp/gpu1.ppm");
  // frame 2 tanpa hapus: kuad putih di atas frame 1 (menguji muat ulang EFB dan cache tekstur)
  cp(0x50,(1<<9)|(1<<13)); cp(0x60,0); cp(0x70,1|(4<<1)|(5<<14)); bp(0x00,0); bp(0x28,0);
  u8(0x80);u16(4); q(250,250,0xFFFF00FF);q(400,250,0xFFFF00FF);q(400,350,0xFFFF00FF);q(250,350,0xFFFF00FF);
  bp(0x52,1<<14); send();
  // bp 0x52 pertama memakai clear, jadi frame ini dimulai kosong
  if(gx_take_frame(fr)) shot(1,&fr,"/tmp/gpu2.ppm");
  u8(0x80);u16(4); q(50,350,0x00FFFFFF);q(150,350,0x00FFFFFF);q(150,420,0x00FFFFFF);q(50,420,0x00FFFFFF);
  bp(0x52,1<<14); send();
  if(gx_take_frame(fr)) { printf("frame3 clear=%d\n",fr.clear); shot(0,&fr,"/tmp/gpu3.ppm"); }
  shot(1,nullptr,"/tmp/gpu4.ppm");
}
