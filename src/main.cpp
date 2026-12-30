#include "news.h"
#include "engine.h"
#include "tune.h"
#include "store.h"
#include "glass.h"
#include "headset.h"
#include "send.h"
#include "care.h"
#include "sound.h"
#include "common.h"
#include <algorithm>
#include <dxgi1_3.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <mutex>
#include <sstream>
#include <thread>
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#undef near
#undef far
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
static HWND window;
static ID3D11Device* device;
static ID3D11DeviceContext* context;
static IDXGISwapChain* chain;
static ID3D11RenderTargetView* target;
static ImFont *body,*strong,*title,*small,*marks;
static float dpi=1;
static int busyFrames=3,page;
static UINT resizeW,resizeH;
static std::recursive_mutex lock;
static std::vector<Game> games;
static std::map<std::string,Icon> icons;
static std::string directLabel="Directly Loaded Games";
static std::string selected,work,notice,playing,removing,inside,naming,typed,dragging,jump;
static std::vector<std::string> shelves;
static bool fresh,picking,more;
static std::atomic<bool> napping{false};
static Release update;
static Game* find(const std::string& package);
static bool metaAsked;
static std::string query;
static std::string keeping;
static int waitKey,waitPad=-1;
static std::string keysOf="?",keysFor;
static float workPart;
static bool slowCard,refresh;
static std::string saving;
enum{libraryPage,directPage,controlsPage,settingsPage,pages};
static bool working,failed,offer,started,shut,reload=true;
static const ImU32 black=IM_COL32(17,17,19,255),panel=IM_COL32(26,26,29,255),raised=IM_COL32(39,40,43,255),line=IM_COL32(54,55,59,255),silver=IM_COL32(146,147,149,255),musty=IM_COL32(176,175,168,255),white=IM_COL32(233,232,226,255),red=IM_COL32(214,108,96,255);
static void wake(){PostMessageW(window,WM_APP,0,0);}
static void tell(const std::string& label,float part){
static ULONGLONG last;
{
std::lock_guard<std::recursive_mutex> g(lock);
work=label;
workPart=std::clamp(part,0.0f,1.0f);
}
if(GetTickCount64()-last>30){last=GetTickCount64();wake();}
}
static void say(const std::string& s,bool bad){
std::lock_guard<std::recursive_mutex> g(lock);
notice=s;
failed=bad;
}
static void settle();
static void job(std::function<void()> f){
{
std::lock_guard<std::recursive_mutex> g(lock);
if(working)return;
working=true;
notice.clear();
work="Working";
workPart=0;
}
std::thread([f]{
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
try{f();}catch(const std::exception& e){say(e.what(),true);}
{
std::lock_guard<std::recursive_mutex> g(lock);
working=false;
reload=true;
}
wake();
CoUninitialize();
}).detach();
}
static Outcome fixGame(const Game& g,const std::function<void()>& shown){
struct Try{const char *way,*compatible;int graphics;};
static const Try tries[]{{"0","",-1},{"0","1",-1},{"1","",-1},{"1","1",-1},{"2","1",-1},{"0","1",lowest},{"2","1",lowest}};
static constexpr int count=(int)std::size(tries);
static const wchar_t* keys[]{L"way",L"compatible",L"graphics",L"level"};
std::string was[4];
for(int i=0;i<4;i++)was[i]=loadGame(g.package,keys[i]);
auto back=[&]{for(int i=0;i<4;i++)saveGame(g.package,keys[i],was[i]);};
fs::path mark=logFile(g.package);
mark.replace_extension(L".probe");
struct Flag{Flag(){SetEnvironmentVariableW(L"APKVR_PROBE",L"1");}~Flag(){SetEnvironmentVariableW(L"APKVR_PROBE",nullptr);}}flag;
for(int i=0;i<count;i++){
saveGame(g.package,L"way",tries[i].way);
saveGame(g.package,L"compatible",tries[i].compatible);
saveGame(g.package,L"graphics",tries[i].graphics<0?"":std::to_string(tries[i].graphics));
saveGame(g.package,L"level","");
std::error_code ec;
fs::remove(mark,ec);
say("Fixing "+g.name+", try "+std::to_string(i+1)+" of "+std::to_string(count)+". The game closes by itself. Close it yourself to stop.",false);
wake();
bool started=false;
Outcome o=play(g,[&]{started=true;shown();},false);
std::string verdict=readLog(mark);
if(verdict=="ok")return {false,g.name+" runs now. ApkVR kept the settings that did it."};
if(!started){back();return o;}
if(verdict!="no"){back();return {false,"Stopped. "+g.name+" has its old settings."};}
}
back();
return {true,"None of the settings got "+g.name+" running. Use Copy report to send what went wrong."};
}
static void launch(Game g,bool headset,bool fixing=false){
if(!fixing)saveGame(g.package,L"view",headset?"headset":"");
{
std::lock_guard<std::recursive_mutex> l(lock);
if(!playing.empty())return;
playing=g.package;
started=false;
notice.clear();
}
std::thread([g,headset,fixing]{
Outcome o;
try{autoBackUp(g);}catch(const std::exception&){}
try{
std::function<void()> shown=[]{std::lock_guard<std::recursive_mutex> l(lock);started=true;wake();PostMessageW(window,WM_APP+7,1,0);if(setting(L"hide",0))PostMessageW(window,WM_APP+3,1,0);};
o=fixing?fixGame(g,shown):play(g,shown,headset);
}
catch(const std::exception& e){o={true,e.what()};}
headsetSleepAgain();
say(o.failed||fixing?o.text:"",o.failed);
{
std::lock_guard<std::recursive_mutex> l(lock);
shut=banned();
playing.clear();
forget();
reload=true;
}
PostMessageW(window,WM_APP+3,0,0);
PostMessageW(window,WM_APP+7,0,0);
wake();
}).detach();
}
static void launch(Game g){launch(g,loadGame(g.package,L"view")=="headset");}
static void runNamed(const std::string& package){
Game g;
{
std::lock_guard<std::recursive_mutex> l(lock);
for(auto& q:games)if(q.package==package&&!q.offered)g=q;
if(working||offer||shut)return;
}
if(g.package.empty())say("That game is no longer in your library.",true);
else launch(g);
}
static void checkGames(){
std::thread([]{
bool was=banned();
syncStrikes();
if(banned()){
std::lock_guard<std::recursive_mutex> g(lock);
shut=true;
}else if(was){
std::lock_guard<std::recursive_mutex> g(lock);
shut=false;
notice="This PC is allowed again.";
failed=false;
reload=true;
}else if(std::string s=checkLibrary();!s.empty()){
say(s,true);
std::lock_guard<std::recursive_mutex> g(lock);
shut=banned();
reload=true;
}
wake();
}).detach();
}
static void install(){
job([]{
setup(tell);
auto all=library();
say(std::all_of(all.begin(),all.end(),[](auto& g){return g.offered;})?"Ready. Add a game, or open Test Apks and add one of those.":"Ready. Pick a game and press Play.",false);
});
}
static void add(std::vector<fs::path> files,bool run=false){
if(files.empty()||shut)return;
job([files,run]{
std::vector<std::string> bad;
std::string into,near0;
{
std::lock_guard<std::recursive_mutex> g(lock);
into=inside;
if(page==libraryPage)near0=selected;
}
auto done=addGames(files,tell,bad,near0);
bool onlyObb=std::all_of(files.begin(),files.end(),[](auto& f){return !lstrcmpiW(f.extension().c_str(),L".obb");});
for(auto& p:done)if(!into.empty()&&loadGame(p,L"folder").empty())putInFolder(p,into);
std::string text;
for(auto& b:bad)text+=(text.empty()?"":"\n")+b;
if(!done.empty()){
std::lock_guard<std::recursive_mutex> g(lock);
jump=done.back();
refresh=true;
page=0;
}
if(text.empty()&&onlyObb&&!done.empty())text=loadGame(done[0],L"name")+" has its .obb now.",say(text,false);
else say(text,!text.empty());
if(banned()){std::lock_guard<std::recursive_mutex> g(lock);shut=true;}
if(run&&done.size()==1&&ready())for(auto& g:library())if(g.package==done[0])launch(g);
});
}
static std::vector<fs::path> choose(bool obb=false){
std::vector<fs::path> out;
IFileOpenDialog* d=nullptr;
if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d))))return out;
COMDLG_FILTERSPEC f[]{{L"Quest games",L"*.apk;*.obb;*.zip;*.xapk;*.apks;*.apkm"},{L"All files",L"*.*"}};
COMDLG_FILTERSPEC data[]{{L"Game data",L"*.obb"},{L"All files",L"*.*"}};
d->SetFileTypes(2,obb?data:f);
if(obb)d->SetTitle(L"Choose the game's .obb file");
else d->SetTitle(L"Choose the .apk and its .obb together");
DWORD o=0;
d->GetOptions(&o);
d->SetOptions(o|FOS_ALLOWMULTISELECT|FOS_FORCEFILESYSTEM);
IShellItemArray* list=nullptr;
if(SUCCEEDED(d->Show(window))&&SUCCEEDED(d->GetResults(&list))){
DWORD n=0;
list->GetCount(&n);
for(DWORD i=0;i<n;i++){
IShellItem* item=nullptr;
PWSTR p=nullptr;
if(SUCCEEDED(list->GetItemAt(i,&item))){
if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&p))){out.push_back(p);CoTaskMemFree(p);}
item->Release();
}
}
list->Release();
}
d->Release();
return out;
}
static fs::path chooseSave(const std::string& name,bool folder,bool save=false,bool open=false,const fs::path& from={}){
fs::path out;
std::wstring file;
for(wchar_t c:wide(name))if(c>=32&&!wcschr(L"<>:\"/\\|?*",c))file+=c;
while(!file.empty()&&(file.back()==L' '||file.back()==L'.'))file.pop_back();
if(file.empty())file=L"game";
IFileDialog* d=nullptr;
if(FAILED(folder||open?CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS((IFileOpenDialog**)&d)):CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS((IFileSaveDialog**)&d))))return out;
DWORD o=0;
d->GetOptions(&o);
d->SetOptions(o|FOS_FORCEFILESYSTEM|(folder?FOS_PICKFOLDERS:0));
if(std::error_code ec;!from.empty()&&fs::exists(from,ec)){
IShellItem* start=nullptr;
if(SUCCEEDED(SHCreateItemFromParsingName(from.c_str(),nullptr,IID_PPV_ARGS(&start)))){d->SetFolder(start);start->Release();}
}
if(!folder){
COMDLG_FILTERSPEC f{save?L"ApkVR save":L"Android app",save?L"*.apkvrsave":L"*.apk"};
d->SetFileTypes(1,&f);
d->SetDefaultExtension(save?L"apkvrsave":L"apk");
if(!open)d->SetFileName((file+(save?L" save.apkvrsave":L".apk")).c_str());
}else d->SetTitle(L"This game has several files. Choose where to put its folder");
IShellItem* item=nullptr;
PWSTR p=nullptr;
if(SUCCEEDED(d->Show(window))&&SUCCEEDED(d->GetResult(&item))){
if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&p))){out=p;CoTaskMemFree(p);if(folder)out/=file;}
item->Release();
}
d->Release();
return out;
}
static void saveGameFile(){
Game g;
{
std::lock_guard<std::recursive_mutex> l(lock);
for(auto& q:games)if(q.package==saving)g=q;
saving.clear();
}
if(g.package.empty())return;
fs::path to=chooseSave(g.name,severalFiles(g));
if(to.empty())return;
job([g,to]{
saveApk(g,to,tell);
say("Saved to "+utf8(to),false);
});
}
static void saveFile(bool back){
Game g;
{
std::lock_guard<std::recursive_mutex> l(lock);
for(auto& q:games)if(q.package==saving)g=q;
saving.clear();
}
if(g.package.empty())return;
if(!back&&!hasSave(g.package)){say(g.name+" has no save yet. Play it once first.",false);return;}
fs::path f=chooseSave(g.name,false,true,back,back?autoSaves(g.package):fs::path());
if(f.empty())return;
job([g,f,back]{
if(back)restore(g,f,tell);
else backUp(g,f,tell);
say(back?"The save of "+g.name+" is back. What was there before is kept in the games folder, under save-before.":"Saved to "+utf8(f),false);
});
}
static void pickObb(){
std::string id;
{
std::lock_guard<std::recursive_mutex> l(lock);
id=saving;
saving.clear();
}
auto list=choose(true);
if(id.empty()||list.empty())return;
job([id,list]{
addObb(id,list,tell);
say(loadGame(id,L"name")+" has its .obb now.",false);
});
}
static void storeGame(){
Game g;
{
std::lock_guard<std::recursive_mutex> l(lock);
for(auto& q:games)if(q.package==keeping)g=q;
keeping.clear();
}
if(g.package.empty())return;
fs::path root=cloudRoot();
if(root.empty()){
IFileOpenDialog* d=nullptr;
if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&d))))return;
DWORD o=0;
d->GetOptions(&o);
d->SetOptions(o|FOS_FORCEFILESYSTEM|FOS_PICKFOLDERS);
d->SetTitle(L"Choose a folder that syncs online, like Google Drive or Dropbox");
IShellItem* item=nullptr;
PWSTR p=nullptr;
if(SUCCEEDED(d->Show(window))&&SUCCEEDED(d->GetResult(&item))){
if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&p))){root=p;CoTaskMemFree(p);}
item->Release();
}
d->Release();
if(root.empty())return;
saveGame("_all",L"cloud",utf8(root));
}
job([g,root]{
keepGame(g,root,tell);
say(g.name+" is in "+cloudName(root)+" now. The space here is free once it has finished uploading. Get it back from the library at any time.",false);
});
}
static void copyText(const std::string& s){
std::wstring w=wide(s);
if(!OpenClipboard(window))return;
EmptyClipboard();
if(HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,(w.size()+1)*2)){
memcpy(GlobalLock(h),w.c_str(),(w.size()+1)*2);
GlobalUnlock(h);
if(!SetClipboardData(CF_UNICODETEXT,h))GlobalFree(h);
}
CloseClipboard();
}
static void seekUpdate(bool asked){
std::thread([asked]{
Release r;
bool found=newerRelease(r);
{
std::lock_guard<std::recursive_mutex> g(lock);
if(found)update=r;
if(!found&&asked)say("ApkVR "+ownVersion()+" is the newest version, or GitHub could not be reached.",false);
}
wake();
}).detach();
}
static void takeUpdate(){
if(!playing.empty()){say("Close the game first, then update.",false);return;}
Release r=update;
job([r]{installRelease(r,tell);});
}
static std::map<std::string,long long> usage;
static bool weighing;
static ULONGLONG weighed;
static void weigh(){
if(weighing||(weighed&&GetTickCount64()-weighed<20000))return;
weighing=true;
std::vector<std::string> ids;
for(auto& g:games)if(!g.offered)ids.push_back(g.package);
std::thread([ids]{
SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
std::map<std::string,long long> all;
for(auto& id:ids)all[id]=gameUse(id);
all["/engine"]=diskUse(core())+diskUse(home()/L"android");
{
std::lock_guard<std::recursive_mutex> g(lock);
usage=std::move(all);
weighing=false;
weighed=GetTickCount64();
}
wake();
}).detach();
}
static std::map<std::string,Pixels> decoded;
static bool glassAway;
static void nap(bool on){
napping=on;
if(on){
std::lock_guard<std::recursive_mutex> g(lock);
for(auto& [k,v]:icons)if(v.view)v.view->Release();
icons.clear();
decoded.clear();
stopGlass();
glassAway=true;
context->ClearState();
context->Flush();
IDXGIDevice3* x=nullptr;
if(SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&x)))){x->Trim();x->Release();}
SetProcessWorkingSetSize(GetCurrentProcess(),(SIZE_T)-1,(SIZE_T)-1);
}
typedef BOOL(WINAPI* Tune)(HANDLE,int,void*,DWORD);
if(auto f=(Tune)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"SetProcessInformation")){
ULONG level=on?1:5;
f(GetCurrentProcess(),0,&level,sizeof(level));
}
if(!on){reload=true;busyFrames=3;}
}

