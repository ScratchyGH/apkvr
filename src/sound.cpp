#include "sound.h"
#include "engine.h"
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <thread>
using Microsoft::WRL::ComPtr;
static SoundBoard* shared;
static bool allowed=true;
static std::atomic<bool> ending{false};
static ComPtr<IMMDeviceEnumerator> list(){
ComPtr<IMMDeviceEnumerator> e;
CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&e));
return e;
}
std::vector<MicDevice> microphones(){
std::vector<MicDevice> out;
auto e=list();
ComPtr<IMMDeviceCollection> all;
UINT n=0;
if(!e||FAILED(e->EnumAudioEndpoints(eCapture,DEVICE_STATE_ACTIVE,&all))||FAILED(all->GetCount(&n)))return out;
for(UINT i=0;i<n;i++){
ComPtr<IMMDevice> d;
ComPtr<IPropertyStore> p;
LPWSTR id=nullptr;
if(FAILED(all->Item(i,&d))||FAILED(d->GetId(&id)))continue;
PROPVARIANT v;
PropVariantInit(&v);
std::string name="Microphone "+std::to_string(i+1);
if(SUCCEEDED(d->OpenPropertyStore(STGM_READ,&p))&&SUCCEEDED(p->GetValue(PKEY_Device_FriendlyName,&v))&&v.vt==VT_LPWSTR)name=narrow(v.pwszVal);
PropVariantClear(&v);
out.push_back({id,name});
CoTaskMemFree(id);
}
return out;
}
void openSound(const std::wstring& device,int volume,int gate,bool on){
allowed=on;
HANDLE h=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(SoundBoard),soundName);
shared=h?(SoundBoard*)MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(SoundBoard)):nullptr;
if(!shared)return;
shared->muted=!on;
shared->volume=volume;
shared->gate=gate;
shared->open=0;
shared->level=0;
lstrcpynW(shared->device,device.c_str(),256);
shared->magic=soundMagic;
}
static void muteOthers(DWORD engine){
auto e=list();
if(!e||!shared)return;
ComPtr<IMMDevice> d;
ComPtr<IAudioSessionManager2> m;
ComPtr<IAudioSessionEnumerator> s;
int n=0;
if(FAILED(e->GetDefaultAudioEndpoint(eCapture,eConsole,&d))||FAILED(d->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,(void**)m.GetAddressOf()))||FAILED(m->GetSessionEnumerator(&s))||FAILED(s->GetCount(&n)))return;
for(int i=0;i<n;i++){
ComPtr<IAudioSessionControl> c;
ComPtr<IAudioSessionControl2> c2;
ComPtr<ISimpleAudioVolume> v;
DWORD pid=0;
if(SUCCEEDED(s->GetSession(i,&c))&&SUCCEEDED(c.As(&c2))&&SUCCEEDED(c2->GetProcessId(&pid))&&pid==engine&&SUCCEEDED(c.As(&v)))v->SetMute(shared->muted!=0,nullptr);
}
}
static ComPtr<IAudioClient3> quicken(){
ComPtr<IAudioClient3> c;
ComPtr<IMMDevice> d;
auto e=list();
WAVEFORMATEX* f=nullptr;
UINT32 usual=0,step=0,least=0,most=0;
if(!e||FAILED(e->GetDefaultAudioEndpoint(eRender,eConsole,&d))||FAILED(d->Activate(__uuidof(IAudioClient3),CLSCTX_ALL,nullptr,(void**)c.GetAddressOf()))||FAILED(c->GetMixFormat(&f)))return nullptr;
bool ok=SUCCEEDED(c->GetSharedModeEnginePeriod(f,&usual,&step,&least,&most))&&least<usual&&SUCCEEDED(c->InitializeSharedAudioStream(0,least,f,nullptr))&&SUCCEEDED(c->Start());
if(ok)fprintf(stderr,"sound: delay per step lowered from %.1f to %.1f ms\n",usual*1000.0/f->nSamplesPerSec,least*1000.0/f->nSamplesPerSec);
CoTaskMemFree(f);
return ok?c:nullptr;
}
static std::atomic<DWORD> target{0};
void watchSound(DWORD engine){
bool first=!target.exchange(engine);
if(!first)return;
std::thread([]{
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
{
auto fast=quicken();
uint32_t last=2;
for(int i=0;!ending;i++){
Sleep(100);
uint32_t now=shared?shared->muted.load():0;
if(now!=last||i%20==0){muteOthers(target);last=now;}
}
}
CoUninitialize();
}).detach();
}
bool toggleMic(){
if(!shared||!allowed)return false;
shared->muted=!shared->muted;
return shared->muted;
}
void closeSound(){ending=true;}
