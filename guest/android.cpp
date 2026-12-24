

#include <dirent.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <string>
#include <vector>
#define OUT extern "C" __attribute__((visibility("default")))
#define HOST(n) host_##n
struct AAsset;struct AFont;struct AFontMatcher;
struct AChoreographer;
struct Frame{int64_t time,id;};
typedef void(*Tick)(int64_t,void*);
extern "C"{
void HOST(AChoreographer_postFrameCallback64)(AChoreographer*,Tick,void*);
void HOST(AChoreographer_postVsyncCallback)(AChoreographer*,void(*)(const Frame*,void*),void*);
void HOST(AChoreographer_registerRefreshRateCallback)(AChoreographer*,Tick,void*);
int64_t HOST(AChoreographerFrameCallbackData_getFrameTimeNanos)(const Frame*);
size_t HOST(AChoreographerFrameCallbackData_getFrameTimelinesLength)(const Frame*);
size_t HOST(AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex)(const Frame*);
int64_t HOST(AChoreographerFrameCallbackData_getFrameTimelineVsyncId)(const Frame*,size_t);
int64_t HOST(AChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos)(const Frame*,size_t);
int64_t HOST(AChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos)(const Frame*,size_t);
int HOST(ASharedMemory_create)(const char*,size_t);
size_t HOST(ASharedMemory_getSize)(int);
int HOST(ASharedMemory_setProt)(int,int);
int HOST(ASharedMemory_dupFromJava)(void*,void*);
int32_t HOST(AInputQueue_getEvent)(void*,void**);
float HOST(AThermal_getThermalHeadroom)(void*,int);
void* HOST(ASystemFontIterator_open)();
AFont* HOST(ASystemFontIterator_next)(void*);
void HOST(ASystemFontIterator_close)(void*);
void HOST(AFont_close)(AFont*);
uint16_t HOST(AFont_getWeight)(const AFont*);
bool HOST(AFont_isItalic)(const AFont*);
const char* HOST(AFont_getFontFilePath)(const AFont*);
AFontMatcher* HOST(AFontMatcher_create)();
void HOST(AFontMatcher_destroy)(AFontMatcher*);
void HOST(AFontMatcher_setStyle)(AFontMatcher*,uint16_t,bool);
AFont* HOST(AFontMatcher_match)(const AFontMatcher*,const char*,const uint16_t*,uint32_t,uint32_t*);
int HOST(AAsset_openFileDescriptor)(AAsset*,off_t*,off_t*);
int HOST(AAsset_openFileDescriptor64)(AAsset*,off64_t*,off64_t*);
const void* HOST(AAsset_getBuffer)(AAsset*);
off64_t HOST(AAsset_getLength64)(AAsset*);
}
struct Want{void(*f)(const Frame*,void*);void* data;};
static std::atomic<int64_t> frameId{1};
OUT void AChoreographer_postFrameCallback64(AChoreographer* c,Tick f,void* d){HOST(AChoreographer_postFrameCallback64)(c,f,d);}
OUT void AChoreographer_postVsyncCallback(AChoreographer* c,void(*f)(const Frame*,void*),void* d){
HOST(AChoreographer_postFrameCallback64)(c,[](int64_t t,void* p){
Want w=*(Want*)p;
delete (Want*)p;
Frame e{t,frameId++};
w.f(&e,w.data);
},new Want{f,d});
}
struct Rate{Tick f;void* data;};
OUT void AChoreographer_registerRefreshRateCallback(AChoreographer* c,Tick f,void* d){
HOST(AChoreographer_postFrameCallback64)(c,[](int64_t,void* p){Rate r=*(Rate*)p;delete (Rate*)p;r.f(11111111,r.data);},new Rate{f,d});
}
OUT int64_t AChoreographerFrameCallbackData_getFrameTimeNanos(const Frame* e){return e->time;}
OUT size_t AChoreographerFrameCallbackData_getFrameTimelinesLength(const Frame*){return 1;}
OUT size_t AChoreographerFrameCallbackData_getPreferredFrameTimelineIndex(const Frame*){return 0;}
OUT int64_t AChoreographerFrameCallbackData_getFrameTimelineVsyncId(const Frame* e,size_t){return e->id;}
OUT int64_t AChoreographerFrameCallbackData_getFrameTimelineExpectedPresentationTimeNanos(const Frame* e,size_t){return e->time+22222222;}
OUT int64_t AChoreographerFrameCallbackData_getFrameTimelineDeadlineNanos(const Frame* e,size_t){return e->time+16666666;}
static int block(const char* n,size_t size){
int f=(int)syscall(__NR_memfd_create,n?n:"none",1);
if(f>=0&&ftruncate64(f,(off64_t)size)){close(f);f=-1;}
return f;
}
OUT int ASharedMemory_create(const char* n,size_t size){return size?block(n,size):-1;}
OUT size_t ASharedMemory_getSize(int f){struct stat64 s;return fstat64(f,&s)?0:(size_t)s.st_size;}
OUT int ASharedMemory_setProt(int,int){return 0;}
OUT int ASharedMemory_dupFromJava(void*,void*){return -1;}
OUT int32_t AInputQueue_getEvent(void*,void**){return -1;}
OUT float AThermal_getThermalHeadroom(void*,int){return .3f;}
struct AFont{std::string path;uint16_t weight;bool slanted;};
struct AFontMatcher{uint16_t weight=400;bool slanted=false;};
struct Walk{std::vector<std::string> names;size_t at=0;};
OUT void* ASystemFontIterator_open(){
auto* w=new Walk;
if(DIR* d=opendir("/system/fonts")){
while(dirent* e=readdir(d)){
std::string n=e->d_name;
if(n.size()>4&&(n.ends_with(".ttf")||n.ends_with(".otf")||n.ends_with(".ttc")))w->names.push_back("/system/fonts/"+n);
}
closedir(d);
}
return w;
}
OUT AFont* ASystemFontIterator_next(void* p){
auto* w=(Walk*)p;
if(!w||w->at>=w->names.size())return nullptr;
const std::string& n=w->names[w->at++];
return new AFont{n,(uint16_t)(n.find("Bold")!=std::string::npos?700:n.find("Light")!=std::string::npos?300:n.find("Medium")!=std::string::npos?500:400),n.find("Italic")!=std::string::npos};
}
OUT void ASystemFontIterator_close(void* p){delete (Walk*)p;}
OUT void AFont_close(AFont* f){delete f;}
OUT uint16_t AFont_getWeight(const AFont* f){return f->weight;}
OUT bool AFont_isItalic(const AFont* f){return f->slanted;}
OUT const char* AFont_getFontFilePath(const AFont* f){return f->path.c_str();}
OUT AFontMatcher* AFontMatcher_create(){return new AFontMatcher;}
OUT void AFontMatcher_destroy(AFontMatcher* m){delete m;}
OUT void AFontMatcher_setStyle(AFontMatcher* m,uint16_t w,bool s){m->weight=w;m->slanted=s;}
OUT AFont* AFontMatcher_match(const AFontMatcher* m,const char*,const uint16_t*,uint32_t n,uint32_t* used){
if(used)*used=n;
for(const char* p:{m->weight>=600?"/system/fonts/Roboto-Bold.ttf":"/system/fonts/Roboto-Regular.ttf",m->weight>=600?"/system/fonts/DroidSans-Bold.ttf":"/system/fonts/DroidSans.ttf"})if(!access(p,R_OK))return new AFont{p,m->weight,m->slanted};
return new AFont{"/system/fonts/DroidSans.ttf",m->weight,m->slanted};
}
OUT const void* AAsset_getBuffer(AAsset* a){return HOST(AAsset_getBuffer)(a);}
OUT off64_t AAsset_getLength64(AAsset* a){return HOST(AAsset_getLength64)(a);}
OUT int AAsset_openFileDescriptor64(AAsset* a,off64_t* from,off64_t* length){
off64_t n=HOST(AAsset_getLength64)(a);
const char* b=(const char*)HOST(AAsset_getBuffer)(a);
if(n<=0||!b)return -1;
int f=block("asset",(size_t)n);
if(f<0)return -1;
for(off64_t i=0;i<n;){
ssize_t w=pwrite64(f,b+i,(size_t)(n-i),i);
if(w<=0){close(f);return -1;}
i+=w;
}
if(from)*from=0;
if(length)*length=n;
return f;
}
OUT int AAsset_openFileDescriptor(AAsset* a,off_t* from,off_t* length){
off64_t s=0,n=0;
int f=AAsset_openFileDescriptor64(a,&s,&n);
if(f>=0){if(from)*from=(off_t)s;if(length)*length=(off_t)n;}
return f;
}
