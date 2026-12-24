#include <android/bitmap.h>
#include <jni.h>
#include <stdlib.h>
#include <mutex>
#include <vector>
#define OUT extern "C" __attribute__((visibility("default")))
#define HOST(n) host_##n
extern "C"{
int HOST(AndroidBitmap_getInfo)(JNIEnv*,jobject,AndroidBitmapInfo*);
int HOST(AndroidBitmap_lockPixels)(JNIEnv*,jobject,void**);
int HOST(AndroidBitmap_unlockPixels)(JNIEnv*,jobject);
int32_t HOST(AndroidBitmap_getDataSpace)(JNIEnv*,jobject);
}
struct Held{jobject o;void* p;int locks;};
static std::mutex guard;
static std::vector<Held> held;
static bool failed(JNIEnv* e){if(!e->ExceptionCheck())return false;e->ExceptionClear();return true;}
static int ask(JNIEnv* e,jobject b,const char* n){
jclass c=e->GetObjectClass(b);
jmethodID m=e->GetMethodID(c,n,"()I");
int v=m?e->CallIntMethod(b,m):0;
if(failed(e))v=0;
e->DeleteLocalRef(c);
return v;
}
OUT int AndroidBitmap_getInfo(JNIEnv* e,jobject b,AndroidBitmapInfo* i){
if(!e||!b)return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
if(!i)return 0;
i->width=(uint32_t)ask(e,b,"getWidth");
i->height=(uint32_t)ask(e,b,"getHeight");
i->stride=(uint32_t)ask(e,b,"getRowBytes");
i->flags=0;
int each=i->width?(int)(i->stride/i->width):4;
i->format=each==4?ANDROID_BITMAP_FORMAT_RGBA_8888:each==2?ANDROID_BITMAP_FORMAT_RGB_565:each==1?ANDROID_BITMAP_FORMAT_A_8:ANDROID_BITMAP_FORMAT_RGBA_F16;
return i->width?0:ANDROID_BITMAP_RESULT_JNI_EXCEPTION;
}
static bool pass(JNIEnv* e,jobject b,void* p,size_t n,const char* how){
jobject w=e->NewDirectByteBuffer(p,(jlong)n);
if(!w)return !failed(e)&&false;
jclass c=e->GetObjectClass(b);
jmethodID m=e->GetMethodID(c,how,"(Ljava/nio/Buffer;)V");
if(m)e->CallVoidMethod(b,m,w);
bool good=!failed(e)&&m;
e->DeleteLocalRef(w);
e->DeleteLocalRef(c);
return good;
}
OUT int AndroidBitmap_lockPixels(JNIEnv* e,jobject b,void** out){
if(!e||!b)return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
std::lock_guard<std::mutex> g(guard);
for(auto& h:held)if(e->IsSameObject(h.o,b)){h.locks++;if(out)*out=h.p;return 0;}
size_t n=(size_t)ask(e,b,"getByteCount");
void* p=n?malloc(n):nullptr;
if(!p)return ANDROID_BITMAP_RESULT_ALLOCATION_FAILED;
if(!pass(e,b,p,n,"copyPixelsToBuffer")){free(p);return ANDROID_BITMAP_RESULT_JNI_EXCEPTION;}
held.push_back({e->NewGlobalRef(b),p,1});
if(out)*out=p;
return 0;
}
OUT int AndroidBitmap_unlockPixels(JNIEnv* e,jobject b){
std::lock_guard<std::mutex> g(guard);
for(size_t i=0;i<held.size();i++)if(e->IsSameObject(held[i].o,b)){
if(--held[i].locks)return 0;
Held h=held[i];
held.erase(held.begin()+(long)i);
pass(e,b,h.p,(size_t)ask(e,b,"getByteCount"),"copyPixelsFromBuffer");
e->DeleteGlobalRef(h.o);
free(h.p);
return 0;
}
return ANDROID_BITMAP_RESULT_BAD_PARAMETER;
}
OUT int32_t AndroidBitmap_getDataSpace(JNIEnv*,jobject){return 142671872;}
