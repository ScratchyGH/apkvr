struct In{float4 p:SV_POSITION;float4 col:COLOR0;float2 uv:TEXCOORD0;};
cbuffer P:register(b0){float4 ua;float4 ub;float4 uc;float4 ud;float4 ue;};
float3 gr(float x){return float3(x,x,x);}
float2 rot(float2 p,float a){float c=cos(a),s=sin(a);return float2(c*p.x-s*p.y,s*p.x+c*p.y);}
float box3(float3 p,float3 h,float r){float3 q=abs(p)-h+gr(r);return length(max(q,gr(0.0)))+min(max(q.x,max(q.y,q.z)),0.0)-r;}
float box2(float2 p,float2 h,float r){float2 q=abs(p)-h+float2(r,r);return length(max(q,float2(0.0,0.0)))+min(max(q.x,q.y),0.0)-r;}
float slab(float d,float z,float h,float r){float2 w=float2(d+r,abs(z)-h+r);return min(max(w.x,w.y),0.0)+length(max(w,float2(0.0,0.0)))-r;}
float capsule(float3 p,float3 a,float3 b,float r){float3 pa=p-a,ba=b-a;float h=clamp(dot(pa,ba)/dot(ba,ba),0.0,1.0);return length(pa-ba*h)-r;}
float cylz(float3 p,float rad,float h,float r){return slab(length(p.xy)-rad,p.z,h,r);}
float logo2(float2 p){
float d=box2(p,float2(1.0,0.737),0.315);
float x=clamp(p.x/0.447,-1.0,1.0);
float y=-0.737+0.184*(1.0+cos(3.14159265*x));
float k=-0.184*3.14159265/0.447*sin(3.14159265*x);
if(abs(p.x)>0.447){y=-0.737;k=0.0;}
return max(d,(y-p.y)/sqrt(1.0+k*k));
}
float star2(float2 p,float r){
float an=3.14159265/5.0;
float2 e=float2(cos(3.14159265/3.2),sin(3.14159265/3.2));
float a=atan2(p.x,p.y);
float bn=a-2.0*an*floor(a/(2.0*an))-an;
float2 q=length(p)*float2(cos(bn),abs(sin(bn)));
q-=r*float2(cos(an),sin(an));
q+=e*clamp(-dot(q,e),0.0,r*sin(an)/e.y);
return length(q)*sign(q.x);
}
float2 pick(float2 a,float d,float m){if(d<a.x){a.x=d;a.y=m;}return a;}
float2 headset(float3 p){
p/=0.98;
p.y-=0.02;
float3 q=p;
q.z+=0.17*q.x*q.x-0.08;
float shell=slab(box2(q.xy,float2(0.95,0.50),0.34),q.z,0.33,0.20);
float nose=length(float3(q.x*0.9,(q.y+0.56)*1.25,q.z-0.02))-0.25;
shell=max(shell,-nose);
float2 r=float2(shell*0.9,1.0);
float plate=slab(box2(q.xy-float2(0.0,0.015),float2(0.83,0.36),0.28),q.z-0.325,0.045,0.035);
plate=max(plate,-(length(float3(q.x*0.9,(q.y+0.50)*1.3,q.z-0.3))-0.23));
r=pick(r,plate*0.9,2.0);
float3 l=float3(abs(q.x)-0.47,q.y-0.02,q.z-0.37);
r=pick(r,max(cylz(l,0.125,0.028,0.012),-(length(l.xy)-0.088)),5.0);
r=pick(r,length(float3(l.x,l.y,l.z*1.9+0.04))*0.8-0.066,2.0);
r=pick(r,cylz(q-float3(0.0,0.20,0.372),0.028,0.012,0.008),7.0);
float gasket=slab(box2(p.xy-float2(0.0,-0.01),float2(0.78,0.41),0.30),p.z+0.30,0.15,0.11);
gasket=max(gasket,-(length(float3(p.x*0.85,p.y+0.50,p.z+0.3))-0.26));
r=pick(r,gasket,3.0);
float3 m=float3(abs(p.x),p.y,p.z);
r=pick(r,capsule(m,float3(0.93,0.05,-0.08),float3(1.05,0.05,-0.62),0.095),1.0);
r=pick(r,length(float3((m.x-0.99)*1.6,m.y-0.05,m.z+0.14))*0.62-0.08,5.0);
float ring=length(float2(length(float2(p.x,p.z+0.62))-1.05,max(abs(p.y-0.05)-0.085,0.0)))-0.035;
r=pick(r,max(ring,p.z+0.60),3.0);
float top=length(float2(length(float2(p.y+0.12,p.z+0.72))-0.78,max(abs(p.x)-0.10,0.0)))-0.032;
r=pick(r,max(top,-(p.y-0.02)),3.0);
r.x*=0.98;
return r;
}
float2 chip(float3 p){
p.xy=rot(p.xy,0.0);
float2 r=float2(box3(p,float3(0.70,0.70,0.12),0.045),4.0);
r=pick(r,box3(p-float3(0.0,0.0,0.13),float3(0.47,0.47,0.055),0.025),9.0);
float mark=logo2((p.xy)/0.29)*0.29;
r.x=max(r.x,-max(mark,abs(p.z-0.19)-0.022));
if(mark<0.004&&p.z>0.14&&r.x<0.012)r.y=7.0;
float2 a=abs(p.xy);
if(a.y>a.x)a=a.yx;
float cell=clamp(floor(a.y/0.176+0.5),0.0,3.0);
float2 pin=float2(a.x-0.80,a.y-cell*0.176);
if(abs(p.x)>abs(p.y))pin.y=abs(p.y)-cell*0.176;else pin.y=abs(p.x)-cell*0.176;
r=pick(r,box3(float3(pin.x,pin.y,p.z+0.03),float3(0.13,0.042,0.022),0.012),6.0);
float2 c=abs(p.xy)-float2(0.585,0.585);
r=pick(r,box3(float3(c,p.z-0.135),float3(0.045,0.045,0.025),0.012),5.0);
float2 s=float2(abs(p.x)-0.585,abs(abs(p.y)-0.2)-0.1);
r=pick(r,box3(float3(s,p.z-0.135),float3(0.035,0.05,0.022),0.008),6.0);
r=pick(r,cylz(p-float3(-0.37,0.37,0.188),0.028,0.006,0.004),7.0);
return r;
}
float2 stick(float3 p,float press){
p.yz=rot(p.yz,-0.62);
float2 r=float2(slab(length(p.xz)-0.30,p.y+0.20,0.09,0.06),4.0);
r=pick(r,max(length(p-float3(0.0,-0.19,0.0))-0.235,-(p.y+0.14)),3.0);
p.y+=press*0.11;
r=pick(r,slab(length(p.xz)-0.075,p.y-0.05,0.13,0.02),5.0);
float cap=slab(length(p.xz)-0.215,p.y-0.21,0.065,0.05);
cap=max(cap,-(length(p-float3(0.0,0.82,0.0))-0.57));
r=pick(r,cap,8.0);
r=pick(r,slab(abs(length(p.xz)-0.185)-0.022,p.y-0.268,0.018,0.012),3.0);
return r;
}
float2 menu(float3 p,float press,float row){
float3 q=p-float3(0.0,0.34,-0.12);
float2 r=float2(slab(box2(q.xy,float2(0.86,0.60),0.14),q.z,0.055,0.025),4.0);
r=pick(r,slab(box2(q.xy-float2(-0.36,0.44),float2(0.30,0.028),0.028),q.z-0.07,0.014,0.008),5.0);
for(int i=0;i<4;i++){
float y=0.24-float(i)*0.215;
float on=clamp(1.0-abs(row-float(i))*1.6,0.0,1.0);
float2 at=q.xy-float2(0.0,y);
r=pick(r,slab(box2(at,float2(0.68,0.078),0.078),q.z-0.066-on*0.035,0.02+on*0.01,0.012),on>0.5?7.0:8.0);
}
float2 a=stick(p-float3(-0.55,-0.62,0.28),press),b=stick(p-float3(0.55,-0.62,0.28),press);
r=pick(r,a.x,a.y);
r=pick(r,b.x,b.y);
return r;
}
float2 favourite(float3 p,float time){
float3 q=p-float3(-0.30,-0.10,-0.42);
q.xy=rot(q.xy,0.20);
float2 r=float2(slab(box2(q.xy,float2(0.62,0.62),0.14),q.z,0.06,0.03),4.0);
q=p-float3(-0.10,-0.04,-0.12);
q.xy=rot(q.xy,0.07);
r=pick(r,slab(box2(q.xy,float2(0.65,0.65),0.15),q.z,0.065,0.03),8.0);
q=p-float3(0.12,0.04,0.20);
q.xy=rot(q.xy,-0.07);
r=pick(r,slab(box2(q.xy,float2(0.68,0.68),0.16),q.z,0.075,0.035),1.0);
float mark=logo2((q.xy+float2(0.0,0.06))/0.40)*0.40;
r=pick(r,slab(mark,q.z-0.085,0.022,0.012),3.0);
float3 s=p-float3(0.66,0.62,0.55);
s.xz=rot(s.xz,sin(time)*0.5);
s.xy=rot(s.xy,-0.16);
r=pick(r,slab(star2(s.xy,0.38)-0.025,s.z,0.085,0.045),6.0);
return r;
}
float2 watch(float3 p,float time){
p.y+=0.08;
float2 r=float2(cylz(p,0.86,0.17,0.09),5.0);
r.x=max(r.x,-cylz(p-float3(0.0,0.0,0.20),0.73,0.08,0.02));
r=pick(r,cylz(p-float3(0.0,0.0,0.09),0.735,0.035,0.01),1.0);
r=pick(r,slab(abs(length(p.xy)-0.775)-0.035,p.z-0.17,0.025,0.018),5.0);
float a=atan2(p.y,p.x),step0=3.14159265/6.0;
float a2=a-step0*floor(a/step0+0.5);
float2 t=length(p.xy)*float2(cos(a2),sin(a2));
float n=floor(a/step0+0.5);
float big=abs(n-3.0*floor(n/3.0+0.5))<0.5?1.0:0.0;
r=pick(r,box3(float3(t.x-0.625+big*0.025,t.y,p.z-0.128),float3(0.045+big*0.03,0.012+big*0.01,0.012),0.004),3.0);
float3 h=p-float3(0.0,0.0,0.16);
h.xy=rot(h.xy,-1.0);
r=pick(r,box3(h-float3(0.0,0.20,0.0),float3(0.038,0.24,0.016),0.014),4.0);
h=p-float3(0.0,0.0,0.19);
h.xy=rot(h.xy,time);
r=pick(r,box3(h-float3(0.0,0.24,0.0),float3(0.014,0.40,0.012),0.008),6.0);
r=pick(r,cylz(p-float3(0.0,0.0,0.19),0.06,0.04,0.02),6.0);
r=pick(r,capsule(p,float3(0.0,0.86,0.0),float3(0.0,0.99,0.0),0.085),5.0);
r=pick(r,slab(length(p.xz)-0.17,p.y-1.06,0.065,0.035),5.0);
float3 m=float3(abs(p.x),p.y,p.z);
r=pick(r,capsule(m,float3(0.60,0.62,0.0),float3(0.70,0.73,0.0),0.07),4.0);
return r;
}
float2 mark3(float3 p){
return float2(slab(logo2(p.xy/1.0),p.z,0.19*ue.w+0.004,0.07*ue.w),1.0);
}
float2 shape(int k,float3 p){
if(k==0)return headset(p);
if(k==1)return chip(p);
if(k==2)return menu(p,ue.x,ue.y);
if(k==3)return favourite(p,ua.w);
if(k==4)return watch(p,ua.w);
return mark3(p);
}
float3 toObject(float3 p){
p.y-=ub.w;
p.xz=rot(p.xz,uc.x);
p.yz=rot(p.yz,uc.y);
return p;
}
float2 world(float3 w){
float3 p=toObject(w);
float t=ub.z;
bool mixing=t>0.0&&t<1.0;
float wave=mixing?sin(3.14159265*t):0.0;
p.xz=rot(p.xz,wave*p.y*1.15);
int first=int((t>=1.0?ub.y:ub.x)+0.5),second=int(ub.y+0.5);
float2 a=float2(9.0,1.0),b=float2(9.0,1.0);
LOOP for(int k=0;k<(mixing?2:1);k++){
float2 h=shape(k==0?first:second,p);
if(k==0)a=h;else b=h;
}
if(!mixing)return a;
float s=smoothstep(0.18,0.82,t);
float d=lerp(a.x,b.x,s)-wave*0.050;
d+=wave*0.018*sin(8.0*p.x+ua.w*7.0)*sin(8.0*p.y-ua.w*5.0)*sin(8.0*p.z+ua.w*6.0);
return float2(d*(1.0-0.3*wave),s<0.5?a.y:b.y);
}
float softbox(float3 r,float3 dir,float3 side,float w,float h,float blur){
dir=normalize(dir);
side=normalize(side-dir*dot(side,dir));
float3 up=cross(dir,side);
float f=dot(r,dir);
if(f<=0.0)return 0.0;
float u=dot(r,side)/f,v=dot(r,up)/f;
return (1.0-smoothstep(w-blur,w+blur,abs(u)))*(1.0-smoothstep(h-blur,h+blur,abs(v)));
}
float3 env(float3 r,float rough){
float b=0.03+rough*0.9;
float3 c=lerp(float3(0.018,0.018,0.020),float3(0.20,0.205,0.22),smoothstep(-0.5-rough,0.7+rough,r.y));
c+=float3(3.2,3.1,2.95)*softbox(r,float3(-0.55,0.65,0.55),float3(1.0,0.0,0.6),0.55,0.34,b);
c+=float3(1.5,1.55,1.7)*softbox(r,float3(0.95,0.10,0.28),float3(0.0,0.0,1.0),0.12,0.80,b);
c+=float3(2.2,2.2,2.3)*softbox(r,float3(0.25,0.45,-0.85),float3(1.0,0.0,0.0),0.70,0.18,b);
c+=float3(0.55,0.54,0.52)*softbox(r,float3(-0.9,-0.05,0.35),float3(0.0,0.0,1.0),0.20,0.60,b);
c+=float3(0.45,0.45,0.46)*softbox(r,float3(0.0,0.05,1.0),float3(1.0,0.0,0.0),1.4,0.10,b+0.05);
return c;
}
float3 shade(float3 p,float3 n,float3 v,float id,float shadow,float ao){
float3 tone=float3(0.74,0.72,0.69);float rough=0.34,metal=0.0,glow=0.0;
if(id>1.5){tone=float3(0.006,0.007,0.010);rough=0.04;}
if(id>2.5){tone=float3(0.030,0.030,0.035);rough=0.85;}
if(id>3.5){tone=float3(0.060,0.064,0.078);rough=0.38;metal=0.35;}
if(id>4.5){tone=float3(0.72,0.71,0.69);rough=0.24;metal=1.0;}
if(id>5.5){tone=float3(0.80,0.62,0.36);rough=0.22;metal=1.0;}
if(id>6.5){tone=float3(0.85,0.84,0.80);rough=0.3;metal=0.0;glow=0.55;}
if(id>7.5){tone=float3(0.20,0.20,0.22);rough=0.42;metal=0.0;glow=0.0;}
if(id>8.5){tone=float3(0.36,0.37,0.40);rough=0.34;metal=1.0;rough+=0.07*sin(p.y*260.0+p.x*3.0);}
float wave=(ub.z>0.0&&ub.z<1.0)?sin(3.14159265*ub.z):0.0;
float liquid=smoothstep(0.08,0.75,wave);
tone=lerp(tone,float3(0.83,0.82,0.80),liquid);
rough=lerp(rough,0.05,liquid);
metal=lerp(metal,1.0,liquid);
glow*=1.0-liquid;
float3 key=normalize(float3(-0.55,0.75,0.55)),rim=normalize(float3(0.7,0.25,-0.65));
float nl=max(dot(n,key),0.0),nv=max(dot(n,v),0.001);
float3 f0=lerp(gr(0.045),tone,metal);
float3 F=f0+(max(gr(1.0-rough),f0)-f0)*pow(1.0-nv,5.0);
float3 diff=tone*(1.0-metal)*(float3(1.15,1.11,1.04)*nl*shadow+lerp(float3(0.07,0.07,0.08),float3(0.30,0.31,0.34),0.5+0.5*n.y)*ao+float3(0.16,0.16,0.18)*max(n.z,0.0)*ao);
float3 hv=normalize(key+v);
float a=max(rough*rough,0.008),nh=max(dot(n,hv),0.0),dd=nh*nh*(a*a-1.0)+1.0;
float3 spec=F*min(a*a/(3.14159265*dd*dd),24.0)*nl*shadow*0.5;
float3 refl=env(reflect(-v,n),rough)*F*(0.45+0.55*ao)*(0.6+0.4*shadow);
float3 edge=float3(0.55,0.57,0.66)*pow(1.0-nv,3.0)*max(dot(n,rim),0.0)*ao;
return diff+spec+refl+edge+tone*glow;
}
float3 film(float3 c){
c*=0.92;
c=(c*(2.51*c+gr(0.03)))/(c*(2.43*c+gr(0.59))+gr(0.14));
return pow(max(c,gr(0.0)),gr(1.0/2.2));
}
float hash(float2 p){return frac(52.9829189*frac(dot(p,float2(0.06711056,0.00583715))));}
float4 draw(float2 pix){
float R=ua.z;
float2 sp=(pix-ua.xy)/R;
sp.y=-sp.y;
float3 bg=float3(17.0,17.0,19.0)/255.0;
float2 g=float2(sp.x*0.55,sp.y*0.75-0.05);
bg+=float3(0.058,0.058,0.064)*exp(-dot(g,g)*0.9)*uc.w*smoothstep(1.9,0.8,length(sp));
float3 ro=float3(0.0,uc.z,9.0);
float3 rd=normalize(float3(sp,0.0)-ro);
float px=1.0/(R*9.0);
float cover=0.0,id=0.0;
float3 hit=gr(0.0);
float bsum=dot(ro-float3(0.0,ub.w,0.0),rd);
float3 oc=ro-float3(0.0,ub.w,0.0);
float disc=bsum*bsum-(dot(oc,oc)-3.24);
if(disc>0.0&&ud.w>0.0){
float t=-bsum-sqrt(disc),far=-bsum+sqrt(disc),near=1.0,nt=t,nid=1.0,last=0.0;
LOOP for(int i=0;i<110;i++){
float2 h=world(ro+rd*t);
float ratio=h.x/(t*px*1.3);
if(ratio<near){near=ratio;nt=t;nid=h.y;}
if(h.x<t*px*0.35){cover=1.0;hit=ro+rd*t;id=h.y;break;}
t+=h.x*0.86;
if(t>far)break;
}
if(cover<0.5&&near<1.0){cover=1.0-max(near,0.0);hit=ro+rd*nt;id=nid;}
}
float3 col=bg;
float floorY=-1.22;
bool floorHit=false;
float3 fp=gr(0.0);
float fade=0.0;
if(cover<0.999&&rd.y<-0.001&&ud.w>0.0){
float tf=(floorY-ro.y)/rd.y;
fp=ro+rd*tf;
float2 f=float2(fp.x,fp.z*1.3);
fade=exp(-dot(f,f)*0.55)*uc.w*smoothstep(1.95,1.3,length(sp));
floorHit=fade>0.004;
}
float3 n=gr(0.0);
float ao=1.0,shadow=1.0;
if(cover>0.0){
float3 nn=gr(0.0);
LOOP for(int i=0;i<4;i++){
float3 e=float3(i==0||i==3?1.0:-1.0,i==2||i==3?1.0:-1.0,i==1||i==3?1.0:-1.0);
nn+=e*world(hit+e*0.0022).x;
}
n=normalize(nn);
}
bool isHit=cover>=0.999;
float area=smoothstep(3.0,1.2,fp.x*fp.x+fp.z*fp.z);
if(isHit||(floorHit&&area>0.0)){
float3 so=isHit?hit+n*0.012:fp+float3(0.0,0.01,0.0);
float3 sd=isHit?normalize(float3(-0.55,0.75,0.55)):normalize(float3(-0.12,1.0,0.12));
float soft=isHit?11.0:2.2;
float t=0.03,s=1.0;
LOOP for(int i=0;i<30;i++){
float h=world(so+sd*t).x;
s=min(s,soft*h/t);
t+=clamp(h,0.03,0.22);
if(s<0.02||t>2.4)break;
}
shadow=smoothstep(0.0,1.0,s);
}
if(isHit){
float occ=0.0,w=1.0;
LOOP for(int i=1;i<=4;i++){
float h=0.035*float(i);
occ+=(h-world(hit+n*h).x)*w;
w*=0.72;
}
ao=clamp(1.0-occ*4.0,0.25,1.0);
}
if(floorHit){
col+=float3(0.030,0.030,0.034)*fade*ud.w;
col*=1.0-(1.0-shadow)*0.80*fade*ud.w*(cover>=0.999?0.0:area);
}
if(cover>0.0){
float3 c=film(shade(toObject(hit),n,-rd,id,isHit?shadow:0.8,ao));
col=lerp(col,c,cover*ud.w);
}
return float4(col,1.0);
}
float4 main(In i):SV_Target{
float2 pix=i.p.xy;
float4 c=draw(pix);
c.rgb+=gr((hash(pix)-0.5)/300.0);
float hole=ud.x;
if(hole>0.0){
float d=length(pix-ud.yz);
c.a*=smoothstep(hole-1.5,hole+1.5,d);
}
c.a*=ue.z;
return c;
}
