package android.graphics;
public class Canvas{
private Bitmap on;
private float dx,dy;
private final java.util.ArrayDeque<float[]> kept=new java.util.ArrayDeque<>();
public Canvas(){}
public Canvas(Bitmap b){on=b;}
public void setBitmap(Bitmap b){on=b;}
public int getWidth(){return on==null?0:on.wide;}
public int getHeight(){return on==null?0:on.high;}
public int save(){kept.push(new float[]{dx,dy});return kept.size();}
public void restore(){if(!kept.isEmpty()){float[] f=kept.pop();dx=f[0];dy=f[1];}}
public int getSaveCount(){return kept.size()+1;}
public void translate(float x,float y){dx+=x;dy+=y;}
private static int mix(int s,int d){
int a=s>>>24;
if(a==255)return s;
if(a==0)return d;
int e=(d>>>24)*(255-a)/255,t=a+e;
return t<<24|((s>>16&255)*a+(d>>16&255)*e)/t<<16|((s>>8&255)*a+(d>>8&255)*e)/t<<8|((s&255)*a+(d&255)*e)/t;
}
private void fill(float l,float t,float r,float b,int c){
if(on==null)return;
int x0=Math.max(0,Math.round(l+dx)),x1=Math.min(on.wide,Math.round(r+dx)),y0=Math.max(0,Math.round(t+dy)),y1=Math.min(on.high,Math.round(b+dy));
for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)on.dots[y*on.wide+x]=mix(c,on.dots[y*on.wide+x]);
}
public void drawColor(int c){if(on!=null)for(int i=0;i<on.dots.length;i++)on.dots[i]=mix(c,on.dots[i]);}
public void drawColor(int c,PorterDuff.Mode m){if(on==null)return;if(m==PorterDuff.Mode.CLEAR)java.util.Arrays.fill(on.dots,0);else if(m==PorterDuff.Mode.SRC)java.util.Arrays.fill(on.dots,c);else drawColor(c);}
public void drawARGB(int a,int r,int g,int b){drawColor(a<<24|r<<16|g<<8|b);}
public void drawRGB(int r,int g,int b){drawARGB(255,r,g,b);}
public void drawPaint(Paint p){drawColor(p.getColor());}
public void drawRect(float l,float t,float r,float b,Paint p){fill(l,t,r,b,p.getColor());}
public void drawRect(Rect r,Paint p){fill(r.left,r.top,r.right,r.bottom,p.getColor());}
public void drawRect(RectF r,Paint p){fill(r.left,r.top,r.right,r.bottom,p.getColor());}
public void drawCircle(float x,float y,float z,Paint p){
if(on==null)return;
for(int v=(int)(y-z);v<=y+z;v++){double e=z*z-(v+.5-y)*(v+.5-y);if(e>0)fill((float)(x-Math.sqrt(e)),v,(float)(x+Math.sqrt(e)),v+1,p.getColor());}
}
private void put(Bitmap b,float l,float t,float w,float h,int sx,int sy,int sw,int sh){
if(on==null||b==null||w<=0||h<=0)return;
int x0=Math.round(l+dx),y0=Math.round(t+dy),W=Math.round(w),H=Math.round(h);
for(int y=Math.max(0,-y0);y<H&&y0+y<on.high;y++)for(int x=Math.max(0,-x0);x<W&&x0+x<on.wide;x++){
int i=(y0+y)*on.wide+x0+x;
on.dots[i]=mix(b.dots[(sy+(int)((long)y*sh/H))*b.wide+sx+(int)((long)x*sw/W)],on.dots[i]);
}
}
public void drawBitmap(Bitmap b,float l,float t,Paint p){put(b,l,t,b.wide,b.high,0,0,b.wide,b.high);}
public void drawBitmap(Bitmap b,Rect s,RectF d,Paint p){if(s==null)s=new Rect(0,0,b.wide,b.high);put(b,d.left,d.top,d.right-d.left,d.bottom-d.top,s.left,s.top,s.right-s.left,s.bottom-s.top);}
public void drawBitmap(Bitmap b,Rect s,Rect d,Paint p){drawBitmap(b,s,new RectF(d),p);}
}
