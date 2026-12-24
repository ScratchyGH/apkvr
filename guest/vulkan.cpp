#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <sys/system_properties.h>
#include <android/log.h>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <mutex>
#include <thread>
#include <shared_mutex>
#include <unordered_map>
#include <vector>
#define OUT extern "C" __attribute__((visibility("default")))
#define HOST(n) extern "C" std::remove_pointer_t<PFN_##n> host_##n
HOST(vkGetInstanceProcAddr);HOST(vkGetDeviceProcAddr);HOST(vkGetPhysicalDeviceProperties);HOST(vkGetPhysicalDeviceProperties2);HOST(vkGetPhysicalDeviceProperties2KHR);
HOST(vkCreateImage);HOST(vkDestroyImage);HOST(vkCreateImageView);HOST(vkCreateSampler);HOST(vkGetDeviceImageMemoryRequirements);HOST(vkGetDeviceImageMemoryRequirementsKHR);
HOST(vkCmdPipelineBarrier);HOST(vkCmdPipelineBarrier2);HOST(vkCmdPipelineBarrier2KHR);HOST(vkCmdWaitEvents);HOST(vkCmdWaitEvents2);HOST(vkCmdWaitEvents2KHR);HOST(vkCmdSetEvent2);HOST(vkCmdSetEvent2KHR);
HOST(vkCmdCopyBufferToImage);HOST(vkCmdCopyBufferToImage2);HOST(vkCmdCopyBufferToImage2KHR);HOST(vkCmdCopyImageToBuffer);HOST(vkCmdCopyImageToBuffer2);HOST(vkCmdCopyImageToBuffer2KHR);
HOST(vkCmdCopyImage);HOST(vkCmdCopyImage2);HOST(vkCmdCopyImage2KHR);HOST(vkCmdBlitImage);HOST(vkCmdBlitImage2);HOST(vkCmdBlitImage2KHR);HOST(vkAllocateMemory);
HOST(vkCreateGraphicsPipelines);HOST(vkCreateComputePipelines);HOST(vkDestroyDevice);
extern "C" std::remove_pointer_t<PFN_vkCreatePipelineCache> vkCreatePipelineCache;
extern "C" std::remove_pointer_t<PFN_vkGetPipelineCacheData> vkGetPipelineCacheData;
extern "C" std::remove_pointer_t<PFN_vkDestroyPipelineCache> vkDestroyPipelineCache;
struct Limits{int texture=0,filter=0,samples=0;};
static const Limits& limits(){
static const Limits v=[]{
Limits l;
char s[PROP_VALUE_MAX]{};
__system_property_get("debug.refract.apkvr_limits",s);
sscanf(s,"%d,%d,%d",&l.texture,&l.filter,&l.samples);
if(l.texture||l.filter||l.samples)__android_log_print(ANDROID_LOG_INFO,"apkvr","limits: textures %d, filtering %d, samples %d",l.texture,l.filter,l.samples);
return l;
}();
return v;
}
static std::shared_mutex lock;
static std::unordered_map<VkImage,uint32_t> images;
static std::atomic<int> count{0};
static std::atomic<uint64_t> total{0};
static uint32_t dropped(VkImage i){
if(!count.load(std::memory_order_acquire))return 0;
std::shared_lock g(lock);
auto f=images.find(i);
return f==images.end()?0:f->second;
}
static bool compressed(VkFormat f){
int v=(int)f;
return (v>=131&&v<=184)||(v>=1000066000&&v<=1000066013);
}
static uint32_t plan(const VkImageCreateInfo& c){
uint32_t cap=(uint32_t)std::max(0,limits().texture),side=std::max(c.extent.width,c.extent.height);
if(!cap||side<=cap||c.mipLevels<2||c.imageType!=VK_IMAGE_TYPE_2D||c.tiling!=VK_IMAGE_TILING_OPTIMAL||!compressed(c.format))return 0;
if(c.usage&~(VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return 0;
if(c.flags&(VK_IMAGE_CREATE_SPARSE_BINDING_BIT|VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT|VK_IMAGE_CREATE_SPARSE_ALIASED_BIT|VK_IMAGE_CREATE_ALIAS_BIT))return 0;
for(auto* n=(const VkBaseInStructure*)c.pNext;n;n=n->pNext)if(n->sType!=VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO)return 0;
uint32_t s=0;
while((side>>s)>cap&&s+1<c.mipLevels)s++;
return s;
}
static VkImageCreateInfo smaller(const VkImageCreateInfo& c,uint32_t s){
VkImageCreateInfo o=c;
o.extent.width=std::max(1u,c.extent.width>>s);
o.extent.height=std::max(1u,c.extent.height>>s);
o.mipLevels-=s;
return o;
}
static bool shift(VkImageSubresourceRange& r,uint32_t s){
if(!s)return true;
uint32_t end=r.levelCount==VK_REMAINING_MIP_LEVELS?UINT32_MAX:r.baseMipLevel+r.levelCount;
if(end<=s)return false;
r.baseMipLevel=std::max(r.baseMipLevel,s)-s;
if(end!=UINT32_MAX)r.levelCount=end-s-r.baseMipLevel;
return true;
}
static bool shift(VkImageSubresourceLayers& r,uint32_t s){
if(r.mipLevel<s)return false;
r.mipLevel-=s;
return true;
}
template<class T>static bool barriers(const T* p,uint32_t& n,std::vector<T>& out){
bool any=false;
for(uint32_t i=0;i<n;i++)any|=dropped(p[i].image)!=0;
if(!any)return false;
for(uint32_t i=0;i<n;i++){
T b=p[i];
if(shift(b.subresourceRange,dropped(b.image)))out.push_back(b);
}
n=(uint32_t)out.size();
return true;
}
struct Dependency{
VkDependencyInfo info;
std::vector<VkImageMemoryBarrier2> list;
explicit Dependency(const VkDependencyInfo& d):info(d){if(barriers(d.pImageMemoryBarriers,info.imageMemoryBarrierCount,list))info.pImageMemoryBarriers=list.data();}
Dependency(const Dependency&)=delete;
};
template<class T>static std::vector<T> regions(const T* p,uint32_t n,uint32_t s){
std::vector<T> out;
for(uint32_t i=0;i<n;i++){
T r=p[i];
if(shift(r.imageSubresource,s))out.push_back(r);
}
return out;
}
template<class T>static std::vector<T> pairs(const T* p,uint32_t n,uint32_t a,uint32_t b){
std::vector<T> out;
for(uint32_t i=0;i<n;i++){
T r=p[i];
if(shift(r.srcSubresource,a)&&shift(r.dstSubresource,b))out.push_back(r);
}
return out;
}
static void adjust(VkPhysicalDeviceProperties& p){
if(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU)p.deviceType=VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
if(int n=limits().samples){
VkSampleCountFlags m=(VkSampleCountFlags)(n*2-1);
auto& l=p.limits;
for(auto* f:{&l.framebufferColorSampleCounts,&l.framebufferDepthSampleCounts,&l.framebufferStencilSampleCounts,&l.framebufferNoAttachmentsSampleCounts})*f&=m;
}
}
OUT void vkGetPhysicalDeviceProperties(VkPhysicalDevice d,VkPhysicalDeviceProperties* p){host_vkGetPhysicalDeviceProperties(d,p);adjust(*p);}
OUT void vkGetPhysicalDeviceProperties2(VkPhysicalDevice d,VkPhysicalDeviceProperties2* p){host_vkGetPhysicalDeviceProperties2(d,p);adjust(p->properties);}
OUT void vkGetPhysicalDeviceProperties2KHR(VkPhysicalDevice d,VkPhysicalDeviceProperties2* p){host_vkGetPhysicalDeviceProperties2KHR(d,p);adjust(p->properties);}
OUT VkResult vkAllocateMemory(VkDevice d,const VkMemoryAllocateInfo* a,const VkAllocationCallbacks* c,VkDeviceMemory* m){
VkResult r=host_vkAllocateMemory(d,a,c,m);
if(r==VK_ERROR_OUT_OF_DEVICE_MEMORY||r==VK_ERROR_OUT_OF_HOST_MEMORY)__android_log_print(ANDROID_LOG_ERROR,"apkvr","out of graphics memory: %llu bytes refused",(unsigned long long)a->allocationSize);
return r;
}
OUT VkResult vkCreateImage(VkDevice d,const VkImageCreateInfo* c,const VkAllocationCallbacks* a,VkImage* i){
uint32_t s=plan(*c);
if(!s)return host_vkCreateImage(d,c,a,i);
VkImageCreateInfo o=smaller(*c,s);
VkResult r=host_vkCreateImage(d,&o,a,i);
if(r==VK_SUCCESS){
std::unique_lock g(lock);
images[*i]=s;
count=(int)images.size();
uint64_t n=++total;
if((n&(n-1))==0)__android_log_print(ANDROID_LOG_INFO,"apkvr","textures reduced: %llu, latest %ux%u to %ux%u",(unsigned long long)n,c->extent.width,c->extent.height,o.extent.width,o.extent.height);
}
return r;
}
OUT void vkDestroyImage(VkDevice d,VkImage i,const VkAllocationCallbacks* a){
if(count){
std::unique_lock g(lock);
if(images.erase(i))count=(int)images.size();
}
host_vkDestroyImage(d,i,a);
}
OUT VkResult vkCreateImageView(VkDevice d,const VkImageViewCreateInfo* c,const VkAllocationCallbacks* a,VkImageView* v){
VkImageViewCreateInfo o=*c;
if(uint32_t s=dropped(c->image);!shift(o.subresourceRange,s)){o.subresourceRange.baseMipLevel=0;o.subresourceRange.levelCount=1;}
return host_vkCreateImageView(d,&o,a,v);
}
OUT VkResult vkCreateSampler(VkDevice d,const VkSamplerCreateInfo* c,const VkAllocationCallbacks* a,VkSampler* v){
VkSamplerCreateInfo o=*c;
if(int f=limits().filter;f&&o.anisotropyEnable){
o.maxAnisotropy=std::min(o.maxAnisotropy,(float)f);
if(f<2)o.anisotropyEnable=VK_FALSE;
}
return host_vkCreateSampler(d,&o,a,v);
}
template<class F>static void requirements(F f,VkDevice d,const VkDeviceImageMemoryRequirements* i,VkMemoryRequirements2* r){
VkDeviceImageMemoryRequirements o=*i;
VkImageCreateInfo c=smaller(*i->pCreateInfo,plan(*i->pCreateInfo));
o.pCreateInfo=&c;
f(d,&o,r);
}
OUT void vkGetDeviceImageMemoryRequirements(VkDevice d,const VkDeviceImageMemoryRequirements* i,VkMemoryRequirements2* r){requirements(host_vkGetDeviceImageMemoryRequirements,d,i,r);}
OUT void vkGetDeviceImageMemoryRequirementsKHR(VkDevice d,const VkDeviceImageMemoryRequirements* i,VkMemoryRequirements2* r){requirements(host_vkGetDeviceImageMemoryRequirementsKHR,d,i,r);}
OUT void vkCmdPipelineBarrier(VkCommandBuffer c,VkPipelineStageFlags s,VkPipelineStageFlags t,VkDependencyFlags f,uint32_t a,const VkMemoryBarrier* x,uint32_t b,const VkBufferMemoryBarrier* y,uint32_t n,const VkImageMemoryBarrier* z){
std::vector<VkImageMemoryBarrier> v;
if(barriers(z,n,v))z=v.data();
host_vkCmdPipelineBarrier(c,s,t,f,a,x,b,y,n,z);
}
OUT void vkCmdWaitEvents(VkCommandBuffer c,uint32_t e,const VkEvent* w,VkPipelineStageFlags s,VkPipelineStageFlags t,uint32_t a,const VkMemoryBarrier* x,uint32_t b,const VkBufferMemoryBarrier* y,uint32_t n,const VkImageMemoryBarrier* z){
std::vector<VkImageMemoryBarrier> v;
if(barriers(z,n,v))z=v.data();
host_vkCmdWaitEvents(c,e,w,s,t,a,x,b,y,n,z);
}
OUT void vkCmdPipelineBarrier2(VkCommandBuffer c,const VkDependencyInfo* i){Dependency d(*i);host_vkCmdPipelineBarrier2(c,&d.info);}
OUT void vkCmdPipelineBarrier2KHR(VkCommandBuffer c,const VkDependencyInfo* i){Dependency d(*i);host_vkCmdPipelineBarrier2KHR(c,&d.info);}
OUT void vkCmdSetEvent2(VkCommandBuffer c,VkEvent e,const VkDependencyInfo* i){Dependency d(*i);host_vkCmdSetEvent2(c,e,&d.info);}
OUT void vkCmdSetEvent2KHR(VkCommandBuffer c,VkEvent e,const VkDependencyInfo* i){Dependency d(*i);host_vkCmdSetEvent2KHR(c,e,&d.info);}
template<class F>static void waits(F f,VkCommandBuffer c,uint32_t n,const VkEvent* e,const VkDependencyInfo* i){
std::vector<std::vector<VkImageMemoryBarrier2>> keep(n);
std::vector<VkDependencyInfo> v(i,i+n);
for(uint32_t k=0;k<n;k++)if(barriers(i[k].pImageMemoryBarriers,v[k].imageMemoryBarrierCount,keep[k]))v[k].pImageMemoryBarriers=keep[k].data();
f(c,n,e,v.data());
}
OUT void vkCmdWaitEvents2(VkCommandBuffer c,uint32_t n,const VkEvent* e,const VkDependencyInfo* i){waits(host_vkCmdWaitEvents2,c,n,e,i);}
OUT void vkCmdWaitEvents2KHR(VkCommandBuffer c,uint32_t n,const VkEvent* e,const VkDependencyInfo* i){waits(host_vkCmdWaitEvents2KHR,c,n,e,i);}
OUT void vkCmdCopyBufferToImage(VkCommandBuffer c,VkBuffer b,VkImage i,VkImageLayout l,uint32_t n,const VkBufferImageCopy* r){
uint32_t s=dropped(i);
if(!s)return host_vkCmdCopyBufferToImage(c,b,i,l,n,r);
auto v=regions(r,n,s);
if(!v.empty())host_vkCmdCopyBufferToImage(c,b,i,l,(uint32_t)v.size(),v.data());
}
OUT void vkCmdCopyImageToBuffer(VkCommandBuffer c,VkImage i,VkImageLayout l,VkBuffer b,uint32_t n,const VkBufferImageCopy* r){
uint32_t s=dropped(i);
if(!s)return host_vkCmdCopyImageToBuffer(c,i,l,b,n,r);
auto v=regions(r,n,s);
if(!v.empty())host_vkCmdCopyImageToBuffer(c,i,l,b,(uint32_t)v.size(),v.data());
}
template<class F,class T>static void buffered(F f,VkCommandBuffer c,const T* i,VkImage image){
uint32_t s=dropped(image);
if(!s)return f(c,i);
auto v=regions(i->pRegions,i->regionCount,s);
T o=*i;
o.regionCount=(uint32_t)v.size();
o.pRegions=v.data();
if(!v.empty())f(c,&o);
}
OUT void vkCmdCopyBufferToImage2(VkCommandBuffer c,const VkCopyBufferToImageInfo2* i){buffered(host_vkCmdCopyBufferToImage2,c,i,i->dstImage);}
OUT void vkCmdCopyBufferToImage2KHR(VkCommandBuffer c,const VkCopyBufferToImageInfo2* i){buffered(host_vkCmdCopyBufferToImage2KHR,c,i,i->dstImage);}
OUT void vkCmdCopyImageToBuffer2(VkCommandBuffer c,const VkCopyImageToBufferInfo2* i){buffered(host_vkCmdCopyImageToBuffer2,c,i,i->srcImage);}
OUT void vkCmdCopyImageToBuffer2KHR(VkCommandBuffer c,const VkCopyImageToBufferInfo2* i){buffered(host_vkCmdCopyImageToBuffer2KHR,c,i,i->srcImage);}
OUT void vkCmdCopyImage(VkCommandBuffer c,VkImage a,VkImageLayout x,VkImage b,VkImageLayout y,uint32_t n,const VkImageCopy* r){
uint32_t s=dropped(a),t=dropped(b);
if(!s&&!t)return host_vkCmdCopyImage(c,a,x,b,y,n,r);
auto v=pairs(r,n,s,t);
if(!v.empty())host_vkCmdCopyImage(c,a,x,b,y,(uint32_t)v.size(),v.data());
}
OUT void vkCmdBlitImage(VkCommandBuffer c,VkImage a,VkImageLayout x,VkImage b,VkImageLayout y,uint32_t n,const VkImageBlit* r,VkFilter f){
uint32_t s=dropped(a),t=dropped(b);
if(!s&&!t)return host_vkCmdBlitImage(c,a,x,b,y,n,r,f);
auto v=pairs(r,n,s,t);
if(!v.empty())host_vkCmdBlitImage(c,a,x,b,y,(uint32_t)v.size(),v.data(),f);
}
template<class F,class T>static void copied(F f,VkCommandBuffer c,const T* i){
uint32_t s=dropped(i->srcImage),t=dropped(i->dstImage);
if(!s&&!t)return f(c,i);
auto v=pairs(i->pRegions,i->regionCount,s,t);
T o=*i;
o.regionCount=(uint32_t)v.size();
o.pRegions=v.data();
if(!v.empty())f(c,&o);
}
OUT void vkCmdCopyImage2(VkCommandBuffer c,const VkCopyImageInfo2* i){copied(host_vkCmdCopyImage2,c,i);}
OUT void vkCmdCopyImage2KHR(VkCommandBuffer c,const VkCopyImageInfo2* i){copied(host_vkCmdCopyImage2KHR,c,i);}
OUT void vkCmdBlitImage2(VkCommandBuffer c,const VkBlitImageInfo2* i){copied(host_vkCmdBlitImage2,c,i);}
OUT void vkCmdBlitImage2KHR(VkCommandBuffer c,const VkBlitImageInfo2* i){copied(host_vkCmdBlitImage2KHR,c,i);}
struct Shelf{
std::mutex door;
VkDevice device=VK_NULL_HANDLE;
VkPipelineCache cache=VK_NULL_HANDLE;
std::atomic<uint32_t> made{0};
uint32_t kept=0;
bool tried=false,working=false;
char file[128]{};
};
static Shelf shelf;
static void keepShelf(){
std::lock_guard g(shelf.door);
uint32_t now=shelf.made;
if(!shelf.cache||now==shelf.kept)return;
size_t n=0;
VkResult r=vkGetPipelineCacheData(shelf.device,shelf.cache,&n,nullptr);
if(r!=VK_SUCCESS||n<32||n>(256u<<20)){__android_log_print(ANDROID_LOG_INFO,"apkvr","shaders not kept: %d, %zu bytes",(int)r,n);shelf.kept=now;return;}
std::vector<char> b(n);
if(vkGetPipelineCacheData(shelf.device,shelf.cache,&n,b.data())!=VK_SUCCESS)return;
char part[140];
snprintf(part,sizeof(part),"%s.part",shelf.file);
FILE* f=fopen(part,"wb");
if(!f){__android_log_print(ANDROID_LOG_INFO,"apkvr","shaders not kept: %s",strerror(errno));shelf.kept=now;return;}
bool ok=fwrite(b.data(),1,n,f)==n;
ok=!fclose(f)&&ok;
if(ok&&!rename(part,shelf.file)){
shelf.kept=now;
__android_log_print(ANDROID_LOG_INFO,"apkvr","shaders kept: %u pipelines, %zu KB",now,n>>10);
}else remove(part);
}
static VkPipelineCache shelfFor(VkDevice d,VkPipelineCache own){
std::lock_guard g(shelf.door);
if(!shelf.tried){
shelf.tried=true;
char dir[PROP_VALUE_MAX]{};
__system_property_get("debug.refract.apkvr_shaders",dir);
if(!*dir)return own;
snprintf(shelf.file,sizeof(shelf.file),"%s/apkvr-shaders.bin",dir);
std::vector<char> b;
if(FILE* f=fopen(shelf.file,"rb")){
fseek(f,0,SEEK_END);
long n=ftell(f);
fseek(f,0,SEEK_SET);
if(n>=32&&n<=(256<<20)){
b.resize((size_t)n);
if(fread(b.data(),1,b.size(),f)!=b.size())b.clear();
}
fclose(f);
}
VkPipelineCacheCreateInfo c{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,nullptr,0,b.size(),b.data()};
if(vkCreatePipelineCache(d,&c,nullptr,&shelf.cache)!=VK_SUCCESS){
c.initialDataSize=0;
c.pInitialData=nullptr;
if(vkCreatePipelineCache(d,&c,nullptr,&shelf.cache)!=VK_SUCCESS)shelf.cache=VK_NULL_HANDLE;
}
shelf.device=d;
__android_log_print(ANDROID_LOG_INFO,"apkvr","shaders from last time: %zu KB",b.size()>>10);
if(shelf.cache&&!shelf.working){
shelf.working=true;
std::thread([]{for(;;){std::this_thread::sleep_for(std::chrono::seconds(6));keepShelf();}}).detach();
}
}
return shelf.cache&&shelf.device==d?shelf.cache:own;
}
OUT VkResult vkCreateGraphicsPipelines(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo* i,const VkAllocationCallbacks* a,VkPipeline* p){
VkResult r=host_vkCreateGraphicsPipelines(d,shelfFor(d,c),n,i,a,p);
shelf.made+=n;
return r;
}
OUT VkResult vkCreateComputePipelines(VkDevice d,VkPipelineCache c,uint32_t n,const VkComputePipelineCreateInfo* i,const VkAllocationCallbacks* a,VkPipeline* p){
VkResult r=host_vkCreateComputePipelines(d,shelfFor(d,c),n,i,a,p);
shelf.made+=n;
return r;
}
OUT void vkDestroyDevice(VkDevice d,const VkAllocationCallbacks* a){
{
std::lock_guard g(shelf.door);
if(shelf.device==d){
if(shelf.cache)vkDestroyPipelineCache(d,shelf.cache,nullptr);
shelf.cache=VK_NULL_HANDLE;
shelf.device=VK_NULL_HANDLE;
shelf.tried=false;
shelf.kept=0;
}
}
host_vkDestroyDevice(d,a);
}
OUT PFN_vkVoidFunction vkGetInstanceProcAddr(VkInstance,const char*);
OUT PFN_vkVoidFunction vkGetDeviceProcAddr(VkDevice,const char*);
static PFN_vkVoidFunction mine(const char* name){
struct Item{const char* name;PFN_vkVoidFunction f;};
#define X(n) {#n,(PFN_vkVoidFunction)n},
static const Item list[]{
#include "wrapped.inc"
};
for(auto& i:list)if(!strcmp(i.name,name))return i.f;
return nullptr;
}
OUT PFN_vkVoidFunction vkGetInstanceProcAddr(VkInstance i,const char* n){
auto f=host_vkGetInstanceProcAddr(i,n);
auto m=f?mine(n):nullptr;
return m?m:f;
}
OUT PFN_vkVoidFunction vkGetDeviceProcAddr(VkDevice d,const char* n){
auto f=host_vkGetDeviceProcAddr(d,n);
auto m=f?mine(n):nullptr;
return m?m:f;
}
