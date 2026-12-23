package refract.gl;
import javax.microedition.khronos.egl.*;
import javax.microedition.khronos.opengles.GL;
public final class Egl implements EGL11{
public static final class Display extends EGLDisplay{final long h;public Display(long v){h=v;}public boolean equals(Object o){return o instanceof Display d&&d.h==h;}public int hashCode(){return Long.hashCode(h);}}
public static final class Surface extends EGLSurface{final long h;public Surface(long v){h=v;}public boolean equals(Object o){return o instanceof Surface d&&d.h==h;}public int hashCode(){return Long.hashCode(h);}}
public static final class Config extends EGLConfig{final long h;public Config(long v){h=v;}public boolean equals(Object o){return o instanceof Config d&&d.h==h;}public int hashCode(){return Long.hashCode(h);}}
public static final class Context extends EGLContext{final long h;public Context(long v){h=v;}public GL getGL(){return null;}public boolean equals(Object o){return o instanceof Context d&&d.h==h;}public int hashCode(){return Long.hashCode(h);}}
private static Egl one;
public static synchronized Egl instance(){
if(one==null){
refract.Runtime.load("/system/lib64/libapkvr_gl.so");
one=new Egl();
}
return one;
}
static native long display();
static native boolean initialize(long d,int[] v);
static native boolean terminate(long d);
static native int choose(long d,int[] a,long[] c);
static native int all(long d,long[] c);
static native boolean attribute(long d,long c,int a,int[] v);
static native long context(long d,long c,long share,int[] a);
static native long surface(long d,long c,int w,int h);
static native boolean dropContext(long d,long c);
static native boolean dropSurface(long d,long s);
static native boolean current(long d,long draw,long read,long c);
static native long now(int what);
static native boolean queryContext(long d,long c,int a,int[] v);
static native boolean querySurface(long d,long s,int a,int[] v);
static native String text(long d,int name);
static native boolean swap(long d,long s);
static native boolean finish();
static native int error();
private static long of(EGLDisplay d){return d instanceof Display x?x.h:0;}
private static long of(EGLSurface d){return d instanceof Surface x?x.h:0;}
private static long of(EGLContext d){return d instanceof Context x?x.h:0;}
private static long of(EGLConfig d){return d instanceof Config x?x.h:0;}
private static int fill(EGLConfig[] c,long[] v,int n){
if(c!=null)for(int i=0;i<Math.min(n,Math.min(c.length,v.length));i++)c[i]=new Config(v[i]);
return n;
}
private static int find(int[] a,int key,int other){
if(a!=null)for(int i=0;i+1<a.length&&a[i]!=EGL_NONE;i+=2)if(a[i]==key)return a[i+1];
return other;
}
public boolean eglChooseConfig(EGLDisplay d,int[] a,EGLConfig[] c,int n,int[] got){
long[] v=new long[c==null?0:n];
int k=choose(of(d),a,v);
if(k<0)return false;
fill(c,v,k);
if(got!=null&&got.length>0)got[0]=k;
return true;
}
public boolean eglGetConfigs(EGLDisplay d,EGLConfig[] c,int n,int[] got){
long[] v=new long[c==null?0:n];
int k=all(of(d),v);
if(k<0)return false;
fill(c,v,k);
if(got!=null&&got.length>0)got[0]=k;
return true;
}
public boolean eglCopyBuffers(EGLDisplay d,EGLSurface s,Object p){return false;}
public EGLContext eglCreateContext(EGLDisplay d,EGLConfig c,EGLContext share,int[] a){
long h=context(of(d),of(c),of(share),a);
return h==0?EGL_NO_CONTEXT:new Context(h);
}
public EGLSurface eglCreatePbufferSurface(EGLDisplay d,EGLConfig c,int[] a){return made(d,c,find(a,EGL_WIDTH,16),find(a,EGL_HEIGHT,16));}
public EGLSurface eglCreatePixmapSurface(EGLDisplay d,EGLConfig c,Object p,int[] a){return EGL_NO_SURFACE;}
public EGLSurface eglCreateWindowSurface(EGLDisplay d,EGLConfig c,Object w,int[] a){return made(d,c,1280,720);}
private static EGLSurface made(EGLDisplay d,EGLConfig c,int w,int h){
long s=surface(of(d),of(c),w,h);
return s==0?EGL_NO_SURFACE:new Surface(s);
}
public boolean eglDestroyContext(EGLDisplay d,EGLContext c){return dropContext(of(d),of(c));}
public boolean eglDestroySurface(EGLDisplay d,EGLSurface s){return dropSurface(of(d),of(s));}
public boolean eglGetConfigAttrib(EGLDisplay d,EGLConfig c,int a,int[] v){return attribute(of(d),of(c),a,v);}
public EGLContext eglGetCurrentContext(){long h=now(0);return h==0?EGL_NO_CONTEXT:new Context(h);}
public EGLDisplay eglGetCurrentDisplay(){long h=now(1);return h==0?EGL_NO_DISPLAY:new Display(h);}
public EGLSurface eglGetCurrentSurface(int which){long h=now(which);return h==0?EGL_NO_SURFACE:new Surface(h);}
public EGLDisplay eglGetDisplay(Object id){long h=display();return h==0?EGL_NO_DISPLAY:new Display(h);}
public int eglGetError(){return error();}
public boolean eglInitialize(EGLDisplay d,int[] v){return initialize(of(d),v);}
public boolean eglMakeCurrent(EGLDisplay d,EGLSurface draw,EGLSurface read,EGLContext c){return current(of(d),of(draw),of(read),of(c));}
public boolean eglQueryContext(EGLDisplay d,EGLContext c,int a,int[] v){return queryContext(of(d),of(c),a,v);}
public String eglQueryString(EGLDisplay d,int name){return text(of(d),name);}
public boolean eglQuerySurface(EGLDisplay d,EGLSurface s,int a,int[] v){return querySurface(of(d),of(s),a,v);}
public boolean eglSwapBuffers(EGLDisplay d,EGLSurface s){return swap(of(d),of(s));}
public boolean eglTerminate(EGLDisplay d){return terminate(of(d));}
public boolean eglWaitGL(){return finish();}
public boolean eglWaitNative(int e,Object t){return true;}
}
