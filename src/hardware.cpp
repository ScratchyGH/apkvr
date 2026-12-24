#include "hardware.h"
#include <dxgi1_4.h>
#include <vulkan/vulkan.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static int rank(const VkPhysicalDeviceProperties& p){
if(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU)return 1;
if(p.vendorID==0x10de)return 4;
return p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU?3:2;
}
Hardware readHardware(){
Hardware h;
MEMORYSTATUSEX m{};
m.dwLength=sizeof(m);
GlobalMemoryStatusEx(&m);
h.memory=m.ullTotalPhys;
HMODULE dll=LoadLibraryW(L"vulkan-1.dll");
auto get=dll?(PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(dll,"vkGetInstanceProcAddr"):nullptr;
auto create=get?(PFN_vkCreateInstance)(void*)get(nullptr,"vkCreateInstance"):nullptr;
if(!create)return h;
VkApplicationInfo a{VK_STRUCTURE_TYPE_APPLICATION_INFO,nullptr,"apkvr",1,"apkvr",1,VK_API_VERSION_1_1};
VkInstanceCreateInfo c{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,nullptr,0,&a,0,nullptr,0,nullptr};
VkInstance i=nullptr;
if(create(&c,nullptr,&i)!=VK_SUCCESS)return h;
auto list=(PFN_vkEnumeratePhysicalDevices)(void*)get(i,"vkEnumeratePhysicalDevices");
auto about=(PFN_vkGetPhysicalDeviceProperties)(void*)get(i,"vkGetPhysicalDeviceProperties");
auto heaps=(PFN_vkGetPhysicalDeviceMemoryProperties)(void*)get(i,"vkGetPhysicalDeviceMemoryProperties");
auto close=(PFN_vkDestroyInstance)(void*)get(i,"vkDestroyInstance");
uint32_t n=16;
VkPhysicalDevice d[16];
int best=0;
if(list(i,&n,d)>=0)for(uint32_t k=0;k<n;k++){
VkPhysicalDeviceProperties p{};
about(d[k],&p);
if(p.apiVersion<VK_API_VERSION_1_1||rank(p)<=best)continue;
best=rank(p);
VkPhysicalDeviceMemoryProperties q{};
heaps(d[k],&q);
h.vulkan=true;
h.software=best==1;
h.name=p.deviceName;
h.video=0;
for(uint32_t j=0;j<q.memoryHeapCount;j++)if(q.memoryHeaps[j].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)h.video=std::max<uint64_t>(h.video,q.memoryHeaps[j].size);
if(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)h.video=std::min<uint64_t>(h.video,std::min<uint64_t>(h.memory/3,3ull<<30));
}
close(i,nullptr);
if(!h.software)FreeLibrary(dll);
h.level=startLevel(h);
return h;
}
fs::path softwareDriver(){
fs::path best;
for(auto v:{L"ProgramFiles(x86)",L"ProgramFiles",L"LOCALAPPDATA"}){
wchar_t root[MAX_PATH];
DWORD n=GetEnvironmentVariableW(v,root,MAX_PATH);
if(!n||n>=MAX_PATH)continue;
for(auto app:{L"Microsoft\\Edge\\Application",L"Google\\Chrome\\Application",L"Microsoft\\EdgeWebView\\Application",L"BraveSoftware\\Brave-Browser\\Application"}){
std::error_code ec;
for(auto& d:fs::directory_iterator(fs::path(root)/app,ec)){
std::error_code e;
if(fs::exists(d.path()/L"vk_swiftshader.dll",e)&&fs::exists(d.path()/L"vk_swiftshader_icd.json",e)&&fs::exists(d.path()/L"vulkan-1.dll",e))best=d.path();
}
if(!best.empty())return best;
}
}
return best;
}
void useSoftware(const fs::path& driver){
std::wstring json=(driver/L"vk_swiftshader_icd.json").wstring();
SetEnvironmentVariableW(L"VK_DRIVER_FILES",json.c_str());
SetEnvironmentVariableW(L"VK_ICD_FILENAMES",json.c_str());
wchar_t path[32768];
DWORD n=GetEnvironmentVariableW(L"PATH",path,32768);
SetEnvironmentVariableW(L"PATH",((n&&n<32768?std::wstring(path,n)+L";":L"")+driver.wstring()).c_str());
}
uint64_t memoryLeft(){
MEMORYSTATUSEX m{};
m.dwLength=sizeof(m);
return GlobalMemoryStatusEx(&m)?m.ullAvailPageFile:UINT64_MAX;
}
uint64_t memoryFree(){
MEMORYSTATUSEX m{};
m.dwLength=sizeof(m);
return GlobalMemoryStatusEx(&m)?m.ullAvailPhys:UINT64_MAX;
}
struct OpenAdapter{LUID id;UINT handle;};
struct VideoMemory{HANDLE process;UINT adapter;UINT group;UINT64 budget,usage,reserved,available;UINT index;};
bool videoFull(HANDLE process){
static std::vector<UINT> adapters=[]{
std::vector<UINT> out;
HMODULE g=LoadLibraryW(L"gdi32.dll");
auto open=(LONG(APIENTRY*)(OpenAdapter*))(void*)GetProcAddress(g,"D3DKMTOpenAdapterFromLuid");
ComPtr<IDXGIFactory1> f;
if(!open||FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f))))return out;
ComPtr<IDXGIAdapter1> a;
for(UINT i=0;f->EnumAdapters1(i,a.ReleaseAndGetAddressOf())==S_OK;i++){
DXGI_ADAPTER_DESC1 d{};
a->GetDesc1(&d);
OpenAdapter o{d.AdapterLuid,0};
if(!(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)&&open(&o)>=0)out.push_back(o.handle);
}
return out;
}();
auto query=(LONG(APIENTRY*)(VideoMemory*))(void*)GetProcAddress(GetModuleHandleW(L"gdi32.dll"),"D3DKMTQueryVideoMemoryInfo");
if(!query)return false;
for(UINT a:adapters){
VideoMemory v{};
v.process=process;
v.adapter=a;
if(query(&v)>=0&&v.budget>(64ull<<20)&&v.usage>v.budget/100*97)return true;
}
return false;
}
