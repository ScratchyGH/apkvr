#include "care.h"
#include "store.h"
#include "tune.h"
#include <winver.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <zlib.h>
#include <algorithm>
#include <set>
#include <thread>
static fs::path selfPath(){
std::wstring p(32768,0);
p.resize(GetModuleFileNameW(nullptr,p.data(),(DWORD)p.size()));
return p;
}
struct External{ULONG algorithm,flags;};
static bool squeeze(const fs::path& file){
typedef HRESULT(WINAPI* Place)(HANDLE,ULONG,void*,ULONG);
static Place place=[]{if(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version"))return (Place)nullptr;HMODULE m=LoadLibraryW(L"wofutil.dll");return m?(Place)(void*)GetProcAddress(m,"WofSetFileDataLocation"):nullptr;}();
if(!place)return false;
HANDLE h=CreateFileW(file.c_str(),FILE_READ_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
if(h==INVALID_HANDLE_VALUE)return false;
External e{2,0};
bool ok=SUCCEEDED(place(h,2,&e,sizeof(e)));
CloseHandle(h);
return ok;
}
void shrinkFolder(const fs::path& folder){
if(!setting(L"shrink",1))return;
std::error_code ec;
std::set<uint64_t> done;
for(auto& f:fs::recursive_directory_iterator(folder,fs::directory_options::skip_permission_denied,ec)){
std::error_code e;
if(!f.is_regular_file(e)||f.file_size(e)<65536)continue;
HANDLE h=CreateFileW(f.path().c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
BY_HANDLE_FILE_INFORMATION i{};
bool ok=h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h,&i);
if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
if(!ok||!done.insert((uint64_t)i.nFileIndexHigh<<32|i.nFileIndexLow).second)continue;
if(f.path().filename()==L"base.apk"&&i.nNumberOfLinks>1)continue;
squeeze(f.path());
}
}
long long diskUse(const fs::path& folder){
long long sum=0;
std::error_code ec;
std::set<uint64_t> seen;
for(auto& f:fs::recursive_directory_iterator(folder,fs::directory_options::skip_permission_denied,ec)){
std::error_code e;
if(!f.is_regular_file(e))continue;
HANDLE h=CreateFileW(f.path().c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
BY_HANDLE_FILE_INFORMATION i{};
bool ok=h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h,&i);
if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
if(ok&&i.nNumberOfLinks>1&&!seen.insert((uint64_t)i.nFileIndexHigh<<32|i.nFileIndexLow).second)continue;
DWORD high=0,low=GetCompressedFileSizeW(f.path().c_str(),&high);
if(low!=INVALID_FILE_SIZE||GetLastError()==NO_ERROR)sum+=(long long)high<<32|low;
}
return sum;
}
static fs::path inner(const std::string& package){return home()/L"data"/L"user"/L"0"/path8(package);}
static fs::path outer(const std::string& package){return home()/L"data"/L"media"/L"0"/L"Android"/L"data"/path8(package);}
long long gameUse(const std::string& package){
return diskUse(home()/L"apps"/path8(package))+diskUse(home()/L"obb"/path8(package))+diskUse(inner(package))+diskUse(outer(package));
}
static long long drop(const fs::path& p){
long long n=0;
std::error_code ec;
if(fs::is_directory(p,ec)){n=diskUse(p);fs::remove_all(p,ec);}
else if(fs::exists(p,ec)){n=(long long)fs::file_size(p,ec);if(!fs::remove(p,ec))n=0;}
return std::max(0LL,n);
}
long long cleanUp(){
long long n=0;
std::error_code ec;
std::set<std::string> mine;
for(auto& g:library())if(!g.offered||!g.kept.empty())mine.insert(g.package);
for(auto& f:fs::directory_iterator(home()/L"logs",ec)){
std::string s=utf8(f.path().filename());
bool known=false;
for(auto& p:mine)known|=s==p+".log"||s==p+".result";
if(!known)n+=drop(f.path());
}
for(auto& d:fs::directory_iterator(home()/L"data"/L"user"/L"0",ec))for(auto s:{L"cache"})n+=drop(d.path()/s);
for(auto& d:fs::directory_iterator(home()/L"data"/L"media"/L"0"/L"Android"/L"data",ec))n+=drop(d.path()/L"cache");
for(auto s:{L"incoming",L"incoming-work",L"incoming-kept",L"headset-progress",L"android-incoming"})n+=drop(home()/s);
if(ready())for(auto s:{L"android.zip",L"system.img",L"adb.zip"})n+=drop(home()/s);
for(auto& f:fs::directory_iterator(home()/L"obb",ec))if(!mine.count(utf8(f.path().filename())))n+=drop(f.path());
for(auto& f:fs::directory_iterator(home()/L"samples",ec))if(f.path().extension()==L".apk")n+=drop(f.path());
return n;
}
bool hasSave(const std::string& package){
std::error_code ec;
return fs::exists(inner(package),ec)||fs::exists(outer(package),ec);
}
static void le(std::string& s,uint64_t v,int n){for(int i=0;i<n;i++)s+=(char)(v>>(8*i));}
struct Pack{
std::ofstream out;
std::string index;
int count=0;
void add(const std::string& name,std::istream& in){
uint64_t at=(uint64_t)out.tellp();
std::string head;
le(head,0x04034b50,4);le(head,45,2);le(head,0x0808,2);le(head,8,2);le(head,0,4);le(head,0,12);le(head,name.size(),2);le(head,0,2);
out.write(head.data(),(std::streamsize)head.size());
out<<name;
z_stream z{};
deflateInit2(&z,6,Z_DEFLATED,-15,8,Z_DEFAULT_STRATEGY);
std::vector<char> a(1<<18),b(1<<18);
uint32_t crc=0;
uint64_t from=0,to=0;
int flush;
do{
in.read(a.data(),(std::streamsize)a.size());
size_t n=(size_t)in.gcount();
flush=in?Z_NO_FLUSH:Z_FINISH;
crc=(uint32_t)crc32(crc,(Bytef*)a.data(),(uInt)n);
from+=n;
z.next_in=(Bytef*)a.data();
z.avail_in=(uInt)n;
do{
z.next_out=(Bytef*)b.data();
z.avail_out=(uInt)b.size();
deflate(&z,flush);
size_t m=b.size()-z.avail_out;
out.write(b.data(),(std::streamsize)m);
to+=m;
}while(!z.avail_out);
}while(flush!=Z_FINISH);
deflateEnd(&z);
if(from>0xfffffffeULL||to>0xfffffffeULL)throw std::runtime_error("One of the save files is larger than 4 GB.");
std::string tail;
le(tail,0x08074b50,4);le(tail,crc,4);le(tail,to,4);le(tail,from,4);
out.write(tail.data(),(std::streamsize)tail.size());
le(index,0x02014b50,4);le(index,45,2);le(index,45,2);le(index,0x0808,2);le(index,8,2);le(index,0,4);le(index,crc,4);le(index,to,4);le(index,from,4);le(index,name.size(),2);le(index,0,12);le(index,at,4);
index+=name;
count++;
if(!out)throw std::runtime_error("The disk is full or not writable.");
if(at>0xfffffffeULL||count>65000)throw std::runtime_error("This save is too large to back up as one file.");
}
void end(){
uint64_t at=(uint64_t)out.tellp();
std::string s=index;
le(s,0x06054b50,4);le(s,0,4);le(s,count,2);le(s,count,2);le(s,index.size(),4);le(s,at,4);le(s,0,2);
out.write(s.data(),(std::streamsize)s.size());
out.close();
if(!out)throw std::runtime_error("The disk is full or not writable.");
}
};
static bool skipped(const fs::path& rel){
std::string top=rel.empty()?"":utf8(*rel.begin());
return top=="cache"||top=="code_cache";
}
void backUp(const Game& g,const fs::path& target,const Tell& tell){
fs::path half=target;
half+=L".part";
std::error_code ec;
try{
Pack p;
p.out.open(half,std::ios::binary|std::ios::trunc);
if(!p.out)throw std::runtime_error("Could not write there.");
std::istringstream note("ApkVR save\n"+g.package+"\n"+g.name+"\n");
p.add("apkvr-save.txt",note);
long long total=1,done=0;
for(auto& r:{inner(g.package),outer(g.package)})for(auto& f:fs::recursive_directory_iterator(r,fs::directory_options::skip_permission_denied,ec)){std::error_code e;if(f.is_regular_file(e))total+=(long long)f.file_size(e);}
for(auto& [root,name]:{std::pair{inner(g.package),std::string("inner/")},std::pair{outer(g.package),std::string("outer/")}})for(auto& f:fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied,ec)){
std::error_code e;
if(!f.is_regular_file(e))continue;
fs::path rel=f.path().lexically_relative(root);
if(skipped(rel))continue;
std::ifstream in(f.path(),std::ios::binary);
if(!in)throw std::runtime_error("Could not read "+utf8(f.path().filename())+". Close the game and try again.");
std::string full=name+utf8(rel);
std::replace(full.begin(),full.end(),'\\','/');
p.add(full,in);
done+=(long long)f.file_size(e);
tell("Backing up "+g.name,(float)((double)done/total));
}
p.end();
fs::rename(half,target);
}catch(...){
fs::remove(half,ec);
throw;
}
}
void restore(const Game& g,const fs::path& from,const Tell& tell){
Zip zip(from);
auto* note=zip.find("apkvr-save.txt");
if(!note)throw std::runtime_error("That file is not an ApkVR save.");
std::string text=zip.text(*note,4096);
if(text.find("\n"+g.package+"\n")==std::string::npos)throw std::runtime_error("That save belongs to another game.");
fs::path stage=home()/L"save-incoming",old=home()/L"save-before";
std::error_code ec;
fs::remove_all(stage,ec);
uint64_t total=1,done=0;
for(auto& e:zip.entries)total+=e.size;
for(auto& e:zip.entries){
if(e.name=="apkvr-save.txt"||e.name.empty()||e.name.back()=='/')continue;
fs::path to=(stage/path8(e.name)).lexically_normal();
auto rel=to.lexically_relative(stage);
if(rel.empty()||*rel.begin()==L".."||(!e.name.starts_with("inner/")&&!e.name.starts_with("outer/")))throw std::runtime_error("That save is damaged.");
fs::create_directories(to.parent_path());
std::ofstream f(to,std::ios::binary|std::ios::trunc);
zip.read(e,[&](const char* p,size_t n){f.write(p,(std::streamsize)n);done+=n;tell("Restoring "+g.name,(float)((double)done/total));return (bool)f;});
f.close();
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
fs::remove_all(old,ec);
fs::create_directories(old);
for(auto& [name,to]:{std::pair{L"inner",inner(g.package)},std::pair{L"outer",outer(g.package)}}){
std::error_code e;
if(fs::exists(to,e))fs::rename(to,old/name);
if(!fs::exists(stage/name,e))continue;
fs::create_directories(to.parent_path(),e);
fs::rename(stage/name,to);
}
fs::remove_all(stage,ec);
}
fs::path autoSaves(const std::string& package){return home()/L"autosaves"/path8(package);}
void autoBackUp(const Game& g){
std::error_code ec;
long long total=0;
fs::file_time_type newest{};
for(auto& root:{inner(g.package),outer(g.package)})for(auto& f:fs::recursive_directory_iterator(root,fs::directory_options::skip_permission_denied,ec)){
std::error_code e;
if(!f.is_regular_file(e)||skipped(f.path().lexically_relative(root)))continue;
total+=(long long)f.file_size(e);
newest=std::max(newest,f.last_write_time(e));
}
if(!total||total>(256ll<<20))return;
fs::path dir=autoSaves(g.package);
fs::create_directories(dir,ec);
std::vector<fs::path> had;
for(auto& f:fs::directory_iterator(dir,ec))if(f.path().extension()==L".apkvrsave")had.push_back(f.path());
std::sort(had.begin(),had.end());
if(!had.empty()){
std::error_code e;
if(fs::last_write_time(had.back(),e)>=newest&&!e)return;
}
SYSTEMTIME t;
GetLocalTime(&t);
wchar_t name[64];
swprintf(name,64,L"%04d-%02d-%02d %02d-%02d-%02d.apkvrsave",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
backUp(g,dir/name,[](const std::string&,float){});
had.push_back(dir/name);
for(size_t i=0;i+5<had.size();i++)fs::remove(had[i],ec);
}
static bool iconFile(const fs::path& from,const fs::path& to){
IWICImagingFactory* f=nullptr;
IWICBitmapDecoder* d=nullptr;
IWICBitmapFrameDecode* one=nullptr;
IWICBitmapScaler* scaled=nullptr;
IWICFormatConverter* plain=nullptr;
IStream* memory=nullptr;
IWICBitmapEncoder* e=nullptr;
IWICBitmapFrameEncode* k=nullptr;
WICPixelFormatGUID format=GUID_WICPixelFormat32bppBGRA;
bool ok=SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)))&&SUCCEEDED(f->CreateDecoderFromFilename(from.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&d))&&SUCCEEDED(d->GetFrame(0,&one))&&SUCCEEDED(f->CreateBitmapScaler(&scaled))&&SUCCEEDED(scaled->Initialize(one,256,256,WICBitmapInterpolationModeFant))&&SUCCEEDED(f->CreateFormatConverter(&plain))&&SUCCEEDED(plain->Initialize(scaled,format,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))&&SUCCEEDED(CreateStreamOnHGlobal(nullptr,TRUE,&memory))&&SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng,nullptr,&e))&&SUCCEEDED(e->Initialize(memory,WICBitmapEncoderNoCache))&&SUCCEEDED(e->CreateNewFrame(&k,nullptr))&&SUCCEEDED(k->Initialize(nullptr))&&SUCCEEDED(k->SetSize(256,256))&&SUCCEEDED(k->SetPixelFormat(&format))&&SUCCEEDED(k->WriteSource(plain,nullptr))&&SUCCEEDED(k->Commit())&&SUCCEEDED(e->Commit());
if(ok){
STATSTG s{};
HGLOBAL g=nullptr;
ok=SUCCEEDED(memory->Stat(&s,STATFLAG_NONAME))&&SUCCEEDED(GetHGlobalFromStream(memory,&g));
if(ok){
uint32_t bytes=(uint32_t)s.cbSize.QuadPart;
std::string head;
le(head,0,2);le(head,1,2);le(head,1,2);le(head,0,4);le(head,1,2);le(head,32,2);le(head,bytes,4);le(head,22,4);
auto* p=(const char*)GlobalLock(g);
std::ofstream out(to,std::ios::binary|std::ios::trunc);
out<<head;
if(p)out.write(p,bytes);
GlobalUnlock(g);
ok=p&&(bool)out;
}
}
for(IUnknown* u:std::initializer_list<IUnknown*>{k,e,memory,plain,scaled,one,d,f})if(u)u->Release();
return ok;
}
bool putOnDesktop(const Game& g){
PWSTR p=nullptr;
if(FAILED(SHGetKnownFolderPath(FOLDERID_Desktop,0,nullptr,&p))){CoTaskMemFree(p);return false;}
fs::path desktop=p;
CoTaskMemFree(p);
std::wstring name;
for(wchar_t c:wide(g.name))if(c>=32&&!wcschr(L"<>:\"/\\|?*",c))name+=c;
while(!name.empty()&&(name.back()==L' '||name.back()==L'.'))name.pop_back();
if(name.empty())name=wide(g.package);
std::error_code ec;
fs::path icon=home()/L"shortcuts"/path8(g.package+".ico");
fs::create_directories(icon.parent_path(),ec);
bool own=!g.icon.empty()&&iconFile(g.icon,icon);
IShellLinkW* link=nullptr;
IPersistFile* file=nullptr;
if(FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))))return false;
fs::path me=selfPath();
link->SetPath(me.c_str());
link->SetArguments((L"--run "+wide(g.package)).c_str());
link->SetWorkingDirectory(me.parent_path().c_str());
link->SetIconLocation(own?icon.c_str():me.c_str(),0);
bool ok=SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))&&SUCCEEDED(file->Save((desktop/(name+L".lnk")).c_str(),TRUE));
if(file)file->Release();
link->Release();
return ok;
}
std::string ownVersion(){
HRSRC r=FindResourceW(nullptr,MAKEINTRESOURCEW(1),MAKEINTRESOURCEW(16));
HGLOBAL h=r?LoadResource(nullptr,r):nullptr;
auto* p=h?(const BYTE*)LockResource(h):nullptr;
DWORD n=r?SizeofResource(nullptr,r):0;
for(DWORD i=0;p&&i+16<=n;i+=4)if(*(const DWORD*)(p+i)==0xfeef04bd){
DWORD a=*(const DWORD*)(p+i+8),b=*(const DWORD*)(p+i+12);
return std::to_string(a>>16)+"."+std::to_string(a&0xffff)+"."+std::to_string(b>>16);
}
return "0.0.0";
}
static std::string registry(HKEY root,const char* key,const char* name){
char b[256]{};
DWORD n=sizeof(b);
return RegGetValueA(root,key,name,RRF_RT_REG_SZ,nullptr,b,&n)?"":b;
}
static void hide(std::string& s,const std::wstring& word,const char* with){
std::string w=narrow(word);
if(w.size()<2)return;
auto low=[](char c){return (char)tolower((unsigned char)c);};
for(size_t p=0;;){
auto i=std::search(s.begin()+p,s.end(),w.begin(),w.end(),[&](char a,char b){return low(a)==low(b);});
if(i==s.end())break;
p=i-s.begin();
s.replace(p,w.size(),with);
p+=strlen(with);
}
}
std::string describeGame(const Game& g){
MEMORYSTATUSEX m{};
m.dwLength=sizeof(m);
GlobalMemoryStatusEx(&m);
std::string nt="SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
std::string s="ApkVR "+ownVersion()+"\nGame: "+g.name+" ("+g.package+") "+g.version+" "+g.engine+(g.old?" 32-bit":"")+"\nMovement: "+g.move+", found "+(g.found.empty()?"none":g.found)+" "+g.reason+"\nResult: "+loadGame(g.package,L"state")+" "+readLog(home()/L"logs"/path8(g.package+".result"))+"\nPlayed on: "+(loadGame(g.package,L"view")=="headset"?"VR headset":"monitor")+"\nRuns as: "+(loadGame(g.package,L"way").empty()?"0":loadGame(g.package,L"way"))+"\nGraphics level: "+loadGame(g.package,L"level")+" "+loadGame(g.package,L"graphics")+"\nGraphics card: "+loadGame(g.package,L"gpu")+"\nProcessor: "+registry(HKEY_LOCAL_MACHINE,"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0","ProcessorNameString")+"\nMemory: "+std::to_string((m.ullTotalPhys+(1ull<<29))>>30)+" GB\nWindows: "+registry(HKEY_LOCAL_MACHINE,nt.c_str(),"DisplayVersion")+" build "+registry(HKEY_LOCAL_MACHINE,nt.c_str(),"CurrentBuild")+"\n";
for(auto kind:{".log",".screen.txt",".previous.log"}){
std::string log=readLog(home()/L"logs"/path8(g.package+kind));
if(log.empty())continue;
if(log.size()>24000)log=log.substr(0,8000)+"\n[...]\n"+log.substr(log.size()-16000);
s+="\n--- "+std::string(kind)+" ---\n"+log;
}
wchar_t b[256]{};
DWORD n=256;
if(GetUserNameW(b,&n))hide(s,b,"<user>");
n=GetEnvironmentVariableW(L"USERPROFILE",b,256);
if(n&&n<256)hide(s,fs::path(std::wstring(b,n)).filename().wstring(),"<user>");
n=256;
if(GetComputerNameW(b,&n))hide(s,b,"<pc>");
return s;
}
static int number(const std::string& v){
int a=0,b=0,c=0;
sscanf(v.c_str(),"%d.%d.%d",&a,&b,&c);
return a*1000000+b*1000+c;
}
bool newerRelease(Release& out){
std::string s=webText(L"api.github.com",L"/repos/ScratchyGH/apkvr/releases/latest");
std::string tag=jsonField(s,0,s.size(),"tag_name");
if(tag.size()<2||tag[0]!='v'||number(tag.substr(1))<=number(ownVersion()))return false;
size_t link=s.find("/ScratchyGH/apkvr/releases/download/"+tag+"/apkvr.exe\"");
if(link==std::string::npos)return false;
size_t name=s.rfind("\"name\":",link);
for(;name!=std::string::npos&&s.compare(name,18,"\"name\":\"apkvr.exe\"");name=name?s.rfind("\"name\":",name-1):std::string::npos);
if(name==std::string::npos)return false;
out.version=tag.substr(1);
out.link=wide(s.substr(link,s.find('"',link)-link));
out.size=strtoull(jsonField(s,name,link,"size").c_str(),nullptr,10);
out.digest=jsonField(s,name,link,"digest");
return out.size>1000000&&out.digest.size()==71&&out.digest.starts_with("sha256:");
}
void installRelease(const Release& r,const Tell& tell){
fs::path me=selfPath(),fresh=me,old=me;
fresh+=L".new";
old+=L".old";
std::error_code ec;
fs::remove(fresh,ec);
if(!download(L"github.com",r.link,r.size,"ApkVR "+r.version,fresh,tell))throw std::runtime_error("The update could not be downloaded. Check your connection, and that ApkVR may write to its own folder.");
tell("Checking the update",1);
if("sha256:"+fileHash(fresh)!=r.digest){fs::remove(fresh,ec);throw std::runtime_error("The update was damaged, so it was not installed. Try again.");}
fs::remove(old,ec);
if(!MoveFileW(me.c_str(),old.c_str()))throw std::runtime_error("ApkVR can't replace itself in this folder. Download the new version from GitHub instead.");
if(!MoveFileW(fresh.c_str(),me.c_str())){MoveFileW(old.c_str(),me.c_str());throw std::runtime_error("The update could not be put in place. Your antivirus may have blocked it.");}
STARTUPINFOW s{};
s.cb=sizeof(s);
PROCESS_INFORMATION p{};
std::wstring command=L"\""+me.wstring()+L"\" --updated";
if(CreateProcessW(nullptr,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&s,&p)){CloseHandle(p.hThread);CloseHandle(p.hProcess);}
ExitProcess(0);
}
void sweepUpdate(){
fs::path old=selfPath();
old+=L".old";
std::error_code ec;
if(fs::exists(old,ec))std::thread([old]{for(int i=0;i<20;i++){std::error_code e;if(fs::remove(old,e)||!fs::exists(old,e))break;Sleep(500);}}).detach();
}
void preferFastCard(){
const wchar_t* key=L"Software\\Microsoft\\DirectX\\UserGpuPreferences";
for(auto& p:{selfPath(),core()/L"build-native"/L"refract_native.exe"}){
wchar_t b[256]{};
DWORD n=sizeof(b);
if(!RegGetValueW(HKEY_CURRENT_USER,key,p.c_str(),RRF_RT_REG_SZ,nullptr,b,&n))continue;
const wchar_t* v=L"GpuPreference=2;";
RegSetKeyValueW(HKEY_CURRENT_USER,key,p.c_str(),REG_SZ,v,(DWORD)(wcslen(v)+1)*2);
}
}
