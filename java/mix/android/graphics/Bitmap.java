package android.graphics;
import java.io.*;
import java.nio.*;
import java.util.Arrays;
public final class Bitmap{
int[] dots;
int wide,high,scale=160;
Config kind;
boolean fixed,alpha=true,gone,mips;
static Bitmap of(int w,int h,Config c){
if(w<=0||h<=0)throw new IllegalArgumentException("width and height must be > 0");
Bitmap b=new Bitmap();
b.dots=new int[w*h];
b.wide=w;
b.high=h;
b.kind=c==null?Config.ARGB_8888:c;
if(b.kind==Config.RGB_565){b.alpha=false;Arrays.fill(b.dots,0xff000000);}
return b;
}
public static Bitmap createBitmap(int w,int h,Config c){return of(w,h,c);}
public static Bitmap createBitmap(int w,int h,Config c,boolean a){Bitmap b=of(w,h,c);b.alpha=a;if(!a)Arrays.fill(b.dots,0xff000000);return b;}
public static Bitmap createBitmap(int w,int h,Config c,boolean a,ColorSpace s){return createBitmap(w,h,c,a);}
public static Bitmap createBitmap(android.util.DisplayMetrics m,int w,int h,Config c){return of(w,h,c);}
public static Bitmap createBitmap(android.util.DisplayMetrics m,int w,int h,Config c,boolean a){return createBitmap(w,h,c,a);}
public static Bitmap createBitmap(int[] p,int o,int s,int w,int h,Config c){Bitmap b=of(w,h,c);for(int y=0;y<h;y++)System.arraycopy(p,o+y*s,b.dots,y*w,w);b.fixed=true;return b;}
public static Bitmap createBitmap(int[] p,int w,int h,Config c){return createBitmap(p,0,w,w,h,c);}
public static Bitmap createBitmap(Bitmap q){return createBitmap(q,0,0,q.wide,q.high);}
public static Bitmap createBitmap(Bitmap q,int x,int y,int w,int h){return createBitmap(q,x,y,w,h,null,false);}
public static Bitmap createBitmap(Bitmap q,int x,int y,int w,int h,Matrix m,boolean smooth){
if(x<0||y<0||x+w>q.wide||y+h>q.high)throw new IllegalArgumentException("x + width must be <= bitmap.width()");
if(m==null||m.isIdentity()){
Bitmap b=of(w,h,q.kind);
for(int r=0;r<h;r++)System.arraycopy(q.dots,(y+r)*q.wide+x,b.dots,r*w,w);
b.alpha=q.alpha;
return b;
}
RectF box=new RectF(0,0,w,h);
m.mapRect(box);
int nw=Math.max(1,Math.round(box.right-box.left)),nh=Math.max(1,Math.round(box.bottom-box.top));
Matrix back=new Matrix();
if(!m.invert(back))return createBitmap(q,x,y,w,h);
Bitmap b=of(nw,nh,Config.ARGB_8888);
float[] f=new float[2];
for(int r=0;r<nh;r++)for(int c=0;c<nw;c++){
f[0]=c+.5f+box.left;
f[1]=r+.5f+box.top;
back.mapPoints(f);
int sx=(int)Math.floor(f[0]),sy=(int)Math.floor(f[1]);
if(sx>=0&&sy>=0&&sx<w&&sy<h)b.dots[r*nw+c]=q.dots[(y+sy)*q.wide+x+sx];
}
return b;
}
public static Bitmap createScaledBitmap(Bitmap q,int w,int h,boolean smooth){
if(w==q.wide&&h==q.high)return q;
Bitmap b=of(w,h,q.kind);
b.alpha=q.alpha;
for(int y=0;y<h;y++){
int y0=(int)((long)y*q.high/h),y1=Math.max(y0+1,(int)((long)(y+1)*q.high/h));
for(int x=0;x<w;x++){
int x0=(int)((long)x*q.wide/w),x1=Math.max(x0+1,(int)((long)(x+1)*q.wide/w));
if(!smooth||x1-x0==1&&y1-y0==1){b.dots[y*w+x]=q.dots[y0*q.wide+x0];continue;}
long A=0,R=0,G=0,B=0;
int n=0;
for(int v=y0;v<y1;v++)for(int u=x0;u<x1;u++){int d=q.dots[v*q.wide+u],a=d>>>24;A+=a;R+=(d>>16&255)*a;G+=(d>>8&255)*a;B+=(d&255)*a;n++;}
b.dots[y*w+x]=A==0?0:(int)(A/n)<<24|(int)(R/A)<<16|(int)(G/A)<<8|(int)(B/A);
}
}
return b;
}
public Bitmap copy(Config c,boolean m){Bitmap b=of(wide,high,c==null?kind:c);System.arraycopy(dots,0,b.dots,0,dots.length);b.fixed=!m;b.alpha=alpha;return b;}
public Bitmap asShared(){return this;}
public Bitmap extractAlpha(){Bitmap b=of(wide,high,Config.ALPHA_8);for(int i=0;i<dots.length;i++)b.dots[i]=dots[i]&0xff000000;return b;}
public void reconfigure(int w,int h,Config c){dots=new int[w*h];wide=w;high=h;kind=c;}
public void setWidth(int w){reconfigure(w,high,kind);}
public void setHeight(int h){reconfigure(wide,h,kind);}
public void recycle(){gone=true;dots=new int[0];}
public boolean isRecycled(){return gone;}
public int getDensity(){return scale;}
public void setDensity(int d){scale=d;}
public int getWidth(){return wide;}
public int getHeight(){return high;}
public int getScaledWidth(int d){return d==0||scale==0?wide:wide*d/scale;}
public int getScaledHeight(int d){return d==0||scale==0?high:high*d/scale;}
public int getScaledWidth(android.util.DisplayMetrics m){return wide;}
public int getScaledHeight(android.util.DisplayMetrics m){return high;}
int each(){return kind==Config.RGB_565||kind==Config.ARGB_4444?2:kind==Config.ALPHA_8?1:kind==Config.RGBA_F16?8:4;}
public int getRowBytes(){return wide*each();}
public int getByteCount(){return getRowBytes()*high;}
public int getAllocationByteCount(){return getByteCount();}
public Config getConfig(){return kind;}
public boolean isMutable(){return !fixed;}
public boolean isPremultiplied(){return true;}
public boolean hasAlpha(){return alpha;}
public void setHasAlpha(boolean a){alpha=a;}
public boolean hasMipMap(){return mips;}
public void setHasMipMap(boolean m){mips=m;}
public void eraseColor(int c){Arrays.fill(dots,alpha?c:c|0xff000000);}
private int spot(int x,int y){if(x<0||y<0||x>=wide||y>=high)throw new IllegalArgumentException("x must be < bitmap.width()");return y*wide+x;}
public int getPixel(int x,int y){return dots[spot(x,y)];}
public void setPixel(int x,int y,int c){if(fixed)throw new IllegalStateException();dots[spot(x,y)]=c;}
public void getPixels(int[] p,int o,int s,int x,int y,int w,int h){for(int r=0;r<h;r++)System.arraycopy(dots,spot(x,y+r),p,o+r*s,w);}
public void setPixels(int[] p,int o,int s,int x,int y,int w,int h){if(fixed)throw new IllegalStateException();for(int r=0;r<h;r++)System.arraycopy(p,o+r*s,dots,spot(x,y+r),w);}
public boolean sameAs(Bitmap b){return b!=null&&b.wide==wide&&b.high==high&&Arrays.equals(b.dots,dots);}
private static int over(int v,int a){return (v*a+127)/255;}
public void copyPixelsToBuffer(Buffer o){
byte[] b=new byte[getByteCount()];
int n=each(),i=0;
for(int d:dots){
int a=d>>>24,r=over(d>>16&255,a),g=over(d>>8&255,a),u=over(d&255,a);
if(n==4){b[i]=(byte)r;b[i+1]=(byte)g;b[i+2]=(byte)u;b[i+3]=(byte)a;}
else if(n==2){int v=(r>>3)<<11|(g>>2)<<5|u>>3;b[i]=(byte)v;b[i+1]=(byte)(v>>8);}
else if(n==1)b[i]=(byte)a;
i+=n;
}
if(o instanceof ByteBuffer t)t.put(b);
else if(o instanceof IntBuffer t)t.put(ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer());
else if(o instanceof ShortBuffer t)t.put(ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer());
else throw new RuntimeException("unsupported Buffer subclass");
}
public void copyPixelsFromBuffer(Buffer o){
byte[] b=new byte[getByteCount()];
if(o instanceof ByteBuffer t)t.get(b);
else if(o instanceof IntBuffer t){int[] v=new int[b.length/4];t.get(v);ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().put(v);}
else if(o instanceof ShortBuffer t){short[] v=new short[b.length/2];t.get(v);ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer().put(v);}
else throw new RuntimeException("unsupported Buffer subclass");
int n=each(),i=0;
for(int k=0;k<dots.length;k++,i+=n){
if(n==4){
int a=b[i+3]&255;
dots[k]=a==0?0:a<<24|Math.min(255,(b[i]&255)*255/a)<<16|Math.min(255,(b[i+1]&255)*255/a)<<8|Math.min(255,(b[i+2]&255)*255/a);
}else if(n==2){
int v=b[i]&255|(b[i+1]&255)<<8;
dots[k]=0xff000000|(v>>11)*255/31<<16|(v>>5&63)*255/63<<8|(v&31)*255/31;
}else if(n==1)dots[k]=b[i]<<24;
}
}
public boolean compress(CompressFormat f,int q,OutputStream o){
try{
if(f==CompressFormat.JPEG)refract.app.Pictures.jpeg(dots,wide,high,q,o);
else refract.app.Pictures.png(dots,wide,high,alpha,o);
return true;
}catch(IOException e){return false;}
}
public int describeContents(){return 0;}
public void writeToParcel(android.os.Parcel p,int f){p.writeValue(this);}
public enum Config{ALPHA_8,RGB_565,ARGB_4444,ARGB_8888,RGBA_F16,HARDWARE,RGBA_1010102}
public enum CompressFormat{JPEG,PNG,WEBP,WEBP_LOSSY,WEBP_LOSSLESS}
}
