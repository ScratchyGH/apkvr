#include "common.h"
#include "motion.h"
#include "engine.h"
#include <cstdio>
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
static Reach clicks[2],grabs[2];
static bool down(int key){return GetAsyncKeyState(controls.keys[key&255])&0x8000;}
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
void loadKeys(const std::string& package){
for(int i=0;i<256;i++)controls.keys[i]=i;
for(int i=0;i<16;i++)controls.pads[i]=(WORD)(1<<i);
for(auto& id:{std::string("_all"),package}){
std::string s=loadGame(id,L"keys");
for(size_t p=0;p<s.size();){
size_t e=std::min(s.find(',',p),s.size());
int a=0,b=0;
if(sscanf(s.substr(p,e-p).c_str(),"k%d=%d",&a,&b)==2&&a>0&&a<256&&b>=0&&b<256)controls.keys[a]=b;
else if(sscanf(s.substr(p,e-p).c_str(),"p%d=%d",&a,&b)==2&&a>=0&&a<16&&b>=0&&b<16)controls.pads[a]=(WORD)(1<<b);
p=e+1;
}
}
}
int askedKey(int pressed){
if(controls.keys[pressed&255]==pressed)return pressed;
for(int i=1;i<256;i++)if(controls.keys[i]==pressed)return i;
return 0;
}
void saveKeys(const std::string& package){
int keys[256];
WORD pads[16];
memcpy(keys,controls.keys,sizeof(keys));
memcpy(pads,controls.pads,sizeof(pads));
loadKeys(package=="_all"?"":"_all");
if(package=="_all"){for(int i=0;i<256;i++)controls.keys[i]=i;for(int i=0;i<16;i++)controls.pads[i]=(WORD)(1<<i);}
std::string s;
for(int i=1;i<256;i++)if(keys[i]!=controls.keys[i])s+=(s.empty()?"k":",k")+std::to_string(i)+"="+std::to_string(keys[i]);
for(int i=0;i<16;i++)if(pads[i]!=controls.pads[i]){
int b=0;
while(b<15&&pads[i]!=(1<<b))b++;
s+=(s.empty()?"p":",p")+std::to_string(i)+"="+std::to_string(b);
}
saveGame(package,L"keys",s);
loadKeys(package);
}
void bindKey(int action,int pressed){
int old=controls.keys[action&255];
for(int i=1;i<256;i++)if(i!=action&&controls.keys[i]==pressed)controls.keys[i]=old;
controls.keys[action&255]=pressed;
}
void bindPad(int action,int pressed){
WORD old=controls.pads[action&15],now=(WORD)(1<<pressed);
for(int i=0;i<16;i++)if(i!=action&&controls.pads[i]==now)controls.pads[i]=old;
controls.pads[action&15]=now;
}
int pressedPad(){
XINPUT_STATE s{};
if(!pad(s))return -1;
for(int i=0;i<16;i++)if(s.Gamepad.wButtons&(1<<i))return i;
return -1;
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
move.slow=key(VK_CONTROL);
Stick right{(float)(key(VK_RIGHT)-key(VK_LEFT)),(float)(key(VK_UP)-key(VK_DOWN))};
static bool going,wasB,wasT;
static float spin;
bool b=key('B'),around=key('T');
if(b&&!wasB)going=!going;
if(key('W')||key('S'))going=going&&b;
if(going)move.y=1;
if(around&&!wasT)spin=3.1415927f;
wasB=b;
wasT=around;
float part=std::min(spin,dt*17);
spin-=part;
yaw=std::remainder(yaw+part,6.2831853f);
bool click[2],grab[2]{key('Q'),key('E')};
click[!controls.swap]=controls.captured&&key(VK_LBUTTON);
click[controls.swap]=controls.captured&&key(VK_RBUTTON);
float stretch[2]{};
for(int i=0;i<2;i++){
float a=clicks[i].update(click[i],true,dt),c=grabs[i].update(grab[i],false,dt);
if(!controls.clickReach){
in.trigger[i]=click[i];
in.squeeze[i]=grab[i];
continue;
}
stretch[i]=std::max(a,c);
in.trigger[i]=clicks[i].press;
in.squeeze[i]=grabs[i].press;
}
auto button=[&](bool on,int hand,uint32_t bit){if(on)in.buttons[hand]|=bit;};
XINPUT_STATE gamepad{};
if(focus&&pad(gamepad)){
auto& g=gamepad.Gamepad;
WORD raw=g.wButtons;
g.wButtons=0;
for(int i=0;i<16;i++)if(raw&controls.pads[i])g.wButtons|=1<<i;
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
static float low;
low+=((ducked?0.65f:0)-low)*(1-std::exp(-dt*14));
in.head.p.y-=low;
Quat look=in.head.q,level=turn(yaw);
for(int i=0;i<2;i++){
Quat frame=out.driven[i]?level:look;
Vec position=in.head.p+rotate(frame,out.hand[i]);
if(stretch[i]>0){
Vec far0=in.head.p+rotate(look,{i?0.035f:-0.035f,-0.03f,-std::min(1.05f,0.8f*controls.reach/0.95f)});
position=mix(position,far0,stretch[i]);
}
Vec target=in.head.p+rotate(look,{0,0,-3});
if(out.lookAim){
Vec ahead=rotate(look,{0,0,-1});
float away=ahead.y<-0.05f?in.head.p.y/-ahead.y*std::hypot(ahead.x,ahead.z):7.0f;
target=in.head.p+rotate(level,{0,0,-std::clamp(away,0.8f,7.0f)});
target.y=0;
}
if(out.floorAim){
Vec ahead=rotate(level,{move.x,0,-move.y});
target=in.head.p+ahead*(2.2f/std::max(0.1f,length(ahead)));
target.y=0;
}
Quat point=out.driven[i]&&!out.floorAim&&!out.lookAim&&stretch[i]<0.3f?level:facing(target-position);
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
