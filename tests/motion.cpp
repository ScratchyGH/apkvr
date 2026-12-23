#include "../src/motion.h"
#include <cstdio>
#include <cstdlib>
#include "gorilla.h"
struct Result{float speed,side,height,peak,low;};
Result run(float body,int hz,float seconds,bool sprint,int jump,bool wall,float x=0,float y=1){
Gorilla g;
g.bodyBelow=body;
g.w.planes.push_back({{0,1,0},0});
if(wall)g.w.planes.push_back({{0,0,1},-1.0f});
Vec head{0,1.6f,0};
g.rig={0,body-1.6f,0};
Mover m;
m.mode=Move::arms;
Vec rest[2]{{-0.18f,-0.22f,-0.4f},{0.18f,-0.22f,-0.4f}};
Vec h[2]{head+rest[0],head+rest[1]};
for(int i=0;i<2;i++)g.last[i]=g.rig+h[i];
g.lastPos=g.rig;
float dt=1.0f/hz,peak=0,low=99,heights=0;int n=0;
Vec start;float t0=1;
bool begun=false;
for(float t=0;t<seconds;t+=dt){
MoveInput in;
in.x=jump==1?0:x;in.y=jump==1?0:y;in.sprint=sprint;
in.jump=jump==1?t>0.3f&&t<0.4f:jump==2?t>0.2f:jump==3?std::fmod(t,1.3f)<0.1f:false;
auto o=m.update(in,rest,dt);
for(int i=0;i<2;i++)h[i]=head+o.hand[i];
g.step(head,h,dt);
float y=g.rig.y+1.6f;
peak=std::max(peak,y);
if(t>=t0){if(!begun){begun=true;start=g.rig;}heights+=y;n++;low=std::min(low,y);}
}
Vec d=(g.rig-start)*(1/(seconds-t0));
return {-d.z,d.x,n?heights/n:0,peak,low};
}
int main(){
int bad=0;
for(float body:{0.55f,0.65f,0.75f,0.9f})for(int hz:{45,72,90,120}){
auto w=run(body,hz,6,false,0,false),s=run(body,hz,6,true,0,false),j=run(body,hz,3,false,1,false),c=run(body,hz,4,false,2,true),l=run(body,hz,6,false,0,false,1,0),f=run(body,hz,8,true,3,false);
printf("body %.2f %3dHz walk %.2f m/s drift %.2f head %.2f-%.2f  sprint %.2f  jump +%.2f  climb %.2f  strafe %.2f  running jump %.2f m/s +%.2f\n",body,hz,w.speed,w.side,w.low,w.peak,s.speed,j.peak-body,c.peak,l.side,f.speed,f.peak-body);
if(f.speed<s.speed*0.7f||f.peak-body<0.8f||w.speed<4||s.speed<w.speed||j.peak-body<0.6f||c.peak<3||l.side<2||std::fabs(w.side)>0.3f)bad++;
}
printf("bad %d\n",bad);
return bad;
}
