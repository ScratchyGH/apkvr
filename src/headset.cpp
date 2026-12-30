#include "headset.h"
#include "engine.h"
#include "store.h"
#include <ws2tcpip.h>
#include <cfgmgr32.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <thread>
static std::mutex door;
static Headset seen;
static std::set<std::string> asked,wanted,given;
static HANDLE bell;
static std::atomic<bool> tabOpen;
static std::function<void()> changed;
static std::function<void(const std::string&)> added;
static Child server;
template<class F>static void change(F f){
{
std::lock_guard<std::mutex> g(door);
f(seen);
}
changed();
}
Headset headset(){
std::lock_guard<std::mutex> g(door);
return seen;
}
void headsetEvent(){if(bell)SetEvent(bell);}
void headsetOpen(bool open){if(tabOpen.exchange(open)!=open&&open)headsetEvent();}
void askProgress(const std::string& package){
{
std::lock_guard<std::mutex> g(door);
wanted.insert(package);
}
headsetEvent();
}
void askSend(const std::string& package){
{
std::lock_guard<std::mutex> g(door);
given.insert(package);
}
headsetEvent();
}
void askGrab(const std::string& package){
{
std::lock_guard<std::mutex> g(door);
asked.insert(package);
}
headsetEvent();
}
struct Wire{
SOCKET s=INVALID_SOCKET;
~Wire(){if(s!=INVALID_SOCKET)closesocket(s);}
bool open(){
s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
sockaddr_in a{};
a.sin_family=AF_INET;
a.sin_port=htons(5037);
a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
DWORD wait=30000;
int room=1<<20;
setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&wait,sizeof(wait));
setsockopt(s,SOL_SOCKET,SO_SNDTIMEO,(char*)&wait,sizeof(wait));
setsockopt(s,SOL_SOCKET,SO_RCVBUF,(char*)&room,sizeof(room));
return !connect(s,(sockaddr*)&a,sizeof(a));
}
bool put(const void* p,size_t n){
for(auto* c=(const char*)p;n;){int k=send(s,c,(int)n,0);if(k<=0)return false;c+=k;n-=k;}
return true;
}
bool take(void* p,size_t n){
for(auto* c=(char*)p;n;){int k=recv(s,c,(int)std::min<size_t>(n,1<<20),0);if(k<=0)return false;c+=k;n-=k;}
return true;
}
bool ask(const std::string& what){
char head[5];
snprintf(head,5,"%04x",(unsigned)what.size());
char answer[4];
return put(head,4)&&put(what.data(),what.size())&&take(answer,4)&&!memcmp(answer,"OKAY",4);
}
std::string block(){
char head[5]{};
if(!take(head,4))return "";
std::string s(strtoul(head,nullptr,16),0);
return take(s.data(),s.size())?s:"";
}
};
static bool serving(){
Wire w;
return w.open()&&w.ask("host:version")&&!w.block().empty();
}
static bool serve(){
if(serving())return true;
if(!usbToolReady())return false;
if(server.running)finish(server);
server=start(L"\""+usbTool().wstring()+L"\" nodaemon server",home(),home()/L"logs"/L"usb.txt");
for(int i=0;i<50&&server.running;i++){
Sleep(100);
if(serving())return true;
if(WaitForSingleObject(server.running,0)==WAIT_OBJECT_0)break;
}
return false;
}
static bool run(const std::string& serial,const std::string& command,std::string& out){
Wire w;
out.clear();
if(!w.open()||!w.ask("host:transport:"+serial)||!w.ask("exec:"+command))return false;
char b[16384];
int n;
while((n=recv(w.s,b,sizeof(b),0))>0)out.append(b,n);
return n==0;
}
static std::string pull(const std::string& serial,const std::string& from,const fs::path& to,long long size,const std::function<bool(long long)>& moved){
static const char* lost="The headset disconnected.";
Wire w;
if(!w.open()||!w.ask("host:transport:"+serial)||!w.ask("sync:"))return lost;
uint32_t n=(uint32_t)from.size();
if(!w.put("RECV",4)||!w.put(&n,4)||!w.put(from.data(),n))return lost;
HANDLE f=CreateFileW(to.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
if(f==INVALID_HANDLE_VALUE)return "The games folder is not writable.";
std::vector<char> b(1<<16);
std::string trouble;
long long have=0;
for(;;){
struct{char id[4];uint32_t size;}head;
if(!w.take(&head,8)){trouble=lost;break;}
if(!memcmp(head.id,"DONE",4))break;
if(head.size>b.size()){trouble=lost;break;}
if(!w.take(b.data(),head.size)){trouble=lost;break;}
if(memcmp(head.id,"DATA",4)){trouble="The headset would not hand it over: "+std::string(b.data(),head.size);break;}
DWORD put=0;
if(!WriteFile(f,b.data(),head.size,&put,nullptr)||put!=head.size){trouble="The disk is full.";break;}
have+=head.size;
if(!moved(head.size)){trouble="Stopped.";break;}
}
CloseHandle(f);
if(trouble.empty()&&have!=size)trouble="A file arrived incomplete.";
return trouble;
}
static std::string push(const std::string& serial,const fs::path& from,const std::string& to){
static const char* lost="The headset disconnected.";
Wire w;
if(!w.open()||!w.ask("host:transport:"+serial)||!w.ask("sync:"))return lost;
std::string spec=to+",33188";
uint32_t n=(uint32_t)spec.size();
if(!w.put("SEND",4)||!w.put(&n,4)||!w.put(spec.data(),n))return lost;
std::ifstream in(from,std::ios::binary);
if(!in)return "A save file on this PC could not be read.";
std::vector<char> b(1<<16);
for(;;){
in.read(b.data(),(std::streamsize)b.size());
n=(uint32_t)in.gcount();
if(!n)break;
if(!w.put("DATA",4)||!w.put(&n,4)||!w.put(b.data(),n))return lost;
}
uint32_t when=(uint32_t)time(nullptr);
struct{char id[4];uint32_t size;}head;
if(!w.put("DONE",4)||!w.put(&when,4)||!w.take(&head,8))return lost;
return memcmp(head.id,"OKAY",4)?"The headset would not take it.":"";
}
struct Plug{bool there=false,door=false,broken=false,meta=false;};
static Plug plugged(){
Plug p;
ULONG n=0,flags=CM_GETIDLIST_FILTER_ENUMERATOR|CM_GETIDLIST_FILTER_PRESENT;
if(CM_Get_Device_ID_List_SizeW(&n,L"USB",flags)||!n)return p;
std::wstring all(n,0);
if(CM_Get_Device_ID_ListW(L"USB",all.data(),n,flags))return p;
for(const wchar_t* id=all.c_str();*id;id+=wcslen(id)+1){
std::wstring s=id;
if(s.find(L"VID_2833")==std::wstring::npos&&s.find(L"VID_2D40")==std::wstring::npos)continue;
p.there=true;
if(s.find(L"VID_2833")!=std::wstring::npos)p.meta=true;
DEVINST d;
wchar_t kinds[1024]{};
ULONG size=sizeof(kinds)-4,state=0,problem=0;
if(CM_Locate_DevNodeW(&d,(wchar_t*)id,CM_LOCATE_DEVNODE_NORMAL)||CM_Get_DevNode_Registry_PropertyW(d,CM_DRP_COMPATIBLEIDS,nullptr,kinds,&size,0))continue;
for(const wchar_t* k=kinds;*k;k+=wcslen(k)+1)if(wcsstr(k,L"Class_FF&SubClass_42&Prot_01")||wcsstr(k,L"Class_ff&SubClass_42&Prot_01")){
p.door=true;
if(!CM_Get_DevNode_Status(&state,&problem,d,0)&&(state&DN_HAS_PROBLEM))p.broken=true;
}
}
return p;
}
static std::vector<std::string> lines(const std::string& s){
std::vector<std::string> r;
for(size_t p=0;p<s.size();){
size_t e=s.find('\n',p);
if(e==std::string::npos)e=s.size();
std::string t=s.substr(p,e-p);
while(!t.empty()&&(t.back()=='\r'||t.back()==' '))t.pop_back();
if(!t.empty())r.push_back(t);
p=e+1;
}
return r;
}
static bool clean(const std::string& package){return !package.empty()&&package.size()<200&&package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._")==std::string::npos&&package.find('.')!=std::string::npos&&package[0]!='.';}
static bool wireless(const std::string& id){return id.find("_adb-tls-connect._tcp")!=std::string::npos;}
static std::vector<std::string> headsets(){
std::vector<std::string> out;
std::string devices;
bool cable=plugged().there;
{
Wire w;
if(w.open()&&w.ask("host:devices"))devices=w.block();
}
for(auto& l:lines(devices)){
size_t t=l.find('\t');
if(t==std::string::npos||l.substr(t+1)!="device")continue;
std::string id=l.substr(0,t);
if(id.starts_with("emulator-"))continue;
if(wireless(id)||(cable&&id.find(':')==std::string::npos))out.push_back(id);
}
return out;
}
static std::vector<std::pair<std::string,std::string>> nearby(const char* kind){
std::vector<std::pair<std::string,std::string>> out;
std::string found;
{
Wire w;
if(w.open()&&w.ask("host:mdns:services"))found=w.block();
}
for(auto& l:lines(found)){
size_t a=l.find('\t'),b=l.rfind('\t');
if(a==std::string::npos||b==a||l.substr(a+1,b-a-1).find(kind)==std::string::npos)continue;
out.push_back({l.substr(0,a),l.substr(b+1)});
}
return out;
}
static void reach(){
for(auto& [name,address]:nearby("_adb-tls-connect")){
Wire w;
if(w.open()&&w.ask("host:connect:"+name+"._adb-tls-connect._tcp"))w.block();
}
}
static fs::path awakeFile(){return home()/L"awake.txt";}
bool headsetWireless(const std::string& serial){return wireless(serial);}
static bool online(){
static std::once_flag once;
std::call_once(once,[]{WSADATA w;WSAStartup(MAKEWORD(2,2),&w);});
static std::mutex starting;
std::lock_guard<std::mutex> g(starting);
return serve();
}
static fs::path pairedFile(){return home()/L"wifi.txt";}
bool headsetPaired(){
std::error_code ec;
return fs::exists(pairedFile(),ec);
}
std::string headsetPair(const std::string& code){
if(code.size()!=6||code.find_first_not_of("0123456789")!=std::string::npos)return "The pairing code is 6 digits.";
if(!usbToolReady()||!online())return "Download the headset tool first.";
std::vector<std::pair<std::string,std::string>> found;
for(int i=0;i<20&&found.empty();i++){
if(i)Sleep(250);
found=nearby("_adb-tls-pairing");
}
if(found.empty())return "No headset is showing a code. Keep that screen open, on the same Wi-Fi as this PC.";
for(auto& [name,address]:found){
Wire w;
if(!w.open()||!w.ask("host:pair:"+code+":"+address)||!w.block().starts_with("Successfully"))continue;
std::ofstream(pairedFile(),std::ios::binary)<<"1";
Sleep(500);
reach();
headsetEvent();
return "";
}
return "That code did not match. Ask the headset for a new one.";
}
static fs::path addressFile(){return home()/L"wifi-address.txt";}
static bool homeAddress(std::string& address){
std::string host=address,port="5555";
if(size_t c=address.find(':');c!=std::string::npos){host=address.substr(0,c);port=address.substr(c+1);}
in_addr a{};
if(inet_pton(AF_INET,host.c_str(),&a)!=1||port.empty()||port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos)return false;
uint32_t h=ntohl(a.s_addr);
if(!((h>>24)==10||(h>>20)==0xac1||(h>>16)==0xc0a8||(h>>16)==0xa9fe))return false;
address=host+":"+port;
return true;
}
static std::string dial(const std::string& address){
Wire w;
return w.open()&&w.ask("host:connect:"+address)?w.block():"";
}
std::string headsetConnect(const std::string& typed){
std::string address=typed;
while(!address.empty()&&address.back()==' ')address.pop_back();
while(!address.empty()&&address.front()==' ')address.erase(0,1);
if(!homeAddress(address))return "Type the headset's address on your Wi-Fi, like 192.168.1.20 or 192.168.1.20:5555.";
if(!usbToolReady()||!online())return "Download the headset tool first.";
std::string reply=dial(address);
bool joined=reply.starts_with("connected to")||reply.starts_with("already connected"),ask=reply.starts_with("failed to authenticate");
if(joined||ask)std::ofstream(addressFile(),std::ios::binary|std::ios::trunc)<<address;
headsetEvent();
if(joined)return "";
if(ask)return "Put the headset on, choose Always allow, then press Connect again.";
return "Nothing answered at "+address+". Wireless debugging has to be on, on the same Wi-Fi.";
}
std::string headsetGoWireless(){
std::string serial=headset().serial,out,address;
if(serial.empty()||!run(serial,"ip -f inet addr show wlan0",out))return "The headset disconnected.";
if(size_t a=out.find("inet ");a!=std::string::npos)address=out.substr(a+5,out.find('/',a)-a-5);
if(address.empty()||!homeAddress(address))return "Connect the headset to the same Wi-Fi as this PC first.";
{
Wire w;
if(!w.open()||!w.ask("host:transport:"+serial)||!w.ask("tcpip:5555"))return "The headset would not switch to Wi-Fi.";
char b[128];
recv(w.s,b,sizeof(b),0);
}
std::string trouble;
for(int i=0;i<8;i++){
Sleep(750);
trouble=headsetConnect(address);
if(trouble.empty())break;
}
return trouble;
}
void headsetKeepAwake(const std::string& serial){
std::error_code ec;
if(!fs::exists(awakeFile(),ec)){
std::string out;
if(!run(serial,"settings get global stay_on_while_plugged_in",out))return;
auto l=lines(out);
std::string was=!l.empty()&&l[0].size()<3&&l[0].find_first_not_of("0123456789")==std::string::npos?l[0]:"0";
std::ofstream(awakeFile(),std::ios::binary)<<serial<<"\n"<<was<<"\n";
}
std::string out;
run(serial,"svc power stayon true; am broadcast -a com.oculus.vrpowermanager.prox_close",out);
}
void headsetSleepAgain(){
std::error_code ec;
if(!fs::exists(awakeFile(),ec)||!online())return;
std::string serial,was;
{
std::ifstream in(awakeFile(),std::ios::binary);
std::getline(in,serial);
std::getline(in,was);
}
if(was.empty()||was.find_first_not_of("0123456789")!=std::string::npos)was="0";
std::string out;
if(run(serial,"settings put global stay_on_while_plugged_in "+was+"; am broadcast -a com.oculus.vrpowermanager.automation_disable; echo done",out)&&out.find("done")!=std::string::npos)fs::remove(awakeFile(),ec);
}
bool headsetThere(const std::string& serial){
if(!online())return false;
for(auto& id:headsets())if(id==serial)return true;
return false;
}
static std::mutex noted;
static fs::path ownedFile(){return home()/L"owned.txt";}
bool headsetKnows(const std::string& package){
std::lock_guard<std::mutex> g(noted);
std::ifstream in(ownedFile(),std::ios::binary);
for(std::string p;in>>p;)if(p==package)return true;
return false;
}
static void remember(const std::string& package){
if(headsetKnows(package))return;
std::lock_guard<std::mutex> g(noted);
std::ofstream out(ownedFile(),std::ios::binary|std::ios::app);
out<<package<<"\n";
}
static bool metaMade(const std::string& id){
std::string maker;
if(!run(id,"getprop ro.product.manufacturer",maker))return false;
auto m=lines(maker);
return !m.empty()&&(!lstrcmpiA(m[0].c_str(),"Oculus")||!lstrcmpiA(m[0].c_str(),"Meta"));
}
static bool fromStore(const std::string& id,const std::string& package){
std::string out;
if(!run(id,"pm path "+package+"; dumpsys package "+package,out))return false;
bool there=false,listed=false,installer=false,caller=false;
for(auto& l:lines(out)){
if(l.starts_with("package:"))there=true;
if(l.find("Package ["+package+"]")!=std::string::npos)listed=true;
for(size_t a=l.find_first_not_of(' ');a<l.size();){
size_t e=std::min(l.find(' ',a),l.size());
std::string word=l.substr(a,e-a);
if(word=="installerPackageName=com.oculus.ocms")installer=true;
if(word=="initiatingPackageName=com.oculus.ocms")caller=true;
a=l.find_first_not_of(' ',e);
}
}
if(!there||!listed||!installer||!caller)return false;
remember(package);
return true;
}
static void learn(const std::string& id){
std::string out;
if(!metaMade(id)||!run(id,"pm list packages -3 -i",out))return;
for(auto& l:lines(out)){
size_t e=l.find(' ');
if(!l.starts_with("package:")||e==std::string::npos||l.find("installer=com.oculus.ocms",e)==std::string::npos)continue;
std::string package=l.substr(8,e-8);
if(clean(package)&&!headsetKnows(package))fromStore(id,package);
}
}
Proof headsetProof(const std::string& package,std::string* serial){
if(!clean(package))return Proof::other;
if(!usbToolReady())return Proof::unset;
bool paired=headsetPaired();
if((!plugged().there&&!paired)||!online())return Proof::absent;
auto ids=headsets();
for(int i=0;paired&&ids.empty()&&i<15;i++){
reach();
Sleep(200);
ids=headsets();
}
Proof result=Proof::absent;
for(auto& id:ids){
if(!metaMade(id))continue;
result=Proof::other;
if(fromStore(id,package)){
if(serial)*serial=id;
return Proof::owned;
}
}
return result;
}
bool headsetUnread(){
if(!plugged().meta)return false;
if(!usbToolReady()||!online())return true;
for(auto& id:headsets())if(metaMade(id))return false;
return true;
}
static std::string guess(const std::string& package){
std::string s=package.substr(package.rfind('.')+1);
if(!s.empty())s[0]=(char)toupper((unsigned char)s[0]);
return s;
}
static fs::path grabbedFile(){return home()/L"direct-grabbed.txt";}
static std::map<std::string,long long> grabbed(){
std::map<std::string,long long> r;
std::ifstream in(grabbedFile(),std::ios::binary);
std::string p;
for(long long c;in>>p>>c;)r[p]=c;
return r;
}
static void remember(const std::string& package,long long code){
auto all=grabbed();
all[package]=code;
std::ofstream f(grabbedFile(),std::ios::binary|std::ios::trunc);
for(auto& [p,c]:all)f<<p<<" "<<c<<"\n";
}
static void sort(HeadsetGame& g,const std::map<std::string,long long>& before){
long long have=libraryCode(g.package);
auto i=before.find(g.package);
if(have>=0&&i!=before.end())have=std::max(have,i->second);
g.update=have>=0&&have<g.code;
if(std::string n=have>=0?loadGame(g.package,L"name"):"";!n.empty())g.name=n;
if(have>=g.code&&have>=0)g.state=Grab::added;
else if(g.state==Grab::paid||g.state==Grab::failed||g.state==Grab::full)return;
else if(!g.vr)g.state=Grab::flat;
else if(!g.update&&i!=before.end()&&i->second>=g.code)g.state=Grab::removed;
else g.state=Grab::waiting;
}
static bool list(const std::string& serial,std::vector<HeadsetGame>& out){
std::string s,command,vr;
if(!run(serial,"pm list packages -3 --show-versioncode",s))return false;
std::map<std::string,HeadsetGame> all;
for(auto& l:lines(s)){
if(!l.starts_with("package:"))continue;
size_t e=l.find(' ');
HeadsetGame g;
g.package=l.substr(8,e==std::string::npos?e:e-8);
if(size_t v=l.find("versionCode:");v!=std::string::npos)g.code=strtoll(l.c_str()+v+12,nullptr,10);
g.name=guess(g.package);
g.vr=false;
if(clean(g.package))all[g.package]=g;
}
run(serial,"for c in com.oculus.intent.category.VR org.khronos.openxr.intent.category.IMMERSIVE_HMD; do cmd package query-activities --brief -a android.intent.action.MAIN -c $c; done",vr);
for(auto& l:lines(vr)){
size_t a=l.find_first_not_of(' '),e=l.find('/');
if(a==std::string::npos||e==std::string::npos)continue;
if(auto i=all.find(l.substr(a,e-a));i!=all.end())i->second.vr=true;
}
for(auto& [p,g]:all)command+=" "+p;
if(!command.empty()&&!run(serial,"for p in"+command+"; do echo \"=$p\"; pm path $p | sed 's/^package://' | while read -r f; do stat -c '%s %n' \"$f\"; done; find /sdcard/Android/obb/$p -type f -exec stat -c '%s %n' {} + 2>/dev/null; find /sdcard/Android/data/$p -type f ! -path '*/cache/*' -exec stat -c '%s %n' {} + 2>/dev/null; done",s))return false;
HeadsetGame* g=nullptr;
for(auto& l:lines(s)){
if(l[0]=='='){auto i=all.find(l.substr(1));g=i==all.end()?nullptr:&i->second;continue;}
size_t e=l.find(' ');
if(!g||e==std::string::npos||l.find_first_not_of("0123456789")!=e)continue;
if(std::string file=l.substr(e+1),root="/sdcard/Android/data/"+g->package+"/";file.starts_with(root)){
g->saves.push_back({file,strtoll(l.c_str(),nullptr,10)});
g->progress+=g->saves.back().second;
continue;
}
g->files.push_back({l.substr(e+1),strtoll(l.c_str(),nullptr,10)});
g->bytes+=g->files.back().second;
}
for(auto& [p,x]:all)if(!x.files.empty())out.push_back(std::move(x));
return true;
}
static void price(HeadsetGame& g){
std::string cost,name;
bool known;
bool paid=gamePaid(g.package,cost,name,known);
if(!name.empty())g.name=name;
if(paid&&headsetProof(g.package)==Proof::owned){
paid=false;
g.note="locked to your Quest";
if(g.state==Grab::paid)g.state=Grab::waiting;
}
if(paid){g.state=Grab::paid;g.note=cost;}
else if(!known&&g.state==Grab::waiting)g.state=Grab::unpriced;
else if(known&&g.state==Grab::unpriced)g.state=Grab::waiting;
}
static std::string leaf(const std::string& path){
std::string s=path.substr(path.rfind('/')+1);
for(auto& c:s)if((unsigned char)c<32||strchr("<>:\"\\|?*",c))c='_';
return s==".."||s=="."?"_":s;
}
static fs::path progressPlace(const std::string& package){return home()/L"data"/L"media"/L"0"/L"Android"/L"data"/path8(package);}
static std::string bringProgress(const std::string& serial,const HeadsetGame& g,const std::function<void(long long)>& moved){
fs::path stage=home()/L"headset-progress",place=progressPlace(g.package),before=home()/L"save-before";
std::string root="/sdcard/Android/data/"+g.package+"/",trouble;
std::error_code ec;
fs::remove_all(stage,ec);
auto space=fs::space(home(),ec);
if(!ec&&space.available<(uint64_t)g.progress+(500u<<20))return "There is not enough free space for its progress.";
long long done=0;
for(auto& [from,size]:g.saves){
fs::path rel;
std::string rest=from.substr(root.size());
bool fine=true;
for(size_t p=0;p<rest.size();){
size_t e=std::min(rest.find('/',p),rest.size());
std::string part=rest.substr(p,e-p);
if(part.empty()||part=="."||part=="..")fine=false;
rel/=wide(leaf(part));
p=e+1;
}
if(!fine||rel.empty())continue;
fs::path to=stage/rel;
fs::create_directories(to.parent_path(),ec);
trouble=pull(serial,from,to,size,[&](long long n){done+=n;moved(done);return !banned()||done%(64<<20);});
if(trouble=="A file arrived incomplete.")trouble.clear();
if(!trouble.empty())break;
}
if(!trouble.empty()){fs::remove_all(stage,ec);return trouble;}
if(!fs::exists(stage,ec))return "";
if(fs::exists(place,ec)){
fs::remove_all(before,ec);
fs::create_directories(before,ec);
fs::rename(place,before/L"outer",ec);
if(ec){fs::remove_all(stage,ec);return "Close the game first, then try again.";}
}
fs::create_directories(place.parent_path(),ec);
fs::rename(stage,place,ec);
return ec?"The games folder is not writable.":"";
}
bool headsetHasSend(const std::string& package){
std::error_code ec;
return fs::exists(progressPlace(package),ec);
}
static void fetchProgress(const std::string& serial,HeadsetGame g){
auto set=[&](auto f){change([&](Headset& h){for(auto& x:h.games)if(x.package==g.package)f(x);});};
set([](HeadsetGame& x){x.state=Grab::busy;x.done=0;x.note="Copying its progress";});
ULONGLONG told=0;
std::string trouble=bringProgress(serial,g,[&](long long n){
if(GetTickCount64()-told>60){told=GetTickCount64();set([&](HeadsetGame& x){x.done=x.bytes*n/std::max(1LL,g.progress);});}
});
set([&](HeadsetGame& x){x.state=Grab::added;x.done=0;x.note=trouble.empty()?"its progress is here now":trouble;});
}
static std::string takeProgress(const std::string& serial,const HeadsetGame& g,const std::function<void(long long)>& moved){
fs::path place=progressPlace(g.package),kept=home()/L"headset-save-before"/path8(g.package);
std::string root="/sdcard/Android/data/"+g.package,out;
std::error_code ec;
if(!clean(g.package)||!fs::exists(place,ec))return "There is no progress on this PC yet.";
if(!run(serial,"[ -d "+root+" ] && echo yes; am force-stop "+g.package+"; find "+root+" -type f ! -path '*/cache/*' -exec stat -c '%s %n' {} + 2>/dev/null",out))return "The headset disconnected.";
auto found=lines(out);
if(found.empty()||found[0]!="yes")return "Open the game on the headset once first.";
fs::remove_all(kept,ec);
for(auto& l:found){
size_t e=l.find(' ');
if(e==std::string::npos||l.find_first_not_of("0123456789")!=e)continue;
std::string from=l.substr(e+1);
if(!from.starts_with(root+"/"))continue;
fs::path rel;
std::string rest=from.substr(root.size()+1);
bool fine=true;
for(size_t p=0;p<rest.size();){
size_t a=std::min(rest.find('/',p),rest.size());
std::string part=rest.substr(p,a-p);
if(part.empty()||part=="."||part=="..")fine=false;
rel/=wide(leaf(part));
p=a+1;
}
if(!fine||rel.empty())continue;
fs::create_directories((kept/rel).parent_path(),ec);
std::string trouble=pull(serial,from,kept/rel,strtoll(l.c_str(),nullptr,10),[](long long){return true;});
if(!trouble.empty())return "The Quest's own save could not be copied first, so nothing was changed.";
}
long long done=0,total=1;
std::vector<fs::path> files;
for(auto& f:fs::recursive_directory_iterator(place,fs::directory_options::skip_permission_denied,ec)){
std::error_code e;
if(!f.is_regular_file(e))continue;
if(utf8(*f.path().lexically_relative(place).begin())=="cache")continue;
files.push_back(f.path());
total+=(long long)f.file_size(e);
}
for(auto& f:files){
std::u8string rel=f.lexically_relative(place).generic_u8string();
std::string trouble=push(serial,f,root+"/"+std::string(rel.begin(),rel.end()));
if(!trouble.empty())return trouble+" The Quest's old save is kept in the games folder, under headset-save-before.";
std::error_code e;
done+=(long long)fs::file_size(f,e);
moved(done*1000/total);
}
return files.empty()?"There is no progress on this PC yet.":"";
}
static void giveProgress(const std::string& serial,HeadsetGame g){
auto set=[&](auto f){change([&](Headset& h){for(auto& x:h.games)if(x.package==g.package)f(x);});};
set([](HeadsetGame& x){x.state=Grab::busy;x.done=0;x.note="Sending progress to the headset";});
ULONGLONG told=0;
std::string trouble=takeProgress(serial,g,[&](long long part){
if(GetTickCount64()-told>60){told=GetTickCount64();set([&](HeadsetGame& x){x.done=x.bytes*part/1000;});}
});
set([&](HeadsetGame& x){x.state=Grab::added;x.done=0;x.note=trouble.empty()?"its progress is on the Quest now":trouble;});
}
static void fetchGame(const std::string& serial,HeadsetGame g){
auto set=[&](auto f){change([&](Headset& h){for(auto& x:h.games)if(x.package==g.package)f(x);});};
auto end=[&](Grab state,const std::string& note){set([&](HeadsetGame& x){x.state=state;x.note=note;x.done=0;x.asked=false;});};
fs::path folder=home()/L"headset"/wide(g.package);
std::error_code ec;
fs::remove_all(home()/L"headset",ec);
auto space=fs::space(home(),ec);
if(!ec&&space.available<(uint64_t)g.bytes*3/2+(2ull<<30)){end(Grab::full,"");return;}
fs::create_directories(folder/wide(g.package),ec);
set([](HeadsetGame& x){x.state=Grab::busy;x.done=0;x.note="Copying from the headset";});
std::vector<fs::path> splits;
std::string trouble;
ULONGLONG told=0;
long long done=0;
for(auto& [from,size]:g.files){
bool apk=from.ends_with(".apk");
fs::path to=(apk?folder:folder/wide(g.package))/wide(leaf(from));
if(apk&&to.filename()!=L"base.apk")splits.push_back(to);
trouble=pull(serial,from,to,size,[&](long long n){
done+=n;
if(GetTickCount64()-told>60){told=GetTickCount64();set([&](HeadsetGame& x){x.done=done;});}
return !banned()||done%(64<<20);
});
if(!trouble.empty())break;
}
if(trouble.empty()){
set([&](HeadsetGame& x){x.done=x.bytes;x.note="Adding it to the library";});
bool fresh=libraryCode(g.package)<0;
std::vector<std::string> gripes;
auto names=addGames({folder},[](const std::string&,float){},gripes);
if(names.empty())trouble=gripes.empty()?"It could not be added.":gripes[0];
else{
keepSplits(g.package,splits);
if(fresh)putInFolder(g.package,directFolder());
remember(g.package,g.code);
std::error_code e2;
if(g.progress&&!fs::exists(progressPlace(g.package),e2)){
set([](HeadsetGame& x){x.note="Copying its progress";});
std::string sad=bringProgress(serial,g,[](long long){});
if(!sad.empty())g.note=sad;
else g.note="with its progress";
}else g.note.clear();
}
}
fs::remove_all(home()/L"headset",ec);
if(!trouble.empty()){end(Grab::failed,trouble);return;}
set([&](HeadsetGame& x){x.name=loadGame(g.package,L"name");});
end(Grab::added,g.note);
added(g.package);
}
static void link(Link l,const std::string& name="",const std::string& trouble=""){
bool same;
{
std::lock_guard<std::mutex> g(door);
same=seen.link==l&&seen.name==name&&seen.trouble==trouble;
}
if(!same)change([&](Headset& h){
h.link=l;
h.name=name;
h.trouble=trouble;
if(l!=Link::ready&&l!=Link::reading){h.games.clear();h.serial.clear();}
});
}
static bool look(){
Plug plug=plugged();
if(!plug.there&&!tabOpen&&!(headsetPaired()&&headset().link==Link::ready)){link(Link::none);return false;}
if(!online()){link(usbToolReady()?plug.there?Link::joining:Link::none:Link::tool,"",plug.there?"plugged":"");return plug.there;}
std::string devices,serial,out;
bool locked=false,joining=false;
{
Wire w;
if(w.open()&&w.ask("host:devices"))devices=w.block();
}
if(headsetPaired()&&devices.find("_adb-tls-connect")==std::string::npos)reach();
static ULONGLONG tried;
if(tabOpen&&devices.find('\t')==std::string::npos&&GetTickCount64()-tried>15000){
std::string last;
std::ifstream(addressFile(),std::ios::binary)>>last;
if(homeAddress(last))dial(last);
tried=GetTickCount64();
}
for(auto& l:lines(devices)){
size_t t=l.find('\t');
if(t==std::string::npos)continue;
std::string id=l.substr(0,t),state=l.substr(t+1);
if(state=="unauthorized")locked=true;
else if(state!="device")joining=true;
else if(serial.empty()){
if(id==headset().serial){serial=id;continue;}
if(run(id,"getprop ro.product.manufacturer; getprop ro.product.model; pm has-feature android.hardware.vr.headtracking && echo headset",out)){
auto l=lines(out);
if(l.size()<2)continue;
bool vr=l.size()>2;
for(auto n:{"Oculus","Meta","Pico"})vr|=!lstrcmpiA(l[0].c_str(),n);
if(!vr)continue;
serial=id;
change([&](Headset& h){h.serial=id;h.name=l[1];h.trouble.clear();h.games.clear();h.link=Link::reading;});
}
}
}
if(serial.empty()){
link(locked?Link::locked:joining||(plug.door&&!plug.broken)?Link::joining:plug.door?Link::driver:plug.there?Link::off:Link::none);
return plug.there||locked||joining||headsetPaired();
}
static std::string listed;
static ULONGLONG when;
Headset now=headset();
if(now.link==Link::reading||listed!=serial||GetTickCount64()-when>20000){
std::vector<HeadsetGame> fresh;
if(!list(serial,fresh)){link(Link::joining);return true;}
learn(serial);
auto before=grabbed();
for(auto& g:fresh){
for(auto& old:now.games)if(old.package==g.package&&old.code==g.code){g.name=old.name;g.note=old.note;g.state=old.state;}
sort(g,before);
}
std::sort(fresh.begin(),fresh.end(),[](auto& a,auto& b){return a.vr!=b.vr?a.vr:a.bytes<b.bytes;});
listed=serial;
when=GetTickCount64();
change([&](Headset& h){h.games=fresh;h.link=Link::ready;});
for(auto& g:fresh)if(g.state==Grab::waiting||g.state==Grab::unpriced||g.state==Grab::removed||g.state==Grab::flat){
if(!now.games.empty()&&g.state!=Grab::unpriced&&std::any_of(now.games.begin(),now.games.end(),[&](auto& o){return o.package==g.package;}))continue;
price(g);
change([&](Headset& h){for(auto& x:h.games)if(x.package==g.package){x.name=g.name;x.note=g.note;x.state=g.state;}});
}
}
if(std::error_code ec;fs::exists(awakeFile(),ec)&&!FindWindowW(L"apkvrGame",nullptr))headsetSleepAgain();
{
HeadsetGame give;
{
std::lock_guard<std::mutex> g(door);
for(auto& x:seen.games)if(given.count(x.package)&&x.state==Grab::added){give=x;break;}
given.erase(give.package);
}
if(!give.package.empty()){giveProgress(serial,give);headsetEvent();return true;}
}
bool itself=setting(L"direct",1);
HeadsetGame next;
{
HeadsetGame want;
{
std::lock_guard<std::mutex> g(door);
for(auto& x:seen.games)if(wanted.count(x.package)&&x.state==Grab::added){want=x;break;}
wanted.erase(want.package);
}
if(!want.package.empty()){fetchProgress(serial,want);headsetEvent();return true;}
}
{
std::lock_guard<std::mutex> g(door);
for(auto& x:seen.games)if(asked.count(x.package)&&x.state!=Grab::paid&&x.state!=Grab::added){next=x;break;}
if(next.package.empty()&&itself)for(auto& x:seen.games)if(x.state==Grab::waiting){next=x;break;}
asked.erase(next.package);
}
if(next.package.empty())return true;
if(next.state!=Grab::waiting){
price(next);
if(next.state==Grab::paid||next.state==Grab::unpriced){change([&](Headset& h){for(auto& x:h.games)if(x.package==next.package){x.state=next.state;x.note=next.note;}});return true;}
}
fetchGame(serial,next);
headsetEvent();
return true;
}
void watchHeadset(std::function<void()> onChange,std::function<void(const std::string&)> onAdded){
changed=std::move(onChange);
added=std::move(onAdded);
bell=CreateEventW(nullptr,FALSE,TRUE,nullptr);
std::thread([]{
WSADATA w;
WSAStartup(MAKEWORD(2,2),&w);
bool busy=true;
for(;;){
WaitForSingleObject(bell,busy||tabOpen?2000:INFINITE);
if(banned()){link(Link::none);busy=false;continue;}
try{busy=look();}catch(const std::exception&){busy=true;}
}
}).detach();
}
