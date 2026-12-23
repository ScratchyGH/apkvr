#include "engine.h"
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
static const char* coreVersion="refract-1.0.2-5";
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
static void writeIni(const fs::path& file,const wchar_t* part,const wchar_t* key,const wchar_t* value){
WritePrivateProfileStringW(part,key,value,file.c_str());
std::lock_guard<std::mutex> g(cacheLock);
cache[file.wstring()+L"|"+key]=value;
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
static void extract(Zip& zip,const std::vector<const Entry*>& list,const fs::path& target,size_t cut,const std::string& label,const Progress& progress){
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
progress(label,(float)done/total);
return (bool)f;
});
f.close();
if(!f)throw std::runtime_error("Disk full or not writable.");
}
}
static void unpackCore(const Progress& progress){
if(coreReady())return;
std::error_code ec;
for(auto& old:fs::directory_iterator(home(),ec)){
std::string n=utf8(old.path().filename());
if(n.rfind("core-",0)==0||n=="engine")fs::remove_all(old.path(),ec);
}
Zip zip(self());
std::vector<const Entry*> list;
for(auto& e:zip.entries)if(e.name.rfind("core/",0)==0)list.push_back(&e);
if(list.empty())throw std::runtime_error("apkvr.exe is incomplete. Download it again.");
extract(zip,list,core(),5,"Unpacking the engine",progress);
std::ofstream(core()/L"ready")<<coreVersion;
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
static bool fetch(const wchar_t* host,const wchar_t* url,uint64_t total,const char* what,const fs::path& target,uint64_t have,const Progress& progress){
HINTERNET session=WinHttpOpen(L"apkvr",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),connection=session?WinHttpConnect(session,host,INTERNET_DEFAULT_HTTPS_PORT,0):nullptr,request=connection?WinHttpOpenRequest(connection,L"GET",url,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE):nullptr;
std::wstring range=L"Range: bytes="+std::to_wstring(have)+L"-";
DWORD status=0,size=4;
bool ok=request&&WinHttpSendRequest(request,have?range.c_str():nullptr,have?(DWORD)-1:0,nullptr,0,0,0)&&WinHttpReceiveResponse(request,nullptr)&&WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&size,nullptr)&&(status==200||status==206);
if(ok){
if(status==200)have=0;
std::ofstream f(target,std::ios::binary|(have?std::ios::app:std::ios::trunc));
std::vector<char> b(1<<18);
DWORD got=0;
while((ok=WinHttpReadData(request,b.data(),(DWORD)b.size(),&got))&&got){
f.write(b.data(),got);
if(!f){ok=false;break;}
have+=got;
char label[128];
snprintf(label,128,"Downloading %s, %d of %d MB",what,(int)(have>>20),(int)(total>>20));
progress(label,(float)have/total);
}
}
for(HINTERNET h:{request,connection,session})if(h)WinHttpCloseHandle(h);
return ok&&have==total;
}
static bool fetchAll(const wchar_t* host,const wchar_t* url,uint64_t total,const char* what,const fs::path& target,const Progress& progress){
std::error_code ec;
uint64_t have=fs::file_size(target,ec);
if(ec)have=0;
for(int i=0;have!=total&&i<5;i++){
if(i)Sleep(2000);
if(have>total){fs::remove(target,ec);have=0;}
fetch(host,url,total,what,target,have,progress);
have=fs::file_size(target,ec);
if(ec)have=0;
}
return have==total;
}
void setup(const Progress& progress){
unpackCore(progress);
if(ready())return;
std::error_code ec;
fs::path zip=home()/L"android.zip",image=home()/L"system.img",stage=home()/L"android-incoming";
fs::remove(image,ec);
fs::remove_all(stage,ec);
uint64_t have=fs::file_size(zip,ec);
if(ec)have=0;
auto space=fs::space(home(),ec);
if(!ec&&space.available+have<3000ull<<20)throw std::runtime_error("Setup needs 3 GB of free space on this drive. Most of it is freed again afterwards.");
if(!fetchAll(L"dl.google.com",imageUrl,imageSize,"Android files from Google",zip,progress))throw std::runtime_error("The download stopped. Check your connection and try again. It continues where it left off.");
progress("Checking the download",1);
if(digest(zip)!=imageHash){fs::remove(zip,ec);throw std::runtime_error("The download was damaged. Try again.");}
{
Zip z(zip);
const Entry* e=nullptr;
for(auto& x:z.entries)if(x.name.ends_with("/system.img"))e=&x;
if(!e)throw std::runtime_error("The download was damaged. Try again.");
extract(z,{e},home(),e->name.size()-10,"Unpacking Android files",progress);
}
fs::create_directories(stage);
buildAndroid(image,stage,progress);
fs::remove_all(android(),ec);
fs::rename(stage,android());
std::ofstream(android()/L"ready")<<imageHash;
fs::remove(image,ec);
fs::remove(zip,ec);
}
struct Sample{const char *package,*name,*version,*engine,*move,*reason;long long size;};
static const Sample samples[]{{"com.Icosa.OpenBrush","Open Brush","2.32.56","Unity","sticks","moveSpeed",308957292},{"dev.deadbyte.armtest","Arm Test","1.0","","arms","",2352766}};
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
std::string renameFolder(const std::string& from,const std::string& to){
auto list=folders(),others=list;
std::erase(others,from);
std::string name=freeName(to,others);
if(name==from)return from;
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
std::string getSample(const std::string& package,const Progress& progress){
std::error_code ec;
fs::path dir=home()/L"samples",file=dir/path8(package+".apk");
fs::create_directories(dir,ec);
if(package==samples[0].package){
auto space=fs::space(home(),ec);
if(!ec&&space.available<1200ull<<20)throw std::runtime_error("Open Brush needs 1.2 GB of free space on this drive.");
if(!fetchAll(L"github.com",L"/icosa-foundation/open-brush/releases/download/2.32.56/OpenBrush_Quest_2.32.56.apk",samples[0].size,"Open Brush",file,progress))throw std::runtime_error("The download stopped. Check your connection and try again. It continues where it left off.");
progress("Checking the download",1);
if(digest(file,L"SHA256",32)!="0acc94032449e42a088a56222b2c36fbed0e33d2b878fdcb7fd2ed2987b846a6"){fs::remove(file,ec);throw std::runtime_error("The download was damaged. Try again.");}
}else{
Zip zip(self());
const Entry* e=zip.find("samples/ArmTest.apk");
if(!e)throw std::runtime_error("apkvr.exe is incomplete. Download it again.");
Entry one=*e;
one.name=utf8(file.filename());
extract(zip,{&one},dir,0,"Adding Arm Test",progress);
}
std::vector<std::string> bad;
auto done=importFiles({file},progress,bad);
fs::remove(file,ec);
if(done.empty())throw std::runtime_error(bad.empty()?"The game could not be added.":bad[0]);
return done[0];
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
std::sort(out.begin(),out.end(),[](const Game& a,const Game& b){return a.played!=b.played?a.played>b.played:lstrcmpiW(wide(a.name).c_str(),wide(b.name).c_str())<0;});
return out;
}
static std::string low(std::string s){
for(auto& c:s)c=(char)tolower((unsigned char)c);
return s;
}
struct CopyState{const Progress* progress;std::string label;uint64_t done,total;};
static DWORD CALLBACK copied(LARGE_INTEGER,LARGE_INTEGER now,LARGE_INTEGER,LARGE_INTEGER,DWORD,DWORD,HANDLE,HANDLE,LPVOID p){
auto* s=(CopyState*)p;
(*s->progress)(s->label,(float)(s->done+now.QuadPart)/std::max<uint64_t>(1,s->total));
return PROGRESS_CONTINUE;
}
static void bring(const fs::path& from,const fs::path& target,CopyState& state){
if(CreateHardLinkW(target.c_str(),from.c_str(),nullptr))return;
if(!CopyFileExW(from.c_str(),target.c_str(),copied,&state,nullptr,0))throw std::runtime_error(GetLastError()==ERROR_DISK_FULL?"The disk is full.":"Could not copy "+utf8(from.filename())+".");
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
PROCESS_INFORMATION p{};
c.job=CreateJobObjectW(nullptr,nullptr);
JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
limit.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
SetInformationJobObject(c.job,JobObjectExtendedLimitInformation,&limit,sizeof(limit));
bool ok=CreateProcessW(nullptr,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|CREATE_SUSPENDED,nullptr,folder.c_str(),&s,&p);
if(out!=INVALID_HANDLE_VALUE)CloseHandle(out);
if(!ok){CloseHandle(c.job);return {};}
AssignProcessToJobObject(c.job,p.hProcess);
ResumeThread(p.hThread);
CloseHandle(p.hThread);
c.process=p.hProcess;
return c;
}
void finish(Child& c){
if(!c.process)return;
TerminateJobObject(c.job,0);
WaitForSingleObject(c.process,3000);
CloseHandle(c.process);
CloseHandle(c.job);
c={};
}
static std::string importOne(const fs::path& apk,const std::vector<fs::path>& files,const Progress& progress){
progress("Reading "+utf8(apk.filename()),0);
ApkInfo a=readApk(apk);
if(a.old)throw std::runtime_error("This is a 32-bit build from the original Quest era. apkvr runs 64-bit games.");
if(!a.arm)throw std::runtime_error("This APK has no 64-bit ARM code, so it is not a Quest game.");
if(!a.properties.count("activity"))throw std::runtime_error("This APK has nothing to start. If it came in several parts, add the main one.");
std::vector<std::pair<fs::path,std::string>> data;
std::set<std::string> seen;
std::string id=low(a.package);
for(auto& f:files){
std::string name=utf8(f.filename()),n=low(name);
bool own=low(utf8(f.parent_path().filename()))==id,obb=n.ends_with("."+id+".obb");
if((!own&&!obb)||n.ends_with(".apk")||n.ends_with(".part")||!seen.insert(n).second)continue;
data.push_back({f,name});
}
fs::path folder=home()/L"apps"/path8(a.package),stage=home()/L"incoming",work=home()/L"incoming-work",store=home()/L"obb"/path8(a.package),libs=stage/L"lib"/L"arm64";
std::error_code ec;
fs::remove_all(stage,ec);
fs::remove_all(work,ec);
fs::create_directories(libs);
fs::create_directories(work);
CopyState state{&progress,"Adding "+a.label,0,fs::file_size(apk)};
for(auto& d:data)state.total+=fs::file_size(d.first);
bring(apk,stage/L"base.apk",state);
state.done+=fs::file_size(apk);
std::vector<fs::path> dex;
{
Zip zip(apk);
std::vector<const Entry*> native,code;
for(auto& e:zip.entries){
if(e.name.starts_with("lib/arm64-v8a/")&&e.name.ends_with(".so"))native.push_back(&e);
if(e.name.starts_with("classes")&&e.name.ends_with(".dex"))code.push_back(&e);
}
std::sort(code.begin(),code.end(),[](auto* x,auto* y){return atoi(x->name.c_str()+7)<atoi(y->name.c_str()+7);});
extract(zip,native,libs,14,"Adding "+a.label,progress);
extract(zip,code,work,0,"Adding "+a.label,progress);
for(auto* e:code)dex.push_back(work/path8(e->name));
}
for(auto& f:fs::directory_iterator(core()/L"runtime"))fs::copy_file(f.path(),libs/f.path().filename(),fs::copy_options::overwrite_existing);
std::vector<fs::path> made;
for(auto& f:fs::directory_iterator(libs))made.push_back(f.path());
for(auto& f:made){
std::string n=utf8(f.filename());
if(!n.starts_with("lib")||!n.ends_with(".so"))continue;
fs::path to=libs/path8(n.substr(3,n.size()-6));
if(!CreateHardLinkW(to.c_str(),f.c_str(),nullptr))fs::copy_file(f,to,fs::copy_options::skip_existing,ec);
}
progress("Converting "+a.label+" for this PC",0.5f);
auto q=[](const fs::path& p){return L" \""+p.wstring()+L"\"";};
fs::path c=core(),log=home()/L"logs"/path8(a.package+".install.log");
std::wstring command=q(c/L"jdk"/L"bin"/L"java.exe").substr(1)+L" -XX:+UseSerialGC"+L" \"-Drefract.shim="+(c/L"build-native"/L"java"/L"refract-android.jar").wstring()+L"\" -cp \""+(c/L"convert"/L"prepare.jar").wstring()+L";"+(c/L"convert").wstring()+L"\\*\" Prepare"+q(work)+q(stage/L"classes.jar")+q(c/L"convert"/L"driver.jar");
for(auto& d:dex)command+=q(d);
SetEnvironmentVariableW(L"JAVA_TOOL_OPTIONS",nullptr);
SetEnvironmentVariableW(L"_JAVA_OPTIONS",nullptr);
Child java=start(command,work,log);
if(!java.process)throw std::runtime_error("The converter could not start. Your antivirus may have blocked it.");
WaitForSingleObject(java.process,INFINITE);
DWORD code=1;
GetExitCodeProcess(java.process,&code);
finish(java);
fs::remove_all(work,ec);
if(code||!fs::exists(stage/L"classes.jar",ec)){fs::remove_all(stage,ec);throw std::runtime_error("Its Android code could not be converted. Details are in logs\\"+a.package+".install.log.");}
std::string apkPath=utf8(folder/L"base.apk");
std::replace(apkPath.begin(),apkPath.end(),'\\','/');
std::string label=a.label;
for(auto& x:label)if(x=='\n'||x=='\r')x=' ';
{
std::ofstream f(stage/L"app.properties",std::ios::binary);
f<<"package="<<a.package<<"\nlabel="<<label<<"\nversionCode="<<a.code<<"\nversionName="<<(a.version.empty()?"1.0":a.version)<<"\napk="<<apkPath<<"\n";
for(auto& [k,v]:a.properties)f<<k<<"="<<v<<"\n";
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
if(!data.empty()){
fs::create_directories(store);
for(auto& d:data){
fs::path to=store/path8(d.second);
fs::remove(to,ec);
bring(d.first,to,state);
state.done+=fs::file_size(d.first);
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
if(!chosen)saveGame(a.package,L"move",moveKey(a.move));
for(auto& s:samples)if(a.package==s.package&&loadGame(a.package,L"played").empty())saveGame(a.package,L"move",s.move);
return a.package;
}
std::vector<std::string> importFiles(const std::vector<fs::path>& picked,const Progress& progress,std::vector<std::string>& problems){
unpackCore(progress);
std::vector<fs::path> files,apks;
std::vector<fs::path> temporary;
std::set<fs::path> seen;
auto note=[&](const fs::path& f){
if(!seen.insert(f).second)return;
files.push_back(f);
std::string n=low(utf8(f.filename()));
if(n.ends_with(".apk")&&n.rfind("split_",0)!=0)apks.push_back(f);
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
else if(n.ends_with(".zip")){
Zip zip(p);
bool any=false;
std::vector<const Entry*> list;
for(auto& e:zip.entries){list.push_back(&e);any|=low(e.name).ends_with(".apk");}
if(!any)throw std::runtime_error("There is no APK inside.");
fs::path out=home()/(L"unzip-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(temporary.size()));
temporary.push_back(out);
extract(zip,list,out,0,"Unzipping "+utf8(p.filename()),progress);
walk(out);
}else note(p);
}catch(const std::exception& e){problems.push_back(utf8(p.filename())+": "+e.what());}
for(size_t i=0,n=apks.size();i<n;i++){
fs::path dir=apks[i].parent_path();
std::error_code ec;
for(auto& f:fs::directory_iterator(dir,ec)){
std::error_code e2;
std::string name=low(utf8(f.path().filename()));
if(f.is_regular_file(e2)&&name.ends_with(".obb")&&seen.insert(f.path()).second)files.push_back(f.path());
if(f.is_directory(e2)&&name.find('.')!=std::string::npos)for(auto& g:fs::directory_iterator(f.path(),e2))if(g.is_regular_file(e2)&&seen.insert(g.path()).second)files.push_back(g.path());
}
}
std::vector<std::string> done;
if(apks.empty()&&problems.empty())problems.push_back("No .apk found in what you dropped.");
for(auto& a:apks)try{done.push_back(importOne(a,files,progress));}
catch(const std::exception& e){problems.push_back(utf8(a.filename())+": "+e.what());}
for(auto& t:temporary){std::error_code ec;fs::remove_all(t,ec);}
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
Outcome play(const Game& g,const std::function<void()>& shown){
if(!ready())return {true,"Set up the Android files first."};
unpackCore([](const std::string&,float){});
if(loadGame(g.package,L"core")!=coreVersion){
std::error_code e;
for(auto& f:fs::directory_iterator(core()/L"runtime",e)){
fs::path to=g.folder/L"lib"/L"arm64"/f.path().filename();
std::string n=utf8(f.path().filename());
fs::copy_file(f.path(),to,fs::copy_options::overwrite_existing,e);
if(n.size()>6)fs::copy_file(f.path(),to.parent_path()/path8(n.substr(3,n.size()-6)),fs::copy_options::skip_existing,e);
}
saveGame(g.package,L"core",coreVersion);
}
fs::path log=logFile(g.package),screen=log,result=log;
screen.replace_extension(L".screen.txt");
result.replace_extension(L".result");
std::error_code ec;
fs::remove(result,ec);
Child c=start(L"\""+self().wstring()+L"\" --play "+wide(g.package),home(),screen,false);
if(!c.process)return {true,"The game could not start. Your antivirus may have blocked it."};
bool seen=false;
while(WaitForSingleObject(c.process,seen?INFINITE:200)==WAIT_TIMEOUT)if(!seen&&FindWindowW(L"apkvrGame",nullptr)){seen=true;shown();}
DWORD code=0;
GetExitCodeProcess(c.process,&code);
finish(c);
saveGame(g.package,L"played",std::to_string((long long)time(nullptr)));
std::string text=readLog(result);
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
