#include "common.h"
#include "motion.h"
#include <xinput.h>
Controls controls;
static float yaw,pitch;
static Vec body{0,1.6f,0};
static Vec hand[2]{{-0.18f,-0.24f,-0.42f},{0.18f,-0.24f,-0.42f}};
static Vec last[2];
static Quat lastAim[2];
static int64_t lastTime;
static std::atomic<int64_t> rumbleEnd[2];
static std::atomic<float> rumblePower[2];
static Mover mover;
static bool down(int key){return GetAsyncKeyState(key)&0x8000;}
typedef DWORD(WINAPI* PadGet)(DWORD,XINPUT_STATE*);
typedef DWORD(WINAPI* PadSet)(DWORD,XINPUT_VIBRATION*);
static PadGet padGet;
static PadSet padSet;
static int padIndex=-1;
static bool pad(XINPUT_STATE& s){
static int64_t next;
static bool loaded;
if(!loaded){
loaded=true;
HMODULE dll=LoadLibraryA("xinput1_4.dll");
if(!dll)dll=LoadLibraryA("xinput9_1_0.dll");
if(dll){
padGet=(PadGet)(void*)GetProcAddress(dll,"XInputGetState");
padSet=(PadSet)(void*)GetProcAddress(dll,"XInputSetState");
}
}
if(!padGet)return false;
if(padIndex>=0){
if(!padGet(padIndex,&s))return true;
padIndex=-1;
}
if(nowNs()<next)return false;
next=nowNs()+2000000000;
for(int i=0;i<4;i++)if(!padGet(i,&s)){padIndex=i;return true;}
return false;
}
static float axis(SHORT v){
float f=v/32767.0f,d=0.18f;
return std::fabs(f)<d?0:(f-(f>0?d:-d))/(1-d);
}
void rumble(int h,float strength,int64_t duration){
rumblePower[h]=std::clamp(strength,0.0f,1.0f)*controls.vibration;
rumbleEnd[h]=nowNs()+std::clamp<int64_t>(duration,20000000,1000000000);
}
Input sampleInput(){
Input in;
int64_t t=nowNs();
float dt=lastTime?std::min((t-lastTime)/1e9f,0.1f):0;
if(!lastTime)body.y=controls.height;
lastTime=t;
mover.mode=(Move)controls.mode.load();
mover.reach=controls.reach;
bool focus=controls.window&&GetForegroundWindow()==controls.window;
auto key=[&](int k){return focus&&down(k);};
float speed=0.0022f*controls.sensitivity;
float dx=controls.mouseX.exchange(0)*speed,dy=controls.mouseY.exchange(0)*speed,dz=controls.wheel.exchange(0)/120.0f*0.05f;
MoveInput move;
move.x=(float)(key('D')-key('A'));
move.y=(float)(key('W')-key('S'));
move.jump=key(VK_SPACE);
static bool ran,ducked,wasShift,wasC;
bool shift=key(VK_SHIFT),c=key('C');
if(controls.sprintToggle){
if(shift&&!wasShift)ran=!ran;
move.sprint=ran;
}else move.sprint=shift;
if(controls.crouchToggle){if(c&&!wasC)ducked=!ducked;}
else ducked=c;
wasShift=shift;
wasC=c;
move.step=key(VK_MENU);
Stick right{(float)(key(VK_RIGHT)-key(VK_LEFT)),(float)(key(VK_UP)-key(VK_DOWN))};
in.trigger[!controls.swap]=controls.captured&&key(VK_LBUTTON);
in.trigger[controls.swap]=controls.captured&&key(VK_RBUTTON);
in.squeeze[1]=key('E');
in.squeeze[0]=key('Q');
auto button=[&](bool on,int hand,uint32_t bit){if(on)in.buttons[hand]|=bit;};
XINPUT_STATE state{};
if(focus&&pad(state)){
auto& g=state.Gamepad;
float x=axis(g.sThumbLX),y=axis(g.sThumbLY);
if(x||y){move.x=x;move.y=y;}
dx+=axis(g.sThumbRX)*dt*2.6f*controls.padSpeed;
dy-=axis(g.sThumbRY)*dt*1.9f*controls.padSpeed;
in.trigger[0]=std::max(in.trigger[0],g.bLeftTrigger/255.0f);
in.trigger[1]=std::max(in.trigger[1],g.bRightTrigger/255.0f);
if(g.wButtons&XINPUT_GAMEPAD_LEFT_SHOULDER)in.squeeze[0]=1;
if(g.wButtons&XINPUT_GAMEPAD_RIGHT_SHOULDER)in.squeeze[1]=1;
if(g.wButtons&XINPUT_GAMEPAD_A)move.jump=true;
if(g.wButtons&XINPUT_GAMEPAD_LEFT_THUMB)move.sprint=true;
button(g.wButtons&XINPUT_GAMEPAD_B,1,secondary|secondaryTouch);
button(g.wButtons&XINPUT_GAMEPAD_X,0,primary|primaryTouch);
button(g.wButtons&XINPUT_GAMEPAD_Y,0,secondary|secondaryTouch);
button(g.wButtons&XINPUT_GAMEPAD_START,0,menu);
button(g.wButtons&XINPUT_GAMEPAD_RIGHT_THUMB,1,stickClick);
if(g.wButtons&XINPUT_GAMEPAD_DPAD_LEFT)right.x=-1;
if(g.wButtons&XINPUT_GAMEPAD_DPAD_RIGHT)right.x=1;
if(g.wButtons&XINPUT_GAMEPAD_DPAD_UP)right.y=1;
if(g.wButtons&XINPUT_GAMEPAD_DPAD_DOWN)right.y=-1;
}
if(padSet&&padIndex>=0){
static WORD sent[2];
XINPUT_VIBRATION v{(WORD)(t<rumbleEnd[0]?rumblePower[0]*60000:0),(WORD)(t<rumbleEnd[1]?rumblePower[1]*60000:0)};
if(v.wLeftMotorSpeed!=sent[0]||v.wRightMotorSpeed!=sent[1]){
padSet(padIndex,&v);
sent[0]=v.wLeftMotorSpeed;
sent[1]=v.wRightMotorSpeed;
}
}
int only=key('1')?0:key('2')?1:-1;
if(only<0){
yaw=std::remainder(yaw-dx,6.2831853f);
pitch=std::clamp(pitch-(controls.flip?-dy:dy),-1.5f,1.5f);
}else{
hand[only].x=std::clamp(hand[only].x+dx*0.4f,-0.8f,0.8f);
hand[only].y=std::clamp(hand[only].y-dy*0.4f,-1.2f,0.8f);
}
for(int i=0;i<2;i++)if(only<0||only==i)hand[i].z=std::clamp(hand[i].z-dz,-0.9f,-0.1f);
if(key('R')){
hand[0]={-0.18f,-0.24f,-0.42f};
hand[1]={0.18f,-0.24f,-0.42f};
pitch=0;
body={0,controls.height,0};
}
if(!move.x&&!move.y)ran=false;
move.yaw=yaw;
MoveOutput out=mover.update(move,hand,dt);
body=body+out.walk;
in.head={turn(yaw,pitch),body};
if(ducked)in.head.p.y-=0.65f;
Quat look=in.head.q,level=turn(yaw);
for(int i=0;i<2;i++){
Quat frame=out.driven[i]?level:look;
Vec position=in.head.p+rotate(frame,out.hand[i]);
Vec target=in.head.p+rotate(look,{0,0,-3});
if(out.floorAim){
Vec ahead=rotate(level,{move.x,0,-move.y});
target=in.head.p+ahead*(2.2f/std::max(0.1f,length(ahead)));
target.y=0;
}
Quat point=out.driven[i]&&!out.floorAim?level:facing(target-position);
in.aim[i]={point,position};
in.grip[i]={point*turn(0,-0.6f),position};
if(dt>0){
in.velocity[i]=(position-last[i])*(1/dt);
Quat d=point*inverse(lastAim[i]);
if(d.w<0)d={-d.x,-d.y,-d.z,-d.w};
in.spin[i]=Vec{d.x,d.y,d.z}*(2/dt);
}
last[i]=position;
lastAim[i]=point;
}
in.stick[0]={out.stickX,out.stickY};
in.stick[1]={right.x,std::max(right.y,out.aimStickY)};
if(right.y<0)in.stick[1].y=right.y;
if(out.grip)in.squeeze[0]=in.squeeze[1]=1;
button(out.jump||key('V'),1,primary|primaryTouch);
button(key('F'),1,secondary|secondaryTouch);
button(key('Z'),0,primary|primaryTouch);
button(key('X'),0,secondary|secondaryTouch);
button(key(VK_TAB),0,menu);
button(out.sprint||key('G'),0,stickClick);
button(key('H'),1,stickClick);
for(int i=0;i<2;i++){
button(in.trigger[i]>0,i,triggerTouch);
button(in.stick[i].x||in.stick[i].y,i,stickTouch);
}
return in;
}
