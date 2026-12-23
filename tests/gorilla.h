#pragma once
#include "../src/math.h"
#include <vector>
struct Plane{Vec n;float d;};
struct World{std::vector<Plane> planes;float r=0.05f;
bool sweep(Vec from,Vec d,Vec& end,Vec* normal=nullptr){
float best=2;Vec n;
for(auto& p:planes){
float a=dot(p.n,from)-p.d-r,b=dot(p.n,from+d)-p.d-r;
if(b<0&&a>=-1e-4f){float t=a<=0?0:a/(a-b);if(t<best){best=t;n=p.n;}}
}
if(best>1){end=from+d;return false;}
end=from+d*best;
if(normal)*normal=n;
return true;
}
bool cast(Vec from,Vec d,Vec& end,bool single){
Vec n;
if(!sweep(from,d,end,&n))return false;
Vec left=from+d-end;
Vec slide=(left-n*dot(left,n))*(single?0.03f:0.001f);
Vec e;
sweep(end,slide,e);
end=e;
return true;
}
};
struct Gorilla{
World w;Vec rig,vel;float bodyBelow;
Vec last[2];bool was[2]{};
std::vector<Vec> hist=std::vector<Vec>(10);int hi=0;Vec avg,lastPos;
Vec clampArm(Vec h,Vec head){Vec d=h-head;float l=length(d);return l<1.5f?h:head+d*(1.5f/l);}
void step(Vec headLocal,Vec handLocal[2],float dt){
bool col[2]{};
Vec first[2];
Vec head=rig+headLocal;
auto cur=[&](int i){return clampArm(rig+handLocal[i],rig+headLocal);};
for(int i=0;i<2;i++){
Vec d=cur(i)-last[i]+Vec{0,-2*9.8f*dt*dt,0},e;
if(w.cast(last[i],d,e,true)){first[i]=(was[i]?last[i]:e)-cur(i);vel={};col[i]=true;}
}
Vec m=(col[0]||was[0])&&(col[1]||was[1])?(first[0]+first[1])*0.5f:first[0]+first[1];
rig=rig+m;
for(int i=0;i<2;i++){
Vec d=cur(i)-last[i],e;
if(w.cast(last[i],d,e,!((col[0]||was[0])&&(col[1]||was[1])))){last[i]=e;col[i]=true;}
else last[i]=cur(i);
}
Vec v=(rig-lastPos)*(1/dt);
avg=avg+(v-hist[hi])*(1.0f/hist.size());
hist[hi]=v;hi=(hi+1)%hist.size();lastPos=rig;
if(col[0]||col[1])if(length(avg)>0.3f)vel=length(avg)*1.1f>6.5f?avg*(6.5f/length(avg)):avg*1.1f;
for(int i=0;i<2;i++){
if(col[i]&&length(cur(i)-last[i])>1){last[i]=cur(i);col[i]=false;}
was[i]=col[i];
}
(void)head;
vel.y-=9.8f*dt;
rig=rig+vel*dt;
float feet=rig.y+headLocal.y-bodyBelow;
if(feet<0){rig.y-=feet;vel.y=std::max(vel.y,0.0f);vel.x*=0.9f;vel.z*=0.9f;}
for(auto& p:w.planes)if(std::fabs(p.n.y)<0.5f){float g=dot(p.n,rig+headLocal)-p.d-0.25f;if(g<0){rig=rig+p.n*-g;float q=dot(vel,p.n);if(q<0)vel=vel-p.n*q;}}
}
};
