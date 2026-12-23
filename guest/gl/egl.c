#include <EGL/egl.h>
#define OUT __attribute__((visibility("default")))
static EGLSurface hidden(EGLDisplay d,EGLConfig c){
EGLint a[]={EGL_WIDTH,1280,EGL_HEIGHT,720,EGL_NONE};
return eglCreatePbufferSurface(d,c,a);
}
OUT EGLSurface eglCreateWindowSurface(EGLDisplay d,EGLConfig c,EGLNativeWindowType w,const EGLint* a){return hidden(d,c);}
OUT EGLSurface eglCreatePlatformWindowSurface(EGLDisplay d,EGLConfig c,void* w,const EGLAttrib* a){return hidden(d,c);}
