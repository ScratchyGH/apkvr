#include "store.h"
#include "engine.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <mutex>
#include <thread>
template<class T>static T need(HMODULE m,const char* name){return (T)(void*)GetProcAddress(m,name);}
#define CALL(m,name) need<decltype(&name)>(m,#name)
static const wchar_t *github=L"raw.githubusercontent.com",*strikeServer=L"apkvr.heavengtwashere.workers.dev";
static bool read(const wchar_t* host,const std::wstring& path,std::string& body,DWORD& answer,const wchar_t* verb=L"GET"){
HMODULE m=LoadLibraryW(L"winhttp.dll");
if(!m)return false;
auto close=CALL(m,WinHttpCloseHandle);
HINTERNET web=CALL(m,WinHttpOpen)(L"apkvr",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0),line=nullptr,ask=nullptr;
if(web){
CALL(m,WinHttpSetTimeouts)(web,4000,4000,5000,6000);
line=CALL(m,WinHttpConnect)(web,host,INTERNET_DEFAULT_HTTPS_PORT,0);
}
if(line)ask=CALL(m,WinHttpOpenRequest)(line,verb,path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE);
DWORD size=4,got=0;
answer=0;
body.clear();
bool ok=ask&&CALL(m,WinHttpSendRequest)(ask,nullptr,0,nullptr,0,0,0)&&CALL(m,WinHttpReceiveResponse)(ask,nullptr)&&CALL(m,WinHttpQueryHeaders)(ask,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&answer,&size,nullptr);
char b[16384];
while(ok&&(ok=CALL(m,WinHttpReadData)(ask,b,sizeof(b),&got))&&got&&body.size()<(4u<<20))body.append(b,got);
for(HINTERNET h:{ask,line,web})if(h)close(h);
return ok;
}
static std::string field(const std::string& s,size_t from,size_t to,const char* key){
std::string k=std::string("\"")+key+"\"";
size_t p=s.find(k,from);
if(p==std::string::npos||p>=to)return "";
p=s.find_first_not_of(" :",p+k.size());
if(p==std::string::npos)return "";
if(s[p]=='"'){size_t e=s.find('"',p+1);return e==std::string::npos?"":s.substr(p+1,e-p-1);}
return s.substr(p,s.find_first_of(",}",p)-p);
}
static std::string plain(const std::string& s){
std::string r;
for(size_t i=0;i<s.size();i++){
if(s[i]!='\\'||i+1>=s.size()){r+=s[i];continue;}
if(s[++i]!='u'||i+4>=s.size()){r+=s[i];continue;}
r+=narrow(std::wstring(1,(wchar_t)strtol(s.substr(i+1,4).c_str(),nullptr,16)));
i+=4;
}
return r;
}
Price storePrice(const std::string& package,std::string& text,std::string* name){
if(package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._")!=std::string::npos)return Price::absent;
std::string s;
DWORD answer=0;
if(!read(github,L"/threethan/MetaMetadata/main/data/oculus_public/"+wide(package)+L".json",s,answer))return Price::unknown;
if(answer==404)return Price::absent;
if(answer!=200)return Price::unknown;
if(name)*name=plain(field(s,0,s.size(),"display_name"));
size_t a=s.find("\"current_offer\"");
if(a==std::string::npos)return Price::absent;
size_t b=s.find("\"price\"",a),e=b==std::string::npos?b:s.find('}',b);
if(e==std::string::npos||b-a>400)return Price::absent;
std::string amount=field(s,b,e,"offset_amount");
if(amount.empty())return Price::absent;
if(strtoll(amount.c_str(),nullptr,10)<=0)return Price::free;
text=field(s,b,e,"formatted");
return Price::paid;
}
static std::string sha(const std::string& s){
HMODULE m=LoadLibraryW(L"bcrypt.dll");
BCRYPT_ALG_HANDLE a=nullptr;
BCRYPT_HASH_HANDLE h=nullptr;
unsigned char out[32]{};
if(!m||CALL(m,BCryptOpenAlgorithmProvider)(&a,L"SHA256",nullptr,0))return "";
if(!CALL(m,BCryptCreateHash)(a,&h,nullptr,0,nullptr,0,0)){
CALL(m,BCryptHashData)(h,(PUCHAR)s.data(),(ULONG)s.size(),0);
CALL(m,BCryptFinishHash)(h,out,32,0);
CALL(m,BCryptDestroyHash)(h);
}
CALL(m,BCryptCloseAlgorithmProvider)(a,0);
std::string r;
char t[3];
for(auto c:out){snprintf(t,3,"%02X",c);r+=t;}
return r;
}
static std::string hardwareId(){
std::string id;
DWORD n=GetSystemFirmwareTable('RSMB',0,nullptr,0);
std::string t(n,0);
if(n>8&&GetSystemFirmwareTable('RSMB',0,t.data(),n)==n)for(size_t p=8;p+4<n;){
unsigned type=(unsigned char)t[p],length=(unsigned char)t[p+1];
if(type==127||length<4)break;
if(type==1&&length>=24&&p+24<=n){
std::string u=t.substr(p+8,16);
if(u.find_first_not_of(u[0])!=std::string::npos)id=u;
break;
}
p+=length;
while(p+1<n&&(t[p]||t[p+1]))p++;
p+=2;
}
if(id.empty()){
char g[64]{};
DWORD size=sizeof(g);
RegGetValueA(HKEY_LOCAL_MACHINE,"SOFTWARE\\Microsoft\\Cryptography","MachineGuid",RRF_RT_REG_SZ|RRF_SUBKEY_WOW6464KEY,nullptr,g,&size);
id=g;
}
return id;
}
static const std::string& deviceHash(){
static std::string hash=sha("apkvr device "+hardwareId());
return hash;
}
std::string deviceCode(){
static std::string code=[]{
const std::string& h=deviceHash();
return h.size()<12?std::string("UNKNOWN"):h.substr(0,4)+"-"+h.substr(4,4)+"-"+h.substr(8,4);
}();
return code;
}
static std::string seal(int n){return std::to_string(n)+" "+sha("apkvr strikes "+std::to_string(n)+" "+deviceCode());}
static std::vector<fs::path> noteFiles(){
wchar_t p[MAX_PATH]{};
std::vector<fs::path> r{home()/L"device"};
if(GetEnvironmentVariableW(L"ProgramData",p,MAX_PATH))r.push_back(fs::path(p)/L"ApkVR"/L"device");
return r;
}
static int opened(const std::string& s){
int n=atoi(s.c_str());
return n>0&&n<=3&&s==seal(n)?n:0;
}
static std::mutex guard;
static void write(int n){
std::string s=seal(n);
for(auto& f:noteFiles()){
std::error_code e;
fs::create_directories(f.parent_path(),e);
std::ofstream(f,std::ios::binary|std::ios::trunc)<<s;
}
RegSetKeyValueA(HKEY_CURRENT_USER,"Software\\ApkVR","device",REG_SZ,s.c_str(),(DWORD)s.size()+1);
}
static int count(){
int n=0;
for(auto& f:noteFiles()){
std::ifstream in(f,std::ios::binary);
std::string s;
std::getline(in,s);
n=std::max(n,opened(s));
}
char b[128]{};
DWORD size=sizeof(b);
if(!RegGetValueA(HKEY_CURRENT_USER,"Software\\ApkVR","device",RRF_RT_REG_SZ,nullptr,b,&size))n=std::max(n,opened(b));
return n;
}
int strikes(){
std::lock_guard<std::mutex> g(guard);
return count();
}
static fs::path unsent(){return home()/L"device.unsent";}
static bool askServer(const std::wstring& path,const wchar_t* verb){
std::string s;
DWORD answer=0;
if(deviceHash().size()!=64||!read(strikeServer,path,s,answer,verb)||answer!=200)return false;
std::string n=field(s,0,s.size(),"strikes");
if(n.empty())return false;
std::lock_guard<std::mutex> g(guard);
int here=count(),there=std::clamp(atoi(n.c_str()),0,3);
if(there>here)write(there);
return true;
}
void syncStrikes(){
static std::mutex once;
std::lock_guard<std::mutex> g(once);
if(strikes())checkUnban();
std::vector<std::string> lines;
{
std::lock_guard<std::mutex> l(guard);
std::ifstream in(unsent(),std::ios::binary);
for(std::string t;std::getline(in,t);)if(!t.empty())lines.push_back(t);
}
std::wstring device=L"?device="+wide(deviceHash());
if(lines.empty()){askServer(L"/status"+device,L"GET");return;}
for(size_t i=0;i<lines.size();i++){
if(i)Sleep(6000);
if(!askServer(L"/strike"+device+L"&games="+wide(lines[i]),L"POST"))return;
std::lock_guard<std::mutex> l(guard);
std::ifstream in(unsent(),std::ios::binary);
std::string left,t;
std::getline(in,t);
while(std::getline(in,t))left+=t+"\n";
in.close();
std::ofstream(unsent(),std::ios::binary|std::ios::trunc)<<left;
}
}
int addStrike(const std::string& games){
std::lock_guard<std::mutex> g(guard);
int n=std::min(3,count()+1);
write(n);
std::ofstream(unsent(),std::ios::binary|std::ios::app)<<games<<"\n";
std::thread(syncStrikes).detach();
return n;
}
bool banned(){return strikes()>=3;}
bool checkUnban(){
std::string s;
DWORD answer=0;
if(!read(github,L"/ScratchyGH/apkvr/main/unban.txt",s,answer)||answer!=200||s.find(deviceCode())==std::string::npos)return false;
std::lock_guard<std::mutex> g(guard);
write(0);
return true;
}
std::string webText(const wchar_t* host,const std::wstring& path){
std::string s;
DWORD answer=0;
return read(host,path,s,answer)&&answer==200?s:"";
}
std::string jsonField(const std::string& s,size_t from,size_t to,const char* key){return field(s,from,to,key);}
