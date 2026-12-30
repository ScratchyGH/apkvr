#include "engine.h"
#include "headset.h"
#include "store.h"
#include "care.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <ctime>
#include <set>
#include <stdexcept>
template<class T>static T lazy(const wchar_t* dll,const char* name){return (T)(void*)GetProcAddress(LoadLibraryW(dll),name);}
#define WinHttpCloseHandle lazy<decltype(&WinHttpCloseHandle)>(L"winhttp.dll","WinHttpCloseHandle")
#define WinHttpConnect lazy<decltype(&WinHttpConnect)>(L"winhttp.dll","WinHttpConnect")
#define WinHttpOpen lazy<decltype(&WinHttpOpen)>(L"winhttp.dll","WinHttpOpen")
#define WinHttpOpenRequest lazy<decltype(&WinHttpOpenRequest)>(L"winhttp.dll","WinHttpOpenRequest")
#define WinHttpQueryHeaders lazy<decltype(&WinHttpQueryHeaders)>(L"winhttp.dll","WinHttpQueryHeaders")
#define WinHttpReadData lazy<decltype(&WinHttpReadData)>(L"winhttp.dll","WinHttpReadData")
#define WinHttpReceiveResponse lazy<decltype(&WinHttpReceiveResponse)>(L"winhttp.dll","WinHttpReceiveResponse")
#define WinHttpSendRequest lazy<decltype(&WinHttpSendRequest)>(L"winhttp.dll","WinHttpSendRequest")
#define BCryptCloseAlgorithmProvider lazy<decltype(&BCryptCloseAlgorithmProvider)>(L"bcrypt.dll","BCryptCloseAlgorithmProvider")
#define BCryptCreateHash lazy<decltype(&BCryptCreateHash)>(L"bcrypt.dll","BCryptCreateHash")
#define BCryptDestroyHash lazy<decltype(&BCryptDestroyHash)>(L"bcrypt.dll","BCryptDestroyHash")
#define BCryptFinishHash lazy<decltype(&BCryptFinishHash)>(L"bcrypt.dll","BCryptFinishHash")
#define BCryptHashData lazy<decltype(&BCryptHashData)>(L"bcrypt.dll","BCryptHashData")
#define BCryptOpenAlgorithmProvider lazy<decltype(&BCryptOpenAlgorithmProvider)>(L"bcrypt.dll","BCryptOpenAlgorithmProvider")
static const char* coreVersion="refract-1.0.2-14";
static const wchar_t* imageUrl=L"/android/repository/sys-img/android/arm64-v8a-34_r04.zip";
static const char* imageHash="d9f2011131919abe952814e041f16f317242c3fa";
static const uint64_t imageSize=705115396;
std::wstring wide(const std::string& s){
int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
std::wstring o(n,0);
MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),o.data(),n);
return o;
}
std::string narrow(const std::wstring& s){
int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
std::string o(n,0);
WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),o.data(),n,nullptr,nullptr);
return o;
}
static fs::path self(){
std::wstring p(32768,0);
p.resize(GetModuleFileNameW(nullptr,p.data(),(DWORD)p.size()));
return p;
}
fs::path home(){
static fs::path p=[]{
wchar_t v[32768];
DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",v,32768);
fs::path p=n&&n<32768?fs::path(std::wstring(v,n))/L"apkvr":self().parent_path()/L"apkvr-data";
std::error_code ec;
for(auto d:{L"games",L"apps",L"obb",L"logs",L"data"})fs::create_directories(p/d,ec);
return p;
}();
return p;
}
static fs::path settingsFile(){return home()/L"apkvr.ini";}
static fs::path gameFile(const std::string& package){return home()/L"games"/path8(package+".ini");}
static std::mutex cacheLock;
static std::map<std::wstring,std::wstring> cache;
void forget(){
std::lock_guard<std::mutex> g(cacheLock);
cache.clear();
}
static std::wstring readIni(const fs::path& file,const wchar_t* part,const wchar_t* key){
std::wstring id=file.wstring()+L"|"+key;
std::lock_guard<std::mutex> g(cacheLock);
auto i=cache.find(id);
if(i!=cache.end())return i->second;
wchar_t v[2048]{};
GetPrivateProfileStringW(part,key,L"",v,2048,file.c_str());
return cache[id]=v;
}
static void writeIni(const fs::path& file,const wchar_t* part,const wchar_t* key,const wchar_t* chosen){
WritePrivateProfileStringW(part,key,chosen,file.c_str());
std::lock_guard<std::mutex> g(cacheLock);
cache[file.wstring()+L"|"+key]=chosen;
}
int setting(const wchar_t* key,int fallback){
std::wstring v=readIni(settingsFile(),L"apkvr",key);
return v.empty()?fallback:_wtoi(v.c_str());
}
void saveSetting(const wchar_t* key,int v){writeIni(settingsFile(),L"apkvr",key,std::to_wstring(v).c_str());}
void resetSettings(){
std::error_code ec;
fs::remove(settingsFile(),ec);
forget();
}
static std::wstring escape(const std::string& s){
std::wstring o;
wchar_t b[8];
for(wchar_t c:wide(s)){
if(c>=32&&c<127&&c!=L'%')o+=c;
else{swprintf(b,8,L"%%%04X",(unsigned)c);o+=b;}
}
return o;
}
static std::string unescape(const std::wstring& s){
std::wstring o;
for(size_t i=0;i<s.size();i++){
if(s[i]==L'%'&&i+4<s.size()){o+=(wchar_t)wcstoul(s.substr(i+1,4).c_str(),nullptr,16);i+=4;}
else o+=s[i];
}
return narrow(o);
}
void saveGame(const std::string& package,const wchar_t* key,const std::string& v){writeIni(gameFile(package),L"game",key,escape(v).c_str());}
std::string loadGame(const std::string& package,const wchar_t* key){return unescape(readIni(gameFile(package),L"game",key));}
bool elevated(){
HANDLE token;
if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
DWORD size=0,level=0;
GetTokenInformation(token,TokenIntegrityLevel,nullptr,0,&size);
std::vector<BYTE> b(size);
if(size&&GetTokenInformation(token,TokenIntegrityLevel,b.data(),size,&size)){
PSID sid=((TOKEN_MANDATORY_LABEL*)b.data())->Label.Sid;
level=*GetSidSubAuthority(sid,*GetSidSubAuthorityCount(sid)-1);
}
CloseHandle(token);
return level>=SECURITY_MANDATORY_HIGH_RID;
}
fs::path core(){return home()/path8(std::string("core-")+coreVersion);}
fs::path android(){return home()/L"android-14";}
fs::path logFile(const std::string& package){return home()/L"logs"/path8(package+".log");}
static bool coreReady(){
std::error_code ec;
return fs::exists(core()/L"ready",ec);
}
bool ready(){
std::error_code ec;
return fs::exists(android()/L"ready",ec);
}
static void extract(Zip& zip,const std::vector<const Entry*>& list,const fs::path& target,size_t cut,const std::string& label,const Tell& tell){
uint64_t total=1,done=0;
for(auto* e:list)total+=e->size;
for(auto* e:list){
if(e->name.empty()||e->name.back()=='/')continue;
fs::path out=(target/path8(e->name.substr(cut))).lexically_normal();
auto inside=out.lexically_relative(target);
if(inside.empty()||*inside.begin()==L"..")throw std::runtime_error("The archive names a file outside its folder.");
fs::create_directories(out.parent_path());
std::ofstream f(out,std::ios::binary|std::ios::trunc);
if(!f)throw std::runtime_error("Could not write "+utf8(out)+". Check free space and antivirus.");
zip.read(*e,[&](const char* p,size_t n){
f.write(p,(std::streamsize)n);
done+=n;
tell(label,(float)done/total);
return (bool)f;
});
f.close();
if(!f)throw std::runtime_error("Disk full or not writable.");
}
}
static void spread(const fs::path& archive,const std::vector<const Entry*>& list,const fs::path& target,size_t cut,const std::string& label,const Tell& tell){
uint64_t total=1;
for(auto* e:list)total+=e->size;
unsigned hands=std::clamp(std::thread::hardware_concurrency(),1u,6u);
hands=std::min<unsigned>(hands,(unsigned)std::max<size_t>(1,list.size()));
auto sorted=list;
std::sort(sorted.begin(),sorted.end(),[](auto* a,auto* b){return a->size>b->size;});
if(hands<2||total<(4u<<20)){
Zip zip(archive);
extract(zip,list,target,cut,label,tell);
return;
}
std::atomic<size_t> next{0};
std::atomic<uint64_t> done{0};
std::mutex talk;
std::exception_ptr trouble;
std::vector<std::thread> crew;
for(unsigned i=0;i<hands;i++)crew.emplace_back([&]{
try{
Zip zip(archive);
for(size_t n;(n=next++)<sorted.size();){
uint64_t base=0;
extract(zip,{sorted[n]},target,cut,label,[&](const std::string&,float part){
uint64_t now=(uint64_t)(part*(sorted[n]->size+1));
if(now>base){done+=now-base;base=now;}
if(std::unique_lock<std::mutex> g(talk,std::try_to_lock);g)tell(label,(float)((double)done/total));
});
}
}catch(...){
std::lock_guard<std::mutex> g(talk);
if(!trouble)trouble=std::current_exception();
next=sorted.size();
}
});
for(auto& t:crew)t.join();
if(trouble)std::rethrow_exception(trouble);
}
static void mendCore(){
Zip zip(self());
std::vector<const Entry*> gone;
for(auto& e:zip.entries){
if(e.name.rfind("core/",0)||e.name.back()=='/')continue;
std::error_code ec;
if(fs::file_size(core()/path8(e.name.substr(5)),ec)!=e.size||ec)gone.push_back(&e);
}
if(gone.empty())return;
extract(zip,gone,core(),5,"Repairing the engine",[](const std::string&,float){});
}
static void unpackCore(const Tell& tell){
if(coreReady()){mendCore();return;}
std::error_code ec;
for(auto& old:fs::directory_iterator(home(),ec)){
std::string n=utf8(old.path().filename());
if(n.rfind("core-",0)==0||n=="engine")fs::remove_all(old.path(),ec);
}
Zip zip(self());
std::vector<const Entry*> list;
for(auto& e:zip.entries)if(e.name.rfind("core/",0)==0)list.push_back(&e);
if(list.empty())throw std::runtime_error("apkvr.exe is incomplete. Download it again.");
spread(self(),list,core(),5,"Unpacking the engine",tell);
std::ofstream(core()/L"ready")<<coreVersion;
std::thread([]{shrinkFolder(core()/L"jdk"/L"lib");}).detach();
}
static std::string digest(const fs::path& file,const wchar_t* kind=L"SHA1",int length=20){
BCRYPT_ALG_HANDLE a=nullptr;
BCRYPT_HASH_HANDLE h=nullptr;
unsigned char out[32]{};
if(BCryptOpenAlgorithmProvider(&a,kind,nullptr,0))return "";
if(!BCryptCreateHash(a,&h,nullptr,0,nullptr,0,0)){
std::ifstream in(file,std::ios::binary);
std::vector<char> b(1<<20);
while(in.read(b.data(),(std::streamsize)b.size()),in.gcount())BCryptHashData(h,(PUCHAR)b.data(),(ULONG)in.gcount(),0);
BCryptFinishHash(h,out,length,0);
BCryptDestroyHash(h);
}
BCryptCloseAlgorithmProvider(a,0);
std::string s;
char t[3];
for(int i=0;i<length;i++){snprintf(t,3,"%02x",out[i]);s+=t;}
return s;
}
static bool fetch(const wchar_t* host,const wchar_t* url,uint64_t total,const char* what,const fs::path& target,uint64_t have,const Tell& tell){
HINTERNET web=WinHttpOpen(L"apkvr",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),line=web?WinHttpConnect(web,host,INTERNET_DEFAULT_HTTPS_PORT,0):nullptr,ask=line?WinHttpOpenRequest(line,L"GET",url,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE):nullptr;
std::wstring range=L"Range: bytes="+std::to_wstring(have)+L"-";
DWORD answer=0,size=4;
bool ok=ask&&WinHttpSendRequest(ask,have?range.c_str():nullptr,have?(DWORD)-1:0,nullptr,0,0,0)&&WinHttpReceiveResponse(ask,nullptr)&&WinHttpQueryHeaders(ask,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&answer,&size,nullptr)&&(answer==200||answer==206);
if(ok){
if(answer==200)have=0;
std::ofstream f(target,std::ios::binary|(have?std::ios::app:std::ios::trunc));
std::vector<char> b(1<<18);
DWORD got=0;
while((ok=WinHttpReadData(ask,b.data(),(DWORD)b.size(),&got))&&got){
f.write(b.data(),got);
if(!f){ok=false;break;}
have+=got;
char label[128];
snprintf(label,128,"Downloading %s, %d of %d MB",what,(int)(have>>20),(int)(total>>20));
tell(label,(float)have/total);
}
}
for(HINTERNET h:{ask,line,web})if(h)WinHttpCloseHandle(h);
return ok&&have==total;
}
static bool fetchAll(const wchar_t* host,const wchar_t* url,uint64_t total,const char* what,const fs::path& target,const Tell& tell){
std::error_code ec;
uint64_t have=fs::file_size(target,ec);
if(ec)have=0;
for(int i=0;have!=total&&i<5;i++){
if(i)Sleep(2000);
if(have>total){fs::remove(target,ec);have=0;}
fetch(host,url,total,what,target,have,tell);
have=fs::file_size(target,ec);
if(ec)have=0;
}
return have==total;
}
void setup(const Tell& tell){
unpackCore(tell);
if(ready())return;
std::error_code ec;
fs::path zip=home()/L"android.zip",image=home()/L"system.img",stage=home()/L"android-incoming";
fs::remove(image,ec);
fs::remove_all(stage,ec);
uint64_t have=fs::file_size(zip,ec);
if(ec)have=0;
auto space=fs::space(home(),ec);
if(!ec&&space.available+have<3000ull<<20)throw std::runtime_error("Setup needs 3 GB of free space on this drive. Most of it is freed again afterwards.");
if(!fetchAll(L"dl.google.com",imageUrl,imageSize,"Android files from Google",zip,tell))throw std::runtime_error("The download stopped. Check your connection and try again. It continues where it left off.");
tell("Checking the download",1);
if(digest(zip)!=imageHash){fs::remove(zip,ec);throw std::runtime_error("The download was damaged. Try again.");}
{
Zip z(zip);
const Entry* e=nullptr;
for(auto& x:z.entries)if(x.name.ends_with("/system.img"))e=&x;
if(!e)throw std::runtime_error("The download was damaged. Try again.");
extract(z,{e},home(),e->name.size()-10,"Unpacking Android files",tell);
}
fs::create_directories(stage);
unpackAndroid(image,stage,tell);
fs::remove_all(android(),ec);
fs::rename(stage,android());
std::ofstream(android()/L"ready")<<imageHash;
fs::remove(image,ec);
fs::remove(zip,ec);
}
bool download(const wchar_t* host,const std::wstring& path,uint64_t size,const std::string& what,const fs::path& target,const Tell& tell){return fetchAll(host,path.c_str(),size,what.c_str(),target,tell);}
std::string fileHash(const fs::path& file){return digest(file,L"SHA256",32);}
static bool isSample(const std::string& package);
static std::string low(std::string s);
long long libraryCode(const std::string& package);
static void nameObbs(const std::string& package,long long code);
struct Sample{const char *package,*name,*version,*engine,*move,*reason;long long size;const wchar_t *host,*link;const char *hash,*note;int room;bool old;};
static const Sample samples[]{
{"com.Icosa.OpenBrush","Open Brush","2.32.56","Unity","sticks","moveSpeed",308957292,L"github.com",L"/icosa-foundation/open-brush/releases/download/2.32.56/OpenBrush_Quest_2.32.56.apk","0acc94032449e42a088a56222b2c36fbed0e33d2b878fdcb7fd2ed2987b846a6","From the Open Brush project on GitHub. A free painting app, good for checking the picture and the controls.",1200,false},
{"com.drbeef.quakequest","QuakeQuest","1.4.1","","sticks","",11445639,L"github.com",L"/DrBeef/QuakeQuest/releases/download/v1.4.1/quakequest-1.4.1.apk","7dd912f1b5b37b30cc831379355c2858b6c16b3dc7f41d70d146c0b696269d70","From the QuakeQuest project on GitHub. Quake's free first episode in VR, running as a 32-bit game.",200,true},
{"dev.deadbyte.armtest","Arm Test","1.0","","arms","",822368,L"raw.githubusercontent.com",L"/ScratchyGH/apkvr/main/apps/ArmTest.apk","9d9dac4b18a20e0fa50435c2bd7180f587029ac9fcf2b6d0eb59f73ed48555ba","From ApkVR's GitHub. A small floor to test arm movement on.",50,false},
{"dev.deadbyte.armtest32","Arm Test 32","1.0","","arms","",717620,L"raw.githubusercontent.com",L"/ScratchyGH/apkvr/main/apps/ArmTest32.apk","361c5e294d65a5db42b57db107530033b938f4067921e3a6710db7c320b2158b","From ApkVR's GitHub. The same floor as a 32-bit game, to test the 32-bit engine.",50,true}};
const char* sampleNote(const std::string& package){
for(auto& s:samples)if(package==s.package)return s.note;
return "";
}
static const char* sampleFolder="Test Apks";
static fs::path foldersFile(){return home()/L"folders.txt";}
static std::mutex folderLock;
std::vector<std::string> folders(){
std::lock_guard<std::mutex> g(folderLock);
std::ifstream in(foldersFile(),std::ios::binary);
if(!in)return {sampleFolder};
std::vector<std::string> out;
for(std::string s;std::getline(in,s);){
while(!s.empty()&&s.back()=='\r')s.pop_back();
if(!s.empty())out.push_back(s);
}
return out;
}
static void writeFolders(const std::vector<std::string>& list){
std::lock_guard<std::mutex> g(folderLock);
std::ofstream f(foldersFile(),std::ios::binary|std::ios::trunc);
for(auto& s:list)f<<s<<"\n";
}
static bool same(const std::string& a,const std::string& b){return !lstrcmpiW(wide(a).c_str(),wide(b).c_str());}
static std::string freeName(std::string want,const std::vector<std::string>& list){
for(auto& c:want)if((unsigned char)c<32)c=' ';
while(!want.empty()&&want.back()==' ')want.pop_back();
while(!want.empty()&&want[0]==' ')want.erase(0,1);
if(want.empty())want="New folder";
std::string name=want;
for(int i=2;std::any_of(list.begin(),list.end(),[&](auto& s){return same(s,name);});i++)name=want+" "+std::to_string(i);
return name;
}
static std::string groupOf(const std::string& package){
std::string s=loadGame(package,L"folder");
if(s=="/")return "";
if(s.empty())for(auto& x:samples)if(package==x.package)return sampleFolder;
return s;
}
void putInFolder(const std::string& package,const std::string& folder){saveGame(package,L"folder",folder.empty()?"/":folder);}
std::string newFolder(const std::string& want){
auto list=folders();
std::string name=freeName(want,list);
list.push_back(name);
writeFolders(list);
return name;
}
static fs::path directFile(){return home()/L"direct.txt";}
std::string directName(){
std::ifstream in(directFile(),std::ios::binary);
std::string s;
std::getline(in,s);
return s.empty()?"Directly Loaded Games":s;
}
std::string directFolder(){
std::string name=directName();
auto list=folders();
if(std::find(list.begin(),list.end(),name)==list.end()){
name=newFolder("Directly Loaded Games");
std::ofstream(directFile(),std::ios::binary|std::ios::trunc)<<name;
}
return name;
}
std::string renameFolder(const std::string& from,const std::string& to){
auto list=folders(),others=list;
std::erase(others,from);
std::string name=freeName(to,others);
if(name==from)return from;
if(from==directName())std::ofstream(directFile(),std::ios::binary|std::ios::trunc)<<name;
for(auto& s:list)if(s==from)s=name;
for(auto& g:library())if(g.group==from)putInFolder(g.package,name);
writeFolders(list);
return name;
}
void deleteFolder(const std::string& name){
for(auto& g:library())if(g.group==name){
if(g.offered)saveGame(g.package,L"hidden","1");
putInFolder(g.package,"");
}
auto list=folders();
std::erase(list,name);
writeFolders(list);
}
static fs::path sampleIcon(const Sample& s){
fs::path icon=home()/L"samples"/path8(std::string(s.package)+".png");
std::error_code ec;
if(!fs::exists(icon,ec))try{
Zip zip(self());
std::vector<const Entry*> list;
for(auto& e:zip.entries)if(e.name.rfind("samples/",0)==0&&e.name.ends_with(".png"))list.push_back(&e);
extract(zip,list,home()/L"samples",8,"",[](const std::string&,float){});
}catch(const std::exception&){}
return fs::exists(icon,ec)?icon:fs::path();
}
std::string getSample(const std::string& package,const Tell& tell){
std::error_code ec;
fs::path dir=home()/L"samples",file=dir/path8(package+".apk");
fs::create_directories(dir,ec);
const Sample* pick=nullptr;
for(auto& s:samples)if(package==s.package)pick=&s;
if(!pick)throw std::runtime_error("Unknown test app.");
auto space=fs::space(home(),ec);
if(!ec&&space.available<(uint64_t)pick->room<<20)throw std::runtime_error(std::string(pick->name)+" needs "+std::to_string(pick->room)+" MB of free space on this drive.");
if(!fetchAll(pick->host,pick->link,pick->size,pick->name,file,tell))throw std::runtime_error("The download stopped. Check your connection and try again. It continues where it left off.");
tell("Checking the download",1);
if(digest(file,L"SHA256",32)!=pick->hash){fs::remove(file,ec);throw std::runtime_error("The download was damaged. Try again.");}
std::vector<std::string> bad;
auto done=addGames({file},tell,bad);
fs::remove(file,ec);
if(done.empty())throw std::runtime_error(bad.empty()?"The game could not be added.":bad[0]);
return done[0];
}
static bool hasObb(const std::string& package){
std::error_code ec;
for(auto& f:fs::directory_iterator(home()/L"obb"/path8(package),ec)){std::error_code e;if(f.is_regular_file(e))return true;}
return false;
}
std::vector<Game> library(){
std::vector<Game> out;
std::error_code ec;
for(auto& p:fs::directory_iterator(home()/L"apps",ec)){
Game g;
std::error_code e2;
g.folder=p.path();
g.package=utf8(p.path().filename());
if(!fs::exists(g.folder/L"app.properties",e2))continue;
g.bytes=(long long)fs::file_size(g.folder/L"base.apk",e2);
if(e2)g.bytes=0;
for(auto& f:fs::directory_iterator(home()/L"obb"/path8(g.package),e2)){std::error_code e3;auto n=fs::file_size(f.path(),e3);if(!e3)g.bytes+=(long long)n;}
g.name=loadGame(g.package,L"name");
if(g.name.empty())g.name=g.package;
g.version=loadGame(g.package,L"version");
g.engine=loadGame(g.package,L"engine");
g.reason=loadGame(g.package,L"reason");
g.move=loadGame(g.package,L"move");
g.found=loadGame(g.package,L"found");
g.played=strtoll(loadGame(g.package,L"played").c_str(),nullptr,10);
if(g.move.empty())g.move="sticks";
g.icon=home()/L"games"/path8(g.package+".img");
if(!fs::exists(g.icon,e2))g.icon.clear();
g.group=groupOf(g.package);
g.account=fs::exists(g.folder/L"lib"/L"arm64"/L"libovrplatformloader.so",e2);
g.old=fs::exists(g.folder/L"lib"/L"arm64"/L"libarm32.so",e2);
g.state=loadGame(g.package,L"state");
g.locked=loadGame(g.package,L"store")=="headset";
g.hours=strtoll(loadGame(g.package,L"seconds").c_str(),nullptr,10);
g.favourite=loadGame(g.package,L"favourite")=="1";
g.lacksObb=loadGame(g.package,L"obb")=="1"&&!hasObb(g.package);
out.push_back(std::move(g));
}
for(auto& f:fs::directory_iterator(home()/L"games",ec)){
if(f.path().extension()!=L".ini")continue;
std::string id=utf8(f.path().stem()),kept=loadGame(id,L"kept");
if(kept.empty()||std::any_of(out.begin(),out.end(),[&](auto& g){return g.package==id;}))continue;
std::error_code e2;
Game g;
g.package=id;
g.name=loadGame(id,L"name");
g.version=loadGame(id,L"version");
g.engine=loadGame(id,L"engine");
g.move=loadGame(id,L"move");
g.bytes=strtoll(loadGame(id,L"keptsize").c_str(),nullptr,10);
g.kept=kept;
g.offered=true;
g.group=groupOf(id);
g.icon=home()/L"games"/path8(id+".img");
if(!fs::exists(g.icon,e2))g.icon.clear();
out.push_back(std::move(g));
}
for(auto& s:samples){
if(std::any_of(out.begin(),out.end(),[&](auto& g){return g.package==s.package;})||loadGame(s.package,L"hidden")=="1")continue;
Game g;
g.package=s.package;
g.name=s.name;
g.version=s.version;
g.engine=s.engine;
g.move=g.found=s.move;
g.reason=s.reason;
g.bytes=s.size;
g.offered=true;
g.group=groupOf(s.package);
g.icon=sampleIcon(s);
out.push_back(std::move(g));
}
std::sort(out.begin(),out.end(),[](const Game& a,const Game& b){return a.favourite!=b.favourite?a.favourite:a.played!=b.played?a.played>b.played:lstrcmpiW(wide(a.name).c_str(),wide(b.name).c_str())<0;});
return out;
}
static std::string low(std::string s){
for(auto& c:s)c=(char)tolower((unsigned char)c);
return s;
}
struct CopyState{const Tell* tell;std::string label;uint64_t done,total;};
static DWORD CALLBACK copied(LARGE_INTEGER,LARGE_INTEGER now,LARGE_INTEGER,LARGE_INTEGER,DWORD,DWORD,HANDLE,HANDLE,LPVOID p){
auto* s=(CopyState*)p;
(*s->tell)(s->label,(float)(s->done+now.QuadPart)/std::max<uint64_t>(1,s->total));
return PROGRESS_CONTINUE;
}
static void bring(const fs::path& from,const fs::path& target,CopyState& tally){
if(CreateHardLinkW(target.c_str(),from.c_str(),nullptr))return;
if(!CopyFileExW(from.c_str(),target.c_str(),copied,&tally,nullptr,0))throw std::runtime_error(GetLastError()==ERROR_DISK_FULL?"The disk is full.":"Could not copy "+utf8(from.filename())+".");
}
Child start(std::wstring command,const fs::path& folder,const fs::path& log,bool hidden){
Child c;
SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
HANDLE out=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,&sa,CREATE_ALWAYS,0,nullptr);
STARTUPINFOW s{};
s.cb=sizeof(s);
s.dwFlags=STARTF_USESTDHANDLES|(hidden?STARTF_USESHOWWINDOW:0);
s.wShowWindow=SW_HIDE;
s.hStdOutput=s.hStdError=out;
HANDLE none=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
s.hStdInput=none;
PROCESS_INFORMATION p{};
c.job=CreateJobObjectW(nullptr,nullptr);
JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
SetInformationJobObject(c.job,JobObjectExtendedLimitInformation,&limit,sizeof(limit));
bool ok=CreateProcessW(nullptr,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,folder.c_str(),&s,&p);
for(HANDLE h:{out,none})if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
if(!ok){CloseHandle(c.job);return {};}
AssignProcessToJobObject(c.job,p.hProcess);
ResumeThread(p.hThread);
CloseHandle(p.hThread);
c.running=p.hProcess;
return c;
}
void finish(Child& c){
if(!c.running)return;
TerminateJobObject(c.job,0);
WaitForSingleObject(c.running,3000);
CloseHandle(c.running);
CloseHandle(c.job);
c={};
}
static void put(const fs::path& from,const fs::path& to){
if(!CopyFileW(from.c_str(),to.c_str(),FALSE))throw std::runtime_error(GetLastError()==ERROR_DISK_FULL?"The disk is full.":"Could not write "+utf8(to.filename())+". Close the game and try again.");
}
static void placeRuntime(const fs::path& libs,bool old){
if(!old){
for(auto& f:fs::directory_iterator(core()/L"runtime"))put(f.path(),libs/f.path().filename());
return;
}
const std::string mark="libarm32g-";
std::string proxy;
{
std::ifstream in(core()/L"runtime32"/L"proxy",std::ios::binary);
proxy.assign(std::istreambuf_iterator<char>(in),{});
}
if(proxy.empty())throw std::runtime_error("The 32-bit part of the engine is missing. Download apkvr.exe again.");
std::error_code gone;
fs::remove(libs/L"libarm32g-libvulkan.so",gone);
for(auto& f:fs::directory_iterator(core()/L"runtime32"))if(f.path().filename()!=L"proxy")put(f.path(),libs/f.path().filename());
std::vector<std::string> names;
for(auto& f:fs::directory_iterator(libs))if(std::string n=utf8(f.path().filename());n.starts_with(mark))names.push_back(n.substr(mark.size()));
for(auto& n:names){
if(n=="libvulkan.so")continue;
std::ofstream f(libs/path8(n),std::ios::binary|std::ios::trunc);
f<<proxy<<"\narm32on64 proxy for "<<n;
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
}
static void writeFacts(const ApkInfo& a,const fs::path& file,const std::string& label,const std::string& apkPath){
std::ofstream f(file,std::ios::binary);
f<<"package="<<a.package<<"\nlabel="<<label<<"\nversionCode="<<a.code<<"\nversionName="<<(a.version.empty()?"1.0":a.version)<<"\napk="<<apkPath<<"\n";
for(auto& [k,v]:a.properties)f<<k<<"="<<v<<"\n";
f.close();
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
static void refreshFacts(const Game& g)try{
ApkInfo a=readApk(g.folder/L"base.apk");
if(!a.properties.count("activity"))return;
std::string label=g.name,apkPath=utf8(g.folder/L"base.apk");
for(auto& x:label)if(x=='\n'||x=='\r')x=' ';
std::replace(apkPath.begin(),apkPath.end(),'\\','/');
writeFacts(a,g.folder/L"app.properties",label,apkPath);
saveGame(g.package,L"mic",a.mic?"1":"");
saveGame(g.package,L"obb",a.obb?"1":"");
nameObbs(g.package,a.code);
if(!g.reason.empty()&&g.reason!="name")return;
bool chosen=g.move!=g.found;
saveGame(g.package,L"reason",a.reason);
saveGame(g.package,L"found",moveKey(a.move));
if(!chosen&&!isSample(g.package))saveGame(g.package,L"move",moveKey(a.move));
}catch(const std::exception&){}
static void learnGame(const Game& g){
std::string found=loadGame(g.package,L"found");
if(isSample(g.package)||!loadGame(g.package,L"reason").empty()||found.empty())return;
Move now=moveFrom(found.c_str()),better=learnMove(readLog(logFile(g.package)),now);
if(better==now)return;
bool chosen=loadGame(g.package,L"move")!=found;
saveGame(g.package,L"found",moveKey(better));
saveGame(g.package,L"reason","controls");
if(!chosen)saveGame(g.package,L"move",moveKey(better));
}
static std::string obbOwner(const fs::path& file){
std::string s=utf8(file.filename()),n=low(s);
if(!n.ends_with(".obb"))return "";
s.resize(s.size()-4);
size_t a=n.starts_with("main.")?5:n.starts_with("patch.")?6:0,b=a;
while(a&&b<s.size()&&isdigit((unsigned char)s[b]))b++;
if(!a||b==a||b>=s.size()||s[b]!='.')return "";
s=s.substr(b+1);
return s.find('.')==std::string::npos||s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._")!=std::string::npos?"":s;
}
static void nameObbs(const std::string& package,long long code){
fs::path store=home()/L"obb"/path8(package);
std::error_code ec;
for(std::string kind:{"main.","patch."}){
fs::path want=store/path8(kind+std::to_string(code)+"."+package+".obb"),have;
if(code<=0||fs::exists(want,ec))continue;
for(auto& f:fs::directory_iterator(store,ec))if(std::string n=utf8(f.path().filename());n.starts_with(kind)&&n.ends_with("."+package+".obb"))have=f.path();
if(!have.empty()&&!CreateHardLinkW(want.c_str(),have.c_str(),nullptr))fs::rename(have,want,ec);
}
}
static void placeObbs(const std::string& package,long long code,const std::vector<fs::path>& files,const Tell& tell){
fs::path store=home()/L"obb"/path8(package);
std::error_code ec;
CopyState tally{&tell,"Adding the .obb",0,0};
for(auto& f:files)tally.total+=fs::file_size(f);
auto space=fs::space(home(),ec);
if(!ec&&space.available<tally.total+(200ull<<20))throw std::runtime_error("There is not enough free space for the .obb file.");
fs::create_directories(store);
int loose=0;
for(auto& f:files){
std::string name=utf8(f.filename());
if(obbOwner(f).empty()){
std::string kind=low(name).find("patch")!=std::string::npos||loose?"patch.":"main.";
name=kind+std::to_string(std::max(1LL,code))+"."+package+".obb";
loose++;
}
fs::path half=store/path8(name+".part"),to=store/path8(name);
fs::remove(half,ec);
bring(f,half,tally);
tally.done+=fs::file_size(f);
fs::remove(to,ec);
fs::rename(half,to);
}
nameObbs(package,code);
}
void addObb(const std::string& package,const std::vector<fs::path>& files,const Tell& tell){placeObbs(package,libraryCode(package),files,tell);}
static std::string addGame(const fs::path& apk,const std::vector<fs::path>& loose,const std::vector<fs::path>& files,const std::vector<fs::path>& splits,const Tell& tell){
tell("Reading "+utf8(apk.filename()),0);
ApkInfo a=readApk(apk);
std::string abi="lib/arm64-v8a/";
{
std::vector<fs::path> parts{apk};
parts.insert(parts.end(),splits.begin(),splits.end());
int best=0;
for(auto& p:parts){
Zip zip(p);
for(auto& e:zip.entries){
int rank=e.name.starts_with("lib/arm64-v8a/")?3:e.name.starts_with("lib/armeabi-v7a/")?2:e.name.starts_with("lib/armeabi/")?1:0;
if(rank>best){best=rank;abi=e.name.substr(0,e.name.find('/',4)+1);}
}
}
if(!best)throw std::runtime_error("This APK has no ARM code, so it is not a Quest game.");
a.old=best<3;
for(auto& s:samples)if(s.old&&a.package==s.package&&!a.old){a.old=true;abi="lib/armeabi-v7a/";}
}
if(!a.properties.count("activity"))throw std::runtime_error("This APK has nothing to start. If it came in several parts, add the main one.");
std::vector<std::pair<fs::path,std::string>> extras;
std::set<std::string> seen;
std::string id=low(a.package);
for(auto& f:files){
std::string name=utf8(f.filename()),n=low(name);
bool own=low(utf8(f.parent_path().filename()))==id,obb=n.ends_with("."+id+".obb");
if((!own&&!obb)||n.ends_with(".apk")||n.ends_with(".part")||!seen.insert(n).second)continue;
extras.push_back({f,name});
}
fs::path folder=home()/L"apps"/path8(a.package),stage=home()/L"incoming",work=home()/L"incoming-work",store=home()/L"obb"/path8(a.package),libs=stage/L"lib"/L"arm64";
std::error_code ec;
fs::remove_all(stage,ec);
fs::remove_all(work,ec);
fs::create_directories(libs);
fs::create_directories(work);
CopyState tally{&tell,"Adding "+a.label,0,fs::file_size(apk)};
for(auto& d:extras)tally.total+=fs::file_size(d.first);
bring(apk,stage/L"base.apk",tally);
tally.done+=fs::file_size(apk);
std::vector<fs::path> dex;
{
Zip zip(apk);
std::vector<const Entry*> native,code;
for(auto& e:zip.entries){
if(!a.old&&e.name.starts_with(abi)&&e.name.ends_with(".so"))native.push_back(&e);
if(e.name.starts_with("classes")&&e.name.ends_with(".dex"))code.push_back(&e);
}
std::sort(code.begin(),code.end(),[](auto* x,auto* y){return atoi(x->name.c_str()+7)<atoi(y->name.c_str()+7);});
spread(apk,native,libs,abi.size(),"Adding "+a.label,tell);
extract(zip,code,work,0,"Adding "+a.label,tell);
for(auto* e:code)dex.push_back(work/path8(e->name));
}
{
std::vector<fs::path> parts=splits;
if(a.old)parts.push_back(apk);
for(auto& p:parts){
Zip zip(p);
std::vector<const Entry*> list;
for(auto& e:zip.entries)if(e.name.starts_with(abi)&&e.name.ends_with(".so"))list.push_back(&e);
fs::path raw=work/L"libs";
fs::create_directories(raw);
extract(zip,list,raw,abi.size(),"Adding "+a.label,tell);
for(auto& f:fs::directory_iterator(raw))fs::rename(f.path(),libs/path8((a.old?"libarm32g-":"")+utf8(f.path().filename())));
}
fs::remove_all(work/L"libs",ec);
}
placeRuntime(libs,a.old);
std::vector<fs::path> made;
for(auto& f:fs::directory_iterator(libs))made.push_back(f.path());
for(auto& f:made){
std::string n=utf8(f.filename());
if(!n.starts_with("lib")||!n.ends_with(".so")||n.starts_with("libarm32"))continue;
fs::path to=libs/path8(n.substr(3,n.size()-6));
if(!CreateHardLinkW(to.c_str(),f.c_str(),nullptr))fs::copy_file(f,to,fs::copy_options::skip_existing,ec);
}
tell("Converting "+a.label+" for this PC",0.5f);
auto q=[](const fs::path& p){return L" \""+p.wstring()+L"\"";};
fs::path c=core(),log=home()/L"logs"/path8(a.package+".install.log");
std::wstring command=q(c/L"jdk"/L"bin"/L"java.exe").substr(1)+L" -XX:+UseSerialGC"+L" \"-Drefract.shim="+(c/L"build-native"/L"java"/L"refract-android.jar").wstring()+L"\" -cp \""+(c/L"convert"/L"prepare.jar").wstring()+L";"+(c/L"convert").wstring()+L"\\*\" Prepare"+q(work)+q(stage/L"classes.jar")+q(c/L"convert"/L"driver.jar");
for(auto& d:dex)command+=q(d);
SetEnvironmentVariableW(L"JAVA_TOOL_OPTIONS",nullptr);
SetEnvironmentVariableW(L"_JAVA_OPTIONS",nullptr);
Child java=start(command,work,log);
if(!java.running)throw std::runtime_error("The converter could not start. Your antivirus may have blocked it.");
WaitForSingleObject(java.running,INFINITE);
DWORD code=1;
GetExitCodeProcess(java.running,&code);
finish(java);
fs::remove_all(work,ec);
if(code||!fs::exists(stage/L"classes.jar",ec)){fs::remove_all(stage,ec);throw std::runtime_error("Its Android code could not be converted. Details are in logs\\"+a.package+".install.log.");}
std::string apkPath=utf8(folder/L"base.apk");
std::replace(apkPath.begin(),apkPath.end(),'\\','/');
std::string label=a.label;
for(auto& x:label)if(x=='\n'||x=='\r')x=' ';
{
writeFacts(a,stage/L"app.properties",label,apkPath);
}
if(!extras.empty()){
fs::create_directories(store);
for(auto& d:extras){
fs::path to=store/path8(d.second);
fs::remove(to,ec);
bring(d.first,to,tally);
tally.done+=fs::file_size(d.first);
}
}
fs::remove_all(folder,ec);
fs::rename(stage,folder);
if(!a.icon.empty())try{
Zip zip(apk);
if(auto* e=zip.find(a.icon)){
std::string bytes=zip.text(*e,32u<<20);
std::ofstream(home()/L"games"/path8(a.package+".img"),std::ios::binary).write(bytes.data(),(std::streamsize)bytes.size());
}
}catch(const std::exception&){}
bool chosen=!loadGame(a.package,L"move").empty()&&loadGame(a.package,L"move")!=loadGame(a.package,L"found");
saveGame(a.package,L"name",label);
saveGame(a.package,L"version",a.version);
saveGame(a.package,L"engine",a.engine);
saveGame(a.package,L"reason",a.reason);
saveGame(a.package,L"found",moveKey(a.move));
saveGame(a.package,L"core",coreVersion);
if(!loose.empty())placeObbs(a.package,a.code,loose,tell);
nameObbs(a.package,a.code);
saveGame(a.package,L"obb",a.obb?"1":"");
saveGame(a.package,L"mic",a.mic?"1":"");
saveGame(a.package,L"state","");
std::thread([folder]{Sleep(4000);shrinkFolder(folder);}).detach();
if(!chosen)saveGame(a.package,L"move",moveKey(a.move));
for(auto& s:samples)if(a.package==s.package&&loadGame(a.package,L"played").empty())saveGame(a.package,L"move",s.move);
return a.package;
}
static const char* blocked="This PC is banned from ApkVR for adding paid games.";
static std::string warn(const std::vector<std::string>& paid,const std::string& games){
if(paid.empty())return "";
int n=addStrike(games);
std::string s;
for(auto& p:paid)s+=(s.empty()?"":"\n")+p;
s+=n>=3?"\nStrike 3 of 3. This PC is now banned from ApkVR.":"\nStrike "+std::to_string(n)+" of 3. At 3, this PC is banned from ApkVR.";
return s;
}
static bool isSample(const std::string& package){
for(auto& s:samples)if(package==s.package)return true;
return false;
}
static bool allowed(const std::string& package,std::string& price){
if(isSample(package)||!loadGame(package,L"store").empty())return true;
Price p=storePrice(package,price);
if(p==Price::free)saveGame(package,L"store","free");
if(p==Price::absent)saveGame(package,L"store","absent");
if(p!=Price::paid)return true;
if(headsetProof(package)!=Proof::owned&&!headsetKnows(package))return false;
saveGame(package,L"store","headset");
return true;
}
bool gamePaid(const std::string& package,std::string& price,std::string& name,bool& known){
known=true;
if(isSample(package)||!loadGame(package,L"store").empty())return false;
Price p=storePrice(package,price,&name);
known=p!=Price::unknown;
return p==Price::paid;
}
fs::path usbTool(){return home()/L"adb"/L"adb.exe";}
bool usbToolReady(){
std::error_code ec;
return fs::exists(home()/L"adb"/L"ready",ec);
}
void getUsbTool(const Tell& tell){
if(usbToolReady())return;
std::error_code ec;
fs::path zip=home()/L"adb.zip",folder=home()/L"adb";
if(!fetchAll(L"dl.google.com",L"/android/repository/platform-tools_r37.0.4-win.zip",8186951,"Google's USB tool",zip,tell))throw std::runtime_error("The download stopped. Check your connection and try again.");
if(digest(zip,L"SHA256",32)!="03970b47fa3fa4115287c1ed1a47226bbee4d7af467abf42b31ddcdbac02722a"){fs::remove(zip,ec);throw std::runtime_error("The download was damaged. Try again.");}
{
Zip z(zip);
std::vector<const Entry*> list;
for(auto n:{"adb.exe","AdbWinApi.dll","AdbWinUsbApi.dll","NOTICE.txt"})if(auto* e=z.find(std::string("platform-tools/")+n))list.push_back(e);
if(list.size()!=4)throw std::runtime_error("The download was damaged. Try again.");
extract(z,list,folder,15,"Unpacking Google's USB tool",tell);
}
std::ofstream(folder/L"ready")<<"37.0.4";
fs::remove(zip,ec);
}
long long libraryCode(const std::string& package){
std::ifstream in(home()/L"apps"/path8(package)/L"app.properties",std::ios::binary);
if(!in)return -1;
for(std::string s;std::getline(in,s);)if(s.starts_with("versionCode="))return strtoll(s.c_str()+12,nullptr,10);
return 0;
}
static std::vector<fs::path> filesIn(const fs::path& folder){
std::vector<fs::path> out;
std::error_code ec;
for(auto& f:fs::directory_iterator(folder,ec))out.push_back(f.path());
return out;
}
void keepSplits(const std::string& package,const std::vector<fs::path>& splits){
fs::path to=home()/L"apps"/path8(package)/L"splits";
std::error_code ec;
fs::remove_all(to,ec);
if(splits.empty())return;
fs::create_directories(to,ec);
for(auto& f:splits)fs::rename(f,to/f.filename(),ec);
}
bool severalFiles(const Game& g){return !filesIn(home()/L"obb"/path8(g.package)).empty()||!filesIn(g.folder/L"splits").empty();}
void saveApk(const Game& g,const fs::path& target,const Tell& tell){
auto splits=filesIn(g.folder/L"splits"),extras=filesIn(home()/L"obb"/path8(g.package));
CopyState tally{&tell,"Saving "+g.name,0,0};
for(auto& f:splits)tally.total+=fs::file_size(f);
for(auto& f:extras)tally.total+=fs::file_size(f);
tally.total+=fs::file_size(g.folder/L"base.apk");
auto save=[&](const fs::path& from,const fs::path& to){
if(!CopyFileExW(from.c_str(),to.c_str(),copied,&tally,nullptr,0))throw std::runtime_error(GetLastError()==ERROR_DISK_FULL?"The disk is full.":"Could not save "+utf8(to.filename())+" there.");
tally.done+=fs::file_size(from);
};
if(splits.empty()&&extras.empty()){save(g.folder/L"base.apk",target);return;}
fs::create_directories(target);
save(g.folder/L"base.apk",target/(target.filename().wstring()+L".apk"));
for(auto& f:splits)save(f,target/f.filename());
if(!extras.empty())fs::create_directories(target/path8(g.package));
for(auto& f:extras)save(f,target/path8(g.package)/f.filename());
}
std::string playerName(){return loadGame("_all",L"player");}
void setPlayerName(const std::string& name){
std::string s;
for(char c:name)if(s.size()<20&&(isalnum((unsigned char)c)||c=='_'||c=='-'||c=='.'))s+=c;
saveGame("_all",L"player",s);
}
fs::path cloudRoot(){
std::error_code ec;
if(fs::path p=path8(loadGame("_all",L"cloud"));!p.empty()&&fs::is_directory(p,ec))return p;
for(auto name:{L"OneDrive",L"OneDriveConsumer",L"OneDriveCommercial"}){
wchar_t b[1024];
DWORD n=GetEnvironmentVariableW(name,b,1024);
if(n&&n<1024&&fs::is_directory(b,ec))return b;
}
return {};
}
std::string cloudName(const fs::path& root){
std::string s=low(utf8(root));
return s.find("onedrive")!=std::string::npos?"OneDrive":s.find("my drive")!=std::string::npos||s.find("google")!=std::string::npos?"Google Drive":s.find("dropbox")!=std::string::npos?"Dropbox":utf8(root.has_filename()?root.filename():root);
}
static uint64_t weight(const fs::path& p){
std::error_code ec;
if(!fs::is_directory(p,ec)){auto n=fs::file_size(p,ec);return ec?0:n;}
uint64_t n=0;
for(auto& f:fs::recursive_directory_iterator(p,ec)){std::error_code e;if(f.is_regular_file(e))n+=f.file_size(e);}
return n;
}
void keepGame(const Game& g,const fs::path& root,const Tell& tell){
bool several=severalFiles(g);
std::wstring name;
for(wchar_t c:wide(g.name))if(c>=32&&!wcschr(L"<>:\"/\\|?*",c))name+=c;
while(!name.empty()&&(name.back()==L' '||name.back()==L'.'))name.pop_back();
name+=(name.empty()?L"":L" ")+wide(g.package);
fs::path folder=root/L"ApkVR games",to=folder/(several?name:name+L".apk");
std::error_code ec;
fs::create_directories(folder,ec);
auto space=fs::space(folder,ec);
if(!ec&&space.available<(uint64_t)g.bytes+(200u<<20))throw std::runtime_error("There is not enough free space to copy "+g.name+" into that folder first. Nothing was deleted.");
fs::remove_all(to,ec);
saveApk(g,to,[&](const std::string&,float part){tell("Copying "+g.name+" to "+cloudName(root),part);});
uint64_t whole=fs::file_size(g.folder/L"base.apk");
for(auto& f:filesIn(g.folder/L"splits"))whole+=fs::file_size(f);
for(auto& f:filesIn(home()/L"obb"/path8(g.package)))whole+=fs::file_size(f);
if(weight(to)!=whole){fs::remove_all(to,ec);throw std::runtime_error("The copy of "+g.name+" was not complete, so nothing was deleted.");}
auto free0=[](const fs::path& f){
DWORD a=GetFileAttributesW(f.c_str());
if(a!=INVALID_FILE_ATTRIBUTES)SetFileAttributesW(f.c_str(),(a&~0x80000u)|0x100000u);
};
free0(to);
if(several)for(auto& f:fs::recursive_directory_iterator(to,ec))free0(f.path());
saveGame(g.package,L"kept",utf8(to));
saveGame(g.package,L"keptsize",std::to_string(whole));
saveGame(g.package,L"state","");
fs::remove_all(g.folder,ec);
fs::remove_all(home()/L"obb"/path8(g.package),ec);
forget();
}
std::string bringBack(const std::string& package,const Tell& tell){
fs::path from=path8(loadGame(package,L"kept")),stage=home()/L"incoming-kept";
std::string name=loadGame(package,L"name");
std::error_code ec;
if(from.empty()||!fs::exists(from,ec))throw std::runtime_error("The stored copy of "+name+" is gone. It was at "+utf8(from)+".");
fs::remove_all(stage,ec);
std::vector<std::pair<fs::path,fs::path>> list;
if(fs::is_directory(from,ec)){for(auto& f:fs::recursive_directory_iterator(from))if(f.is_regular_file())list.push_back({f.path(),stage/f.path().lexically_relative(from)});}
else list.push_back({from,stage/from.filename()});
CopyState tally{&tell,"Getting "+name+" back",0,0};
for(auto& [a,b]:list)tally.total+=fs::file_size(a);
auto space=fs::space(home(),ec);
if(!ec&&space.available<tally.total*2+(300u<<20)){throw std::runtime_error("There is not enough free space to get "+name+" back.");}
std::vector<fs::path> files;
for(auto& [a,b]:list){
fs::create_directories(b.parent_path());
if(!CopyFileExW(a.c_str(),b.c_str(),copied,&tally,nullptr,0)){fs::remove_all(stage,ec);throw std::runtime_error("Could not read the stored copy. Is this PC online, and is the cloud app running?");}
tally.done+=fs::file_size(a);
files.push_back(b);
}
std::vector<std::string> bad;
auto done=addGames(files,tell,bad);
fs::remove_all(stage,ec);
if(done.empty())throw std::runtime_error(bad.empty()?"The game could not be added.":bad[0]);
saveGame(package,L"kept","");
return done[0];
}
void forgetKept(const std::string& package){
std::error_code ec;
fs::remove(gameFile(package),ec);
fs::remove(home()/L"games"/path8(package+".img"),ec);
forget();
}
std::string checkLibrary(){
std::vector<std::string> paid;
std::string games;
if(banned())return "";
for(auto& g:library()){
std::string price;
if(g.offered||allowed(g.package,price)||headsetUnread())continue;
removeGame(g);
games+=(games.empty()?"":",")+g.package;
paid.push_back(g.name+" costs "+price+" on the Meta store, so ApkVR removed it.");
}
return warn(paid,games);
}
std::vector<std::string> addGames(const std::vector<fs::path>& picked,const Tell& tell,std::vector<std::string>& gripes,const std::string& target){
if(banned()){gripes.push_back(blocked);return {};}
static std::mutex oneAtATime;
std::lock_guard<std::mutex> alone(oneAtATime);
unpackCore(tell);
std::vector<fs::path> files,apks;
std::vector<fs::path> unzipped;
std::set<fs::path> seen;
auto note=[&](const fs::path& f){
if(!seen.insert(f).second)return;
files.push_back(f);
std::string n=low(utf8(f.filename()));
if(n.ends_with(".apk"))apks.push_back(f);
};
auto walk=[&](const fs::path& root){
std::error_code ec;
int n=0;
for(auto it=fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied,ec);!ec&&it!=fs::recursive_directory_iterator()&&n<20000;it.increment(ec),n++){
if(it.depth()>=4)it.disable_recursion_pending();
std::error_code e2;
if(it->is_regular_file(e2))note(it->path());
}
};
for(auto& p:picked)try{
std::error_code ec;
std::string n=low(utf8(p.filename()));
if(fs::is_directory(p,ec))walk(p);
else if(n.ends_with(".zip")||n.ends_with(".xapk")||n.ends_with(".apks")||n.ends_with(".apkm")){
Zip zip(p);
bool any=false;
std::vector<const Entry*> list;
for(auto& e:zip.entries){list.push_back(&e);any|=low(e.name).ends_with(".apk");}
if(!any)throw std::runtime_error("There is no APK inside.");
fs::path out=home()/(L"unzip-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(unzipped.size()));
unzipped.push_back(out);
extract(zip,list,out,0,"Unzipping "+utf8(p.filename()),tell);
walk(out);
}else note(p);
}catch(const std::exception& e){gripes.push_back(utf8(p.filename())+": "+e.what());}
std::vector<fs::path> asked=files;
for(size_t i=0,n=apks.size();i<n;i++){
fs::path dir=apks[i].parent_path();
std::error_code ec;
for(auto sub:{dir/L"Android"/L"obb",dir/L"obb"})for(auto& d:fs::directory_iterator(sub,ec)){
std::error_code e2;
if(d.is_directory(e2))for(auto& g:fs::directory_iterator(d.path(),e2))if(g.is_regular_file(e2)&&seen.insert(g.path()).second)files.push_back(g.path());
}
for(auto& f:fs::directory_iterator(dir,ec)){
std::error_code e2;
std::string name=low(utf8(f.path().filename()));
if(f.is_regular_file(e2)&&name.ends_with(".obb")&&seen.insert(f.path()).second)files.push_back(f.path());
if(f.is_directory(e2)&&name.find('.')!=std::string::npos)for(auto& g:fs::directory_iterator(f.path(),e2))if(g.is_regular_file(e2)&&seen.insert(g.path()).second)files.push_back(g.path());
}
}
std::vector<std::string> done;
std::vector<fs::path> loose;
std::map<std::string,std::vector<fs::path>> late;
{
std::set<std::string> coming;
for(auto& a:apks)try{coming.insert(low(readHead(a).package));}catch(const std::exception&){}
for(auto& p:asked){
if(!low(utf8(p.filename())).ends_with(".obb"))continue;
std::string who=obbOwner(p),beside=utf8(p.parent_path().filename());
if(who.empty()&&libraryCode(beside)>=0)who=beside;
if(who.empty()&&(coming.count(low(beside))))continue;
if(who.empty())loose.push_back(p);
else if(!coming.count(low(who)))late[who].push_back(p);
}
}
if(apks.empty()&&!loose.empty()&&libraryCode(target)>=0){
auto& to=late[target];
to.insert(to.end(),loose.begin(),loose.end());
loose.clear();
}
for(auto& [who,list]:late)try{
long long code=libraryCode(who);
placeObbs(who,code,list,tell);
if(code>=0)done.push_back(who);
else gripes.push_back("The .obb for "+who+" is stored. Now add that game's .apk and it gets used.");
}catch(const std::exception& e){gripes.push_back(e.what());}
if(!loose.empty()&&apks.empty())gripes.push_back(utf8(loose[0].filename())+" doesn't say which game it belongs to. Open that game in the library, choose More, then Add .obb file.");
if(apks.empty()&&gripes.empty()&&done.empty())gripes.push_back("No .apk or .obb found in what you dropped.");
std::vector<fs::path> mains;
std::map<std::string,std::vector<fs::path>> splits;
std::map<fs::path,std::string> ids;
for(auto& a:apks)try{
auto h=readHead(a);
ids[a]=h.package;
if(h.split.empty())mains.push_back(a);
else splits[h.package].push_back(a);
}catch(const std::exception&){mains.push_back(a);}
if(mains.empty()&&!apks.empty())gripes.push_back("These are only parts of a game. Add its base APK together with them.");
std::vector<std::string> paid;
std::string games;
for(auto& a:mains)try{
tell("Checking the Meta store",0);
std::string price;
if(!ids[a].empty()&&!allowed(ids[a],price)){
if(headsetUnread())throw std::runtime_error("It costs "+price+" on the Meta store and ApkVR cannot read your Quest yet. Allow USB debugging in the headset (open DirectLoad once if you never have), then add it again. No strike.");
games+=(games.empty()?"":",")+ids[a];
paid.push_back(utf8(a.filename())+" costs "+price+" on the Meta store, so ApkVR did not keep it.");
for(auto& g:library())if(g.package==ids[a]&&!g.offered)removeGame(g);
continue;
}
if(mains.size()>1&&!loose.empty()){gripes.push_back("Several games and an .obb without a game's name came together. Add that game's .apk and .obb on their own.");loose.clear();}
done.push_back(addGame(a,loose,files,splits[ids[a]],tell));
if(loadGame(done.back(),L"obb")=="1"&&!hasObb(done.back()))gripes.push_back(loadGame(done.back(),L"name")+" needs its .obb file too. Drop it on ApkVR, it finds its game by itself.");
}catch(const std::exception& e){gripes.push_back(utf8(a.filename())+": "+e.what());}
if(std::string s=warn(paid,games);!s.empty())gripes.push_back(s);
for(auto& t:unzipped){std::error_code ec;fs::remove_all(t,ec);}
return done;
}
std::string readLog(const fs::path& file){
std::ifstream in(file,std::ios::binary);
if(!in)return "";
in.seekg(0,std::ios::end);
auto n=(long long)in.tellg(),from=std::max(0LL,n-(4LL<<20));
std::string s((size_t)(n-from),0);
in.seekg(from);
in.read(s.data(),(std::streamsize)s.size());
return s;
}
Outcome play(const Game& g,const std::function<void()>& shown,bool headset){
if(banned())return {true,blocked};
if(!ready())return {true,"Set up the Android files first."};
if(std::string price;!allowed(g.package,price)){
if(headsetUnread())return {true,"ApkVR cannot read your Quest yet. Allow USB debugging in the headset (open DirectLoad once if you never have), then press play again."};
removeGame(g);
return {true,warn({g.name+" costs "+price+" on the Meta store, and no connected Quest owns it, so ApkVR removed it."},g.package)};
}
if(loadGame(g.package,L"store")=="headset")switch(headsetProof(g.package)){
case Proof::owned:break;
case Proof::unset:return {true,g.name+" is locked to your Quest. Open DirectLoad once to set up USB, then plug the Quest in."};
case Proof::absent:return {true,g.name+" is locked to your Quest. Connect the headset that bought it, by USB data cable or Wi-Fi in DirectLoad, then press play."};
case Proof::other:return {true,"The connected Quest doesn't have "+g.name+" from the Meta store. Plug in the one that bought it."};
}
unpackCore([](const std::string&,float){});
if(loadGame(g.package,L"core")!=coreVersion){
fs::path libs=g.folder/L"lib"/L"arm64";
placeRuntime(libs,g.old);
if(!g.old)for(auto& f:fs::directory_iterator(core()/L"runtime")){
std::error_code e;
std::string n=utf8(f.path().filename());
if(n.size()>6)fs::copy_file(f.path(),libs/path8(n.substr(3,n.size()-6)),fs::copy_options::skip_existing,e);
}
refreshFacts(g);
saveGame(g.package,L"core",coreVersion);
}
preferFastCard();
fs::path log=logFile(g.package),screen=log,endNote=log;
screen.replace_extension(L".screen.txt");
endNote.replace_extension(L".result");
std::error_code ec;
fs::remove(endNote,ec);
Child c=start(L"\""+self().wstring()+L"\" --play "+wide(g.package)+(headset?L" --headset":L""),home(),screen,false);
if(!c.running)return {true,"The game could not start. Your antivirus may have blocked it."};
bool seen=false;
ULONGLONG from=GetTickCount64();
while(WaitForSingleObject(c.running,seen?INFINITE:200)==WAIT_TIMEOUT)if(!seen&&FindWindowW(L"apkvrGame",nullptr)){seen=true;shown();}
saveGame(g.package,L"seconds",std::to_string(strtoll(loadGame(g.package,L"seconds").c_str(),nullptr,10)+(long long)((GetTickCount64()-from)/1000)));
DWORD code=0;
GetExitCodeProcess(c.running,&code);
finish(c);
saveGame(g.package,L"played",std::to_string((long long)time(nullptr)));
learnGame(g);
std::string text=readLog(endNote);
if(text.empty()&&code)text=g.name+" closed unexpectedly. Open log shows the details.";
return {!text.empty(),text};
}
void stopGame(){if(HWND w=FindWindowW(L"apkvrGame",nullptr))PostMessageW(w,WM_CLOSE,0,0);}
void removeGame(const Game& g){
std::error_code ec;
fs::remove_all(home()/L"apps"/path8(g.package),ec);
fs::remove_all(home()/L"obb"/path8(g.package),ec);
fs::remove(gameFile(g.package),ec);
forget();
fs::remove(home()/L"games"/path8(g.package+".img"),ec);
}
