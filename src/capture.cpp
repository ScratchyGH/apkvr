#include "capture.h"
#include "common.h"
#include "engine.h"
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
using Microsoft::WRL::ComPtr;
std::atomic<bool> wantPicture{false},recording{false};
template<class T>static T out(const wchar_t* dll,const char* name){HMODULE m=LoadLibraryW(dll);return m?(T)(void*)GetProcAddress(m,name):nullptr;}
static fs::path place(REFKNOWNFOLDERID id,const std::string& name,const wchar_t* kind){
PWSTR p=nullptr;
fs::path dir=home();
if(SUCCEEDED(SHGetKnownFolderPath(id,KF_FLAG_CREATE,nullptr,&p)))dir=p;
CoTaskMemFree(p);
dir/=L"ApkVR";
std::error_code ec;
fs::create_directories(dir,ec);
SYSTEMTIME t;
GetLocalTime(&t);
wchar_t at[64];
swprintf(at,64,L" %04d-%02d-%02d %02d-%02d-%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
std::wstring file;
for(wchar_t c:wide(name))if(c>=32&&!wcschr(L"<>:\"/\\|?*",c))file+=c;
return dir/(file+at+kind);
}
void grabPicture(const uint8_t* pixels,int pitch,int w,int h,const std::string& name){
std::vector<uint8_t> copy((size_t)w*h*4);
for(int y=0;y<h;y++)memcpy(copy.data()+(size_t)y*w*4,pixels+(size_t)y*pitch,(size_t)w*4);
for(size_t i=3;i<copy.size();i+=4)copy[i]=255;
std::thread([copy=std::move(copy),w,h,name]()mutable{
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
{
fs::path file=place(FOLDERID_Pictures,name,L".png");
ComPtr<IWICImagingFactory> f;
ComPtr<IWICStream> s;
ComPtr<IWICBitmapEncoder> e;
ComPtr<IWICBitmapFrameEncode> k;
WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
bool ok=SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)))&&SUCCEEDED(f->CreateStream(&s))&&SUCCEEDED(s->InitializeFromFilename(file.c_str(),GENERIC_WRITE))&&SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng,nullptr,&e))&&SUCCEEDED(e->Initialize(s.Get(),WICBitmapEncoderNoCache))&&SUCCEEDED(e->CreateNewFrame(&k,nullptr))&&SUCCEEDED(k->Initialize(nullptr))&&SUCCEEDED(k->SetSize(w,h))&&SUCCEEDED(k->SetPixelFormat(&format))&&SUCCEEDED(k->WritePixels(h,w*4,(UINT)copy.size(),copy.data()))&&SUCCEEDED(k->Commit())&&SUCCEEDED(e->Commit());
fprintf(stderr,"picture: %s %s\n",ok?"saved":"failed",utf8(file).c_str());
}
CoUninitialize();
}).detach();
}
struct Clip{
ComPtr<IMFSinkWriter> writer;
DWORD video=0,audio=0;
bool sound=false;
int w=0,h=0;
int64_t began=0,last=-1;
std::mutex lock;
std::thread ear;
std::atomic<bool> stop{false};
fs::path file;
};
static std::unique_ptr<Clip> clip;
static std::string clipName;
static ComPtr<IMFMediaType> kind(GUID major,GUID sub){
ComPtr<IMFMediaType> t;
auto make=out<decltype(&MFCreateMediaType)>(L"mfplat.dll","MFCreateMediaType");
if(make&&SUCCEEDED(make(&t))){t->SetGUID(MF_MT_MAJOR_TYPE,major);t->SetGUID(MF_MT_SUBTYPE,sub);}
return t;
}
static void put(Clip& c,DWORD stream,const void* data,DWORD size,int64_t at,int64_t span,bool turn,int pitch){
static auto makeSample=out<decltype(&MFCreateSample)>(L"mfplat.dll","MFCreateSample");
static auto makeBuffer=out<decltype(&MFCreateMemoryBuffer)>(L"mfplat.dll","MFCreateMemoryBuffer");
ComPtr<IMFSample> s;
ComPtr<IMFMediaBuffer> b;
BYTE* p=nullptr;
if(FAILED(makeSample(&s))||FAILED(makeBuffer(size,&b))||FAILED(b->Lock(&p,nullptr,nullptr)))return;
if(turn){
int row=c.w*4;
for(int y=0;y<c.h;y++)memcpy(p+(size_t)(c.h-1-y)*row,(const uint8_t*)data+(size_t)y*pitch,row);
}else memcpy(p,data,size);
b->Unlock();
b->SetCurrentLength(size);
s->AddBuffer(b.Get());
s->SetSampleTime(at/100);
s->SetSampleDuration(span/100);
std::lock_guard<std::mutex> g(c.lock);
c.writer->WriteSample(stream,s.Get());
}
static void hear(Clip* c){
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
{
ComPtr<IMMDeviceEnumerator> e;
ComPtr<IMMDevice> d;
ComPtr<IAudioClient> a;
ComPtr<IAudioCaptureClient> g;
WAVEFORMATEX f{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&e)))&&SUCCEEDED(e->GetDefaultAudioEndpoint(eRender,eConsole,&d))&&SUCCEEDED(d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)a.GetAddressOf()))&&SUCCEEDED(a->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK|0x80000000|0x08000000,2000000,0,&f,nullptr))&&SUCCEEDED(a->GetService(IID_PPV_ARGS(&g)))&&SUCCEEDED(a->Start())){
int64_t made=0;
std::vector<int16_t> none(480*2);
while(!c->stop){
UINT32 n=0;
bool got=false;
while(SUCCEEDED(g->GetNextPacketSize(&n))&&n){
BYTE* p=nullptr;
DWORD flags=0;
if(FAILED(g->GetBuffer(&p,&n,&flags,nullptr,nullptr)))break;
std::vector<int16_t> b((int16_t*)p,(int16_t*)p+n*2);
if(flags&AUDCLNT_BUFFERFLAGS_SILENT)std::fill(b.begin(),b.end(),0);
g->ReleaseBuffer(n);
put(*c,c->audio,b.data(),n*4,made*1000000000/48000,(int64_t)n*1000000000/48000,false,0);
made+=n;
got=true;
}
if(!got)while((nowNs()-c->began)-made*1000000000/48000>150000000){
put(*c,c->audio,none.data(),(DWORD)none.size()*2,made*1000000000/48000,10000000,false,0);
made+=480;
}
Sleep(8);
}
a->Stop();
}
}
CoUninitialize();
}
bool startClip(const std::string& name){
if(recording)return false;
clipName=name;
recording=true;
return true;
}
static bool begin(int w,int h,bool quick){
auto start=out<decltype(&MFStartup)>(L"mfplat.dll","MFStartup");
auto make=out<decltype(&MFCreateSinkWriterFromURL)>(L"mfreadwrite.dll","MFCreateSinkWriterFromURL");
auto traits=out<decltype(&MFCreateAttributes)>(L"mfplat.dll","MFCreateAttributes");
if(!start||!make||!traits||FAILED(start(MF_VERSION,MFSTARTUP_LITE)))return false;
auto c=std::make_unique<Clip>();
c->w=w&~1;
c->h=h&~1;
c->file=place(FOLDERID_Videos,clipName,L".mp4");
ComPtr<IMFAttributes> wish;
traits(&wish,2);
wish->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS,quick);
wish->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING,1);
auto drop=[&]{c->writer.Reset();std::error_code ec;fs::remove(c->file,ec);return false;};
if(FAILED(make(c->file.c_str(),nullptr,wish.Get(),&c->writer)))return drop();
auto to=kind(MFMediaType_Video,MFVideoFormat_H264),from=kind(MFMediaType_Video,MFVideoFormat_RGB32);
for(auto& t:{to,from}){
t->SetUINT64(MF_MT_FRAME_SIZE,(UINT64)c->w<<32|(UINT32)c->h);
t->SetUINT64(MF_MT_FRAME_RATE,(UINT64)60<<32|1);
t->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO,(UINT64)1<<32|1);
t->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive);
}
to->SetUINT32(MF_MT_AVG_BITRATE,(UINT32)std::min<int64_t>(40000000,(int64_t)c->w*c->h*9));
if(FAILED(c->writer->AddStream(to.Get(),&c->video))||FAILED(c->writer->SetInputMediaType(c->video,from.Get(),nullptr)))return drop();
auto aac=kind(MFMediaType_Audio,MFAudioFormat_AAC),pcm=kind(MFMediaType_Audio,MFAudioFormat_PCM);
for(auto& t:{aac,pcm}){
t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16);
t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,48000);
t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2);
}
aac->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,20000);
pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,4);
pcm->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,192000);
c->sound=SUCCEEDED(c->writer->AddStream(aac.Get(),&c->audio))&&SUCCEEDED(c->writer->SetInputMediaType(c->audio,pcm.Get(),nullptr));
if(FAILED(c->writer->BeginWriting()))return drop();
c->began=nowNs();
clip=std::move(c);
if(clip->sound)clip->ear=std::thread(hear,clip.get());
return true;
}
void clipFrame(const uint8_t* pixels,int pitch,int w,int h){
if(!recording)return;
if(!clip&&!begin(w,h,true)&&!begin(w,h,false)){fprintf(stderr,"clip: this PC can't record video\n");recording=false;return;}
if((w&~1)!=clip->w||(h&~1)!=clip->h){stopClip();return;}
int64_t at=nowNs()-clip->began;
if(clip->last>=0&&at-clip->last<16000000)return;
put(*clip,clip->video,pixels,clip->w*clip->h*4,at,16666667,true,pitch);
clip->last=at;
}
void stopClip(){
recording=false;
if(!clip)return;
clip->stop=true;
if(clip->ear.joinable())clip->ear.join();
HRESULT r=clip->writer->Finalize();
fprintf(stderr,"clip: %s %s\n",SUCCEEDED(r)?"saved":"failed",utf8(clip->file).c_str());
clip.reset();
}