static void readIcons(std::vector<std::pair<std::string,std::wstring>> list){
std::thread([list=std::move(list)]{
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
for(auto& [id,file]:list){
Pixels p=readPicture(file);
std::lock_guard<std::recursive_mutex> g(lock);
decoded[id]=std::move(p);
if(window)wake();
}
CoUninitialize();
}).detach();
}
static void wantIcons(){
std::vector<std::pair<std::string,std::wstring>> list;
for(auto& g:games)if(!g.icon.empty()&&!icons.count(g.package)&&!decoded.count(g.package))list.push_back({g.package,g.icon.wstring()});
if(!list.empty())readIcons(std::move(list));
}
static Icon iconOf(const Game& g){
auto it=icons.find(g.package);
if(it!=icons.end())return it->second;
auto ready=decoded.find(g.package);
if(ready==decoded.end())return {};
it=icons.emplace(g.package,upload(device,context,ready->second)).first;
decoded.erase(ready);
return it->second;
}
static float S(float v){return v*dpi;}
static float fade=1;
static double lastInput;
static ImU32 ink(ImU32 c,float a=1){return (c&~IM_COL32_A_MASK)|((ImU32)((c>>IM_COL32_A_SHIFT)*std::clamp(fade*a,0.0f,1.0f)+.5f)<<IM_COL32_A_SHIFT);}
static ImU32 blend(ImU32 a,ImU32 b,float t){
ImU32 o=0;
for(int i=0;i<32;i+=8)o|=(ImU32)((a>>i&255)+((float)(b>>i&255)-(a>>i&255))*std::clamp(t,0.0f,1.0f)+.5f)<<i;
return o;
}
static void text(ImFont* f,ImVec2 p,ImU32 c,const std::string& s,float wrap=0){ImGui::GetWindowDrawList()->AddText(f,f->LegacySize,{std::round(p.x),std::round(p.y)},ink(c),s.c_str(),nullptr,wrap);}
static ImVec2 measure(ImFont* f,const std::string& s,float wrap=0){return f->CalcTextSizeA(f->LegacySize,FLT_MAX,wrap,s.c_str());}
static std::string fit(ImFont* f,std::string s,float w){
if(measure(f,s).x<=w)return s;
while(!s.empty()&&measure(f,s+"...").x>w){
while(!s.empty()&&((unsigned char)s.back()&0xc0)==0x80)s.pop_back();
if(!s.empty())s.pop_back();
}
return s+"...";
}
static Look clear(float radius){
Look l;
l.radius=S(radius);
l.edge=S(24);
l.bend=S(44);
l.shadow=S(18);
l.opacity=fade;
return l;
}
static void slab(ImVec2 a,ImVec2 b,const Look& l){drawGlass(ImGui::GetWindowDrawList(),a,b,l);}
static void behindHere(){copyBehind(ImGui::GetWindowDrawList());}
static std::string pressed;
static std::vector<ImVec4> covers;
static bool layer;
static bool covered(){
ImVec2 m=ImGui::GetIO().MousePos;
return std::any_of(covers.begin(),covers.end(),[&](auto& c){return m.x>=c.x&&m.y>=c.y&&m.x<c.z&&m.y<c.w;});
}
static bool hit(const std::string& name,ImVec2 p,ImVec2 size,bool& over,bool enabled=true){
auto& io=ImGui::GetIO();
std::string id=(layer?"over ":"page ")+name;
over=enabled&&!newsShowing()&&fade>.6f&&ImGui::IsMousePosValid()&&io.MousePos.x>=p.x&&io.MousePos.y>=p.y&&io.MousePos.x<p.x+size.x&&io.MousePos.y<p.y+size.y&&(layer||!covered())&&(pressed.empty()||pressed==id);
if(over)ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
if(over&&ImGui::IsMouseClicked(0))pressed=id;
return over&&ImGui::IsMouseReleased(0)&&pressed==id;
}
static bool button(const char* label,ImVec2 p,ImVec2 size,int kind=0,bool enabled=true){
bool over;
bool b=hit(label,p,size,over,enabled);
bool down=over&&ImGui::IsMouseDown(0);
std::string key=std::string("button ")+label;
float lift=Motion::spring(key,down?-1.0f:over?1.0f:0.0f,520,24),live=Motion::glide(key+" on",enabled?1:0),warm=Motion::glide(key+" warm",over?1:0,16);
float g=S(1.6f)*lift;
ImVec2 a{p.x-g*1.4f,p.y-g},e{p.x+size.x+g*1.4f,p.y+size.y+g};
Look l=clear(size.y/2/dpi);
l.edge=S(17);
l.bend=S(34);
l.blur=1.1f;
l.shadow=S(kind==1?14:9);
l.opacity*=.45f+.55f*live;
float m=kind==1?.88f+.08f*warm:.34f-.10f*warm;
l.tint=kind==1?ImVec4(.914f,.91f,.886f,m):kind==2?ImVec4(.62f,.27f,.23f,.62f+.15f*warm):ImVec4(.17f,.172f,.184f,m);
l.shine=1+.35f*warm;
slab(a,e,l);
std::string shown=label;
shown=shown.substr(0,shown.find("##"));
ImVec2 t=measure(strong,shown);
float old=fade;
fade*=.45f+.55f*live;
text(strong,{p.x+(size.x-t.x)/2,p.y+(size.y-t.y)/2},kind==1?black:white,shown);
fade=old;
return b;
}
static void badge(ImVec2 p,const std::string& s){
ImVec2 t=measure(small,s);
Look l=clear(12);
l.edge=S(9);
l.bend=S(12);
l.shadow=S(5);
l.tint={.05f,.05f,.056f,.62f};
slab(p,{p.x+t.x+S(18),p.y+t.y+S(8)},l);
text(small,{p.x+S(9),p.y+S(4)},white,s);
}
static void tile(const Game& g,ImVec2 p,float side,float edge=1){
auto* d=ImGui::GetWindowDrawList();
ImVec2 e{p.x+side,p.y+side};
Icon v=iconOf(g);
float round=side*v.round;
float come=Motion::glide("icon "+g.package,v.view?1:0,16);
if(v.view)d->AddImageRounded((ImTextureID)(intptr_t)v.view,p,e,{0,0},{1,1},ink(IM_COL32_WHITE,come),v.loose?0:round);
else if(!g.icon.empty()&&!icons.count(g.package))return;
else{
d->AddRectFilled(p,e,ink(raised),round);
std::string s=g.name.substr(0,1);
ImVec2 t=measure(title,s);
text(title,{p.x+(side-t.x)/2,p.y+(side-t.y)/2},musty,s);
}
if(v.loose)return;
Look l=clear(0);
l.radius=round;
l.edge=side*.16f;
l.body=0;
l.shadow=0;
l.shine=.95f*edge;
slab(p,e,l);
if(g.locked||g.favourite){
float r=side*.085f;
auto mark=[&](float cx,bool chip){
float cy=p.y+side*.15f;
d->AddCircleFilled({cx,cy},r*1.45f,ink(black,.82f),24);
ImU32 c=ink(white);
if(chip){
float h=r*.5f;
d->AddRect({cx-h,cy-h},{cx+h,cy+h},c,h*.3f,0,std::max(1.0f,r*.16f));
for(int i=-1;i<=1;i+=2){
float o=i*h*.45f;
d->AddLine({cx+o,cy-h},{cx+o,cy-h*1.7f},c,1);
d->AddLine({cx+o,cy+h},{cx+o,cy+h*1.7f},c,1);
d->AddLine({cx-h,cy+o},{cx-h*1.7f,cy+o},c,1);
d->AddLine({cx+h,cy+o},{cx+h*1.7f,cy+o},c,1);
}
}else{
ImVec2 v[10];
for(int i=0;i<10;i++){float t=-1.5708f+i*.62832f,q=i&1?r*.4f:r*.9f;v[i]={cx+std::cos(t)*q,cy+std::sin(t)*q};}
d->AddConcavePolyFilled(v,10,c);
}
};
if(g.favourite)mark(p.x+side*.15f,false);
if(g.locked)mark(p.x+side*.85f,true);
}
}
static void drops(ImVec2 c,float r,ImU32 colour){
auto* d=ImGui::GetWindowDrawList();
float t=(float)ImGui::GetTime();
for(int i=0;i<3;i++){
float a=t*3.4f+i*2.094f,k=.62f+.38f*std::sin(t*2.1f+i*1.7f);
d->AddCircleFilled({c.x+std::cos(a)*r*k,c.y+std::sin(a)*r*k},r*(.34f+.10f*std::sin(t*2.7f+i)),ink(colour));
}
Motion::moving=true;
}
static std::string size(long long b){
char s[32];
if(b>=1LL<<30)snprintf(s,32,"%.1f GB",b/1073741824.0);
else snprintf(s,32,"%lld MB",std::max(1LL,b>>20));
return s;
}
static void details(Game& g,ImVec2 p,float w,float h,bool busy){
slab(p,{p.x+w,p.y+h},clear(28));
behindHere();
static std::string before;
static int skip;
if(before!=g.package){before=g.package;picking=more=false;skip=0;Motion::set("details",0);}
float in=Motion::glide("details",1,11),old=fade;
fade*=in;
float x=p.x+S(22),y=p.y+S(22),inner=w-S(44),slide=(1-in)*S(14);
tile(g,{x+slide,y},S(72));
text(title,{x+S(88)+slide,y+S(6)},white,fit(title,g.name,inner-S(88)));
std::string facts=g.version.empty()?"":g.version;
if(!g.engine.empty())facts+=(facts.empty()?"":"  ")+g.engine;
facts+=(facts.empty()?"":"  ")+size(g.bytes);
text(small,{x+S(88)+slide,y+S(38)},musty,fit(small,facts,inner-S(88)));
if(!g.offered){
const char* star=g.favourite?"Unfavourite":"Favourite";
ImVec2 z=measure(small,g.locked?"Quest locked":"Save APK"),q{x+S(88)+slide,y+S(57)};
{
ImVec2 fz=measure(small,star),fq{q.x+z.x+S(16),q.y};
bool over;
if(hit("favourite",{fq.x-S(4),fq.y-S(2)},{fz.x+S(8),fz.y+S(4)},over)){saveGame(g.package,L"favourite",g.favourite?"":"1");reload=true;}
ImU32 c=blend(musty,white,Motion::glide("favourite",over?1:0));
text(small,fq,c,star);
ImGui::GetWindowDrawList()->AddLine({fq.x,fq.y+fz.y},{fq.x+fz.x,fq.y+fz.y},ink(c,.45f));
}
if(g.locked)text(small,q,white,"Quest locked");
else{
bool over;
if(hit("save apk",{q.x-S(4),q.y-S(2)},{z.x+S(8),z.y+S(4)},over,!busy)){saving=g.package;PostMessageW(window,WM_APP+4,0,0);}
ImU32 c=blend(musty,white,Motion::glide("save apk",over?1:0));
text(small,q,c,"Save APK");
ImGui::GetWindowDrawList()->AddLine({q.x,q.y+z.y},{q.x+z.x,q.y+z.y},ink(c,.45f));
}
}
fade=old;
y+=S(92);
bool mine=playing==g.package;
float bottom=p.y+h-S(20)-S(36);
if(g.offered){
if(button(g.kept.empty()?"Download":"Get back",{x,y},{inner,S(46)},1,!busy)){
std::string id=g.package;
bool stored=!g.kept.empty();
job([id,stored]{
auto done=stored?bringBack(id,tell):getSample(id,tell);
std::lock_guard<std::recursive_mutex> l(lock);
jump=done;
});
}
std::string note=size(g.bytes)+". "+(g.kept.empty()?std::string(sampleNote(g.package)):"Stored in "+cloudName(fs::path(wide(g.kept)).parent_path().parent_path())+". Your progress is still on this PC.");
text(small,{x,y+S(57)},musty,note,inner);
}else if(mine){
if(button("Stop",{x,y},{inner,S(46)}))stopGame();
if(!started)drops({x+S(8),y+S(65)},S(7),white);
text(small,{x+(started?0:S(26)),y+S(57)},musty,started?loadGame(g.package,L"view")=="headset"?"Running in the headset. The window shows what you see.":"Running. Esc frees the mouse, a click takes it back.":"Opening the game window",inner);
}else{
bool free0=!busy&&!offer&&playing.empty(),last=loadGame(g.package,L"view")=="headset";
float half0=(inner-S(8))/2;
if(button("Flat monitor",{x,y},{half0,S(46)},last?0:1,free0))launch(g,false);
if(button("VR headset",{x+half0+S(8),y},{half0,S(46)},last?1:0,free0))launch(g,true);
text(small,{x,y+S(57)},g.lacksObb?white:musty,g.lacksObb?"Needs its .obb file. Drop it on ApkVR, or choose More and Add .obb file.":offer?"Needs the one-time setup below first":g.account?"Uses a Meta account. You play as a guest, and buying things in the game won't work.":"On your screen, or in a PC VR headset",inner);
if(g.account||g.lacksObb)y+=S(16);
}
y+=S(90);
if(picking){
fade=old*Motion::glide("picking",1,12);
text(strong,{x,y},white,"Folder");
y+=S(32);
float row=S(40);
std::vector<std::string> list{""};
list.insert(list.end(),shelves.begin(),shelves.end());
list.push_back("/");
int room=std::max(1,(int)((bottom-S(12)-y)/row));
auto& io=ImGui::GetIO();
if(io.MousePos.x>=p.x&&io.MouseWheel)skip-=io.MouseWheel>0?1:-1;
skip=std::clamp(skip,0,std::max(0,(int)list.size()-room));
bool found=std::find(shelves.begin(),shelves.end(),g.group)!=shelves.end();
for(int i=skip;i<(int)list.size()&&i<skip+room;i++){
auto& s=list[i];
bool on=s==(found?g.group:std::string()),over;
if(on){
Look l=clear(14);
l.edge=S(13);
l.bend=S(18);
l.blur=1.4f;
l.shadow=S(8);
l.tint={.30f,.303f,.32f,.30f};
slab({x-S(6),y},{x+inner+S(6),y+row-S(2)},l);
}
if(hit("into "+s,{x-S(6),y},{inner+S(12),row},over)){
picking=false;
if(s=="/"){
std::string made=newFolder();
putInFolder(g.package,made);
naming=typed=made;
fresh=true;
inside.clear();
selected="/"+made;
}else{
putInFolder(g.package,s);
jump=g.package;
}
reload=true;
}
text(body,{x+S(8),y+S(9)},blend(musty,white,Motion::glide("into "+s,on?1:over?.6f:0,14)),s.empty()?"No folder":s=="/"?"New folder":fit(body,s,inner-S(16)));
y+=row;
}
fade=old;
}else if(more&&!g.offered){
fade=old*Motion::glide("more",1,12);
text(strong,{x,y},white,"More");
static const char* says[]{"","Works on this PC","Had problems on this PC","Needs a real Quest"};
int kind=g.state=="works"?1:g.state=="trouble"?2:g.state=="quest"?3:0;
std::string note=says[kind];
if(usage.count(g.package))note+=(note.empty()?"Takes up ":". Takes up ")+size(usage[g.package]);
if(g.hours>=60)note+=(note.empty()?"Played ":". Played ")+(g.hours>=3600?std::to_string(g.hours/3600)+" h ":std::string())+std::to_string(g.hours/60%60)+" min";
text(small,{x,y+S(21)},musty,note.empty()?g.played?"Played on this PC":"Not played yet":note,inner);
weigh();
y+=S(52);
struct Line{const char *name,*hint;int act;};
static const Line lines[]{{"Copy report","What to send when a game doesn't work",0},{"Open log","Everything the game wrote last time",1},{"Add .obb file","For games that keep their data in a second file",6},{"Keys for this game","Change keyboard and gamepad buttons",2},{"How it runs","",7},{"Back up save","Puts your progress in one file",3},{"Restore save","A backup of yours or an automatic one",4},{"Pictures and clips","F8 and F9 make them while you play",5},{"Desktop shortcut","Starts this game from your desktop",8},{"Fix this game","Tries other settings until it runs",9}};
float row=std::clamp((bottom-S(8)-y)/(float)std::size(lines),S(27),S(44));
bool tight=row<S(41);
static const char* ways[]{"Fast. Changes by itself if the game won't start","Exact. Closest to a real Quest, a bit slower","Careful. Slowest, for games that crash"};
int way=std::clamp(atoi(loadGame(g.package,L"way").c_str()),0,2);
for(auto& r:lines){
bool over;
if(hit(r.name,{x-S(6),y},{inner+S(12),row},over,(r.act!=3&&r.act!=4&&r.act!=6&&r.act!=9)||(!mine&&!busy&&playing.empty()))){
switch(r.act){
case 0:copyText(describeGame(g));say("The report is copied. Paste it wherever you want to send it. Your Windows name is taken out.",false);break;
case 1:{
auto f=logFile(g.package);
std::error_code ec;
bool there=fs::exists(f,ec);
ShellExecuteW(window,L"open",there?L"notepad.exe":f.parent_path().c_str(),there?(L"\""+f.wstring()+L"\"").c_str():nullptr,nullptr,SW_SHOWNORMAL);
break;
}
case 6:saving=g.package;PostMessageW(window,WM_APP+9,0,0);break;
case 2:keysFor=g.package;page=controlsPage;break;
case 7:saveGame(g.package,L"way",std::to_string((std::clamp(atoi(loadGame(g.package,L"way").c_str()),0,2)+1)%3));break;
case 3:case 4:saving=g.package;PostMessageW(window,r.act==3?WM_APP+5:WM_APP+6,0,0);break;
case 8:{
bool ok=putOnDesktop(g);
say(ok?g.name+" is on your desktop.":"Windows would not make the shortcut.",!ok);
break;
}
case 9:more=false;launch(g,false,true);break;
case 5:{
PWSTR p=nullptr;
std::error_code ec;
for(auto& id:{FOLDERID_Videos,FOLDERID_Pictures})if(SUCCEEDED(SHGetKnownFolderPath(id,0,nullptr,&p))){
fs::path dir=fs::path(p)/L"ApkVR";
CoTaskMemFree(p);
if(id==FOLDERID_Pictures)fs::create_directories(dir,ec);
if(fs::exists(dir,ec))ShellExecuteW(window,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}
}
}
}
float warm=Motion::glide(std::string("more ")+r.name,over?1:0,14);
if(warm>.01f)ImGui::GetWindowDrawList()->AddRectFilled({x-S(6),y},{x+inner+S(6),y+row-S(3)},ink(white,.07f*warm),S(13));
if(tight){
text(body,{x+S(8),y+(row-S(3)-body->LegacySize)/2},white,r.name);
if(r.act==7){
static const char* brief[]{"Fast","Exact","Careful"};
ImVec2 z=measure(small,brief[way]);
text(small,{x+inner-z.x-S(8),y+(row-S(3)-small->LegacySize)/2},musty,brief[way]);
}
}else{
text(body,{x+S(8),y+S(4)},blend(white,white,1),r.name);
text(small,{x+S(8),y+S(23)},blend(silver,musty,warm),fit(small,r.act==7?ways[way]:r.hint,inner-S(16)));
}
y+=row;
}
fade=old;
}else if(!g.offered){
Motion::set("picking",0);
Motion::set("more",0);
fade=old*in;
text(strong,{x,y},white,"Movement");
std::string why=g.found.empty()?"":!g.reason.empty()?(g.reason=="name"?"Guessed from the game's name":"Found "+g.reason+" in the game"):"No movement code recognised, so this is a guess";
if(g.reason=="controls")why="Learned from the controls the game asks for";
text(small,{x,y+S(21)},musty,why,inner);
y+=S(21)+std::max(S(18),measure(small,why,inner).y)+S(8);
fade=old;
static const char* hints[]{"W A S D pushes the thumbstick","Hands pull you along the ground","Hold W to aim, let go to jump there","Arms pump while you hold W","W A S D walks your real body","Arms and stick together, for a game's own style"};
int chosen=(int)moveFrom(g.move.c_str());
float row=S(41),head=Motion::spring("move head",chosen*row,520,30),tail=Motion::spring("move tail",chosen*row,240,24);
Look l=clear(15);
l.edge=S(14);
l.bend=S(18);
l.blur=1.4f;
l.shadow=S(8);
l.tint={.30f,.303f,.32f,.30f};
slab({x-S(6),y+std::min(head,tail)},{x+inner+S(6),y+std::max(head,tail)+row},l);
for(int i=0;i<(int)Move::count;i++){
Move m=(Move)i;
bool on=i==chosen,over;
if(hit(moveKey(m),{x-S(6),y},{inner+S(12),row},over,!mine)){
g.move=moveKey(m);
saveGame(g.package,L"move",g.move);
}
float hot=Motion::glide(std::string("move ")+moveKey(m),on?1:over?.55f:0,14);
text(body,{x+S(8),y+S(4)},blend(musty,white,hot),moveLabel(m));
text(small,{x+S(8),y+S(23)},blend(silver,musty,hot),fit(small,hints[i],inner-S(16)));
if(g.found==moveKey(m)){
std::string t=g.reason.empty()?"guess":"detected";
ImVec2 z=measure(small,t);
text(small,{x+inner-z.x-S(8),y+S(5)},musty,t);
}
y+=row;
}
y+=S(12);
std::string own=loadGame(g.package,L"graphics"),learned=loadGame(g.package,L"level");
int all=setting(L"graphics",9);
bool picked=!own.empty(),known=picked||all<=lowest||!learned.empty();
text(strong,{x,y},white,"Graphics");
if((picked||!learned.empty())&&!mine){
ImVec2 z=measure(small,"Reset");
bool over;
if(hit("reset",{x+inner-z.x-S(6),y-S(2)},{z.x+S(12),z.y+S(8)},over)){saveGame(g.package,L"graphics","");saveGame(g.package,L"level","");saveGame(g.package,L"vrlevel","");}
text(small,{x+inner-z.x,y+S(2)},blend(musty,white,Motion::glide("reset",over?1:0)),"Reset");
}
std::string shown=known?describe(picked?atoi(own.c_str()):all<=lowest?all:atoi(learned.c_str())):"Set for this PC when you press Play";
if(!picked&&all>lowest&&known)shown="Auto. "+shown;
text(small,{x,y+S(21)},musty,shown,inner);
y+=S(21)+measure(small,shown,inner).y+S(8);
}else Motion::set("picking",0);
float half=(inner-S(10))/2,third=(inner-S(16))/3;
if(bottom<y+S(4))bottom=y+S(4);
if(removing==g.package){
fs::path root=cloudRoot();
if(!g.locked&&button((root.empty()?std::string("Delete, keep a copy online"):"Delete, keep it in "+cloudName(root)).c_str(),{x,bottom-S(46)},{inner,S(36)},0,!busy)){
removing.clear();
keeping=g.package;
PostMessageW(window,WM_APP+8,0,0);
}
if(button("Delete game",{x,bottom},{half,S(36)},2)){
removing.clear();
Game copy=g;
job([copy]{removeGame(copy);});
}
if(button("Keep",{x+half+S(10),bottom},{half,S(36)}))removing.clear();
}else{
if(button(picking?"Back":"Folder",{x,bottom},{third,S(36)})){picking=!picking;more=false;}
if(!g.offered&&button(more?"Less":"More",{x+third+S(8),bottom},{third,S(36)})){more=!more;picking=false;}
if(g.offered){
if(button(g.kept.empty()?"Hide":"Forget",{x+(third+S(8))*2,bottom},{third,S(36)},0,!busy)){
if(g.kept.empty())saveGame(g.package,L"hidden","1");
else{
say(g.name+" is off the list. Its copy stays at "+g.kept,false);
forgetKept(g.package);
}
reload=true;
}
}else if(button("Remove",{x+(third+S(8))*2,bottom},{third,S(36)},0,!mine&&!busy))removing=g.package;
}
}
struct Page{
ImVec2 o;
float scroll;
std::string key;
Page(const char* id,ImVec2 p,float w,float h,float content):key(id){
ImGui::SetCursorScreenPos(p);
ImGui::BeginChild(id,{w,h},0,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoInputs);
static std::map<std::string,float> goal;
float& g=goal[key];
if(fade>.6f&&!covered()&&!newsShowing())g-=ImGui::GetIO().MouseWheel*S(110);
g=std::clamp(g,0.0f,std::max(0.0f,content-h));
scroll=Motion::glide("scroll "+key,g,15);
o={p.x,p.y-scroll};
if(content>h+1){
float a=Motion::glide("bar "+key,std::fabs(g-scroll)>1?.6f:.18f,6),part=h/content,top=S(90),room=h-top-S(24);
ImGui::GetWindowDrawList()->AddRectFilled({p.x+w-S(8),p.y+top+room*scroll/content},{p.x+w-S(4),p.y+top+room*(scroll/content+part)},ink(white,a),S(2));
}
}
~Page(){ImGui::EndChild();}
};
static bool within(ImVec2 a,ImVec2 size){
ImVec2 q=ImGui::GetIO().MousePos;
return ImGui::IsMousePosValid()&&!newsShowing()&&!covered()&&q.x>=a.x&&q.y>=a.y&&q.x<a.x+size.x&&q.y<a.y+size.y;
}
static Game* find(const std::string& package){
for(auto& g:games)if(g.package==package)return &g;
return nullptr;
}
static bool placed(const Game& g){return std::find(shelves.begin(),shelves.end(),g.group)!=shelves.end();}
static std::vector<Game*> held(const std::string& folder){
std::vector<Game*> out;
for(auto& g:games)if(folder.empty()?!placed(g):g.group==folder)out.push_back(&g);
return out;
}
static void enter(const std::string& folder){
inside=folder;
removing.clear();
Motion::set("room",0);
Motion::set("scroll shelf",0);
}
static void leave(){
std::string was=inside;
enter("");
selected="/"+was;
}
static void finishName(){
if(naming=="@player"){setPlayerName(typed);return;}
std::string now=renameFolder(naming,typed);
if(inside==naming)inside=now;
if(selected=="/"+naming)selected="/"+now;
reload=true;
}
static void type(){
auto& io=ImGui::GetIO();
for(ImWchar c:io.InputQueueCharacters)if(c>=32&&c!=127&&c!='/'&&c!='\\'){
if(fresh)typed.clear();
fresh=false;
if(typed.size()<60)typed+=narrow(std::wstring(1,(wchar_t)c));
}
if(ImGui::IsKeyPressed(ImGuiKey_Backspace)){
if(fresh)typed.clear();
fresh=false;
while(!typed.empty()&&((unsigned char)typed.back()&0xc0)==0x80)typed.pop_back();
if(!typed.empty())typed.pop_back();
}
bool stop=ImGui::IsKeyPressed(ImGuiKey_Escape),done=ImGui::IsKeyPressed(ImGuiKey_Enter)||ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)||ImGui::IsMouseClicked(0);
if(!stop&&!done)return;
if(!stop)finishName();
naming.clear();
}
static void field(ImFont* f,ImVec2 p,float w){
Look l=clear(10);
l.edge=S(8);
l.bend=S(10);
l.shadow=0;
l.shine=.7f;
l.tint={.05f,.05f,.056f,.55f};
float h=measure(f,"Ag").y;
slab({p.x-S(8),p.y-S(5)},{p.x+w,p.y+h+S(5)},l);
std::string s=typed;
while(!s.empty()&&measure(f,s).x>w-S(14))s.erase(0,1);
auto* d=ImGui::GetWindowDrawList();
float n=measure(f,s).x;
if(fresh)d->AddRectFilled({p.x-S(2),p.y},{p.x+n+S(2),p.y+h},ink(silver,.55f),S(3));
text(f,p,white,s);
if(std::fmod(ImGui::GetTime(),1.0)<.55)d->AddRectFilled({p.x+n+S(1),p.y+S(1)},{p.x+n+S(2.5f),p.y+h-S(1)},ink(white));
Motion::moving=true;
}
static void folderTile(const std::string& name,ImVec2 p,float side,float warm){
Look l=clear(0);
l.radius=side*.25f;
l.edge=side*.17f;
l.bend=side*.24f;
l.blur=1.5f;
l.shadow=S(12);
l.tint={.30f,.303f,.32f,.20f+.14f*warm};
l.shine=1+.35f*warm;
slab(p,{p.x+side,p.y+side},l);
auto list=held(name);
float cell=side*.335f,gap=side*.09f,pad=(side-cell*2-gap)/2;
int n=(int)std::min<size_t>(4,list.size());
if(n==1)tile(*list[0],{p.x+side*.24f,p.y+side*.24f},side*.52f,.7f);
else for(int i=0;i<n;i++)tile(*list[i],{p.x+pad+(i%2)*(cell+gap),n<3?p.y+(side-cell)/2:p.y+pad+(i/2)*(cell+gap)},cell,.7f);
}
static bool matches(const Game& g){
auto low=[](std::string s){std::wstring w=wide(s);CharLowerBuffW(w.data(),(DWORD)w.size());return w;};
std::wstring name=low(g.name+" "+g.package+" "+g.group);
std::wistringstream words(low(query));
for(std::wstring q;words>>q;)if(name.find(q)==std::wstring::npos)return false;
return true;
}
static void seek(){
if(newsShowing())return;
auto& io=ImGui::GetIO();
std::string was=query;
if(!io.KeyCtrl&&!io.KeyAlt)for(ImWchar c:io.InputQueueCharacters)if((c>32&&c!=127)||(c==32&&!query.empty()))if(query.size()<40)query+=narrow(std::wstring(1,(wchar_t)c));
if(!query.empty()&&ImGui::IsKeyPressed(ImGuiKey_Backspace)){
while(!query.empty()&&((unsigned char)query.back()&0xc0)==0x80)query.pop_back();
if(!query.empty())query.pop_back();
if(query.empty())reload=true;
}
if(!query.empty()&&ImGui::IsKeyPressed(ImGuiKey_Escape)){query.clear();reload=true;}
if(query==was||query.empty())return;
removing.clear();
for(auto& g:games)if(matches(g)){selected=g.package;return;}
}
static void searchField(ImVec2 p,float w){
Look l=clear(20);
l.edge=S(14);
l.bend=S(20);
l.shadow=S(8);
l.tint={.05f,.05f,.056f,.46f};
slab(p,{p.x+w,p.y+S(40)},l);
auto* d=ImGui::GetWindowDrawList();
ImVec2 c{p.x+S(21),p.y+S(18)};
ImU32 ink0=ink(query.empty()?silver:white);
d->AddCircle(c,S(6),ink0,0,S(2));
d->AddLine({c.x+S(4.5f),c.y+S(4.5f)},{c.x+S(9.5f),c.y+S(9.5f)},ink0,S(2));
float y=p.y+(S(40)-measure(body,"Ag").y)/2,x=p.x+S(40);
if(query.empty()){text(body,{x,y},silver,"Type to search your games");return;}
std::string s=query;
while(!s.empty()&&measure(body,s).x>w-S(90))s.erase(0,1);
text(body,{x,y},white,s);
float n=measure(body,s).x;
if(std::fmod(ImGui::GetTime(),1.0)<.55)d->AddRectFilled({x+n+S(2),y+S(1)},{x+n+S(3.5f),y+S(19)},ink(white));
Motion::moving=true;
bool over;
if(hit("clear search",{p.x+w-S(38),p.y+S(2)},{S(36),S(36)},over)){query.clear();reload=true;}
ImU32 k=ink(blend(musty,white,Motion::glide("clear search",over?1:0)));
ImVec2 q{p.x+w-S(24),p.y+S(15)};
d->AddLine(q,{q.x+S(10),q.y+S(10)},k,S(1.8f));
d->AddLine({q.x+S(10),q.y},{q.x,q.y+S(10)},k,S(1.8f));
}
static void shelf(ImVec2 p,float w,float h,float top){
bool free1=naming.empty()&&dragging.empty()&&page==libraryPage&&playing.empty()&&!metaAsked;
bool hadQuery=!query.empty();
if(free1)seek();
bool searching=!query.empty(),bar=searching||(inside.empty()&&games.size()>8);
struct Item{std::string id;Game* game;};
std::vector<Item> items;
bool root=inside.empty()||searching;
if(searching){for(auto& g:games)if(matches(g))items.push_back({g.package,&g});}
else{
if(root)for(auto& s:shelves)items.push_back({"/"+s,nullptr});
for(auto* g:held(inside))items.push_back({g->package,g});
}
float side=S(148),gap=S(26),pad=S(34),head=bar?S(60):root?0:S(58),pitch=side+S(84),room=Motion::glide("room",1,9,1);
int columns=std::max(1,(int)((w-pad*2+gap)/(side+gap))),rows=((int)items.size()+columns-1)/columns;
Page view("shelf",p,w,h,top+head+rows*pitch+S(80));
auto& io=ImGui::GetIO();
int chosen=-1;
for(size_t i=0;i<items.size();i++)if(items[i].id==selected)chosen=(int)i;
if(naming.empty()&&dragging.empty()&&page==libraryPage&&playing.empty()&&!metaAsked){
int n=std::max(0,chosen),was=n;
if(ImGui::IsKeyPressed(ImGuiKey_RightArrow))n++;
if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow))n--;
if(ImGui::IsKeyPressed(ImGuiKey_DownArrow))n+=columns;
if(ImGui::IsKeyPressed(ImGuiKey_UpArrow))n-=columns;
if(n!=was&&n>=0&&n<(int)items.size()){chosen=n;selected=items[n].id;removing.clear();}
if(ImGui::IsKeyPressed(ImGuiKey_Enter,false)&&chosen>=0){
if(!items[chosen].game){
enter(items[chosen].id.substr(1));
auto list=held(inside);
selected=list.empty()?"":list[0]->package;
return;
}
if(!working&&!offer&&!items[chosen].game->offered)launch(*items[chosen].game);
}
if(!root&&!hadQuery&&(ImGui::IsKeyPressed(ImGuiKey_Escape)||ImGui::IsKeyPressed(ImGuiKey_Backspace))){leave();return;}
}
std::string target;
auto* d=ImGui::GetWindowDrawList();
if(!root){
float x=view.o.x+pad,y=view.o.y+top-S(4),r=S(19);
bool over,near=!dragging.empty()&&within({p.x,y-S(8)},{w,S(56)});
if(near)target="/";
if(hit("back",{x-S(4),y},{r*2,r*2},over)){leave();return;}
float warm=Motion::glide("back",over||near?1:0,14);
Look l=clear(19);
l.edge=S(11);
l.bend=S(18);
l.shadow=S(8);
l.tint={.22f,.222f,.235f,.30f+.25f*warm};
l.shine=1+.4f*warm;
slab({x-S(4),y},{x-S(4)+r*2,y+r*2},l);
ImVec2 c{x-S(4)+r-S(2),y+r};
ImVec2 v[]{{c.x+S(4),c.y-S(7)},{c.x-S(3),c.y},{c.x+S(4),c.y+S(7)}};
d->AddPolyline(v,3,ink(white),0,S(2.2f));
float tx=x+S(48),ty=y+(r*2-measure(title,"Ag").y)/2,wide=w-pad-S(48)-S(240);
if(naming==inside)field(title,{tx,ty},std::min(wide,S(320)));
else text(title,{tx,ty},white,near?"Move out of "+fit(title,inside,wide-S(160)):fit(title,inside,wide));
if(naming.empty()&&dragging.empty()){
float bx=p.x+w-S(14)-S(204);
if(button("Rename",{bx,y+S(1)},{S(98),S(36)})){naming=typed=inside;fresh=true;}
if(button("Ungroup",{bx+S(106),y+S(1)},{S(98),S(36)})){
deleteFolder(inside);
enter("");
selected.clear();
reload=true;
return;
}
}
}
if(bar)searchField({view.o.x+pad-S(4),view.o.y+top-S(4)},std::min(S(420),w-pad*2));
auto spot=[&](int i){return ImVec2(pad+(i%columns)*(side+gap),top+head+(i/columns)*pitch);};
if(chosen>=0){
ImVec2 at=spot(chosen);
float x=Motion::spring("ring x",at.x,460,30),y=Motion::spring("ring y",at.y,300,26),x2=Motion::spring("ring x2",at.x,230,23),thick=S(3);
ImVec2 a{view.o.x+std::min(x,x2),view.o.y+y+side+S(59)},b{view.o.x+std::max(x,x2)+S(30),view.o.y+y+side+S(59)+thick};
d->AddRectFilled(a,b,ink(white,.9f*room),thick/2);
}
if(items.empty())text(body,{view.o.x+pad,view.o.y+top+head+S(14)},musty,searching?"No game matches that.":"Nothing in here yet. Drag a game onto the folder, or add an APK while it is open.");
float old=fade;
for(size_t i=0;i<items.size();i++){
auto& it=items[i];
Game* g=it.game;
ImVec2 at=spot((int)i);
float x=view.o.x+at.x,y=view.o.y+at.y;
if(y>p.y+h||y+side+S(60)<p.y)continue;
bool over,mine=dragging==it.id,near=!dragging.empty()&&!mine&&root&&within({x,y},{side,side+S(48)});
if(near)target=it.id;
bool click=hit(it.id,{x,y},{side,side+S(48)},over)&&dragging.empty()&&naming.empty();
if(g&&pressed=="page "+it.id&&dragging.empty()&&playing.empty()&&ImGui::IsMouseDragging(0,S(9)))dragging=it.id;
if(click){
removing.clear();
if(!g){
enter(it.id.substr(1));
auto list=held(inside);
selected=list.empty()?"":list[0]->package;
fade=old;
return;
}
selected=it.id;
}
if(g&&over&&ImGui::IsMouseDoubleClicked(0)&&playing.empty()&&!working&&!offer&&!g->offered)launch(*g);
bool on=(int)i==chosen,down=over&&ImGui::IsMouseDown(0);
float grow=Motion::spring("tile "+it.id,down?-.025f*side:near?.07f*side:on||over?.035f*side:0,380,20),hot=Motion::glide("name "+it.id,on||over||near?1:0),small1=side*(.72f+.28f*room);
float cx=x+side/2+(1-room)*(root?0:(p.x+pad+side/2-x-side/2)*.5f),cy=y+side/2+(1-room)*(root?0:(view.o.y+top+side/2-y-side/2)*.5f),half=small1/2+grow;
fade=old*room*(mine?.25f:g&&g->offered?.62f:1);
if(g)tile(*g,{cx-half,cy-half},half*2,.8f+.5f*hot);
else folderTile(it.id.substr(1),{cx-half,cy-half},half*2,near?1.6f:hot);
fade=old*room;
if(g&&g->account)badge({x+S(7),y+side-S(31)},"No purchases");
if(g&&!g->state.empty()&&!g->offered)badge({x+S(7),y+S(7)},g->state=="works"?"Works":g->state=="quest"?"Needs a real Quest":"Has problems");
ImVec2 name{x,y+side+S(16)};
if(!g&&naming==it.id.substr(1))field(strong,name,side);
else text(strong,name,blend(musty,white,.45f+.55f*hot),fit(strong,g?g->name:it.id.substr(1),side));
if(!g){
size_t n=held(it.id.substr(1)).size();
text(small,{x,y+side+S(36)},silver,near?"Move here":n==1?"1 game":std::to_string(n)+" games");
}else{
bool opening=playing==g->package&&!started;
if(opening)drops({x+S(6),y+side+S(44)},S(5),musty);
text(small,{x+(opening?S(18):0),y+side+S(36)},playing==g->package?white:silver,near?"Make a folder":playing==g->package?started?"Playing":"Opening":g->offered?g->kept.empty()?"Not downloaded":"Stored online":moveLabel(moveFrom(g->move.c_str())));
}
}
fade=old;
if(!dragging.empty()&&!ImGui::IsMouseDown(0)){
std::string from=dragging;
dragging.clear();
if(!target.empty()&&find(from)){
if(target=="/")putInFolder(from,"");
else if(target[0]=='/')putInFolder(from,target.substr(1));
else{
std::string made=newFolder();
putInFolder(target,made);
putInFolder(from,made);
naming=typed=made;
fresh=true;
}
if(selected==from&&root)selected="/"+(target[0]=='/'?target.substr(1):naming);
reload=true;
}
}
}
static bool empty(ImVec2 p,float w,float h,float top){
Page view("empty",p,w,h,0);
ImVec2 a{p.x+S(24),p.y+top-S(8)},b{p.x+w-S(24),p.y+h-S(24)};
bool over;
bool pressed=hit("drop",a,{b.x-a.x,b.y-a.y},over,!working);
float warm=Motion::glide("empty",over?1:0,9),lift=Motion::spring("empty lift",over?S(6):0,170,14);
Look l=clear(34);
l.edge=S(30);
l.bend=S(48);
l.tint={.14f,.142f,.153f,.36f-.12f*warm};
l.shine=1+.4f*warm;
slab(a,b,l);
std::string t="Drop a Quest .apk here",s="or click to choose. If the game has an .obb too, drop both together or one after the other.";
ImVec2 m=measure(title,t),n=measure(body,s);
float y=(a.y+b.y)/2;
drawLogo(ImGui::GetWindowDrawList(),{(a.x+b.x)/2-S(42),y-S(104)-lift},S(84),ink(blend(musty,white,warm)));
text(title,{(a.x+b.x-m.x)/2,y-S(4)},white,t);
text(body,{(a.x+b.x-n.x)/2,y+S(36)},musty,s);
return pressed;
}
static Game* find(const std::string& package);
struct Action{const char* fixed;int key,pad;const char *padName,*does;};
static const Action actions[]{
{nullptr,'W',-1,"Left stick","Forward"},{nullptr,'S',-1,"","Back"},{nullptr,'A',-1,"","Left"},{nullptr,'D',-1,"","Right"},
{"Mouse",0,-1,"Right stick","Look around and aim both hands"},
{"Left click",0,-1,"RT","Right arm reaches to where you look and pulls the trigger"},
{"Right click",0,-1,"LT","Left arm reaches to where you look and pulls the trigger"},
{nullptr,'E',9,"","Right arm reaches out, grabs and comes back"},{nullptr,'Q',8,"","Left arm reaches out, grabs and comes back"},
{nullptr,VK_SPACE,12,"","Jump. In arm movement, hold it with forward to climb a wall"},{nullptr,VK_SHIFT,6,"","Sprint"},{nullptr,VK_CONTROL,-1,"","Walk slowly"},
{nullptr,'B',-1,"","Keep walking by itself"},{nullptr,'T',-1,"","Turn around"},{nullptr,'C',-1,"","Crouch"},
{nullptr,'V',-1,"","A button"},{nullptr,'F',13,"","B button"},{nullptr,'Z',14,"","X button"},{nullptr,'X',15,"","Y button"},{nullptr,VK_TAB,4,"","Menu button"},
{nullptr,'G',-1,"","Press the left thumbstick"},{nullptr,'H',7,"","Press the right thumbstick"},
{nullptr,VK_LEFT,2,"","Right thumbstick left, usually snap turn"},{nullptr,VK_RIGHT,3,"","Right thumbstick right"},{nullptr,VK_UP,0,"","Right thumbstick up"},{nullptr,VK_DOWN,1,"","Right thumbstick down"},
{nullptr,'1',-1,"","Hold to move only the left hand with the mouse"},{nullptr,'2',-1,"","Hold to move only the right hand with the mouse"},
{"Mouse wheel",0,-1,"","Push your hands out or pull them in"},
{nullptr,VK_MENU,-1,"","Hold to step around without the game's movement"},{nullptr,'R',-1,"","Reset hands and view"},{nullptr,'M',-1,"","Change movement type while playing"},
{nullptr,'N',-1,"","Mute or unmute the microphone"},{nullptr,VK_F7,-1,"","Save an instant replay"},{nullptr,VK_F8,-1,"","Save a picture"},{nullptr,VK_F9,-1,"","Start or stop recording a clip"},
{nullptr,VK_F5,-1,"","Lower the graphics"},{nullptr,VK_F6,-1,"","Raise the graphics"},{nullptr,VK_F11,-1,"","Fullscreen"},
{"Esc",0,-1,"","Free the mouse. Click the game to go back in"}};
static std::string keyName(int k){
switch(k){
case VK_SPACE:return "Space";
case VK_TAB:return "Tab";
case VK_SHIFT:return "Shift";
case VK_CONTROL:return "Ctrl";
case VK_MENU:return "Alt";
case VK_LEFT:return "Left arrow";
case VK_RIGHT:return "Right arrow";
case VK_UP:return "Up arrow";
case VK_DOWN:return "Down arrow";
case VK_MBUTTON:return "Middle click";
case VK_XBUTTON1:return "Mouse back";
case VK_XBUTTON2:return "Mouse forward";
}
UINT code=MapVirtualKeyW(k,MAPVK_VK_TO_VSC);
wchar_t b[64]{};
bool far0=k==VK_INSERT||k==VK_DELETE||k==VK_HOME||k==VK_END||k==VK_PRIOR||k==VK_NEXT;
if(code&&GetKeyNameTextW((LONG)(code<<16|(far0?1<<24:0)),b,64))return narrow(b);
return "Key "+std::to_string(k);
}
static const char* padName(int i){
static const char* n[]{"D-pad up","D-pad down","D-pad left","D-pad right","Start","Back","Left stick click","Right stick click","LB","RB","Guide","","A","B","X","Y"};
return n[i&15];
}
static void finishKeys(){
saveKeys(keysOf);
waitKey=0;
waitPad=-1;
}
static bool takeKey(int k){
if(!waitKey&&waitPad<0)return false;
if(k==VK_ESCAPE||!waitKey){waitKey=0;waitPad=-1;return true;}
bindKey(waitKey,k);
finishKeys();
return true;
}
static void chip(const std::string& id,const std::string& s,ImVec2 p,float w,bool waiting,bool changed,const std::function<void()>& act){
bool over;
if(hit(id,p,{w,S(27)},over))act();
float warm=Motion::glide(id,waiting?1:over?.7f:0,14);
ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+w,p.y+S(27)},ink(white,.05f+.10f*warm),S(9));
if(waiting){ImGui::GetWindowDrawList()->AddRect(p,{p.x+w,p.y+S(27)},ink(white,.8f),S(9),0,S(1.5f));}
text(strong,{p.x+S(10),p.y+S(3)},waiting||changed?white:blend(musty,white,.35f+.65f*warm),fit(strong,waiting?"Press one":s,w-S(16)));
}
static void keysPage(ImVec2 p,float w,float h,float top){
float step=S(34),tall=S(132)+step*std::size(actions);
Page view("controls",p,w,h,top+tall+S(24));
float x=view.o.x+S(24),y=view.o.y+top-S(6),e=view.o.x+w-S(24);
slab({x,y},{e,y+tall},clear(28));
behindHere();
Game* g=keysFor.empty()?nullptr:find(keysFor);
std::string want=g?g->package:"_all";
if(want!=keysOf){keysOf=want;loadKeys(want);waitKey=0;waitPad=-1;}
auto* d=ImGui::GetWindowDrawList();
x+=S(26);
float right=e-S(26);
text(strong,{x,y+S(18)},white,g?fit(strong,"Keys in "+g->name,S(520)):"Keys in every game");
text(small,{x,y+S(39)},musty,g?"Only this game uses these. Everything you don't change here follows the keys for every game.":"Click a key or gamepad button to change it. To change keys for one game, open it in the library and choose More.");
if(button("Reset keys",{right-S(118),y+S(18)},{S(118),S(36)})){saveGame(keysOf,L"keys","");loadKeys(keysOf);waitKey=0;waitPad=-1;}
if(g&&button("Every game",{right-S(246),y+S(18)},{S(120),S(36)}))keysFor.clear();
y+=S(76);
text(small,{x,y},musty,"Keyboard");
text(small,{x+S(190),y},musty,"Gamepad");
text(small,{x+S(380),y},musty,"In the game");
y+=S(28);
if(waitKey)for(int i=2;i<5;i++)if(ImGui::IsMouseClicked(i)){takeKey(i==2?VK_MBUTTON:i==3?VK_XBUTTON1:VK_XBUTTON2);break;}
if(waitPad>=0){
Motion::moving=true;
if(int b=pressedPad();b>=0){bindPad(waitPad,b);finishKeys();}
}
for(auto& r:actions){
d->AddLine({x,y-S(3)},{right,y-S(3)},ink(white,.07f));
if(r.fixed)text(strong,{x+S(10),y+S(3)},musty,r.fixed);
else chip("key "+std::to_string(r.key),keyName(controls.keys[r.key]),{x,y},S(164),waitKey==r.key,controls.keys[r.key]!=r.key,[&]{waitKey=r.key;waitPad=-1;});
if(r.pad<0)text(body,{x+S(200),y+S(3)},musty,r.padName);
else{
int b=0;
while(b<15&&controls.pads[r.pad]!=(1<<b))b++;
chip("pad "+std::to_string(r.pad),padName(b),{x+S(190),y},S(164),waitPad==r.pad,b!=r.pad,[&]{waitPad=r.pad;waitKey=0;});
}
text(body,{x+S(380),y+S(3)},musty,r.does);
y+=step;
}
}
static bool choice(const char* id,const char* name,const char* hint,ImVec2 p,float w,const wchar_t* key,int fallback,std::vector<std::pair<const char*,int>> options){
text(strong,p,white,name);
text(small,{p.x,p.y+S(21)},musty,hint,S(330));
int now=setting(key,fallback),chosen=-1;
float bw=std::min(S(92),(w-S(360))/options.size()),x=p.x+w-bw*options.size(),tall=S(38);
for(size_t i=0;i<options.size();i++)if(now==options[i].second)chosen=(int)i;
Look l=clear(19);
l.edge=S(10);
l.bend=S(12);
l.shadow=0;
l.shine=.6f;
l.tint={.05f,.05f,.056f,.46f};
slab({x,p.y},{x+bw*options.size(),p.y+tall},l);
bool changed=false;
if(chosen>=0){
float a=Motion::spring(std::string("pick a ")+id,chosen*bw,540,32),b=Motion::spring(std::string("pick b ")+id,chosen*bw,250,25),m=S(3);
l=clear(16);
l.edge=S(11);
l.bend=S(14);
l.shadow=S(6);
l.tint={.914f,.91f,.886f,.90f};
slab({x+std::min(a,b)+m,p.y+m},{x+std::max(a,b)+bw-m,p.y+tall-m},l);
}
for(size_t i=0;i<options.size();i++){
bool over,on=(int)i==chosen;
ImVec2 q{x+i*bw,p.y};
if(hit((std::string(id)+options[i].first).c_str(),q,{bw,tall},over)&&!on){saveSetting(key,options[i].second);changed=true;}
float hot=Motion::glide(std::string("pick ")+id+options[i].first,on?1:0,20),warm=Motion::glide(std::string("near ")+id+options[i].first,over?1:0);
ImVec2 t=measure(body,options[i].first);
text(body,{q.x+(bw-t.x)/2,q.y+(tall-t.y)/2},blend(blend(musty,white,warm),black,hot),options[i].first);
}
return changed;
}
static float rule(float x,float y,float w,const std::string& s){
text(body,{x,y},musty,s,w);
return y+measure(body,s,w).y+S(10);
}
static void direct(ImVec2 p,float w,float h,float top){
Headset hs=headset();
std::stable_partition(hs.games.begin(),hs.games.end(),[](auto& g){return g.state!=Grab::paid&&g.state!=Grab::flat;});
float row=S(66),head=S(166);
int shown=(int)hs.games.size();
bool rows=hs.link==Link::ready&&shown;
static char code[8],address[32];
int way=std::clamp(setting(L"directway",0),0,3);
Page view("direct",p,w,h,top+head+(rows?S(14)+S(30)+row*shown:S(480))+S(90));
float x=view.o.x+S(24),y=view.o.y+top-S(6),e=view.o.x+w-S(24),in=e-x-S(52);
slab({x,y},{e,y+head},clear(28));
float list=y+head+S(14),tall=rows?S(30)+row*shown:S(466);
if(hs.link!=Link::reading)slab({x,list},{e,list+tall},clear(28));
behindHere();
x+=S(26);
std::string big,little,label;
int act=0;
auto count=[&](Grab s){return std::count_if(hs.games.begin(),hs.games.end(),[&](auto& g){return g.state==s;});};
switch(hs.link){
case Link::none:big="Connect your headset";little="Pick a way below that fits your cable. ApkVR does the rest.";break;
case Link::tool:big=hs.trouble.empty()?"DirectLoad needs one small download":"Headset found";little="Google's USB tool, 8 MB. ApkVR uses it to talk to the headset.";label="Download";act=1;break;
case Link::off:big="Headset found, but it is closed off";little="Turn on developer mode, then plug it in again. The steps are below.";break;
case Link::driver:big="Windows is missing the headset's driver";little="Unzip Meta's ADB driver, right-click android_winusb.inf and choose Install. Then plug the headset in again.";label="Get driver";act=2;break;
case Link::locked:big="Put the headset on";little="Choose Always allow from this computer in the question it shows.";break;
case Link::joining:big="Connecting to the headset";little="This takes a few seconds.";break;
case Link::reading:big=hs.name;little="Looking for games";break;
case Link::ready:{
big=hs.name;
size_t left=count(Grab::waiting)+count(Grab::busy),have=count(Grab::added);
little=!shown?"No games are installed on it.":left?std::to_string(left)+(left==1?" game":" games")+(setting(L"direct",1)?" to copy. You can keep using ApkVR.":" can be copied."):std::to_string(have)+(have==1?" game is":" games are")+" in your library, under "+directLabel+".";
if(hs.serial.find(':')==std::string::npos&&hs.serial.find("_adb-tls")==std::string::npos){label="Go wireless";act=4;}
break;
}
}
bool turning=hs.link==Link::joining||hs.link==Link::reading;
if(turning)drops({x+S(9),y+S(37)},S(8),white);
float room=in-(act?S(170):0);
text(title,{x+(turning?S(34):0),y+S(20)},white,fit(title,big,room-S(34)));
text(body,{x,y+S(56)},musty,fit(body,little,room));
if(act&&button((label+"##direct").c_str(),{x+in-S(150),y+S(28)},{S(150),S(42)},1,act!=1||!working)){
if(act==1)job([]{getUsbTool(tell);headsetEvent();});
else if(act==2)ShellExecuteW(window,L"open",L"https://developers.meta.com/horizon/downloads/package/oculus-adb-drivers/",nullptr,nullptr,SW_SHOWNORMAL);
else job([]{
std::string trouble=headsetGoWireless();
say(trouble.empty()?"Wireless now. You can unplug the cable.":trouble,!trouble.empty());
});
}
if(act==1){
ImVec2 z=measure(small,"Terms");
bool over;
if(hit("tool terms",{x+in-S(150)-z.x-S(24),y+S(34)},{z.x+S(16),S(30)},over))ShellExecuteW(window,L"open",L"https://developer.android.com/studio/terms",nullptr,nullptr,SW_SHOWNORMAL);
text(small,{x+in-S(150)-z.x-S(16),y+S(41)},blend(musty,white,Motion::glide("tool terms",over?1:0)),"Terms");
}
auto* d=ImGui::GetWindowDrawList();
d->AddLine({x,y+S(92)},{x+in,y+S(92)},ink(white,.07f));
if(choice("direct","Copy games by itself","As soon as the headset is plugged in",{x,y+S(108)},in,L"direct",1,{{"Off",0},{"On",1}}))headsetEvent();
if(hs.link==Link::reading)return;
if(!rows){
float at=list+S(20);
if(choice("directway","Get games over","Pick the way that fits your cable",{x,at},in,L"directway",0,{{"Cable",0},{"Code",1},{"Address",2},{"Browser",3}}))headsetEvent();
at+=S(60);
bool tool=usbToolReady();
float foot=list+tall-S(58),vx=x;
auto video=[&](const char* name,const wchar_t* url){
float width=measure(strong,std::string(name).substr(0,std::string(name).find("##"))).x+S(36);
if(button(name,{vx,foot},{width,S(38)}))ShellExecuteW(window,L"open",url,nullptr,nullptr,SW_SHOWNORMAL);
vx+=width+S(10);
};
auto entry=[&](const char* id,const char* hint,char* into,size_t room,ImGuiInputTextFlags flags){
ImGui::PushFont(strong,strong->LegacySize);
ImGui::PushStyleVar(ImGuiStyleVar_Alpha,fade);
ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,S(19));
ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(16),(S(38)-strong->LegacySize)/2});
ImGui::PushStyleColor(ImGuiCol_FrameBg,raised);
ImGui::PushStyleColor(ImGuiCol_Text,white);
ImGui::SetCursorScreenPos({x,at});
ImGui::SetNextItemWidth(S(220));
bool enter=ImGui::InputTextWithHint(id,hint,into,room,flags|ImGuiInputTextFlags_EnterReturnsTrue);
ImGui::PopStyleColor(2);
ImGui::PopStyleVar(3);
ImGui::PopFont();
return enter;
};
auto go=[&](const char* name,bool full,bool enter){
bool pressed_=button(tool?name:"Download tool##direct way",{x+S(232),at},{S(tool?120:170),S(38)},1,!working&&(full||!tool));
if(!tool&&pressed_&&!working){job([]{getUsbTool(tell);headsetEvent();});return false;}
return tool&&full&&!working&&(pressed_||enter);
};
if(way==0){
at=rule(x,at,in,"1.  Turn on developer mode. In the Meta Horizon app on your phone, open your headset's settings and look for Developer mode. Meta asks you to verify your account first.");
at=rule(x,at,in,"2.  Connect the headset to this PC with a cable that carries data and put it on. Choose Always allow from this computer.");
at=rule(x,at,in,"3.  ApkVR copies its games into the folder "+directLabel+". Paid games this headset bought come over too and only run while it is connected.");
video("Watch: developer mode",L"https://www.youtube.com/watch?v=GNeMzIY7Qgc");
video("Watch: USB debugging",L"https://www.youtube.com/watch?v=6K9Ibip2DcU");
}else if(way==1){
at=rule(x,at,in,"1.  No cable needed. Turn on developer mode in the Meta Horizon phone app, with the headset and this PC on the same Wi-Fi.");
at=rule(x,at,in,"2.  In the headset, open Android's developer settings, turn on Wireless debugging and choose Pair device with pairing code. The headset's own Settings does not list this page, and some headset software hides it.");
at=rule(x,at,in,"3.  Type the 6 digits while the headset still shows them. Paid games stop if the headset falls asleep.");
at+=S(4);
bool enter=entry("##pairing code","6-digit code",code,7,ImGuiInputTextFlags_CharsDecimal);
if(go("Pair##wifi",strlen(code)==6,enter)){
std::string typed=code;
code[0]=0;
job([typed]{
std::string trouble=headsetPair(typed);
say(trouble.empty()?"Paired with your Quest over Wi-Fi.":trouble,!trouble.empty());
});
}
video("Watch: the pairing screen",L"https://www.youtube.com/watch?v=dih-l9zFbOs");
}else if(way==2){
at=rule(x,at,in,"1.  For a headset that already has wireless ADB on, from SideQuest or an earlier cable. Both on the same Wi-Fi.");
at=rule(x,at,in,"2.  Type the headset's address, then choose Always allow in the headset if it asks.");
at=rule(x,at,in,"3.  Free games only this way. Paid games need the cable or a pairing code.");
at+=S(4);
bool enter=entry("##headset address","192.168.1.20:5555",address,sizeof(address),ImGuiInputTextFlags_None);
if(go("Connect##wifi",address[0]!=0,enter)){
std::string typed=address;
job([typed]{
std::string trouble=headsetConnect(typed);
say(trouble.empty()?"Connected over Wi-Fi.":trouble,!trouble.empty());
});
}
video("Watch: finding the address",L"https://www.youtube.com/watch?v=5caD2TdLyzM");
}else{
Sending s=sending();
at=rule(x,at,in,"Send .apk and .obb files you already have on the headset or a phone. No developer mode and no data cable. Games installed from the Meta Store are not files you can pick.");
at=rule(x,at,in,"1.  Join the same Wi-Fi as this PC and open the browser on the headset or phone.");
at=rule(x,at,in,"2.  Go to this address. If Windows asks, allow ApkVR on private networks.");
text(title,{x,at},white,!s.on?"Not running":s.address.empty()?"This PC is not on a network":s.address);
at+=S(40);
at=rule(x,at,in,"3.  Type this code, choose your files and press Send.");
text(title,{x,at},white,s.on?s.code:"----");
at+=S(42);
if(!s.status.empty())text(small,{x,at},silver,s.status,in);
}
return;
}
y=list+S(15);
for(int i=0;i<shown;i++,y+=row){
if(y>p.y+h||y+row<p.y)continue;
auto& g=hs.games[i];
Game* mine=g.state==Grab::added||g.update?find(g.package):nullptr;
Game blank;
blank.package="headset "+g.package;
blank.name=g.name;
if(i)d->AddLine({x,y},{x+in,y},ink(white,.06f));
float old=fade,side=S(44);
bool can=g.state!=Grab::paid&&g.state!=Grab::flat;
if(!can)fade*=.6f;
tile(mine?*mine:blank,{x,y+S(11)},side);
std::string note=size(g.bytes);
const char* call=nullptr;
switch(g.state){
case Grab::waiting:note+=g.update?", update waiting":setting(L"direct",1)?", waiting":"";if(!setting(L"direct",1))call=g.update?"Update":"Copy";break;
case Grab::busy:note=g.done>=g.bytes?g.note:g.note+", "+size(g.done)+" of "+size(g.bytes);break;
case Grab::added:note+=g.note.empty()?", in your library":", in your library, "+g.note;break;
case Grab::removed:note+=", you removed it from the library";call="Copy";break;
case Grab::flat:note+=", not a VR app";call="Copy";break;
case Grab::paid:note="Costs "+g.note+(hs.serial.find(':')==std::string::npos?" and this headset did not buy it, so it stays":". Paid games need the cable or a pairing code");break;
case Grab::unpriced:note="Its price can't be checked right now. Is this PC online?";break;
case Grab::full:note="Needs "+size(g.bytes*3/2+(2LL<<30))+" of free space on the drive of the games folder";call="Try again";break;
case Grab::failed:note=g.note;call="Try again";break;
}
float gap=S(60),wide_=in-gap-(call?S(128):mine?S((g.progress?388:258)+(headsetHasSend(g.package)?130:0)):S(8));
text(strong,{x+gap,y+S(13)},white,fit(strong,g.name,wide_));
text(small,{x+gap,y+S(35)},musty,fit(small,note,wide_));
fade=old;
std::string id="##"+g.package;
if(g.state==Grab::busy){
float a=x+in-S(200),b=x+in,v=Motion::glide("copy "+g.package,g.bytes?(float)((double)g.done/g.bytes):0,9),m=y+row/2;
d->AddRectFilled({a,m-S(3)},{b,m+S(3)},ink(white,.12f),S(3));
d->AddRectFilled({a,m-S(3)},{a+std::max(S(6),(b-a)*v),m+S(3)},ink(white),S(3));
}else if(call){
if(button((call+id).c_str(),{x+in-S(116),y+S(14)},{S(116),S(38)}))askGrab(g.package);
}else if(mine){
if(button(("Save APK"+id).c_str(),{x+in-S(116),y+S(14)},{S(116),S(38)},0,!working)){saving=g.package;PostMessageW(window,WM_APP+4,0,0);}
if(g.progress&&!g.update&&button(("Get progress"+id).c_str(),{x+in-S(116)-S(94)-S(130),y+S(14)},{S(120),S(38)},0,!working&&playing.empty()))askProgress(g.package);
if(headsetHasSend(g.package)){
static std::string sure;
if(button(((sure==g.package?"Replace it?":"Send progress")+id).c_str(),{x+in-S(116)-S(94)-S(g.progress?260:130),y+S(14)},{S(120),S(38)},sure==g.package?2:0,!working&&playing.empty())){
if(sure==g.package){askSend(g.package);sure.clear();}
else sure=g.package;
}
}
if(button(("Show"+id).c_str(),{x+in-S(116)-S(94),y+S(14)},{S(84),S(38)})){page=libraryPage;jump=g.package;reload=true;}
}
}
}
struct Row{const char *name,*hint;const wchar_t* key;int fallback;std::vector<std::pair<const char*,int>> options;};
struct Group{const char* name;std::vector<Row> rows;};
static const std::vector<Group>& groups(){
static const std::vector<std::pair<const char*,int>> toggle{{"Off",0},{"On",1}};
static const std::vector<Group> all{
{"Picture",{
{"Graphics","Auto lowers textures, resolution and effects until a game runs well on this PC",L"graphics",9,{{"Auto",9},{"Original",0},{"Medium",2},{"Low",4},{"Minimum",6}}},
{"Resolution","Height of the game window and of the picture the game draws",L"resolution",900,{{"720",720},{"900",900},{"1080",1080},{"1440",1440}}},
{"Render scale","Lower is faster, higher is sharper",L"scale",100,{{"60%",60},{"80%",80},{"100%",100},{"130%",130}}},
{"Frame rate","72 is easiest to hold",L"refresh",90,{{"60",60},{"72",72},{"90",90},{"120",120}}},
{"Field of view","Side to side, in degrees",L"fov",100,{{"80",80},{"90",90},{"100",100},{"110",110},{"120",120}}},
{"Picture transfer","Compatible is slower. Use it if a game runs but stays black",L"compatible",0,{{"Fast",0},{"Compatible",1}}}}},
{"Game window",{
{"Start in fullscreen","F11 switches while you play",L"full",0,toggle},
{"Sync to monitor","Stops tearing, adds a little delay",L"vsync",0,toggle},
{"Speed and memory counter","Small numbers in the top left corner of the game",L"counter",0,toggle},
{"Instant replay","F7 saves the last half minute. Costs some speed while on",L"replay",0,toggle},
{"Hide ApkVR while playing","It comes back when you close the game",L"hide",0,toggle}}},
{"Microphone",{
{"Microphone","For games with voice chat or voice controls. N mutes it while you play",L"mic",1,toggle},
{"Which microphone","Click to switch to the next one",L"device",0,{}},
{"Microphone volume","How loud the game hears you",L"micvolume",100,{{"50%",50},{"100%",100},{"150%",150},{"200%",200},{"300%",300}}},
{"Cut background noise","Stays silent until you speak",L"micgate",0,{{"Off",0},{"Light",6},{"Strong",18}}}}},
{"Mouse, keyboard and gamepad",{
{"Mouse speed","How far the view turns when you move the mouse",L"sensitivity",100,{{"50%",50},{"75%",75},{"100%",100},{"150%",150},{"200%",200}}},
{"Gamepad look speed","How fast the right stick turns the view",L"pad",100,{{"50%",50},{"75%",75},{"100%",100},{"150%",150},{"200%",200}}},
{"Flip up and down","Moving up looks down",L"flip",0,toggle},
{"Swap mouse buttons","Left click pulls the left trigger",L"swap",0,toggle},
{"Arms reach when you click","Clicks and grabs move your arm to where you look",L"clickreach",1,toggle},
{"Sprint key","Shift",L"sprint",0,{{"Hold",0},{"Toggle",1}}},
{"Crouch key","C",L"crouch",0,{{"Hold",0},{"Toggle",1}}},
{"Gamepad vibration","When the game shakes a controller",L"vibration",100,{{"Off",0},{"Weak",45},{"Full",100}}}}},
{"Body",{
{"Arm reach","For arm movement. Go longer if your hands miss the floor",L"reach",95,{{"Short",80},{"Normal",95},{"Long",115},{"Longest",135}}},
{"Height","How far your eyes are above the floor",L"height",160,{{"1.4 m",140},{"1.6 m",160},{"1.75 m",175},{"1.9 m",190}}}}},
{"ApkVR",{
{"Glass effects","Light is easier on slow graphics cards",L"glass",0,{{"Auto",0},{"Full",1},{"Light",2}}},
{"Animations","Reduced keeps movement on screen short",L"animations",0,{{"Full",0},{"Reduced",1}}},
{"Moving background","The slow drift behind the glass",L"drift",1,toggle},
{"Save disk space","Windows compresses ApkVR's copies of games. Your own APK files are never changed",L"shrink",1,toggle}}}};
return all;
}
static bool windowsStill;
static void look(){
static bool forced=GetEnvironmentVariableW(L"APKVR_GLASS",nullptr,0)>0;
int glass=setting(L"glass",0);
if(glass)slowCard=false;
Motion::plain=glass==2||(!glass&&slowCard&&!forced);
Motion::still=windowsStill||setting(L"animations",0)==1;
}
static void pickMic(ImVec2 p,float w){
static std::vector<MicDevice> list;
static ULONGLONG seen;
if(!seen||GetTickCount64()-seen>5000){
seen=GetTickCount64();
std::thread([]{
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
{
auto now=microphones();
std::lock_guard<std::recursive_mutex> g(lock);
list=std::move(now);
}
wake();
CoUninitialize();
}).detach();
}
text(strong,p,white,"Which microphone");
text(small,{p.x,p.y+S(21)},musty,list.empty()?"No microphone is connected":"Click to switch to the next one");
std::string id=loadGame("_all",L"mic"),name="Windows default";
int at=-1;
for(size_t i=0;i<list.size();i++)if(narrow(list[i].id)==id){at=(int)i;name=list[i].name;}
if(button((fit(strong,name,S(290))+"##mic").c_str(),{p.x+w-S(330),p.y},{S(330),S(38)},0,!list.empty())){
at++;
saveGame("_all",L"mic",at<(int)list.size()?narrow(list[at].id):"");
}
}
static void settings(ImVec2 p,float w,float h,float top){
weigh();
std::vector<std::pair<long long,std::string>> heavy;
long long sum=0;
for(auto& [id,n]:usage){
sum+=n;
Game* g=find(id);
if(n>0&&(g||id=="/engine"))heavy.push_back({n,g?g->name:"Engine and Android files"});
}
std::sort(heavy.rbegin(),heavy.rend());
float line0=S(26),store=S(92)+line0*std::max<size_t>(1,heavy.size());
float step=S(66),tall=S(190)+store+S(14);
for(auto& g:groups())tall+=S(76)+step*g.rows.size();
Page view("settings",p,w,h,top+tall);
float x=view.o.x+S(24),y=view.o.y+top-S(6),e=view.o.x+w-S(24),in=e-x-S(52);
for(auto& g:groups()){
float high=S(62)+step*g.rows.size();
if(y<p.y+h&&y+high>p.y)slab({x,y},{e,y+high},clear(28));
y+=high+S(14);
}
slab({x,y},{e,y+store},clear(28));
behindHere();
y=view.o.y+top-S(6);
x+=S(26);
for(auto& g:groups()){
text(strong,{x,y+S(18)},musty,g.name);
y+=S(54);
for(auto& r:g.rows){
if(r.options.empty()){
if(y<p.y+h&&y+step>p.y)pickMic({x,y},in);
}else if(y<p.y+h&&y+step>p.y&&choice(r.name,r.name,r.hint,{x,y},in,r.key,r.fallback,r.options)){
if(!lstrcmpW(r.key,L"graphics"))for(auto& q:games){saveGame(q.package,L"graphics","");saveGame(q.package,L"level","");saveGame(q.package,L"vrlevel","");}
if(!lstrcmpW(r.key,L"compatible")&&!setting(r.key,0))for(auto& q:games)saveGame(q.package,L"compatible","0");
}
y+=step;
}
y+=S(22);
}
text(strong,{x,y+S(18)},musty,"Storage");
text(small,{x+S(80),y+S(20)},musty,usage.empty()?"Adding it up":size(sum)+" in total");
if(button("Clean up",{x+in-S(120),y+S(14)},{S(120),S(38)},0,!working&&playing.empty()))job([]{
long long n=cleanUp();
{std::lock_guard<std::recursive_mutex> g(lock);weighed=0;}
say(n>(1<<20)?"Freed "+size(n)+". Games and saves were left alone.":"There was nothing left over to remove.",false);
});
y+=S(66);
auto* d=ImGui::GetWindowDrawList();
for(auto& [n,name]:heavy){
ImVec2 z=measure(body,size(n));
text(body,{x,y},white,fit(body,name,S(300)));
float a=x+S(320),b=x+in-S(90),part=(float)((double)n/std::max(1LL,heavy[0].first));
d->AddRectFilled({a,y+S(8)},{b,y+S(13)},ink(white,.09f),S(3));
d->AddRectFilled({a,y+S(8)},{a+std::max(S(5),(b-a)*part),y+S(13)},ink(silver),S(3));
text(body,{x+in-z.x,y},musty,size(n));
y+=line0;
}
if(heavy.empty())y+=line0;
y+=S(40);
y+=S(4);
if(button("Open games folder",{x,y},{S(180),S(38)}))ShellExecuteW(window,L"open",home().c_str(),nullptr,nullptr,SW_SHOWNORMAL);
if(button("Reset settings",{x+S(192),y},{S(150),S(38)}))resetSettings();
if(button("What's new",{x,y+S(48)},{S(180),S(38)}))startChanges();
if(button(update.version.empty()?"Check for updates":("Update to "+update.version+"##bottom").c_str(),{x+S(354),y},{S(176),S(38)},update.version.empty()?0:1,!working)){if(update.version.empty())seekUpdate(true);else takeUpdate();}
text(small,{x+S(546),y+S(3)},musty,"Changes reach a game the next time you press Play");
static const std::string own="This is ApkVR "+ownVersion();
text(small,{x+S(546),y+S(20)},silver,own);
y+=S(56);
y+=S(48);
const char* credit="Based on Refract: https://github.com/MIXIDtheSilly/Refract";
ImVec2 z=measure(small,credit);
bool over;
if(hit("credit",{x,y},z,over))ShellExecuteW(window,L"open",L"https://github.com/MIXIDtheSilly/Refract",nullptr,nullptr,SW_SHOWNORMAL);
text(small,{x,y},blend(musty,white,Motion::glide("credit",over?1:0)),credit);
text(small,{x,y+S(20)},silver,"ApkVR is free software under the GPL-3.0, with no warranty. Licences are in the games folder, under core.");
}
static void settle(){
if(!query.empty()&&find(selected))return;
if(!inside.empty()&&std::find(shelves.begin(),shelves.end(),inside)==shelves.end())inside.clear();
auto list=held(inside);
if(std::any_of(list.begin(),list.end(),[](auto* g){return g->package==selected;}))return;
if(inside.empty()&&selected[0]=='/'&&std::find(shelves.begin(),shelves.end(),selected.substr(1))!=shelves.end())return;
selected=!list.empty()?list[0]->package:inside.empty()&&!shelves.empty()?"/"+shelves[0]:"";
}
static void frame(){
if(reload){
std::lock_guard<std::recursive_mutex> g(lock);
if(!working&&reload){
reload=false;
offer=!ready();
games=library();
if(refresh){
for(auto& [k,v]:icons)if(v.view)v.view->Release();
icons.clear();
refresh=false;
}
wantIcons();
shelves=folders();
directLabel=directName();
if(!jump.empty()){
if(Game* g=find(jump)){
std::string to=placed(*g)?g->group:"";
if(to!=inside)enter(to);
selected=jump;
}
jump.clear();
}
settle();
}
}
auto& io=ImGui::GetIO();
Motion::step=std::clamp(io.DeltaTime,.001f,.12f);
static float pace0=.016f;
if(busyFrames>0&&io.DeltaTime<.5f)pace0+=(io.DeltaTime-pace0)*.08f;
if(pace0>.09f)slowCard=true;
look();
headsetOpen(page==directPage);
if(page==directPage&&setting(L"directway",0)==3){if(!working)sendStart(home()/L"sent",wake);}
else if(!sendBusy())sendStop();
if(!working){
static bool adding;
if(auto got=sentFiles();!got.empty()){adding=true;add(got);}
else if(adding&&!sendBusy()){
adding=false;
std::error_code ec;
fs::remove_all(home()/L"sent",ec);
}
}
Motion::moving=false;
ImGui::SetNextWindowPos({0,0});
ImGui::SetNextWindowSize(io.DisplaySize);
ImGui::Begin("root",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBringToFrontOnFocus|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoBackground);
std::lock_guard<std::recursive_mutex> g(lock);
if(!naming.empty()){if(page&&naming!="@player")naming.clear();else if(!newsShowing())type();}
if(naming=="@player"&&!metaAsked){finishName();naming.clear();}
float W=io.DisplaySize.x,H=io.DisplaySize.y,M=S(16),intro=Motion::glide("intro",1,16,.55f),top=S(98);
if(io.MouseDelta.x||io.MouseDelta.y||io.MouseWheel||ImGui::IsAnyMouseDown())lastInput=ImGui::GetTime();
static float flow=40;
bool drift=setting(L"drift",1)&&pace0<.045f&&!Motion::still&&GetForegroundWindow()==window&&playing.empty()&&ImGui::GetTime()-lastInput<25;
float pace=Motion::glide("drift",drift?1:0,1.5f);
if(pace>.01f){flow+=Motion::step*pace;Motion::moving=true;}
static std::string shownArt,oldArt;
if(shownArt!=selected){oldArt=shownArt;shownArt=selected;Motion::set("art",0);}
auto art=[&](const std::string& p){for(auto& q:games)if(q.package==p)return iconOf(q).view;return (ID3D11ShaderResourceView*)nullptr;};
ImVec2 mouse=ImGui::IsMousePosValid()?ImVec2(io.MousePos.x/W-.5f,io.MousePos.y/H-.5f):ImVec2(0,0);
Scenery s{art(oldArt),art(shownArt),flow,Motion::glide("art",1,5),Motion::glide("look x",mouse.x,3.5f),Motion::glide("look y",mouse.y,3.5f),1};
drawScenery(ImGui::GetWindowDrawList(),io.DisplaySize,s);
behindHere();
if(shut){
float cw=S(560),ch=S(300);
ImVec2 a{(W-cw)/2,(H-ch)/2};
slab(a,{a.x+cw,a.y+ch},clear(28));
behindHere();
float x=a.x+S(30),y0=a.y+S(28),in=cw-S(60);
text(title,{x,y0},white,"This PC is banned from ApkVR");
text(body,{x,y0+S(48)},musty,"Paid games from the Meta store were added three times. ApkVR only runs free games.",in);
text(body,{x,y0+S(104)},musty,"If this is a mistake, send this code to the developer:",in);
text(title,{x,y0+S(132)},white,deviceCode());
if(button("Copy code",{x,a.y+ch-S(66)},{S(150),S(42)},1))ImGui::SetClipboardText(deviceCode().c_str());
if(button("Check again",{x+S(162),a.y+ch-S(66)},{S(150),S(42)}))checkGames();
if(button("Close",{x+S(324),a.y+ch-S(66)},{S(120),S(42)}))PostMessageW(window,WM_CLOSE,0,0);
ImGui::End();
if(!ImGui::IsMouseDown(0))pressed.clear();
if(Motion::moving)busyFrames=std::max(busyFrames,2);
return;
}
Game* now=nullptr;
for(auto& q:games)if(q.package==selected)now=&q;
float open=Motion::glide("side",page==libraryPage&&now?1:0,10),pw=(S(332)+M)*open,at=Motion::glide("page",page,11);
bool need=offer&&!working&&notice.empty(),ask=false,go=false,drop=false;
if(need)failed=false;
static bool later;
bool newer=!update.version.empty()&&!later&&!working&&!need&&notice.empty()&&playing.empty(),bar=working||need||newer||!notice.empty();
for(int i=0;i<pages;i++){
float away=i-at;
if(std::fabs(away)>.98f)continue;
fade=intro*std::pow(1-std::fabs(away),1.6f);
ImVec2 p{away*S(130),(1-intro)*S(18)};
if(i==0){
bool bare=inside.empty()&&std::all_of(games.begin(),games.end(),[](auto& g){return g.offered;});
float row=S(148)+S(84);
if(bare&&!shelves.empty()&&H-top-row>S(200)){
drop=empty(p,W-pw,H-Motion::glide("empty room",bar?S(84):0,11),top+row);
shelf(p,W-pw,top+row,top);
}else if(bare&&shelves.empty()&&games.empty())drop=empty(p,W,H-Motion::glide("empty room",bar?S(84):0,11),top);
else shelf(p,W-pw,H,top);
}
else if(i==directPage)direct(p,W,H,top);
else if(i==controlsPage)keysPage(p,W,H,top);
else settings(p,W,H,top);
}
fade=intro;
layer=true;
covers.clear();
ImGui::SetCursorScreenPos({0,0});
ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
ImGui::BeginChild("over",{W,H},0,ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_NoInputs);
ImGui::PopStyleVar();
behindHere();
float y=M-(1-intro)*S(30),tall=S(50);
auto* d=ImGui::GetWindowDrawList();
const char* tabs[]{"Library","DirectLoad","Controls","Settings"};
covers.push_back({0,0,W,y+tall+S(6)});
float brand=S(30)+measure(title,"ApkVR").x+S(12),widths[pages],total=0;
for(int i=0;i<pages;i++)total+=widths[i]=measure(strong,tabs[i]).x+S(32);
Look l=clear(25);
l.edge=S(17);
slab({M,y},{M+S(20)+brand+total+S(6),y+tall},l);
drawLogo(d,{M+S(18),y+S(15)},S(27),ink(white));
text(title,{M+S(53),y+(tall-measure(title,"ApkVR").y)/2-S(1)},white,"ApkVR");
float x0=M+S(20)+brand,starts[pages];
for(int i=0;i<pages;i++)starts[i]=(i?starts[i-1]+widths[i-1]:0);
behindHere();
{
float a=Motion::spring("tab a",starts[page],460,30),b=Motion::spring("tab b",starts[page],230,24),c=Motion::spring("tab c",starts[page]+widths[page],460,30),e=Motion::spring("tab e",starts[page]+widths[page],230,24);
Look q=clear(20);
q.edge=S(12);
q.bend=S(18);
q.blur=1.2f;
q.shadow=S(7);
q.tint={.38f,.383f,.40f,.34f};
q.shine=1.2f;
slab({x0+std::min(a,b),y+S(6)},{x0+std::max(c,e),y+tall-S(6)},q);
}
for(int i=0;i<pages;i++){
bool over;
if(hit(tabs[i],{x0+starts[i],y+S(6)},{widths[i],tall-S(12)},over))page=i;
ImVec2 t=measure(strong,tabs[i]);
text(strong,{x0+starts[i]+(widths[i]-t.x)/2,y+(tall-t.y)/2},blend(musty,white,Motion::glide(std::string("tab ")+tabs[i],page==i?1:over?.6f:0,16)),tabs[i]);
}
{
float r=tall/2,cx=M+S(20)+brand+total+S(6)+S(12)+r,cy=y+r;
bool over;
if(hit("meta account",{cx-r,y},{tall,tall},over))metaAsked=!metaAsked;
float warm=Motion::glide("meta account",over||metaAsked?1:0,14);
Look q=clear(25);
q.edge=S(17);
q.shine=1+.35f*warm;
slab({cx-r,y},{cx+r,y+tall},q);
ImU32 c=ink(blend(musty,white,warm));
d->AddCircle({cx,cy-S(5)},S(5),c,0,S(2));
d->PathArcTo({cx,cy+S(12)},S(9.5f),3.1416f,6.2832f);
d->PathStroke(c,0,S(2));
}
if(button("Add APK",{W-pw-M-S(118),y},{S(118),tall},0,!working))ask=true;
if(float seen=Motion::glide("new folder",page==libraryPage&&inside.empty()?1:0,12);seen>.02f){
float old=fade;
fade*=seen;
if(button("New folder",{W-pw-M-S(118)-S(142),y},{S(132),tall})){
std::string made=newFolder();
naming=typed=made;
fresh=true;
selected="/"+made;
reload=true;
}
fade=old;
}
static const std::string ask1="One-time setup: ApkVR needs Android's own system files to run games. It downloads them from Google (700 MB) and keeps 480 MB.";
static std::string held;
static int heldKind;
if(bar){held=need?ask1:newer?"ApkVR "+update.version+" is out. Your games, saves and settings stay as they are.":notice;heldKind=working?0:need?1:newer?4:failed?2:3;}
float up=Motion::glide("notice",bar?1:0,10);
if(up>.01f){
float e=W-pw-M,wrap=e-M-S(48)-(heldKind==1||heldKind==4?S(280):S(40)),bh=heldKind==0?S(66):std::max(S(56),measure(body,held,wrap).y+S(36));
bh=Motion::glide("notice tall",bh,14);
float t=H-M-bh+(1-up)*(bh+M*2),old=fade;
covers.push_back({M,t,e,t+bh});
fade*=up;
Look q=clear(24);
if(heldKind==2)q.tint={.42f,.17f,.15f,.46f};
slab({M,t},{e,t+bh},q);
if(heldKind==0){
text(body,{M+S(24),t+S(14)},white,fit(body,work,e-M-S(48)));
float a=M+S(24),b=e-S(24),v=Motion::glide("work",workPart,9);
d->AddRectFilled({a,t+S(44)},{b,t+S(50)},ink(white,.12f),S(3));
d->AddRectFilled({a,t+S(44)},{a+std::max(S(6),(b-a)*v),t+S(50)},ink(white),S(3));
if(working){
float shine=(float)std::fmod(ImGui::GetTime()*.55,1.0),c=a+(b-a)*v*shine;
d->AddRectFilledMultiColor({std::max(a,c-S(60)),t+S(44)},{std::min(a+(b-a)*v,c),t+S(50)},ink(musty,0),ink(silver,.9f),ink(silver,.9f),ink(musty,0));
Motion::moving=true;
}
}else{
text(body,{M+S(24),t+(bh-measure(body,held,wrap).y)/2},white,held,wrap);
if(heldKind==1){
behindHere();
if(button("Terms",{e-S(16)-S(250),t+(bh-S(38))/2},{S(92),S(38)}))ShellExecuteW(window,L"open",L"https://developer.android.com/studio/terms",nullptr,nullptr,SW_SHOWNORMAL);
if(button("Download",{e-S(16)-S(148),t+(bh-S(38))/2},{S(148),S(38)},1))go=true;
}else if(heldKind==4){
behindHere();
if(button("Later",{e-S(16)-S(230),t+(bh-S(38))/2},{S(92),S(38)}))later=true;
if(button("Update",{e-S(16)-S(128),t+(bh-S(38))/2},{S(128),S(38)},1))takeUpdate();
}else{
bool over;
ImVec2 q{e-S(40),t+bh/2-S(6)};
if(hit("close",{q.x-S(12),q.y-S(12)},{S(36),S(36)},over))notice.clear();
ImU32 c=ink(blend(musty,white,Motion::glide("close",over?1:0)));
d->AddLine(q,{q.x+S(12),q.y+S(12)},c,S(1.8f));
d->AddLine({q.x+S(12),q.y},{q.x,q.y+S(12)},c,S(1.8f));
}
}
fade=old;
}
if(open>.01f){
float old=fade;
fade*=open;
float x=W-pw;
covers.push_back({x-S(6),0,W,H});
if(now)details(*now,{x,M},S(332),H-M*2,working);
fade=old;
}
if(float in=Motion::glide("profile",metaAsked&&!need?1:0,12);in>.01f){
float old=fade,cw=S(560),ch=S(346);
fade*=in;
ImVec2 a{(W-pw-cw)/2,(H-ch)/2-S(6)+(1-in)*S(14)};
covers.push_back({0,0,W,H});
behindHere();
Look q=clear(28);
q.tint={.10f,.10f,.112f,.62f};
q.shadow=S(30);
slab(a,{a.x+cw,a.y+ch},q);
behindHere();
float x=a.x+S(28),y1=a.y+S(24),in1=cw-S(56);
text(title,{x,y1},white,"You");
if(button("Done",{x+in1-S(92),y1-S(2)},{S(92),S(36)}))metaAsked=false;
y1+=S(52);
text(strong,{x,y1},white,"Your name in games");
text(small,{x,y1+S(22)},musty,"For games that show Meta names",S(270));
std::string who=playerName();
if(naming=="@player")field(strong,{x+S(310),y1+S(8)},in1-S(310));
else if(button((fit(strong,who.empty()?"Set a name":who,S(170))+"##who").c_str(),{x+S(300),y1},{in1-S(300),S(38)})){naming="@player";typed=who;fresh=true;}
y1+=S(68);
d->AddLine({x,y1-S(8)},{x+in1,y1-S(8)},ink(white,.08f));
Headset hs=headset();
int here=(int)std::count_if(hs.games.begin(),hs.games.end(),[](auto& g){return g.state==Grab::added;});
text(strong,{x,y1+S(4)},white,hs.link==Link::ready?hs.name+" is connected":"Your headset");
text(small,{x,y1+S(26)},musty,hs.link==Link::ready?std::to_string(here)+" of "+std::to_string(hs.games.size())+" games are in your library. Their progress comes along where the headset hands it out.":"Plug it in with a USB cable. Its free games come over, with their progress where the headset hands it out.",S(330));
if(button("DirectLoad##you",{x+in1-S(140),y1+S(10)},{S(140),S(38)})){page=directPage;metaAsked=false;}
y1+=S(86);
d->AddLine({x,y1-S(8)},{x+in1,y1-S(8)},ink(white,.08f));
text(strong,{x,y1+S(4)},white,"Meta account");
text(small,{x,y1+S(26)},musty,"Sign in on Meta's website to pick free games for your headset. Games on this PC can't use that sign-in: Meta gives it out inside the headset only, so online games that check it may turn you away.",S(330));
if(button("Open Meta",{x+in1-S(140),y1+S(10)},{S(140),S(38)}))ShellExecuteW(window,L"open",L"https://www.meta.com/experiences/",nullptr,nullptr,SW_SHOWNORMAL);
fade=old;
}
if(Game* g=dragging.empty()?nullptr:find(dragging)){
float side=S(124);
ImVec2 q=io.MousePos;
fade=.92f;
tile(*g,{q.x-side/2,q.y-side/2},side);
fade=1;
Motion::moving=true;
}
ImGui::EndChild();
ImGui::End();
fade=1;
layer=false;
if(newsShowing()){
if(drawNews(dpi,title,body,strong,marks,{M+S(18),M+S(15)},S(27)))Motion::moving=true;
}
if(!ImGui::IsMouseDown(0))pressed.clear();
if(Motion::moving)busyFrames=std::max(busyFrames,2);
if(ask||drop)PostMessageW(window,WM_APP+1,0,0);
if(go)PostMessageW(window,WM_APP+2,0,0);
}
static void resize(){
if(target){target->Release();target=nullptr;}
chain->ResizeBuffers(0,resizeW,resizeH,DXGI_FORMAT_UNKNOWN,0);
ID3D11Texture2D* b=nullptr;
chain->GetBuffer(0,IID_PPV_ARGS(&b));
if(b){device->CreateRenderTargetView(b,nullptr,&target);b->Release();}
}
static void fonts(){
auto& io=ImGui::GetIO();
wchar_t w[MAX_PATH];
GetWindowsDirectoryW(w,MAX_PATH);
fs::path dir=fs::path(w)/L"Fonts";
auto load=[&](std::initializer_list<const wchar_t*> names,float size){
for(auto n:names)if(GetFileAttributesW((dir/n).c_str())!=INVALID_FILE_ATTRIBUTES)if(auto* f=io.Fonts->AddFontFromFileTTF(utf8(dir/n).c_str(),std::round(size*dpi)))return f;
ImFontConfig c;
c.SizePixels=std::round(size*dpi);
return io.Fonts->AddFontDefault(&c);
};
body=load({L"segoeui.ttf",L"arial.ttf"},16);
strong=load({L"seguisb.ttf",L"segoeuib.ttf",L"arialbd.ttf"},16);
title=load({L"seguisb.ttf",L"segoeuib.ttf",L"arialbd.ttf"},25);
small=load({L"segoeui.ttf",L"arial.ttf"},14);
if(GetFileAttributesW((dir/L"segmdl2.ttf").c_str())!=INVALID_FILE_ATTRIBUTES)marks=io.Fonts->AddFontFromFileTTF(utf8(dir/L"segmdl2.ttf").c_str(),std::round(18*dpi));
}
static int sinceStart(){
FILETIME a,b,c,d,n;
GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);
GetSystemTimeAsFileTime(&n);
auto v=[](FILETIME f){return (int64_t)f.dwHighDateTime<<32|f.dwLowDateTime;};
return (int)((v(n)-v(a))/10000);
}
static void render(){
if(resizeW){resize();resizeW=resizeH=0;}
if(!target)return;
if(glassAway){glassAway=false;startGlass(device,context);}
ImGui_ImplDX11_NewFrame();
ImGui_ImplWin32_NewFrame();
ImGui::NewFrame();
frame();
ImGui::Render();
const float c[]{17/255.f,17/255.f,19/255.f,1};
context->OMSetRenderTargets(1,&target,nullptr);
context->ClearRenderTargetView(target,c);
ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
static bool first=true;
chain->Present(first?0:1,0);
first=false;
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
busyFrames=3;
if((m==WM_KEYDOWN||m==WM_SYSKEYDOWN)&&takeKey((int)w))return 0;
if(ImGui::GetCurrentContext()&&ImGui_ImplWin32_WndProcHandler(h,m,w,l))return 1;
switch(m){
case WM_SIZE:if(w!=SIZE_MINIMIZED){resizeW=LOWORD(l);resizeH=HIWORD(l);if(target)render();}return 0;
case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize={(LONG)S(1240),(LONG)S(700)};return 0;
case WM_DROPFILES:{
HDROP d=(HDROP)w;
std::vector<fs::path> list;
for(UINT i=0,n=DragQueryFileW(d,0xffffffff,nullptr,0);i<n;i++){
std::wstring p(DragQueryFileW(d,i,nullptr,0)+1,0);
DragQueryFileW(d,i,p.data(),(UINT)p.size());
p.pop_back();
list.push_back(p);
}
DragFinish(d);
add(list);
return 0;
}
case WM_COPYDATA:{
auto* c=(COPYDATASTRUCT*)l;
std::wstring s((wchar_t*)c->lpData,c->cbData/2);
std::vector<fs::path> list;
for(size_t p=0;p<s.size();){size_t e=s.find(L'\n',p);if(e==std::wstring::npos)e=s.size();if(e>p)list.push_back(s.substr(p,e-p));p=e+1;}
SetForegroundWindow(h);
if(c->dwData==2)runNamed(narrow(s));
else add(list,true);
return 1;
}
case WM_APP+1:add(choose());return 0;
case WM_APP+2:install();return 0;
case WM_APP+4:saveGameFile();return 0;
case WM_APP+5:saveFile(false);return 0;
case WM_APP+6:saveFile(true);return 0;
case WM_APP+9:pickObb();return 0;
case WM_APP+8:storeGame();return 0;
case WM_APP+7:nap(w);return 0;
case WM_DEVICECHANGE:headsetEvent();break;
case WM_APP+3:{
static bool hidden;
if(w){hidden=true;ShowWindow(h,SW_SHOWMINNOACTIVE);}
else if(hidden){hidden=false;ShowWindow(h,SW_RESTORE);}
return 0;
}
case WM_SYSCOMMAND:if((w&0xfff0)==SC_KEYMENU)return 0;break;
case WM_ACTIVATE:if(napping&&LOWORD(w)&&icons.empty())reload=true;lastInput=ImGui::GetCurrentContext()?ImGui::GetTime():0;break;
case WM_ERASEBKGND:if(target)return 1;break;
case WM_DESTROY:PostQuitMessage(0);return 0;
}
return DefWindowProcW(h,m,w,l);
}
int WINAPI wWinMain(HINSTANCE self,HINSTANCE,PWSTR,int){
int n=0;
auto** v=CommandLineToArgvW(GetCommandLineW(),&n);
std::vector<fs::path> files;
std::wstring run=n>=3&&!lstrcmpW(v[1],L"--run")?v[2]:L"";
for(int i=run.empty()?1:3;i<n;i++)if(v[i][0]!=L'-'){std::error_code ec;files.push_back(fs::absolute(v[i],ec));}
std::wstring play=n>=3&&!lstrcmpW(v[1],L"--play")?v[2]:L"";
bool worn=n>=4&&!lstrcmpW(v[3],L"--headset");
LocalFree(v);
if(!play.empty())return playGame(narrow(play),worn);
CreateMutexW(nullptr,TRUE,L"apkvr-window");
if(GetLastError()==ERROR_ALREADY_EXISTS)if(HWND other=FindWindowW(L"apkvr",nullptr)){
ShowWindow(other,SW_RESTORE);
SetForegroundWindow(other);
std::wstring s;
for(auto& f:files)s+=f.wstring()+L"\n";
COPYDATASTRUCT c{1,(DWORD)(s.size()*2),s.data()};
if(!s.empty())SendMessageW(other,WM_COPYDATA,0,(LPARAM)&c);
COPYDATASTRUCT named{2,(DWORD)(run.size()*2),run.data()};
if(!run.empty())SendMessageW(other,WM_COPYDATA,0,(LPARAM)&named);
return 0;
}
OleInitialize(nullptr);
SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
WNDCLASSEXW c{sizeof(c),CS_CLASSDC,proc,0,0,self,LoadIconW(self,MAKEINTRESOURCEW(1)),LoadCursorW(nullptr,(LPCWSTR)IDC_ARROW),CreateSolidBrush(RGB(17,17,19)),nullptr,L"apkvr",LoadIconW(self,MAKEINTRESOURCEW(1))};
RegisterClassExW(&c);
dpi=GetDpiForSystem()/96.0f;
RECT work;
SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
dpi=std::min(dpi,(work.bottom-work.top-40)/760.0f);
int w=(int)S(1260),h=(int)S(740);
std::error_code seenBefore;
bool used=fs::exists(home()/L"logs"/L"start.txt",seenBefore);
std::thread graphics([]{
D3D_FEATURE_LEVEL want[]{D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_0},got;
for(auto t:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP})if(SUCCEEDED(D3D11CreateDevice(nullptr,t,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT|D3D11_CREATE_DEVICE_SINGLETHREADED,want,2,D3D11_SDK_VERSION,&device,&got,&context)))break;
});
std::thread shelfReader([]{
auto list=library();
auto names=folders();
bool missing=!ready(),stopped=banned();
std::lock_guard<std::recursive_mutex> g(lock);
games=std::move(list);
shelves=std::move(names);
offer=missing;
shut=stopped;
settle();
wantIcons();
});
window=CreateWindowW(L"apkvr",L"ApkVR",WS_OVERLAPPEDWINDOW,work.left+(work.right-work.left-w)/2,work.top+(work.bottom-work.top-h)/2,w,h,nullptr,nullptr,self,nullptr);
BOOL dark=TRUE;
DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
DragAcceptFiles(window,TRUE);
ShowWindow(window,SW_SHOW);
int seen=sinceStart();
IMGUI_CHECKVERSION();
ImGui::CreateContext();
auto& io=ImGui::GetIO();
io.IniFilename=nullptr;
auto& style=ImGui::GetStyle();
style.WindowPadding={0,0};
style.WindowBorderSize=style.ChildBorderSize=0;
style.CircleTessellationMaxError=.12f;
style.CurveTessellationTol=.6f;
style.Colors[ImGuiCol_WindowBg]=style.Colors[ImGuiCol_ChildBg]=ImVec4(0,0,0,0);
ImGui_ImplWin32_Init(window);
fonts();
int fontsAt=sinceStart();
graphics.join();
int cardAt=sinceStart();
bool drawn=false;
if(device){
DXGI_SWAP_CHAIN_DESC s{};
s.BufferCount=2;
s.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
s.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
s.OutputWindow=window;
s.SampleDesc.Count=1;
s.Windowed=TRUE;
IDXGIDevice* x=nullptr;
IDXGIAdapter* y=nullptr;
IDXGIFactory* z=nullptr;
if(SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&x)))&&SUCCEEDED(x->GetAdapter(&y))&&SUCCEEDED(y->GetParent(IID_PPV_ARGS(&z))))for(auto e:{DXGI_SWAP_EFFECT_FLIP_DISCARD,DXGI_SWAP_EFFECT_DISCARD}){
s.SwapEffect=e;
if(SUCCEEDED(z->CreateSwapChain(device,&s,&chain))){drawn=true;break;}
}
for(IUnknown* u:std::initializer_list<IUnknown*>{z,y,x})if(u)u->Release();
}
if(!drawn||!ImGui_ImplDX11_Init(device,context)||!startGlass(device,context)){MessageBoxW(nullptr,L"Direct3D could not start. Update your graphics driver.",L"ApkVR",MB_ICONERROR);return 1;}
BOOL motion=TRUE;
SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
windowsStill=!motion;
int glassAt=sinceStart();
shelfReader.join();
reload=false;
RECT r;
GetClientRect(window,&r);
resizeW=r.right;
resizeH=r.bottom;
render();
if(!shut&&setting(L"news",0)<210){
if(used&&files.empty()&&run.empty()){
if(setting(L"news",0)<200)startNews();
else startChanges();
}else if(!used)saveSetting(L"news",210);
}
{std::ofstream f(home()/L"logs"/L"start.txt");f<<"window "<<seen<<", fonts "<<fontsAt<<", graphics card "<<cardAt<<", glass "<<glassAt<<", first picture "<<sinceStart()<<" ms after opening\n";}
if(elevated())say("ApkVR is running as administrator, so Windows blocks dropping files on it. Use Add APK, or reopen it normally.",false);
if(!files.empty()&&!shut)add(files,true);
checkGames();
if(!run.empty())runNamed(narrow(run));
sweepUpdate();
seekUpdate(false);
watchHeadset([]{
Headset h=headset();
{
std::lock_guard<std::recursive_mutex> g(lock);
static Link last=Link::none;
if(h.link!=last&&page!=directPage&&!working&&(h.link==Link::tool||h.link==Link::driver||h.link==Link::off||h.link==Link::locked)&&notice.empty()){notice="Headset found. Open DirectLoad to finish connecting it.";failed=false;}
last=h.link;
}
wake();
},[](const std::string&){
{
std::lock_guard<std::recursive_mutex> g(lock);
reload=true;
}
wake();
});
MSG msg{};
while(msg.message!=WM_QUIT){
if(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);continue;}
if(busyFrames>0&&!IsIconic(window)&&!(napping&&GetForegroundWindow()!=window)){busyFrames--;render();}
else MsgWaitForMultipleObjects(0,nullptr,FALSE,INFINITE,QS_ALLINPUT);
}
stopGame();
return 0;
}
