#include "store.h"
#include "engine.h"
#include "hardware.h"
#include "glass.h"
#include "motion.h"
#include "screen.h"
#include "sound.h"
#include "vr.h"
#include "capture.h"
#include "headset.h"
#include <psapi.h>
#include <mmsystem.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "imgui.h"
#include "imgui_impl_win32.h"
#pragma pack(push,1)
struct WirePose{float x,y,z,qx,qy,qz,qw;};
struct WireInput{uint32_t active,buttons;float trigger,squeeze,x,y;};
struct WireSpeed{uint64_t flags;float linear[3],angular[3];};
struct WireHand{uint8_t bytes[1048];};
struct WireFrame{
uint32_t magic;
uint16_t version,type;
uint64_t frameNumber,time;
WirePose head,grip[2];
uint32_t reserved;
WireInput input[2];
WirePose aim[2];
uint64_t gripFlags[2],aimFlags[2];
uint32_t aimActive[2];
WireHand hands[2];
uint32_t handTracking,period,width,height;
WirePose origin;
uint32_t originFlags,headFlags,reserved5;
WireSpeed headSpeed,gripSpeed[2],aimSpeed[2],originSpeed;
};
struct WireRumble{uint32_t magic;uint8_t hand,stop;uint16_t pad;int64_t duration;float frequency,amplitude;};
#pragma pack(pop)
static_assert(sizeof(WireFrame)==2600&&sizeof(WireRumble)==24);
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
static HWND window;
static std::string package,label;
static std::atomic<bool> revealed{false},impatient{false};
static int64_t startedAt;
static bool quiet,counter,inHeadset,probing;
static VrEyes eyes;
static std::atomic<uint64_t> used{0};
static void retitle(){
std::string s=label;
if(inHeadset)s+="  (in the headset)";
if(quiet)s+="  (mic muted)";
if(recording)s+="  (recording)";
SetWindowTextW(window,wide(s).c_str());
}
static std::atomic<bool> closing{false},resized{false};
static std::atomic<bool> lockedOut{false},menuOpen{false};
static std::atomic<int> menuRow{0},menuAct{-1};
static constexpr int menuRows=7;
static bool full;
static int64_t rested;
static Hardware hardware;
static Tuner tuner;
static std::atomic<int> level{0},launched{0};
static std::atomic<bool> pinned{false},stepDown{false},stepUp{false};
static std::string status;
static std::atomic<int> drops{0};
static int baseHeight=900;
static WINDOWPLACEMENT placement{sizeof(placement)};
static ImFont *body,*strong,*title,*small;
static float dpi=1;
static int eyeWidth=1600,eyeHeight=900,refresh=90;
static std::mutex poseLock;
static WireFrame pose;
static std::atomic<bool> linked{false};
static Child engine;
static std::mutex engineLock;
static WirePose wire(const Pose& p){return {p.p.x,p.p.y,p.p.z,p.q.x,p.q.y,p.q.z,p.q.w};}
static bool sendAll(SOCKET s,const void* saves,int n){
for(auto* p=(const char*)saves;n>0;){
int k=send(s,p,n,0);
if(k<=0)return false;
p+=k;
n-=k;
}
return true;
}
static bool receiveAll(SOCKET s,void* saves,size_t n){
for(auto* p=(char*)saves;n>0;){
int k=recv(s,p,(int)std::min<size_t>(n,1<<24),0);
if(k<=0)return false;
p+=k;
n-=k;
}
return true;
}
static SOCKET listenOn(int port){
SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
BOOL one=TRUE;
setsockopt(s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(char*)&one,sizeof(one));
sockaddr_in a{};
a.sin_family=AF_INET;
a.sin_port=htons((u_short)port);
a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
if(bind(s,(sockaddr*)&a,sizeof(a))||listen(s,8)){closesocket(s);return INVALID_SOCKET;}
return s;
}
static void samplePoses(){
static uint64_t frameNumber;
timeBeginPeriod(1);
Quat last;
Vec place{0,controls.height,0};
int64_t before=0;
while(!closing){
Input in=sampleInput();
int64_t t=nowNs();
float dt=before?std::max(1e-4f,(t-before)/1e9f):0;
before=t;
WireFrame f{};
f.magic=0x54434652;
f.version=6;
f.type=1;
f.frameNumber=++frameNumber;
f.time=(uint64_t)t;
f.head=wire(in.head);
f.headFlags=f.originFlags=15;
f.origin={0,controls.height,0,0,0,0,1};
f.period=1000000000u/refresh;
f.width=eyeWidth;
f.height=eyeHeight;
f.reserved5=(uint32_t)(level+1)|(uint32_t)std::clamp(100*qualities[level].scale/qualities[launched].scale,20,200)<<8;
f.originSpeed.flags=3;
f.headSpeed.flags=3;
if(dt>0){
Vec v=(in.head.p-place)*(1/dt);
Quat d=in.head.q*inverse(last);
if(d.w<0)d={-d.x,-d.y,-d.z,-d.w};
f.headSpeed={3,{v.x,v.y,v.z},{d.x*2/dt,d.y*2/dt,d.z*2/dt}};
}
place=in.head.p;
last=in.head.q;
for(int i=0;i<2;i++){
f.grip[i]=wire(in.grip[i]);
f.aim[i]=wire(in.aim[i]);
f.gripFlags[i]=f.aimFlags[i]=15;
f.aimActive[i]=1;
f.input[i]={1,in.buttons[i],in.trigger[i],in.squeeze[i],in.stick[i].x,in.stick[i].y};
f.gripSpeed[i]=f.aimSpeed[i]={3,{in.velocity[i].x,in.velocity[i].y,in.velocity[i].z},{in.spin[i].x,in.spin[i].y,in.spin[i].z}};
}
{
std::lock_guard<std::mutex> g(poseLock);
pose=f;
}
Sleep(4);
}
}
static WireSpeed speed(Vec v,Vec w,uint32_t flags){return {(flags&3)==3?3ull:0ull,{v.x,v.y,v.z},{w.x,w.y,w.z}};}
static bool menuInput(const VrState& s){
static bool chord,pushed,pressed,settling;
bool both=(s.buttons[0]&stickClick)&&(s.buttons[1]&stickClick);
if(both&&!chord&&!lockedOut){
menuOpen=!menuOpen;
menuRow=0;
pressed=true;
settling=true;
}
chord=both;
if(menuOpen&&!lockedOut){
float y=std::fabs(s.stick[0].y)>std::fabs(s.stick[1].y)?s.stick[0].y:s.stick[1].y;
if(std::fabs(y)>.6f){
if(!pushed)menuRow=(menuRow+(y<0?1:menuRows-1))%menuRows;
pushed=true;
}else if(std::fabs(y)<.3f)pushed=false;
bool go=s.trigger[0]>.7f||s.trigger[1]>.7f||(s.buttons[0]&primary)||(s.buttons[1]&primary);
if(go&&!pressed)menuAct=menuRow.load();
pressed=go;
}
if(menuOpen||lockedOut){
settling=true;
return true;
}
if(settling){
bool held=false;
for(int i=0;i<2;i++)held|=s.trigger[i]>.2f||s.squeeze[i]>.2f||(s.buttons[i]&(primary|secondary|menu|stickClick))||std::fabs(s.stick[i].x)>.3f||std::fabs(s.stick[i].y)>.3f;
settling=held;
return held;
}
return false;
}
static void followHeadset(const VrState& s){
static uint64_t frameNumber;
WireFrame f{};
f.magic=0x54434652;
f.version=6;
f.type=1;
f.frameNumber=++frameNumber;
f.time=(uint64_t)nowNs();
f.head=wire(s.head);
f.headFlags=s.headFlags;
f.origin=wire(s.origin);
f.originFlags=15;
f.period=s.period;
f.width=eyeWidth;
f.height=eyeHeight;
f.reserved5=(uint32_t)(level+1)|(uint32_t)std::clamp(100*qualities[level].scale/qualities[launched].scale,20,200)<<8;
f.originSpeed.flags=3;
f.headSpeed=speed(s.headMove,s.headTurn,s.headFlags);
for(int i=0;i<2;i++){
f.grip[i]=wire(s.grip[i]);
f.aim[i]=wire(s.aim[i]);
f.gripFlags[i]=s.gripFlags[i];
f.aimFlags[i]=s.aimFlags[i];
f.aimActive[i]=s.held[i];
f.input[i]={s.held[i]?1u:0u,s.buttons[i],s.trigger[i],s.squeeze[i],s.stick[i].x,s.stick[i].y};
f.gripSpeed[i]=speed(s.gripMove[i],s.gripTurn[i],s.gripFlags[i]);
f.aimSpeed[i]=speed(s.aimMove[i],s.aimTurn[i],s.aimFlags[i]);
if(s.trigger[i]>.8f&&shownFrames&&!revealed&&nowNs()-startedAt>45000000000LL)impatient=true;
}
if(menuInput(s))for(int i=0;i<2;i++)f.input[i]={s.held[i]?1u:0u,0,0,0,0,0};
std::lock_guard<std::mutex> g(poseLock);
pose=f;
}
static std::string lenses(){
char s[92];
auto& f=eyes.fov;
auto k=[](float v){return (int)std::lround(v*1000);};
snprintf(s,sizeof(s),"%d,%d,%d,%d,%d,%d,%d,%d,%d",k(f[0][0]),k(f[0][1]),k(f[0][2]),k(f[0][3]),k(f[1][0]),k(f[1][1]),k(f[1][2]),k(f[1][3]),(int)std::lround(eyes.half*100000));
return s;
}
static void servePoses(SOCKET server){
for(;;){
SOCKET s=accept(server,nullptr,nullptr);
if(s==INVALID_SOCKET)return;
std::thread([s]{
BOOL one=TRUE;
setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(char*)&one,sizeof(one));
std::string back;
uint64_t sent=0;
while(!closing){
WireFrame f;
{
std::lock_guard<std::mutex> g(poseLock);
f=pose;
}
if(f.frameNumber!=sent&&f.magic){
if(!sendAll(s,&f,sizeof(f)))break;
sent=f.frameNumber;
}
fd_set r;
FD_ZERO(&r);
FD_SET(s,&r);
timeval wait{0,2000};
if(select(0,&r,nullptr,nullptr,&wait)>0){
char b[960];
int n=recv(s,b,sizeof(b),0);
if(n<=0)break;
back.append(b,n);
while(back.size()>=sizeof(WireRumble)){
WireRumble h;
memcpy(&h,back.data(),sizeof(h));
if(h.magic!=0x54504852){back.erase(0,1);continue;}
back.erase(0,sizeof(h));
for(int i=0;i<2;i++)if(h.hand==i||h.hand==2){if(inHeadset)vrRumble(i,h.stop?0:h.amplitude*controls.vibration,h.stop?0:h.duration);else rumble(i,h.stop?0:h.amplitude,h.stop?0:h.duration);}
}
}
}
closesocket(s);
}).detach();
}
}
static void serveFrames(SOCKET server){
for(;;){
SOCKET s=accept(server,nullptr,nullptr);
if(s==INVALID_SOCKET)return;
BOOL one=TRUE;
setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(char*)&one,sizeof(one));
int space=8<<20;
setsockopt(s,SOL_SOCKET,SO_RCVBUF,(char*)&space,sizeof(space));
FrameHeader h;
FrameView v;
std::vector<uint8_t> saves;
int refused=0;
while(receiveAll(s,&h,sizeof(h))&&h.magic==0x49585241&&h.frameBytes<=512u<<20){
v={};
if(h.version!=1&&!receiveAll(s,&v,sizeof(v)))break;
saves.resize((size_t)h.frameBytes);
if(!receiveAll(s,saves.data(),saves.size()))break;
bool good=acceptFrame(h,v,saves);
linked=true;
if(!good&&refused++<3)fprintf(stderr,"screen: refused frame type %u, %ux%u\n",h.version,h.width,h.height);
uint64_t reply=good?h.frameNumber:UINT64_MAX;
if(!sendAll(s,&reply,sizeof(reply))||!good)break;
}
closesocket(s);
if(++drops>=3)pictureBroken=true;
}
}
static void capture(bool on){
if(on&&lockedOut)return;
if(controls.captured==on)return;
controls.captured=on;
if(on){
RECT r;
GetClientRect(window,&r);
MapWindowPoints(window,nullptr,(POINT*)&r,2);
ClipCursor(&r);
while(ShowCursor(FALSE)>=0);
}else{
ClipCursor(nullptr);
while(ShowCursor(TRUE)<0);
}
}
static void fullscreen(){
full=!full;
if(full){
GetWindowPlacement(window,&placement);
MONITORINFO m{};
m.cbSize=sizeof(m);
GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);
SetWindowLongPtrW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
SetWindowPos(window,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED);
}else{
SetWindowLongPtrW(window,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
SetWindowPlacement(window,&placement);
SetWindowPos(window,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
}
if(controls.captured){
RECT r;
GetClientRect(window,&r);
MapWindowPoints(window,nullptr,(POINT*)&r,2);
ClipCursor(&r);
}
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
switch(m){
case WM_CLOSE:closing=true;capture(false);ShowWindow(h,SW_HIDE);PostQuitMessage(0);return 0;
case WM_SIZE:if(w!=SIZE_MINIMIZED)resized=true;return 0;
case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize={480,320};return 0;
case WM_LBUTTONDOWN:if(shownFrames&&!revealed){impatient=true;return 0;}
if(!controls.captured&&!inHeadset)capture(true);return 0;
case WM_KILLFOCUS:capture(false);break;
case WM_MOUSEWHEEL:controls.wheel+=GET_WHEEL_DELTA_WPARAM(w);return 0;
case WM_ERASEBKGND:return 1;
case WM_PAINT:ValidateRect(h,nullptr);return 0;
case WM_SYSKEYDOWN:if(w==VK_RETURN){fullscreen();return 0;}if(w!=VK_F4)return 0;break;
case WM_SYSCOMMAND:if((w&0xfff0)==SC_KEYMENU)return 0;break;
case WM_KEYDOWN:
if(l&(1<<30))break;
w=askedKey((int)w);
if(w=='N'){quiet=toggleMic();retitle();}
if(w==VK_F7)wantReplay=true;
if(w==VK_F8)wantPicture=true;
if(w==VK_F9){if(recording)recording=false;else startClip(label);retitle();}
if(w==VK_ESCAPE)capture(false);
if(w==VK_F11)fullscreen();
if(w==VK_F5)stepDown=true;
if(w==VK_F6)stepUp=true;
if(w=='M'){
controls.mode=(controls.mode+1)%(int)Move::count;
saveGame(package,L"move",moveKey((Move)controls.mode.load()));
}
break;
case WM_INPUT:if(controls.captured){
RAWINPUT raw;
UINT size=sizeof(raw);
if(GetRawInputData((HRAWINPUT)l,RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER))!=(UINT)-1&&raw.header.dwType==RIM_TYPEMOUSE&&!(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
controls.mouseX+=raw.data.mouse.lLastX;
controls.mouseY+=raw.data.mouse.lLastY;
}
}break;
}
return DefWindowProcW(h,m,w,l);
}
static float S(float v){return std::round(v*dpi);}
static ImVec2 measure(ImFont* f,const std::string& s){return f->CalcTextSizeA(f->LegacySize,FLT_MAX,0,s.c_str());}
static std::atomic<int64_t> openedAt{0};
static int usual;
static bool hudMoving;
static Look clear(float radius,float seen){
Look l;
l.radius=S(radius);
l.edge=S(16);
l.bend=S(26);
l.shadow=S(14);
l.blur=2.8f;
l.tint={.085f,.085f,.095f,.56f};
l.opacity=seen;
return l;
}
static void hud(float W,float H){
auto& io=ImGui::GetIO();
static int64_t from=nowNs(),last=from;
int64_t t=nowNs();
io.DisplaySize={W,H};
io.DeltaTime=std::clamp((t-last)/1e9f,.001f,.1f);
last=t;
Motion::step=io.DeltaTime;
Motion::moving=false;
ImGui::NewFrame();
auto* d=ImGui::GetForegroundDrawList();
const ImU32 white=IM_COL32(233,232,226,255),dim=IM_COL32(208,207,200,255);
auto tint=[](ImU32 c,float a){return (c&0xffffff)|((ImU32)(std::clamp(a,0.0f,1.0f)*(c>>24)+.5f)<<24);};
auto say=[&](ImFont* f,float x,float y,ImU32 c,const std::string& s,float a=1){d->AddText(f,f->LegacySize,{std::round(x),std::round(y)},tint(c,a),s.c_str());};
if(lockedOut){
hudMoving=true;
float k=std::clamp(std::min(H/640,W/820),.5f,3.0f),cx=W/2,cy=H/2-70*k,r=44*k,pulse=.55f+.45f*(float)std::sin((t-from)/1e9*2.6);
d->AddRectFilled({0,0},{W,H},IM_COL32(17,17,19,232));
d->AddRect({cx-r,cy-r},{cx+r,cy+r},white,10*k,0,3*k);
d->AddRect({cx-r*.48f,cy-r*.48f},{cx+r*.48f,cy+r*.48f},tint(white,pulse),5*k,0,3*k);
for(int i=-1;i<=1;i++){
float o=i*r*.55f;
d->AddLine({cx+o,cy-r},{cx+o,cy-r*1.34f},white,3*k);
d->AddLine({cx+o,cy+r},{cx+o,cy+r*1.34f},white,3*k);
d->AddLine({cx-r,cy+o},{cx-r*1.34f,cy+o},white,3*k);
d->AddLine({cx+r,cy+o},{cx+r*1.34f,cy+o},white,3*k);
}
auto middle=[&](ImFont* f,float size,float y,ImU32 c,const std::string& s){
float n=f->CalcTextSizeA(size,FLT_MAX,0,s.c_str()).x;
if(n>W*.92f){size*=W*.92f/n;n=W*.92f;}
d->AddText(f,size,{std::round((W-n)/2),std::round(y)},c,s.c_str());
};
middle(title,36*k,cy+r*1.9f,white,"Reconnect your Quest");
middle(body,19*k,cy+r*1.9f+54*k,dim,label+" is paused until the headset that bought it is plugged back in.");
ImGui::Render();
return;
}
if(!revealed)openedAt=0;
else if(!openedAt)openedAt=t;
float open=openedAt?std::min(1.0f,(t-openedAt)/1.25e9f):0;
if(Motion::still&&open>0)open=1;
if(open<1){
hudMoving=true;
float k=std::clamp(std::min(H/640,W/820),.5f,3.0f),half=std::round(96*k),reach=half*2+136*k,cy=std::round(H/2-(reach-half)/2),gone=1-std::min(1.0f,open*5);
auto wide=[&](ImFont* f,float size,const std::string& s){return f->CalcTextSizeA(size,FLT_MAX,0,s.c_str()).x;};
auto centre=[&](ImFont* f,float size,float y,ImU32 c,std::string s){
float n=wide(f,size,s);
if(n>W*.92f){size*=W*.92f/n;n=wide(f,size,s);}
d->AddText(f,size,{std::round((W-n)/2),std::round(y)},tint(c,gone),s.c_str());
};
bool cheap=Motion::plain;
Motion::plain=false;
if(open>0)copyBehind(d);
Motion::plain=cheap;
Icon art=screenArt();
float clock=(float)((t-from)/1e9),beat=1.5f*k*std::sin(clock*2.2f),round=art.view?art.round*half*2:half*.44f;
bool bare=art.view&&art.loose;
Loading l{art.view,clock,open,W/2,cy,bare?half*.5f:half-1,bare?half*.5f:round,1,k*1.3f};
drawLoading(d,{W,H},l);
if(gone>0){
ImVec2 a{W/2-half-beat,cy-half-beat},b{W/2+half+beat,cy+half+beat};
if(art.view){
d->AddImageRounded((ImTextureID)(intptr_t)art.view,a,b,{0,0},{1,1},tint(IM_COL32_WHITE,gone),bare?0:round);
if(!bare){
Look g=clear(0,gone);
g.radius=round;
g.edge=half*.3f;
g.body=g.shadow=0;
g.shine=1.2f;
drawGlass(d,a,b,g);
}
}else drawLogo(d,{W/2-half*.56f,cy-half*.42f},half*1.12f,tint(white,gone));
double spent=(t-startedAt)/1e9;
std::string s=!status.empty()?status:shownFrames?spent>45?inHeadset?"Still loading. Pull a trigger to look anyway":"Still loading. Click to look anyway":"The game is loading":linked?"Opening":spent<1.5?"Starting the engine":!usual&&spent>12?"The first start of a game takes the longest":"Loading";
centre(title,44*k,cy+half*2,white,label);
centre(body,21*k,cy+half*2+62*k,dim,s);
float part=usual?(float)std::min(.96,spent*1000/usual*.94):(float)(.93*(1-std::exp(-spent/28)));
part=Motion::glide("load",part,5,0);
float w=std::round(400*k),x=std::round((W-w)/2),y=std::round(cy+half*2+120*k),h=std::round(16*k),m=std::max(2.0f,std::round(2.5f*k));
copyBehind(d);
Look g=clear(0,gone);
g.radius=h/2;
g.edge=h/2;
g.bend=h*.7f;
g.shadow=8*k;
g.tint={.05f,.05f,.056f,.35f};
drawGlass(d,{x,y},{x+w,y+h},g);
float full=std::max(h-m*2,(w-m*2)*part);
d->AddRectFilled({x+m,y+m},{x+m+full,y+h-m},tint(white,gone),(h-m*2)/2);
}
}else hudMoving=false;
float mark=std::clamp((open-.6f)/.4f,0.0f,1.0f)*.65f;
if(mark>0){
std::string s="Launched With ApkVR";
ImVec2 n=measure(small,s);
float x=S(16),y=H-S(16)-n.y,z=S(19);
for(auto [ox,oy,c]:{std::tuple{S(1),S(1),IM_COL32(0,0,0,150)},std::tuple{0.0f,0.0f,white}}){
say(small,x+ox,y+oy,c,s,mark);
drawLogo(d,{x+n.x+S(8)+ox,y+(n.y-z*.74f)/2+oy},z,tint(c,mark));
}
}
if(counter&&open>=1){
static int64_t since=t;
static int before=shownFrames,rate=0;
if(t-since>500000000){rate=(int)std::lround((shownFrames-before)*1e9/(t-since));before=shownFrames;since=t;}
char s[64];
snprintf(s,64,"%d FPS   %.1f GB",rate,used/1073741824.0);
say(small,S(16)+S(1),S(14)+S(1),IM_COL32(0,0,0,150),s,.9f);
say(small,S(16),S(14),white,s,.9f);
}
hudMoving|=Motion::moving;
ImGui::Render();
}
static void fonts(){
auto& io=ImGui::GetIO();
wchar_t w[MAX_PATH];
GetWindowsDirectoryW(w,MAX_PATH);
fs::path dir=fs::path(w)/L"Fonts";
auto load=[&](std::initializer_list<const wchar_t*> names,float size){
std::error_code ec;
for(auto n:names)if(fs::exists(dir/n,ec))if(auto* f=io.Fonts->AddFontFromFileTTF(utf8(dir/n).c_str(),std::round(size*dpi)))return f;
ImFontConfig c;
c.SizePixels=std::round(size*dpi);
return io.Fonts->AddFontDefault(&c);
};
body=load({L"segoeui.ttf",L"arial.ttf"},16);
strong=load({L"seguisb.ttf",L"segoeuib.ttf",L"arialbd.ttf"},16);
title=load({L"seguisb.ttf",L"segoeuib.ttf",L"arialbd.ttf"},30);
small=load({L"seguisb.ttf",L"segoeuib.ttf",L"arialbd.ttf"},14);
}
static void parkSplash(){
static HWND parked;
HWND h=FindWindowW(L"RefractNativeWindow",nullptr);
if(!h)return;
if(h!=parked){
SetWindowLongPtrW(h,GWL_EXSTYLE,(GetWindowLongPtrW(h,GWL_EXSTYLE)|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)&~WS_EX_APPWINDOW);
SetWindowPos(h,HWND_BOTTOM,-20000,-20000,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_FRAMECHANGED|SWP_ASYNCWINDOWPOS);
parked=h;
}
if(GetForegroundWindow()==h)SetForegroundWindow(window);
}
static int way;
static const char* wayNames[]{"fast","exact","careful"};
static bool startEngine(bool compatible){
std::lock_guard<std::mutex> g(engineLock);
auto set=[](const wchar_t* k,const std::wstring& v){SetEnvironmentVariableW(k,v.empty()?nullptr:v.c_str());};
fs::path c=core(),app=home()/L"apps"/path8(package),obb=home()/L"obb"/path8(package),saves=home()/L"data";
std::error_code ec;
fs::create_directories(saves,ec);
set(L"REFRACT_JAVA_HOME",(c/L"jdk").wstring());
set(L"REFRACT_CPU",way==1?L"dynarmic":L"digitalis");
set(L"BERBERIS_MODE",way==2?L"lite-translate-or-interpret":L"");
set(L"BERBERIS_CHAIN",way==2?L"0":L"");
set(L"BERBERIS_RETPRED",way==2?L"0":L"");
set(L"BERBERIS_GEARUP_MIN_INSNS",hardware.memory>(14ull<<30)?L"":hardware.memory>(7ull<<30)?L"4":L"12");
fprintf(stderr,"engine: %s\n",wayNames[way]);
int heap=atoi(loadGame(package,L"heap").c_str());
if(heap<128)heap=hardware.memory>(14ull<<30)?512:hardware.memory>(7ull<<30)?384:256;
std::wstring java=L"-XX:+UnlockDiagnosticVMOptions -XX:-BytecodeVerificationRemote -XX:+UseSerialGC -XX:TieredStopAtLevel=1 -Xms16m -Xmx"+std::to_wstring(heap)+L"m -XX:MinHeapFreeRatio=10 -XX:MaxHeapFreeRatio=25 -XX:ReservedCodeCacheSize=64m -Dapkvr.mic="+(setting(L"mic",1)?L"1":L"0");
if(fs::path own=c/L"build-native"/L"apkvr_audio.dll";fs::exists(own,ec)&&own.wstring().find(L' ')==std::wstring::npos)java+=L" -Dapkvr.audio="+own.wstring();
set(L"REFRACT_JVM_OPTS",java);
set(L"REFRACT_GPU_LAYER",compatible?L"0":L"");
set(L"JAVA_TOOL_OPTIONS",L"");
set(L"_JAVA_OPTIONS",L"");
auto q=[](const fs::path& p){return L"\""+p.wstring()+L"\"";};
fs::path exe=c/L"build-native"/L"refract_native.exe";
std::wstring command=q(exe)+L" --sysroot "+q(android())+L" --data "+q(saves)+L" --app "+q(app);
auto& quality=qualities[level];
launched=level.load();
drops=0;
eyeHeight=std::max(240,baseHeight*quality.scale/100)&~7;
eyeWidth=(eyeHeight*16/9)&~7;
if(inHeadset){
eyeWidth=std::max<int>(240,(int)((int64_t)eyeHeight*eyes.width/std::max(1u,eyes.height)))&~7;
command+=L" --prop debug.refract.apkvr_eyes="+wide(lenses());
}
if(level)command+=L" --prop debug.refract.apkvr_limits="+std::to_wstring(quality.texture)+L","+std::to_wstring(quality.filter)+L","+std::to_wstring(quality.samples);
command+=L" --prop debug.refract.hfov="+std::to_wstring(std::clamp(setting(L"fov",100),70,120));
bool listed=loadGame(package,L"store")=="free";
std::string who=playerName();
if(!who.empty())command+=L" --prop debug.refract.platform.user_name="+wide(who)+L" --prop debug.refract.platform.display_name="+wide(who);
command+=L" --prop debug.refract.apkvr_shaders=/data/user/0/"+wide(package)+L"/code_cache";
fs::create_directories(saves/L"user"/L"0"/path8(package)/L"code_cache",ec);
if(listed)command+=L" --prop debug.refract.platform.owned."+wide(package)+L"=1";
if(fs::path libs=app/L"lib"/L"arm64";fs::exists(libs/L"libarm32.so",ec)){
std::ofstream f(libs/L"apkvr.props",std::ios::binary|std::ios::trunc);
f<<"debug.refract.host_addr=127.0.0.1\ndebug.refract.runtime_name=Oculus\ndebug.refract.hfov="<<std::clamp(setting(L"fov",100),70,120)<<"\n";
if(inHeadset)f<<"debug.refract.apkvr_eyes="<<lenses()<<"\n";
if(!who.empty())f<<"debug.refract.platform.user_name="<<who<<"\ndebug.refract.platform.display_name="<<who<<"\n";
if(listed)f<<"debug.refract.platform.owned."<<package<<"=1\n";
fs::create_directories(saves/L"user"/L"0"/path8(package)/L"code_cache",ec);
}
if(fs::exists(obb,ec))command+=L" --mount \"/sdcard/Android/obb/"+wide(package)+L"="+obb.wstring()+L"\"";
engine=start(command,exe.parent_path(),logFile(package));
if(engine.running){
SetPriorityClass(engine.running,ABOVE_NORMAL_PRIORITY_CLASS);
typedef BOOL(WINAPI* Tune)(HANDLE,int,void*,DWORD);
if(auto f=(Tune)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SetProcessInformation")){
struct{ULONG version,mask,state;}full{1,5,0};
if(!f(engine.running,4,&full,sizeof(full))){full.mask=1;f(engine.running,4,&full,sizeof(full));}
}
watchSound(GetProcessId(engine.running));
}
return engine.running;
}
static std::string after(const std::string& s,const std::string& mark){
size_t p=s.find(mark);
if(p==std::string::npos)return "";
p+=mark.size();
return s.substr(p,std::min(s.find_first_of("\r\n",p)-p,(size_t)200));
}
struct Ending{std::string text;bool fixable=false,memory=false;std::string state;bool odd=false;};
static Ending explain(DWORD code,int64_t seconds){
std::string log=readLog(logFile(package));
auto has=[&](const char* s){return log.find(s)!=std::string::npos;};
for(auto s:{"DeviceApplicationIntegrity","PlayIntegrity","play.core.integrity","AppIntegrity"})if(has(s)&&seconds<300)return {label+" asks Meta to confirm that it runs on a real Quest. ApkVR is not one, so the game closed itself. It only runs on a headset.",false,false,"quest"};
if(has("libpairipcore")||has("com.pairip"))return {label+" has protection that ties it to the device it was installed on, so it only runs on a headset.",false,false,"quest"};
if(has("entitlement check for ")&&has("not in the owned list")&&seconds<180)return {label+(loadGame(package,L"store")=="headset"?" asks Meta whether you own it while running. Meta only answers that on the headset itself, so this one can't run on the PC.":" asks Meta whether you own it, and it isn't listed as a free game on the Meta store, so it closed itself."),false,false,"quest"};
if(has("java.lang.OutOfMemoryError")&&atoi(loadGame(package,L"heap").c_str())<1024){
int heap=std::max(256,atoi(loadGame(package,L"heap").c_str()))*2;
saveGame(package,L"heap",std::to_string(std::min(1024,heap)));
return {label+" needed more memory than it was given. ApkVR gives it more on the next start.",false,false,"trouble"};
}
if(shownFrames&&!code)return {};
bool memory=has("out of graphics memory")||has("OUT_OF_DEVICE_MEMORY")||has("OUT_OF_HOST_MEMORY")||has("OutOfMemoryError")||has("bad_alloc")||has("Could not allocate memory")||has("DEVICE_LOST");
if(memory)return {label+" ran out of memory, even with the lowest graphics.",true,true};
if(!shownFrames&&has("libEGL.so!eglGetDisplay"))return {label+" uses OpenGL and did not show a picture. Update your graphics driver, then try again."};
if(!shownFrames&&has(".obb")&&!fs::exists(home()/L"obb"/path8(package)))return {label+" is missing its data. Add the .obb file together with the .apk."};
if(!shownFrames&&(has("UnknownHostException")||has("Unable to resolve host")))return {label+" could not reach its server. Check that this PC is online, then try again.",false,false,"trouble"};
if(std::string need=after(log,"NoClassDefFoundError: ");!need.empty()||!(need=after(log,"ClassNotFoundException: ")).empty())return {label+" needs a part of Android that ApkVR doesn't have yet ("+need+"). Copy report has what's needed to fix it.",false,false,"trouble"};
if(!shownFrames&&has("cannot locate symbol"))return {label+" needs a system function that ApkVR doesn't have yet ("+after(log,"cannot locate symbol ")+"). Copy report has what's needed to fix it.",false,false,"trouble"};
if(!shownFrames&&has("last activity closed"))return {label+" closed itself while starting. Some games do that when they need an update, a sign-in or a real Quest. Copy report shows its last steps.",false,false,"trouble"};
if(!shownFrames&&has("(unmapped)")&&has("/libunity.so+0x")&&!has("I/Unity("))return {label+" stopped inside its own engine file before the game began, in every way ApkVR can run it. Games with built-in protection do that when they aren't on a real Quest, and ApkVR doesn't get around that. If you think it's a bug, Copy report has the details.",false,false,"quest",true};
std::string e=after(log,"Fatal signal ");
if(e.empty())e=after(log,"FATAL EXCEPTION");
bool link=e.empty();
if(e.empty())e=after(log,"UnsatisfiedLinkError: ");
if(!e.empty())return {label+" crashed: "+e,!link,false,"",!link};
return {shownFrames?label+" crashed while it was running. Copy report has the details.":label+" stopped while starting, before it drew a picture. Copy report has the details.",true,false,"",true};
}
static void remember(){
saveGame(package,pinned?L"graphics":inHeadset?L"vrlevel":L"level",std::to_string(level));
}
static void freeze(const Child& c,bool on){
typedef LONG(WINAPI* Pause)(HANDLE);
auto f=(Pause)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"),on?"NtSuspendProcess":"NtResumeProcess");
if(!f)return;
struct{DWORD assigned,listed;ULONG_PTR ids[64];}list{};
if(c.job&&QueryInformationJobObject(c.job,JobObjectBasicProcessIdList,&list,sizeof(list),nullptr)&&list.listed){
for(DWORD i=0;i<list.listed;i++)if(HANDLE p=OpenProcess(PROCESS_SUSPEND_RESUME,FALSE,(DWORD)list.ids[i])){f(p);CloseHandle(p);}
}else if(c.running)f(c.running);
}
static void announce(const std::string& head){
fprintf(stderr,"graphics: %s, %s\n",head.c_str(),describe(level).c_str());
}
int playGame(const std::string& id,bool headset){
if(banned())return 1;
package=id;
label=loadGame(id,L"name");
if(label.empty())label=id;
fs::path endNote=logFile(id);
endNote.replace_extension(L".result");
auto report=[&](const std::string& s){std::ofstream(endNote,std::ios::binary)<<s;};
report("");
WSADATA wsa;
WSAStartup(MAKEWORD(2,2),&wsa);
SOCKET poses=listenOn(38490),frames=listenOn(38491);
if(poses==INVALID_SOCKET||frames==INVALID_SOCKET){report("Another game is still open. Close it and press Play again.");return 1;}
int64_t opened=nowNs();
std::thread probe([]{
hardware=readHardware();
if(!hardware.vulkan)if(fs::path driver=softwareDriver();!driver.empty()){
useSoftware(driver);
hardware.vulkan=hardware.software=hardware.borrowed=true;
hardware.name="Processor";
hardware.level=startLevel(hardware);
}
});
loadKeys(id);
gameName=label;
counter=setting(L"counter",0);
if(wchar_t b[4];GetEnvironmentVariableW(L"APKVR_PROBE",b,4))probing=true;
if(setting(L"replay",0))startReplay(label);
openSound(wide(loadGame("_all",L"mic")),setting(L"micvolume",100),setting(L"micgate",0),setting(L"mic",1));
refresh=std::clamp(setting(L"refresh",90),40,240);
controls.sensitivity=std::clamp(setting(L"sensitivity",100),10,500)/100.0f;
controls.reach=std::clamp(setting(L"reach",95),60,140)/100.0f;
controls.padSpeed=std::clamp(setting(L"pad",100),10,500)/100.0f;
controls.height=std::clamp(setting(L"height",160),100,220)/100.0f;
controls.vibration=std::clamp(setting(L"vibration",100),0,100)/100.0f;
controls.flip=setting(L"flip",0);
controls.swap=setting(L"swap",0);
controls.crouchToggle=setting(L"crouch",0);
controls.sprintToggle=setting(L"sprint",0);
controls.clickReach=setting(L"clickreach",1);
waitForScreen=setting(L"vsync",0)?1:0;
controls.mode=(int)moveFrom(loadGame(id,L"move").c_str());
SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
dpi=GetDpiForSystem()/96.0f;
HINSTANCE self=GetModuleHandleW(nullptr);
WNDCLASSEXW c{};
c.cbSize=sizeof(c);
c.lpfnWndProc=proc;
c.hInstance=self;
c.hIcon=c.hIconSm=LoadIconW(self,MAKEINTRESOURCEW(1));
c.hCursor=LoadCursorW(nullptr,(LPCWSTR)IDC_ARROW);
c.hbrBackground=CreateSolidBrush(RGB(22,22,24));
c.lpszClassName=L"apkvrGame";
RegisterClassExW(&c);
RECT work;
SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
int h=std::clamp(setting(L"resolution",900),480,2160),w=h*16/9,limitW=work.right-work.left-20,limitH=work.bottom-work.top-50;
if(w>limitW){w=limitW;h=w*9/16;}
if(h>limitH){h=limitH;w=h*16/9;}
RECT r{0,0,w,h};
AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
window=CreateWindowW(L"apkvrGame",wide(label).c_str(),WS_OVERLAPPEDWINDOW,work.left+(work.right-work.left-(r.right-r.left))/2,work.top+(work.bottom-work.top-(r.bottom-r.top))/2,r.right-r.left,r.bottom-r.top,nullptr,nullptr,self,nullptr);
BOOL dark=TRUE;
if(auto dwm=LoadLibraryW(L"dwmapi.dll"))if(auto f=(HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD))(void*)GetProcAddress(dwm,"DwmSetWindowAttribute"))f(window,20,&dark,sizeof(dark));
IMGUI_CHECKVERSION();
ImGui::CreateContext();
ImGui::GetIO().IniFilename=nullptr;
fonts();
CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
BOOL motion=TRUE;
SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
Motion::still=!motion||setting(L"animations",0)==1;
startedAt=nowNs();
usual=atoi(loadGame(id,L"loading").c_str());
if(fs::path icon=home()/L"games"/path8(id+".img");GetFileAttributesW(icon.c_str())!=INVALID_FILE_ATTRIBUTES)setScreenArt(icon.wstring());
if(!openScreen(window)){report("Direct3D 11 could not start. Update your graphics driver.");ExitProcess(1);}
ShowWindow(window,SW_SHOWNORMAL);
if(setting(L"full",0))fullscreen();
SetForegroundWindow(window);
int shownAt=(int)((nowNs()-opened)/1000000);
drawScreen(hud);
probe.join();
if(!hardware.vulkan){ShowWindow(window,SW_HIDE);report("This PC's graphics card has no Vulkan driver. Update the driver, or install Edge or Chrome so apkvr can draw with the processor instead.");ExitProcess(1);}
if(headset){
status="Starting your headset";
std::string why;
std::atomic<bool> stop{false},over{false};
bool good=false;
std::thread t([&]{CoInitializeEx(nullptr,COINIT_MULTITHREADED);good=vrOpen(eyes,why,stop);over=true;});
while(!over){
MSG m;
while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){if(m.message==WM_QUIT)stop=true;TranslateMessage(&m);DispatchMessageW(&m);}
drawScreen(hud);
Sleep(15);
}
t.join();
status.clear();
if(!good||stop){
ShowWindow(window,SW_HIDE);
if(!stop)report(why);
vrClose();
fflush(stderr);
ExitProcess(stop?0:1);
}
inHeadset=true;
refresh=eyes.refresh;
startedAt=nowNs();
retitle();
}
baseHeight=std::clamp(setting(L"resolution",900)*std::clamp(setting(L"scale",100),40,200)/100,360,3000);
if(inHeadset)baseHeight=std::clamp((int)eyes.height*std::clamp(setting(L"scale",100),40,200)/100,480,3600);
if(hardware.software)baseHeight=std::min(baseHeight,720);
if(loadGame(id,L"gpu")!=hardware.name){
saveGame(id,L"gpu",hardware.name);
saveGame(id,L"level","");
saveGame(id,L"vrlevel","");
}
int glass=setting(L"glass",0);
Motion::plain=glass==2||(!glass&&hardware.software&&GetEnvironmentVariableW(L"APKVR_GLASS",nullptr,0)==0);
int all=setting(L"graphics",9);
std::string own=loadGame(id,L"graphics"),learned=loadGame(id,inHeadset?L"vrlevel":L"level");
pinned=!own.empty()||all<=lowest;
level=std::clamp(!own.empty()?atoi(own.c_str()):all<=lowest?all:learned.empty()?hardware.level:atoi(learned.c_str()),0,lowest);
fprintf(stderr,"hardware: %s, %d MB graphics memory, %d MB memory%s\n",hardware.name.c_str(),(int)(hardware.video>>20),(int)(hardware.memory>>20),hardware.software?", drawing on the processor":"");
fprintf(stderr,"graphics: %s%s\n",describe(level).c_str(),pinned?", chosen by you":"");
RAWINPUTDEVICE d{1,2,0,window};
RegisterRawInputDevices(&d,1,sizeof(d));
controls.window=window;
if(inHeadset)vrRun(followHeadset,[]{PostMessageW(window,WM_CLOSE,0,0);});
else std::thread(samplePoses).detach();
std::thread(servePoses,poses).detach();
std::thread(serveFrames,frames).detach();
way=std::clamp(atoi(loadGame(id,L"way").c_str()),0,2);
if(wchar_t b[8];GetEnvironmentVariableW(L"APKVR_WAY",b,8))way=std::clamp(_wtoi(b),0,2);
bool compatible=hardware.software||setting(L"compatible",0)||loadGame(id,L"compatible")=="1";
if(!startEngine(compatible)){report("The engine could not start. Your antivirus may have blocked it.");return 1;}
if(loadGame(id,L"store")=="headset")std::thread([id]{
std::string serial;
int missed=0;
bool air=false,kept=false;
ULONGLONG last=0;
while(!closing){
bool here=!serial.empty()&&headsetThere(serial);
if(!here){serial.clear();here=headsetProof(id,&serial)==Proof::owned;}
missed=here?0:missed+1;
if(here){
last=GetTickCount64();
air=headsetWireless(serial);
lockedOut=false;
if(air&&!kept&&!closing){headsetKeepAwake(serial);kept=true;}
}else if(missed>=2&&(!air||GetTickCount64()-last>60000))lockedOut=true;
for(int i=0;i<8&&!closing;i++)Sleep(250);
}
}).detach();
int64_t frozenAt=0;
HANDLE frozen=nullptr;
int rate=0,counted=0;
int64_t countedAt=0;
fprintf(stderr,"start: window after %d ms, engine after %d ms\n",shownAt,(int)((nowNs()-opened)/1000000));
std::thread([]{
if(memoryFree()<(6ull<<30))return;
SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
std::vector<char> b(1<<20);
std::error_code ec;
fs::path app=home()/L"apps"/path8(package);
for(auto& p:{app/L"classes.jar",app/L"base.apk"}){
std::ifstream f(p,std::ios::binary);
for(uint64_t n=0;f&&n<(1500ull<<20)&&!closing;n+=b.size())f.read(b.data(),(std::streamsize)b.size());
}
}).detach();
int64_t revealedAt=0,darkFrom=0;
int64_t begin=nowNs(),firstShown=0,lastShown=0,lastCheck=0,gap=0;
int seen=0,retries=0,proving=-1,tried=1<<way;
const int firstWay=way;
std::string wayText;
bool noticed=false,live=loadGame(id,L"engine").rfind("Unity",0)==0,crowded=false;
std::string original;
tuner.refresh=refresh;
tuner.leap=!live;
tuner.strict=inHeadset;
tuner.restart(level);
auto relaunch=[&](const std::string& why,bool other=false){
fprintf(stderr,"%s Restarting with %s\n",why.c_str(),other?wayNames[way]:describe(level).c_str());
status=why+(other?" Trying another way to run it.":" Trying again with "+std::string(qualities[level].name)+" graphics.");
finish(engine);
fs::path log=logFile(id),old=log;
old.replace_extension(L".previous.log");
std::error_code ec;
fs::remove(old,ec);
fs::rename(log,old,ec);
clearScreen();
shownFrames=0;
linked=false;
firstShown=lastShown=0;
seen=0;
noticed=false;
revealed=impatient=pictureLit=false;
pictureDark=true;
revealedAt=darkFrom=0;
tuner.restart(level);
begin=startedAt=nowNs();
return startEngine(compatible);
};
std::string text;
MSG msg{};
while(msg.message!=WM_QUIT){
HANDLE wait[]{frameReady,engine.running};
bool moving=!revealed||hudMoving||controls.captured||menuOpen;
DWORD got=MsgWaitForMultipleObjects(2,wait,FALSE,moving?(nowNs()<rested?(DWORD)((rested-nowNs())/1000000+1):8):200,QS_ALLINPUT);
while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
if(msg.message==WM_QUIT)break;
TranslateMessage(&msg);
DispatchMessageW(&msg);
}
if(msg.message==WM_QUIT)break;
if(pictureBroken&&!compatible){
fprintf(stderr,"screen: no shared picture, restarting in compatible mode\n");
compatible=true;
saveGame(id,L"compatible","1");
finish(engine);
pictureBroken=false;
if(!startEngine(true)){text="The engine could not start again.";break;}
begin=nowNs();
continue;
}
if(got==WAIT_OBJECT_0+1){
DWORD code=0;
GetExitCodeProcess(engine.running,&code);
Ending end=explain(code,(nowNs()-begin)/1000000000);
text=end.text;
if(!text.empty()&&end.odd&&!shownFrames&&proving<0){
if(wayText.empty())wayText=text;
int next=-1;
for(int n:{1,2,0})if(next<0&&!(tried>>n&1))next=n;
if(next>=0){
way=next;
tried|=1<<way;
text.clear();
if(relaunch("The game stopped while starting.",true))continue;
text="The engine could not start again.";
break;
}
way=firstWay;
text=wayText;
}
if(proving>=0){
level=proving;
if(!end.memory)text=original;
}
if(!text.empty())saveGame(id,L"state",end.state.empty()?"trouble":end.state);
if(text.empty()||!end.fixable||pinned||retries>=5||level>=lowest||(proving>=0&&!end.memory))break;
if(end.memory){
proving=-1;
level=std::min(lowest,level+2);
remember();
}else{
if(level>=3)break;
original=text;
proving=level;
level=std::min(lowest,level+3);
}
retries++;
text.clear();
if(relaunch(end.memory?"Not enough memory.":"The game crashed."))continue;
text="The engine could not start again.";
break;
}
if(!frozen)parkSplash();
int64_t t=nowNs();
static int64_t minded;
if(t-minded>1000000000){
minded=t;
static bool was;
if(was!=recording){was=recording;if(!was)stopClip();retitle();}
PROCESS_MEMORY_COUNTERS_EX m{};
if((counter||menuOpen)&&GetProcessMemoryInfo(engine.running,(PROCESS_MEMORY_COUNTERS*)&m,sizeof(m)))used=m.PrivateUsage;
static int64_t trimmed,hostTrimmed;
if(!hostTrimmed||(memoryFree()<(1200ull<<20)&&t-hostTrimmed>60000000000LL)){
hostTrimmed=t;
SetProcessWorkingSetSize(GetCurrentProcess(),(SIZE_T)-1,(SIZE_T)-1);
}
if(firstShown&&(!trimmed||(memoryFree()<(1200ull<<20)&&t-trimmed>60000000000LL))&&t-firstShown>8000000000LL){
trimmed=t;
if(memoryFree()<(1200ull<<20)){
fprintf(stderr,"memory: %d MB free, moving unused parts of the game out\n",(int)(memoryFree()>>20));
SetProcessWorkingSetSize(engine.running,(SIZE_T)-1,(SIZE_T)-1);
}
}
}
if(t-countedAt>500000000){
rate=countedAt?(int)std::lround((shownFrames-counted)*1e9/(t-countedAt)):0;
counted=shownFrames;
countedAt=t;
}
bool gate=lockedOut;
if(gate&&frozen!=engine.running){
if(!frozenAt)frozenAt=t;
menuOpen=false;
recording=false;
capture(false);
freeze(engine,true);
frozen=engine.running;
fprintf(stderr,"lock: the headset is gone, game paused\n");
}
if(!gate&&frozenAt){
freeze(engine,false);
frozen=nullptr;
int64_t away=t-frozenAt;
frozenAt=0;
begin+=away;
startedAt+=away;
if(firstShown)firstShown+=away;
if(revealedAt)revealedAt+=away;
if(lastShown)lastShown=t;
gap=0;
lastCheck=t;
darkFrom=0;
fprintf(stderr,"lock: the headset is back, game resumed\n");
}
if(inHeadset){
if(int act=menuAct.exchange(-1);act>=0&&menuOpen){
if(act==1)vrRecentre();
else if(act==2)wantPicture=true;
else if(act==3){if(recording)recording=false;else startClip(label);retitle();}
else if(act==4)stepDown=true;
else if(act==5)stepUp=true;
else if(act==6)PostMessageW(window,WM_CLOSE,0,0);
if(act<4||act==6)menuOpen=false;
}
vrPanel(menuOpen||gate);
if(gate)vrMenuCard("Reconnect your Quest",label+" is paused until the headset that bought it is plugged back in.",{},0);
else if(menuOpen){
SYSTEMTIME now;
GetLocalTime(&now);
char line[128];
snprintf(line,sizeof(line),"%02d:%02d     %d FPS     %.1f GB     %s graphics",now.wHour,now.wMinute,rate,used.load()/1073741824.0,qualities[level].name);
vrMenuCard(label,line,{"Back to the game","Recentre view","Take picture",recording?"Stop recording":"Record clip","Lower graphics","Raise graphics","Close game"},menuRow);
}
}
if(gate){
if((!IsIconic(window)||inHeadset))drawScreen(hud);
continue;
}
if(int n=shownFrames;n!=seen){
if(!firstShown){
firstShown=t;
}
if(lastShown)gap=std::max(gap,t-lastShown);
lastShown=t;
seen=n;
}
if(firstShown){
if(!pictureDark)darkFrom=0;
else if(!darkFrom)darkFrom=t;
if(!revealed&&(pictureLit&&!pictureDark||impatient||t-firstShown>120000000000LL)){
revealed=true;
if(!revealedAt){
revealedAt=t;
if(pictureLit){
saveGame(id,L"loading",std::to_string((t-begin)/1000000));
fprintf(stderr,"start: first frame after %lld ms, first picture after %lld ms\n",(long long)((firstShown-begin)/1000000),(long long)((t-begin)/1000000));
}else fprintf(stderr,"start: shown while still black\n");
}
}else if(revealed&&!impatient&&darkFrom&&t-darkFrom>2500000000LL&&t-firstShown<120000000000LL)revealed=false;
}
if(inHeadset){
vrReveal(revealed);
static int64_t told;
if(!revealed&&!menuOpen&&t-told>400000000){
told=t;
double spent=(t-startedAt)/1e9;
std::string s=!status.empty()?status:shownFrames&&spent>45?"Still loading. Pull a trigger to look anyway":usual&&spent*1000<usual?"Loading, "+std::to_string(std::max(1,(int)((usual-spent*1000)/1000)))+" seconds to go":spent>12&&!usual?"The first start of a game takes the longest":"Loading";
if(status.empty()&&spent>4)s+="\nClick both thumbsticks for the ApkVR menu";
fs::path icon=home()/L"games"/path8(id+".img");
vrCard(label,s,icon.wstring());
}
}
if(probing){
static int64_t lit,first=t;
static bool judged;
if(revealed&&pictureLit&&!pictureDark&&!impatient){if(!lit)lit=t;}
else lit=0;
bool good=lit&&t-lit>20000000000LL,bad=!good&&((!pictureLit&&t-begin>120000000000LL)||t-first>240000000000LL);
if(!judged&&(good||bad)){
judged=true;
fs::path mark=logFile(id);
mark.replace_extension(L".probe");
std::ofstream(mark,std::ios::binary)<<(good?"ok":"no");
if(good)saveGame(id,L"state","works");
PostMessageW(window,WM_CLOSE,0,0);
}
}
if(revealed&&!noticed){
noticed=true;
status.clear();
if(level&&!pinned)announce(hardware.software?"No graphics card found, drawing with the processor":"Graphics set for this PC");
if(GetForegroundWindow()==window&&!inHeadset)capture(true);
}
if(proving>=0&&firstShown&&t-firstShown>20000000000LL){proving=-1;remember();}
static bool kept;
if(!kept&&way!=firstWay&&pictureLit&&firstShown&&t-firstShown>10000000000LL){
kept=true;
saveGame(id,L"way",std::to_string(way));
fprintf(stderr,"engine: %s works for this game, kept\n",wayNames[way]);
}
bool down=stepDown.exchange(false),up=stepUp.exchange(false);
if((down||up)&&shownFrames){
int n=std::clamp(level+(down?1:-1),0,lowest);
pinned=true;
tuner.done=true;
if(n!=level){
level=n;
remember();
announce(live?"Graphics changed":"Graphics changed, takes effect on the next start");
}
}
if(!pinned&&t-lastCheck>1000000000){
lastCheck=t;
double since=lastShown?std::max(gap,t-lastShown)/1e9:0;
gap=0;
int before=level,n=tuner.update((t-begin)/1e9,revealed?seen:0,since);
if(n<0&&!crowded&&firstShown&&level<lowest&&(memoryLeft()<(500ull<<20)||videoFull(engine.running))){
crowded=true;
n=std::min(lowest,level+2);
tuner.restart(n);
if(t-firstShown<60000000000LL&&retries<3){
level=n;
remember();
retries++;
if(relaunch("Graphics memory is full."))continue;
text="The engine could not start again.";
break;
}
}
if(n>=0&&n!=before){
level=n;
remember();
if(tuner.limited)announce("This PC's processor is the limit, so graphics stay as they are");
else if(live)announce("Lowered to keep the game smooth");
else if(revealedAt&&revealedAt-begin<25000000000LL&&t-revealedAt<60000000000LL&&retries<2){
retries++;
if(relaunch("Too slow."))continue;
text="The engine could not start again.";
break;
}else announce("Too slow. The next start uses lower graphics");
}
}
if(resized.exchange(false))resizeScreen();
if((!IsIconic(window)||inHeadset)&&(shownFrames||nowNs()>=rested)){
int64_t begun=nowNs();
drawScreen(hud);
if(!shownFrames){
int64_t cost=nowNs()-begun;
rested=begun+cost+std::min<int64_t>(cost>20000000?cost*5:0,400000000);
}
}
}
if(text.empty()&&firstShown&&nowNs()-firstShown>45000000000LL)saveGame(id,L"state","works");
if(probing&&!closing){
fs::path mark=logFile(id);
mark.replace_extension(L".probe");
std::error_code ec;
if(!fs::exists(mark,ec))std::ofstream(mark,std::ios::binary)<<"no";
}
closing=true;
ShowWindow(window,SW_HIDE);
capture(false);
stopClip();
stopReplay();
headsetSleepAgain();
closeSound();
finish(engine);
if(inHeadset)vrClose();
report(text);
closeScreen();
fflush(stderr);
ExitProcess(text.empty()?0:1);
}
