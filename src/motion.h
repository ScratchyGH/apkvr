#pragma once
#include "math.h"
enum class Move{sticks,arms,teleport,swing,room,count};
inline const char* moveKey(Move m){
static const char* names[]{"sticks","arms","teleport","swing","room"};
return names[(int)m];
}
inline const char* moveLabel(Move m){
static const char* names[]{"Thumbsticks","Arm movement","Teleport","Arm swinging","Room-scale"};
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
bool jump=false,sprint=false,step=false;
float yaw=0;
};
struct MoveOutput{
Vec hand[2];
bool driven[2]{};
bool floorAim=false;
float stickX=0,stickY=0,aimStickY=0;
bool sprint=false,jump=false,grip=false;
Vec walk;
};
class Mover{
float phase=0,jumpTime=-1,held=0,pulse=0,blend=0;
bool wasJump=false;
Vec shown[2];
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
static Vec leap(int i,float dx,float dy,float t,float reach,Vec rest){
Vec ready{side(i)+dx*0.3f,-reach+0.5f,-0.05f-dy*0.3f};
Vec pushed{side(i)-dx*0.45f,-reach-0.42f,-0.05f+dy*0.45f};
Vec lifted{side(i)-dx*0.2f,-reach+0.6f,-0.05f+dy*0.2f};
if(t<0.10f)return mix(rest,ready,ease(t/0.10f));
if(t<0.29f)return mix(ready,pushed,(t-0.10f)/0.19f);
if(t<0.37f)return mix(pushed,lifted,(t-0.29f)/0.08f);
return mix(lifted,rest,ease((t-0.37f)/0.2f));
}
public:
float reach=0.95f;
static constexpr float climbStance=0.26f,climbTop=0.03f,climbPull=1.39f,climbNear=0.57f,climbFar=1.02f,climbRate=2.92f;
Move mode=Move::sticks;
MoveOutput update(const MoveInput& in,const Vec rest[2],float dt){
MoveOutput out;
out.hand[0]=rest[0];
out.hand[1]=rest[1];
float size=std::hypot(in.x,in.y);
float dx=size>0?in.x/size:0,dy=size>0?in.y/size:0;
if(in.step){
out.walk=rotate(turn(in.yaw),{dx*dt*1.4f,0,-dy*dt*1.4f});
phase=0;
return out;
}
bool pressed=in.jump&&!wasJump;
held=in.jump?held+dt:0;
wasJump=in.jump;
if(mode==Move::sticks){
out.stickX=std::clamp(in.x,-1.0f,1.0f);
out.stickY=std::clamp(in.y,-1.0f,1.0f);
out.sprint=in.sprint&&size>0;
out.jump=in.jump;
}else if(mode==Move::room){
float speed=in.sprint?2.8f:1.6f;
out.walk=rotate(turn(in.yaw),{dx*dt*speed*std::min(size,1.0f),0,-dy*dt*speed*std::min(size,1.0f)});
out.jump=in.jump;
}else if(mode==Move::teleport){
if(size>0){
pulse+=dt;
if(pulse>0.55f)pulse=0;
out.aimStickY=pulse<0.35f?1:0;
out.stickY=out.aimStickY;
out.floorAim=true;
}else pulse=0;
out.jump=in.jump;
}else if(mode==Move::swing){
out.jump=in.jump;
if(size>0){
phase+=dt*(in.sprint?2.6f:1.8f);
out.grip=true;
out.stickX=dx;
out.stickY=dy;
for(int i=0;i<2;i++){
float a=(phase+i*0.5f)*6.2831853f;
out.hand[i]={side(i),-0.45f+0.24f*std::sin(a),-0.25f+0.24f*std::cos(a)};
out.driven[i]=true;
}
}else phase=0;
}else{
if(pressed&&jumpTime<0)jumpTime=0;
bool climbing=held>0.45f&&size>0&&dy>0.5f;
if(climbing)jumpTime=-1;
if(jumpTime>=0){
for(int i=0;i<2;i++){out.hand[i]=leap(i,dx*(size>0),dy*(size>0),jumpTime,reach,rest[i]);out.driven[i]=true;}
jumpTime+=dt;
if(jumpTime>0.57f){jumpTime=-1;phase=0;}
blend=1;
}else if(climbing){
phase+=dt*climbRate*(in.sprint?1.3f:1);
for(int i=0;i<2;i++){out.hand[i]=climb(i,phase);out.driven[i]=true;}
blend=1;
}else if(size>0){
phase+=dt*(in.sprint?2.7f:1.9f);
blend=std::min(1.0f,blend+dt/0.25f);
for(int i=0;i<2;i++){out.hand[i]=mix(rest[i],stride(i,dx,dy,phase,reach),blend);out.driven[i]=true;}
}else{
phase=0;
blend=std::max(0.0f,blend-dt/0.15f);
if(blend>0)for(int i=0;i<2;i++){out.hand[i]=mix(rest[i],shown[i],blend);out.driven[i]=true;}
}
if(blend<=0)for(int i=0;i<2;i++)shown[i]=rest[i];
else if(size>0||jumpTime>=0)for(int i=0;i<2;i++)shown[i]=out.hand[i];
}
return out;
}
};
