#include <windows.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <jni.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <vector>
#include "sound.h"
static SoundBoard* board(){
static SoundBoard* b=[]()->SoundBoard*{
HANDLE h=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,soundName);
auto* p=h?(SoundBoard*)MapViewOfFile(h,FILE_MAP_ALL_ACCESS,0,0,sizeof(SoundBoard)):nullptr;
return p&&p->magic==soundMagic?p:nullptr;
}();
return b;
}
struct Recorder{
int rate=48000,channels=1,format=1,frameBytes=2;
size_t capacity=0,head=0,size=0;
std::vector<float> ring;
int64_t delivered=0;
bool running=false,lost=false,quit=false;
float open=1;
std::mutex lock;
std::condition_variable news;
std::thread worker;
HANDLE pulse=nullptr;
};
static IMMDevice* pick(){
IMMDeviceEnumerator* list=nullptr;
IMMDevice* d=nullptr;
if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&list)))return nullptr;
if(auto* b=board();b&&b->device[0]){
DWORD state=0;
if(SUCCEEDED(list->GetDevice(b->device,&d))&&(FAILED(d->GetState(&state))||state!=DEVICE_STATE_ACTIVE)){d->Release();d=nullptr;}
}
if(!d)list->GetDefaultAudioEndpoint(eCapture,eCommunications,&d);
if(!d)list->GetDefaultAudioEndpoint(eCapture,eConsole,&d);
list->Release();
return d;
}
static void process(Recorder* r,const float* in,UINT32 frames,bool silent){
auto* b=board();
float gain=b?b->volume/100.0f:1,gate=b?b->gate/1000.0f:0,top=0;
bool quiet=silent||(b&&b->muted);
UINT32 n=frames*r->channels;
if(!quiet)for(UINT32 i=0;i<n;i++)top=std::max(top,std::fabs(in[i]*gain));
float want=gate>0&&top<gate?0:1;
std::lock_guard<std::mutex> g(r->lock);
for(UINT32 i=0;i<n;i++){
r->open+=(want-r->open)*(want>r->open?.02f:.0006f);
float v=quiet?0:std::clamp(in[i]*gain*r->open,-1.0f,1.0f);
if(r->size==r->capacity){r->head=(r->head+r->channels)%r->capacity;r->size-=r->channels;}
r->ring[(r->head+r->size)%r->capacity]=v;
r->size++;
}
if(b)b->level=(uint32_t)(std::min(1.0f,top)*1000);
r->news.notify_all();
}
static bool session(Recorder* r){
IMMDevice* d=pick();
if(!d)return false;
IAudioClient* c=nullptr;
IAudioCaptureClient* g=nullptr;
bool good=false;
if(SUCCEEDED(d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&c))){
WAVEFORMATEX f{};
f.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;
f.nChannels=(WORD)r->channels;
f.nSamplesPerSec=r->rate;
f.wBitsPerSample=32;
f.nBlockAlign=(WORD)(4*r->channels);
f.nAvgBytesPerSec=f.nBlockAlign*r->rate;
if(SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK|0x80000000|0x08000000,0,0,&f,nullptr))&&SUCCEEDED(c->SetEventHandle(r->pulse))&&SUCCEEDED(c->GetService(__uuidof(IAudioCaptureClient),(void**)&g))&&SUCCEEDED(c->Start())){
good=true;
for(;;){
{
std::lock_guard<std::mutex> l(r->lock);
if(r->quit||!r->running)break;
}
WaitForSingleObject(r->pulse,200);
UINT32 next=0;
HRESULT h;
while(SUCCEEDED(h=g->GetNextPacketSize(&next))&&next){
BYTE* p=nullptr;
UINT32 n=0;
DWORD flags=0;
if(FAILED(h=g->GetBuffer(&p,&n,&flags,nullptr,nullptr)))break;
process(r,(float*)p,n,flags&AUDCLNT_BUFFERFLAGS_SILENT);
g->ReleaseBuffer(n);
}
if(FAILED(h))break;
}
c->Stop();
}
}
if(g)g->Release();
if(c)c->Release();
d->Release();
return good;
}
static void work(Recorder* r){
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
DWORD task=0;
HANDLE fast=AvSetMmThreadCharacteristicsW(L"Pro Audio",&task);
auto* b=board();
if(b)b->open++;
for(;;){
{
std::unique_lock<std::mutex> l(r->lock);
if(r->quit||!r->running)break;
}
if(!session(r)){
std::vector<float> none(r->rate/50*r->channels);
for(int i=0;i<50;i++){
{
std::lock_guard<std::mutex> l(r->lock);
if(r->quit||!r->running)break;
}
process(r,none.data(),(UINT32)(none.size()/r->channels),true);
Sleep(20);
}
}
}
if(b){b->open--;b->level=0;}
if(fast)AvRevertMmThreadCharacteristics(fast);
CoUninitialize();
}
static void halt(Recorder* r){
{
std::lock_guard<std::mutex> l(r->lock);
r->running=false;
r->news.notify_all();
}
SetEvent(r->pulse);
if(r->worker.joinable())r->worker.join();
}
static int take(Recorder* r,uint8_t* to,int bytes,bool wait){
size_t want=(size_t)(bytes/r->frameBytes)*r->channels,done=0;
std::unique_lock<std::mutex> l(r->lock);
while(done<want){
if(!r->size){
if(!wait||!r->running||r->quit)break;
r->news.wait_for(l,std::chrono::milliseconds(100));
continue;
}
size_t n=std::min(want-done,r->size);
for(size_t i=0;i<n;i++){
float v=r->ring[r->head];
r->head=(r->head+1)%r->capacity;
switch(r->format){
case 2:memcpy(to,&v,4);to+=4;break;
case 3:{int x=(int)(v*8388607);to[0]=(uint8_t)x;to[1]=(uint8_t)(x>>8);to[2]=(uint8_t)(x>>16);to+=3;break;}
case 4:{int x=(int)(v*2147483000.0);memcpy(to,&x,4);to+=4;break;}
default:{short x=(short)(v*32767);memcpy(to,&x,2);to+=2;}
}
}
r->size-=n;
done+=n;
}
r->delivered+=done/r->channels;
return (int)(done/r->channels)*r->frameBytes;
}
#define FN(type,name) extern "C" JNIEXPORT type JNICALL Java_refract_media_Mic_##name
FN(jlong,open0)(JNIEnv*,jclass,jint rate,jint channels,jint format,jint frames){
if(rate<4000||rate>384000||channels<1||channels>8||format<1||format>4)return 0;
auto* r=new Recorder;
r->rate=rate;
r->channels=channels;
r->format=format;
r->frameBytes=channels*(format==1?2:format==3?3:4);
r->capacity=(size_t)std::max(std::max<int>(frames,rate/5),1024)*channels;
r->ring.resize(r->capacity);
r->pulse=CreateEventW(nullptr,FALSE,FALSE,nullptr);
return (jlong)r;
}
FN(jint,start0)(JNIEnv*,jclass,jlong s){
auto* r=(Recorder*)s;
if(r->worker.joinable()){
if(r->running)return 0;
r->worker.join();
}
r->running=true;
r->head=r->size=0;
r->worker=std::thread(work,r);
return 0;
}
FN(void,stop0)(JNIEnv*,jclass,jlong s){halt((Recorder*)s);}
FN(void,close0)(JNIEnv*,jclass,jlong s){
auto* r=(Recorder*)s;
halt(r);
CloseHandle(r->pulse);
delete r;
}
FN(jint,frames0)(JNIEnv*,jclass,jlong s){auto* r=(Recorder*)s;return (jint)(r->capacity/r->channels);}
FN(jlong,position0)(JNIEnv*,jclass,jlong s){auto* r=(Recorder*)s;std::lock_guard<std::mutex> g(r->lock);return r->delivered;}
FN(jint,readArray0)(JNIEnv* e,jclass,jlong s,jobject a,jint offset,jint bytes,jboolean wait){
std::vector<uint8_t> b(bytes);
int n=take((Recorder*)s,b.data(),bytes,wait);
if(n>0){
void* p=e->GetPrimitiveArrayCritical((jarray)a,nullptr);
if(!p)return -1;
memcpy((uint8_t*)p+offset,b.data(),n);
e->ReleasePrimitiveArrayCritical((jarray)a,p,0);
}
return n;
}
FN(jint,readBuffer0)(JNIEnv* e,jclass,jlong s,jobject d,jint offset,jint bytes,jboolean wait){
auto* p=(uint8_t*)e->GetDirectBufferAddress(d);
return p?take((Recorder*)s,p+offset,bytes,wait):-1;
}
