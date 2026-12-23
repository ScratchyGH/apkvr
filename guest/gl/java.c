#include <EGL/egl.h>
#include <jni.h>
#include <stdlib.h>
#define F(t,n,...) JNIEXPORT t JNICALL Java_refract_gl_Egl_##n(JNIEnv* e,jclass k,##__VA_ARGS__)
#define D (EGLDisplay)(intptr_t)d
static EGLint* ints(JNIEnv* e,jintArray a){return a?(*e)->GetIntArrayElements(e,a,0):0;}
static void done(JNIEnv* e,jintArray a,EGLint* p){if(a)(*e)->ReleaseIntArrayElements(e,a,p,0);}
static void put(JNIEnv* e,jlongArray a,EGLConfig* c,int n){
for(int i=0,m=a?(*e)->GetArrayLength(e,a):0;i<n&&i<m;i++){jlong v=(jlong)(intptr_t)c[i];(*e)->SetLongArrayRegion(e,a,i,1,&v);}
}
F(jlong,display){return (jlong)(intptr_t)eglGetDisplay(EGL_DEFAULT_DISPLAY);}
F(jboolean,initialize,jlong d,jintArray v){
EGLint a=0,b=0;
jboolean ok=eglInitialize(D,&a,&b);
if(v&&(*e)->GetArrayLength(e,v)>1){(*e)->SetIntArrayRegion(e,v,0,1,&a);(*e)->SetIntArrayRegion(e,v,1,1,&b);}
return ok;
}
F(jboolean,terminate,jlong d){return eglTerminate(D);}
F(jint,choose,jlong d,jintArray a,jlongArray c){
int m=c?(*e)->GetArrayLength(e,c):0;
EGLint n=0,*p=ints(e,a);
EGLConfig* s=m?calloc(m,sizeof(*s)):0;
EGLBoolean ok=eglChooseConfig(D,p,s,m,&n);
done(e,a,p);
if(ok&&s)put(e,c,s,n);
free(s);
return ok?n:-1;
}
F(jint,all,jlong d,jlongArray c){
int m=c?(*e)->GetArrayLength(e,c):0;
EGLint n=0;
EGLConfig* s=m?calloc(m,sizeof(*s)):0;
EGLBoolean ok=eglGetConfigs(D,s,m,&n);
if(ok&&s)put(e,c,s,n);
free(s);
return ok?n:-1;
}
F(jboolean,attribute,jlong d,jlong c,jint a,jintArray v){EGLint x=0;jboolean ok=eglGetConfigAttrib(D,(EGLConfig)(intptr_t)c,a,&x);if(ok&&v)(*e)->SetIntArrayRegion(e,v,0,1,&x);return ok;}
F(jlong,context,jlong d,jlong c,jlong s,jintArray a){
EGLint* p=ints(e,a);
eglBindAPI(EGL_OPENGL_ES_API);
EGLContext x=eglCreateContext(D,(EGLConfig)(intptr_t)c,(EGLContext)(intptr_t)s,p);
done(e,a,p);
return (jlong)(intptr_t)x;
}
F(jlong,surface,jlong d,jlong c,jint w,jint h){EGLint a[]={EGL_WIDTH,w,EGL_HEIGHT,h,EGL_NONE};return (jlong)(intptr_t)eglCreatePbufferSurface(D,(EGLConfig)(intptr_t)c,a);}
F(jboolean,dropContext,jlong d,jlong c){return eglDestroyContext(D,(EGLContext)(intptr_t)c);}
F(jboolean,dropSurface,jlong d,jlong s){return eglDestroySurface(D,(EGLSurface)(intptr_t)s);}
F(jboolean,current,jlong d,jlong a,jlong b,jlong c){return eglMakeCurrent(D,(EGLSurface)(intptr_t)a,(EGLSurface)(intptr_t)b,(EGLContext)(intptr_t)c);}
F(jlong,now,jint w){return (jlong)(intptr_t)(w==0?(void*)eglGetCurrentContext():w==1?(void*)eglGetCurrentDisplay():(void*)eglGetCurrentSurface(w));}
F(jboolean,queryContext,jlong d,jlong c,jint a,jintArray v){EGLint x=0;jboolean ok=eglQueryContext(D,(EGLContext)(intptr_t)c,a,&x);if(ok&&v)(*e)->SetIntArrayRegion(e,v,0,1,&x);return ok;}
F(jboolean,querySurface,jlong d,jlong s,jint a,jintArray v){EGLint x=0;jboolean ok=eglQuerySurface(D,(EGLSurface)(intptr_t)s,a,&x);if(ok&&v)(*e)->SetIntArrayRegion(e,v,0,1,&x);return ok;}
F(jstring,text,jlong d,jint n){const char* s=eglQueryString(D,n);return s?(*e)->NewStringUTF(e,s):0;}
F(jboolean,swap,jlong d,jlong s){return eglSwapBuffers(D,(EGLSurface)(intptr_t)s);}
F(jboolean,finish){return eglWaitGL();}
F(jint,error){return eglGetError();}
