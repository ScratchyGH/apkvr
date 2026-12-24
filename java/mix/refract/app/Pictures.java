package refract.app;
import java.io.*;
import java.util.zip.*;
public final class Pictures{
private static int u16(byte[] d,int p){return (d[p]&255)<<8|d[p+1]&255;}
private static int u32(byte[] d,int p){return u16(d,p)<<16|u16(d,p+2);}
private static boolean isPng(byte[] d,int p,int n){return n>33&&u32(d,p)==0x89504e47;}
private static boolean isJpeg(byte[] d,int p,int n){return n>4&&u16(d,p)==0xffd8;}
public static int[] size(byte[] d,int p,int n){
if(isPng(d,p,n))return new int[]{u32(d,p+16),u32(d,p+20),0};
if(isJpeg(d,p,n))for(int q=p+2;q+9<p+n;){
if((d[q]&255)!=255){q++;continue;}
int m=d[q+1]&255;
if(m==255){q++;continue;}
if(m>=0xc0&&m<=0xc2)return new int[]{u16(d,q+7),u16(d,q+5),1};
q+=2+u16(d,q+2);
}
return null;
}
public static int[] read(byte[] d,int p,int n,int[] s)throws IOException{
if(isPng(d,p,n))return readPng(d,p,n,s);
if(isJpeg(d,p,n))return new Jpeg(d,p,n).read(s);
return null;
}
private static int[] readPng(byte[] d,int p,int n,int[] s)throws IOException{
int end=p+n,w=u32(d,p+16),h=u32(d,p+20),deep=d[p+24],kind=d[p+25],lace=d[p+28];
s[0]=w;
s[1]=h;
if((long)w*h>1<<28||w<1||h<1)return null;
int[] map=null;
int clear=-1,clearG=0,clearB=0;
ByteArrayOutputStream z=new ByteArrayOutputStream();
for(int q=p+8;q+12<=end;){
int l=u32(d,q),t=u32(d,q+4),a=q+8;
if(l<0||a+l>end)break;
if(t==0x504c5445){map=new int[256];for(int i=0;i<l/3&&i<256;i++)map[i]=0xff000000|(d[a+i*3]&255)<<16|(d[a+i*3+1]&255)<<8|d[a+i*3+2]&255;}
else if(t==0x74524e53){
if(kind==3&&map!=null)for(int i=0;i<l&&i<256;i++)map[i]=map[i]&0xffffff|d[a+i]<<24;
else if(kind==0&&l>1)clear=u16(d,a);
else if(kind==2&&l>5){clear=u16(d,a);clearG=u16(d,a+2);clearB=u16(d,a+4);}
}else if(t==0x49444154)z.write(d,a,l);
else if(t==0x49454e44)break;
q=a+l+4;
}
InputStream in=new BufferedInputStream(new InflaterInputStream(new ByteArrayInputStream(z.toByteArray())),65536);
int parts=kind==2?3:kind==4?2:kind==6?4:1,step=Math.max(1,parts*deep/8);
int[] out=new int[w*h];
int[] X={0,4,0,2,0,1,0},Y={0,0,4,0,2,0,1},DX={8,8,4,4,2,2,1},DY={8,8,8,4,4,2,2};
for(int k=0;k<(lace==1?7:1);k++){
int x0=lace==1?X[k]:0,y0=lace==1?Y[k]:0,dx=lace==1?DX[k]:1,dy=lace==1?DY[k]:1,pw=(w-x0+dx-1)/dx,ph=(h-y0+dy-1)/dy;
if(pw<=0||ph<=0)continue;
int row=(pw*parts*deep+7)/8;
byte[] now=new byte[row],old=new byte[row];
for(int y=0;y<ph;y++){
int f=in.read();
if(f<0||in.readNBytes(now,0,row)<row)return out;
for(int i=0;i<row;i++){
int a=i>=step?now[i-step]&255:0,b=old[i]&255,c=i>=step?old[i-step]&255:0,v=0;
if(f==1)v=a;else if(f==2)v=b;else if(f==3)v=(a+b)/2;
else if(f==4){int e=a+b-c,g=Math.abs(e-a),u=Math.abs(e-b),r=Math.abs(e-c);v=g<=u&&g<=r?a:u<=r?b:c;}
now[i]+=(byte)v;
}
for(int x=0;x<pw;x++){
int v;
if(deep<8){
int g=now[x*deep/8]>>8-deep-x*deep%8&(1<<deep)-1;
if(kind==3)v=map==null?0:map[g];
else{int e=g*255/((1<<deep)-1);v=(g==clear?0:0xff000000)|e*0x10101;}
}else{
int b=deep/8,q=x*parts*b,r=now[q]&255;
if(kind==3)v=map==null?0:map[r];
else if(kind==0)v=((deep==16?u16(now,q):r)==clear?0:0xff000000)|r*0x10101;
else if(kind==4)v=now[q+b]<<24|r*0x10101;
else{
int g=now[q+b]&255,u=now[q+2*b]&255,a=kind==6?now[q+3*b]&255:255;
if(kind==2&&clear>=0&&(deep==16?u16(now,q)==clear&&u16(now,q+2)==clearG&&u16(now,q+4)==clearB:r==clear&&g==clearG&&u==clearB))a=0;
v=a<<24|r<<16|g<<8|u;
}
}
out[(y0+y*dy)*w+x0+x*dx]=v;
}
byte[] t=old;
old=now;
now=t;
}
}
return out;
}
public static void png(int[] p,int w,int h,boolean alpha,OutputStream o)throws IOException{
DataOutputStream d=new DataOutputStream(o);
d.writeLong(0x89504e470d0a1a0aL);
ByteArrayOutputStream b=new ByteArrayOutputStream();
DataOutputStream t=new DataOutputStream(b);
t.writeInt(w);
t.writeInt(h);
t.write(new byte[]{8,(byte)(alpha?6:2),0,0,0});
chunk(d,"IHDR",b.toByteArray());
b.reset();
int n=alpha?4:3;
Deflater q=new Deflater(3);
try(DeflaterOutputStream z=new DeflaterOutputStream(b,q,65536)){
byte[] r=new byte[w*n+1];
for(int y=0;y<h;y++){
r[0]=1;
int x0=0,x1=0,x2=0,x3=0;
for(int x=0,i=1;x<w;x++){
int v=p[y*w+x],a=v>>16&255,g=v>>8&255,c=v&255,e=v>>>24;
r[i++]=(byte)(a-x0);
r[i++]=(byte)(g-x1);
r[i++]=(byte)(c-x2);
if(alpha)r[i++]=(byte)(e-x3);
x0=a;x1=g;x2=c;x3=e;
}
z.write(r);
}
}
q.end();
chunk(d,"IDAT",b.toByteArray());
chunk(d,"IEND",new byte[0]);
d.flush();
}
private static void chunk(DataOutputStream d,String n,byte[] b)throws IOException{
byte[] t=n.getBytes("US-ASCII");
CRC32 c=new CRC32();
c.update(t);
c.update(b);
d.writeInt(b.length);
d.write(t);
d.write(b);
d.writeInt((int)c.getValue());
}
static final int[] zig={0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
static final double[] wave=new double[64];
static{for(int x=0;x<8;x++)for(int u=0;u<8;u++)wave[x*8+u]=Math.cos((2*x+1)*u*Math.PI/16)*(u==0?Math.sqrt(.125):.5);}
private static final class Jpeg{
final byte[] d;
int p,end,w,h,high=1,wideMax=1,rest;
final int[][] q=new int[4][64];
final int[][] codes=new int[8][];
int[] id,sx,sy,tq,dc,bw,bh;
short[][] blocks;
boolean steps;
int bits,left,run;
Jpeg(byte[] b,int at,int n){d=b;p=at+2;end=at+n;}
int bit(){
if(left==0){
if(p>=end){bits=0;left=8;}
else{
bits=d[p]&255;
if(bits==255){
int m=p+1<end?d[p+1]&255:0xd9;
if(m==0)p+=2;else bits=0;
}else p++;
left=8;
}
}
return bits>>--left&1;
}
int get(int n){int v=0;while(n-->0)v=v<<1|bit();return v;}
int grow(int n){if(n==0)return 0;int v=get(n);return v<1<<n-1?v-(1<<n)+1:v;}
int code(int[] t)throws IOException{
int v=0,first=0,at=0;
for(int l=1;l<=16;l++){
v|=bit();
int c=t[l];
if(v-c<first)return t[17+at+v-first];
at+=c;
first=first+c<<1;
v<<=1;
}
throw new IOException("bad code");
}
int[] read(int[] s)throws IOException{
int eob=0;
while(p+4<=end){
if((d[p]&255)!=255){p++;continue;}
int m=d[p+1]&255;
if(m==255){p++;continue;}
if(m==0||m>=0xd0&&m<=0xd8||m==1){p+=2;continue;}
if(m==0xd9)break;
int l=u16(d,p+2),a=p+4,z=p+2+l;
if(z>end)break;
if(m==0xdb)while(a<z){int t=d[a]>>4&15,k=d[a++]&3;for(int i=0;i<64;i++){q[k][zig[i]]=t==0?d[a++]&255:u16(d,a);if(t!=0)a+=2;}}
else if(m==0xc4)while(a<z){
int k=(d[a]>>4&1)*4+(d[a]&3),n=0;
a++;
for(int i=0;i<16;i++)n+=d[a+i]&255;
int[] t=new int[17+n];
for(int i=0;i<16;i++)t[i+1]=d[a+i]&255;
for(int i=0;i<n;i++)t[17+i]=d[a+16+i]&255;
codes[k]=t;
a+=16+n;
}
else if(m>=0xc0&&m<=0xc2){
steps=m==0xc2;
h=u16(d,a+1);
w=u16(d,a+3);
int n=d[a+5]&255;
if(w<1||h<1||(long)w*h>1<<28||d[a]!=8)return null;
id=new int[n];sx=new int[n];sy=new int[n];tq=new int[n];dc=new int[n];bw=new int[n];bh=new int[n];
blocks=new short[n][];
for(int i=0;i<n;i++){id[i]=d[a+6+i*3]&255;sx[i]=d[a+7+i*3]>>4&15;sy[i]=d[a+7+i*3]&15;tq[i]=d[a+8+i*3]&3;wideMax=Math.max(wideMax,sx[i]);high=Math.max(high,sy[i]);}
for(int i=0;i<n;i++){bw[i]=(w+wideMax*8-1)/(wideMax*8)*sx[i];bh[i]=(h+high*8-1)/(high*8)*sy[i];blocks[i]=new short[bw[i]*bh[i]*64];}
}else if(m==0xc3||m>=0xc5&&m<=0xcf&&m!=0xc8&&m!=0xcc)return null;
else if(m==0xdd)rest=u16(d,a);
else if(m==0xda){
if(blocks==null)return null;
p=z;
scan(a);
continue;
}
p=z;
}
if(blocks==null)return null;
s[0]=w;
s[1]=h;
return paint();
}
void scan(int a)throws IOException{
int n=d[a++]&255;
int[] c=new int[n],td=new int[n],ta=new int[n];
for(int i=0;i<n;i++){for(int k=0;k<id.length;k++)if(id[k]==(d[a]&255))c[i]=k;td[i]=d[a+1]>>4&3;ta[i]=d[a+1]&3;a+=2;}
int from=d[a]&63,to=d[a+1]&63,hi=d[a+2]>>4&15,lo=d[a+2]&15;
if(!steps){from=0;to=63;hi=lo=0;}
left=0;
run=0;
java.util.Arrays.fill(dc,0);
boolean one=n==1;
int mx=one?(w*sx[c[0]]+wideMax*8-1)/(wideMax*8):(w+wideMax*8-1)/(wideMax*8),my=one?(h*sy[c[0]]+high*8-1)/(high*8):(h+high*8-1)/(high*8);
int until=rest;
try{
for(int y=0;y<my;y++)for(int x=0;x<mx;x++){
if(rest>0&&until==0){
left=0;
while(p+1<end&&!((d[p]&255)==255&&(d[p+1]&255)>=0xd0&&(d[p+1]&255)<=0xd7)){if((d[p]&255)==255&&(d[p+1]&255)>=0xc0&&(d[p+1]&255)!=255)return;p++;}
p+=2;
java.util.Arrays.fill(dc,0);
run=0;
until=rest;
}
until--;
for(int i=0;i<n;i++){
int k=c[i];
for(int v=0;v<(one?1:sy[k]);v++)for(int u=0;u<(one?1:sx[k]);u++){
int at=((one?y:y*sy[k]+v)*bw[k]+(one?x:x*sx[k]+u))*64;
block(blocks[k],at,k,codes[td[i]],codes[4+ta[i]],from,to,hi,lo);
}
}
}
}catch(IOException|IndexOutOfBoundsException|NullPointerException e){}
left=0;
}
void block(short[] b,int at,int k,int[] D,int[] A,int from,int to,int hi,int lo)throws IOException{
if(from==0){
if(hi==0){dc[k]+=grow(code(D));b[at]=(short)(dc[k]<<lo);}
else if(bit()==1)b[at]|=(short)(1<<lo);
if(steps)return;
from=1;
}
if(hi==0){
if(run>0){run--;return;}
for(int i=from;i<=to;i++){
int c=code(A),r=c>>4,s=c&15;
if(s==0){
if(r<15){if(steps)run=(1<<r)-1+get(r);return;}
i+=15;
continue;
}
i+=r;
if(i>63)return;
b[at+zig[i]]=(short)(grow(s)<<lo);
}
return;
}
int plus=1<<lo,i=from;
if(run==0)for(;i<=to;i++){
int c=code(A),r=c>>4,s=c&15,v=0;
if(s==0){if(r<15){run=(1<<r)+get(r);break;}}
else v=bit()==1?plus:-plus;
for(;i<=to;i++){
int z=at+zig[i];
if(b[z]!=0)fix(b,z,plus);
else if(r--==0){if(v!=0)b[z]=(short)v;break;}
}
}
if(run>0){for(;i<=to;i++){int z=at+zig[i];if(b[z]!=0)fix(b,z,plus);}run--;}
}
void fix(short[] b,int z,int plus){if(bit()==1&&(b[z]&plus)==0)b[z]+=(short)(b[z]>0?plus:-plus);}
int[] paint(){
int n=blocks.length;
byte[][] flat=new byte[n][];
double[] t=new double[64];
for(int k=0;k<n;k++){
int wide=bw[k]*8;
byte[] f=flat[k]=new byte[wide*bh[k]*8];
int[] Q=q[tq[k]];
short[] b=blocks[k];
for(int by=0;by<bh[k];by++)for(int bx=0;bx<bw[k];bx++){
int at=(by*bw[k]+bx)*64;
for(int v=0;v<8;v++)for(int x=0;x<8;x++){double s=0;for(int u=0;u<8;u++){int c=b[at+v*8+u];if(c!=0)s+=c*Q[v*8+u]*wave[x*8+u];}t[v*8+x]=s;}
for(int y=0;y<8;y++)for(int x=0;x<8;x++){double s=128.5;for(int v=0;v<8;v++)s+=t[v*8+x]*wave[y*8+v];f[(by*8+y)*wide+bx*8+x]=(byte)Math.max(0,Math.min(255,(int)Math.floor(s)));}
}
}
int[] o=new int[w*h];
for(int y=0;y<h;y++)for(int x=0;x<w;x++){
int l=flat[0][y*sy[0]/high*bw[0]*8+x*sx[0]/wideMax]&255;
if(n<3){o[y*w+x]=0xff000000|l*0x10101;continue;}
double cb=(flat[1][y*sy[1]/high*bw[1]*8+x*sx[1]/wideMax]&255)-128,cr=(flat[2][y*sy[2]/high*bw[2]*8+x*sx[2]/wideMax]&255)-128;
o[y*w+x]=0xff000000|cut(l+1.402*cr)<<16|cut(l-.344136*cb-.714136*cr)<<8|cut(l+1.772*cb);
}
return o;
}
}
private static int cut(double v){return v<0?0:v>255?255:(int)(v+.5);}
private static final int[] lum={16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99};
public static void jpeg(int[] p,int w,int h,int quality,OutputStream o)throws IOException{
int s=quality<=0?5000:quality<50?5000/quality:200-Math.min(100,quality)*2;
int[] q=new int[64];
for(int i=0;i<64;i++)q[i]=Math.max(1,Math.min(255,(lum[i]*s+50)/100));
DataOutputStream d=new DataOutputStream(new BufferedOutputStream(o));
d.writeShort(0xffd8);
d.write(new byte[]{(byte)255,(byte)0xe0,0,16,'J','F','I','F',0,1,1,0,0,1,0,1,0,0});
d.writeShort(0xffdb);d.writeShort(67);d.write(0);
for(int i=0;i<64;i++)d.write(q[zig[i]]);
d.writeShort(0xffc0);d.writeShort(17);d.write(8);d.writeShort(h);d.writeShort(w);d.write(new byte[]{3,1,0x11,0,2,0x11,0,3,0x11,0});
d.writeShort(0xffc4);d.writeShort(19+12);d.write(0);d.write(new byte[]{0,0,0,12,0,0,0,0,0,0,0,0,0,0,0,0});for(int i=0;i<12;i++)d.write(i);
int[] ac=new int[256];
int many=0;
java.util.List<Integer> all=new java.util.ArrayList<>();
all.add(0);
all.add(0xf0);
for(int r=0;r<16;r++)for(int c=1;c<=10;c++)all.add(r<<4|c);
d.writeShort(0xffc4);d.writeShort(19+all.size());d.write(0x10);
byte[] count=new byte[16];
count[7]=(byte)all.size();
d.write(count);
for(int i=0;i<all.size();i++){d.write(all.get(i));ac[all.get(i)]=i;}
d.writeShort(0xffda);d.writeShort(12);d.write(new byte[]{3,1,0,2,0,3,0,0,63,0});
long[] acc=new long[2];
int[] last=new int[3];
double[] f=new double[64],t=new double[64];
for(int by=0;by<h;by+=8)for(int bx=0;bx<w;bx+=8)for(int k=0;k<3;k++){
for(int y=0;y<8;y++)for(int x=0;x<8;x++){
int v=p[Math.min(h-1,by+y)*w+Math.min(w-1,bx+x)],r=v>>16&255,g=v>>8&255,b=v&255;
f[y*8+x]=k==0?.299*r+.587*g+.114*b-128:k==1?-.168736*r-.331264*g+.5*b:.5*r-.418688*g-.081312*b;
}
for(int y=0;y<8;y++)for(int u=0;u<8;u++){double e=0;for(int x=0;x<8;x++)e+=f[y*8+x]*wave[x*8+u];t[y*8+u]=e;}
int[] c=new int[64];
for(int v=0;v<8;v++)for(int u=0;u<8;u++){double e=0;for(int y=0;y<8;y++)e+=t[y*8+u]*wave[y*8+v];c[v*8+u]=(int)Math.round(e/q[v*8+u]);}
int diff=c[0]-last[k],n=32-Integer.numberOfLeadingZeros(Math.abs(diff));
last[k]=c[0];
bits(d,acc,n,4);
if(n>0)bits(d,acc,diff<0?diff+(1<<n)-1:diff,n);
int z=0;
for(int i=1;i<64;i++){
int v=Math.max(-1023,Math.min(1023,c[zig[i]]));
if(v==0){z++;continue;}
while(z>15){bits(d,acc,ac[0xf0],8);z-=16;}
n=32-Integer.numberOfLeadingZeros(Math.abs(v));
bits(d,acc,ac[z<<4|n],8);
bits(d,acc,v<0?v+(1<<n)-1:v,n);
z=0;
}
if(z>0)bits(d,acc,ac[0],8);
}
bits(d,acc,127,7);
d.writeShort(0xffd9);
d.flush();
}
private static void bits(DataOutputStream d,long[] a,int v,int n)throws IOException{
a[0]=a[0]<<n|v&(1L<<n)-1;
a[1]+=n;
while(a[1]>=8){int b=(int)(a[0]>>a[1]-8)&255;d.write(b);if(b==255)d.write(0);a[1]-=8;a[0]&=(1L<<a[1])-1;}
}
}
