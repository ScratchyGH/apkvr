#pragma once
#include "math.h"
enum class Move{sticks,arms,teleport,swing,room,mixed,count};
inline const char* moveKey(Move m){
static const char* names[]{"sticks","arms","teleport","swing","room","mixed"};
return names[(int)m];
}
inline const char* moveLabel(Move m){
static const char* names[]{"Thumbsticks","Arm movement","Teleport","Arm swinging","Room-scale","Custom mix"};
return names[(int)m];
}
inline Move moveFrom(const char* s){
for(int i=0;i<(int)Move::count;i++){
const char* a=moveKey((Move)i);
const char* b=s;
while(*a&&*a==*b){a++;b++;}
if(!*a&&!*b)return (Move)i;
}
return Move::sticks;
}
struct MoveInput{
float x=0,y=0;
bool jump=false,sprint=false,step=false,slow=false;
float yaw=0;
};
struct MoveOutput{
Vec hand[2];
bool driven[2]{};
bool floorAim=false,lookAim=false;
float stickX=0,stickY=0,aimStickY=0;
bool sprint=false,jump=false,grip=false;
Vec walk;
};
class Reach{
float out=0,back=0,hold=0;
bool was=false,due=false,shut=false;
public:
bool press=false;
float update(bool down,bool stay,float dt){
if(down&&!was){due=true;hold=0;shut=false;}
was=down;
bool want=due||(down&&stay&&!shut);
out=want?std::min(1.0f,out+dt/0.085f):std::max(0.0f,out-dt/0.17f);
press=out>0.8f&&want;
if(press&&due){hold+=dt;if(hold>=0.07f){due=false;if(!stay)shut=true;}}
if(!stay&&down&&!due)press=true;
return ease(out);
}
};
class Mover{
float phase=0,jumpTime=-1,held=0,pulse=0,blend=0,goX=0,goY=0,rate=0,driftX=0,driftY=0;
bool wasJump=false,aiming=false;
Vec shown[2],origin[2];
static float side(int i){return i?0.24f:-0.24f;}
static Vec stride(int i,float dx,float dy,float phase,float reach){
float u=phase+i*0.5f;
u-=std::floor(u);
const float stance=0.56f,half=0.55f;
float along,lift=0;
if(u<stance)along=half-u/stance*2*half;
else{
float r=(u-stance)/(1-stance);
along=-half+ease(r)*2*half;
lift=std::min(1.0f,std::sin(r*3.14159265f)*2.2f)*0.42f;
}
return {side(i)+dx*along,-reach+lift,-0.05f-dy*along};
}
static Vec climb(int i,float phase){
float u=phase+i*0.5f;
u-=std::floor(u);
if(u<climbStance){
float r=u/climbStance;
return {side(i),climbTop-r*climbPull,-(climbNear+(climbFar-climbNear)*r)};
}
float r=(u-climbStance)/(1-climbStance);
return {side(i),climbTop-climbPull+ease(r)*climbPull,-climbNear-(climbFar-climbNear)*(1-r)+std::min(1.0f,std::sin(r*3.14159265f)*2.2f)*0.4f};
}
static Vec leap(int i,float dx,float dy,float t,float reach,Vec from,Vec rest,float power){
Vec ready{side(i)+dx*0.42f,-reach+0.42f,-0.05f-dy*0.42f};
Vec pushed{side(i)-dx*0.55f,-reach-0.42f*power,-0.05f+dy*0.55f};
Vec lifted{side(i)-dx*0.2f,-reach+0.6f,-0.05f+dy*0.2f};
if(t<0.07f)return mix(from,ready,ease(t/0.07f));
if(t<0.25f)return mix(ready,pushed,(t-0.07f)/0.18f);
if(t<0.33f)return mix(pushed,lifted,(t-0.25f)/0.08f);
return mix(lifted,rest,ease((t-0.33f)/0.16f));
}
static float toward(float a,float b,float step){return b>a?std::min(b,a+step):std::max(b,a-step);}
public:
float reach=0.95f;
static constexpr float climbStance=0.26f,climbTop=0.03f,climbPull=1.39f,climbNear=0.57f,climbFar=1.02f,climbRate=2.92f;
Move mode=Move::sticks;
MoveOutput update(const MoveInput& in,const Vec rest[2],float dt){
MoveOutput out;
out.hand[0]=rest[0];
out.hand[1]=rest[1];
float size=std::hypot(in.x,in.y),gain=in.slow?0.45f:1;
float dx=size>0?in.x/size:0,dy=size>0?in.y/size:0;
bool walking=in.step||mode==Move::room;
float pace=walking?(in.step?1.4f:(in.sprint?3.6f:2.1f)*gain)*std::min(size,1.0f):0,ease2=1-std::exp(-dt*(size>0?11:16));
driftX+=(dx*pace-driftX)*ease2;
driftY+=(dy*pace-driftY)*ease2;
if(std::hypot(driftX,driftY)<0.02f&&!(size>0))driftX=driftY=0;
if(walking||driftX||driftY)out.walk=rotate(turn(in.yaw),{driftX*dt,0,-driftY*dt});
if(in.step){
phase=0;
return out;
}
bool pressed=in.jump&&!wasJump;
held=in.jump?held+dt:0;
wasJump=in.jump;
if(mode==Move::sticks){
float most=std::max(1.0f,size)/gain;
goX=toward(goX,in.x/most,dt*(size>0?9:16));
goY=toward(goY,in.y/most,dt*(size>0?9:16));
out.stickX=goX;
out.stickY=goY;
out.sprint=in.sprint&&size>0;
out.jump=in.jump;
}else if(mode==Move::room){
out.jump=in.jump;
}else if(mode==Move::teleport){
if(dy>0.9f){
aiming=true;
out.aimStickY=1;
out.lookAim=true;
}else if(aiming){
aiming=false;
pulse=0.35f;
out.lookAim=true;
}else if(size>0){
pulse+=dt;
if(pulse>0.55f)pulse=0;
out.aimStickY=pulse<0.35f?1:0;
out.floorAim=true;
}else pulse=0;
out.stickY=out.aimStickY;
out.jump=in.jump;
}else if(mode==Move::swing){
out.jump=in.jump;
rate+=((size>0?(in.sprint?2.8f:1.9f)*(in.slow?0.6f:1):0)-rate)*std::min(1.0f,dt*10);
blend=toward(blend,size>0?1:0,dt/(size>0?0.1f:0.16f));
if(size>0){
out.grip=true;
out.stickX=dx*gain;
out.stickY=dy*gain;
}
if(blend>0){
phase+=dt*std::max(rate,0.6f);
for(int i=0;i<2;i++){
float a=(phase+i*0.5f)*6.2831853f;
out.hand[i]=mix(rest[i],Vec{side(i),-0.45f+0.24f*std::sin(a),-0.25f+0.24f*std::cos(a)},ease(blend));
out.driven[i]=true;
}
}else phase=0;
}else{
if(size>0){
float t=std::min(1.0f,dt*14);
goX+=(dx-goX)*t;
goY+=(dy-goY)*t;
float n=std::hypot(goX,goY);
if(n>0.05f){dx=goX/n;dy=goY/n;}
}else goX=goY=0;
rate+=((size>0?(in.slow?1.15f:in.sprint?3.2f:2.35f):0)-rate)*std::min(1.0f,dt*(size>0?9:20));
bool climbing=held>0.45f&&size>0&&dy>0.5f;
if((pressed||(in.jump&&held>0.6f&&!climbing))&&jumpTime<0){
jumpTime=0;
for(int i=0;i<2;i++)origin[i]=blend>0?shown[i]:rest[i];
}
if(climbing&&jumpTime>0.25f)jumpTime=-1;
if(jumpTime>=0){
for(int i=0;i<2;i++){out.hand[i]=leap(i,dx*(size>0),dy*(size>0),jumpTime,reach,origin[i],rest[i],in.sprint?1.25f:1);out.driven[i]=true;}
jumpTime+=dt;
blend=1;
if(jumpTime>(size>0?0.36f:0.49f)){jumpTime=-1;phase=0;blend=size>0?0.35f:0;}
}else if(climbing){
phase+=dt*climbRate*(in.sprint?1.3f:1);
for(int i=0;i<2;i++){out.hand[i]=climb(i,phase);out.driven[i]=true;}
blend=1;
}else if(size>0){
phase+=dt*rate;
blend=std::min(1.0f,blend+dt/0.12f);
for(int i=0;i<2;i++){out.hand[i]=mix(rest[i],stride(i,dx,dy,phase,reach),blend);out.driven[i]=true;}
}else{
phase=0;
blend=std::max(0.0f,blend-dt/0.13f);
if(blend>0)for(int i=0;i<2;i++){out.hand[i]=mix(rest[i],shown[i],blend);out.driven[i]=true;}
}
if(mode==Move::mixed){
float most=std::max(1.0f,size)/gain;
out.stickX=in.x/most;
out.stickY=in.y/most;
out.sprint=in.sprint&&size>0;
out.jump=in.jump;
}
if(blend<=0)for(int i=0;i<2;i++)shown[i]=rest[i];
else if(size>0||jumpTime>=0)for(int i=0;i<2;i++)shown[i]=out.hand[i];
}
return out;
}
};
