#include "send.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>
namespace fs=std::filesystem;
static std::mutex door;
static Sending state;
static std::vector<fs::path> arriving,ready;
static std::function<void()> told;
static std::atomic<unsigned> turn;
static std::atomic<int> active,uploads,wrong;
static bool locked;
static std::atomic<long long> touched;
static long long now(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static const char* page=R"(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width"><title>Send to ApkVR</title><style>body{background:#000;color:#e9e8e2;font:18px system-ui,sans-serif;max-width:30em;margin:8vh auto;padding:0 20px}input,button{font:inherit;display:block;width:100%;box-sizing:border-box;margin:12px 0;padding:14px;border-radius:12px;border:1px solid #444;background:#141416;color:inherit}button{background:#e9e8e2;color:#000;border:0}</style><h1>Send to ApkVR</h1><input id=c inputmode=numeric maxlength=4 placeholder="Code shown on your PC"><input id=f type=file multiple><button id=b>Send</button><p id=s></p><script>b.onclick=async()=>{const q='?c='+encodeURIComponent(c.value);if(!f.files.length){s.textContent='Choose a file first.';return}b.disabled=true;try{if(!(await fetch('/check'+q,{method:'POST'})).ok)throw 'That code did not match.';for(const x of f.files)await new Promise((ok,no)=>{const r=new XMLHttpRequest();r.open('POST','/up'+q+'&n='+encodeURIComponent(x.name));r.upload.onprogress=e=>s.textContent=x.name+' '+Math.floor(e.loaded*100/e.total)+'%';r.onload=()=>r.status==200?ok():no(r.responseText||'The PC refused it.');r.onerror=()=>no('The connection dropped.');r.send(x)});if(!(await fetch('/done'+q,{method:'POST'})).ok)throw 'The PC refused it.';s.textContent='Sent. ApkVR is adding it.'}catch(e){s.textContent=typeof e=='string'?e:'The PC did not answer.'}b.disabled=false}</script>)";
static void note(const std::string& s){
{
std::lock_guard<std::mutex> g(door);
state.status=s;
}
if(told)told();
}
Sending sending(){
std::lock_guard<std::mutex> g(door);
return state;
}
bool sendBusy(){
std::lock_guard<std::mutex> g(door);
return uploads>0||!ready.empty()||(!arriving.empty()&&now()-touched<60);
}
std::vector<fs::path> sentFiles(){
std::lock_guard<std::mutex> g(door);
std::vector<fs::path> out;
out.swap(ready);
return out;
}
static bool local(uint32_t a){
return (a>>24)==10||(a>>24)==127||(a>>20)==0xac1||(a>>16)==0xc0a8||(a>>16)==0xa9fe;
}
static std::string here(){
SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
if(s==INVALID_SOCKET)return "";
sockaddr_in to{},me{};
to.sin_family=AF_INET;
to.sin_port=htons(53);
inet_pton(AF_INET,"8.8.8.8",&to.sin_addr);
socklen_t n=sizeof(me);
char text[64]{};
if(!connect(s,(sockaddr*)&to,sizeof(to))&&!getsockname(s,(sockaddr*)&me,&n))inet_ntop(AF_INET,&me.sin_addr,text,sizeof(text));
closesocket(s);
return text;
}
static std::string decode(const std::string& s){
std::string out;
for(size_t i=0;i<s.size();i++){
if(s[i]=='%'&&i+2<s.size()&&isxdigit((unsigned char)s[i+1])&&isxdigit((unsigned char)s[i+2])){
out+=(char)strtoul(s.substr(i+1,2).c_str(),nullptr,16);
i+=2;
}else out+=s[i];
}
return out;
}
static std::string field(const std::string& target,const std::string& key){
size_t q=target.find('?');
while(q!=std::string::npos){
size_t a=q+1,e=target.find('&',a);
std::string part=target.substr(a,e==std::string::npos?e:e-a);
if(part.starts_with(key+"="))return decode(part.substr(key.size()+1));
q=e;
}
return "";
}
static std::string safe(std::string name){
if(size_t s=name.find_last_of("/\\");s!=std::string::npos)name=name.substr(s+1);
for(auto& c:name)if((unsigned char)c<32||strchr("<>:\"|?*",c))c='_';
while(!name.empty()&&(name[0]=='.'||name[0]==' '))name.erase(0,1);
std::string low=name;
for(auto& c:low)c=(char)tolower((unsigned char)c);
for(auto e:{".apk",".obb",".apks",".apkm",".xapk",".zip"})if(low.ends_with(e)&&name.size()<200)return name;
return "";
}
static void answer(SOCKET s,const char* status,const std::string& body,const char* type="text/plain"){
std::string r=std::string("HTTP/1.1 ")+status+"\r\nContent-Type: "+type+"; charset=utf-8\r\nContent-Length: "+std::to_string(body.size())+"\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n"+body;
for(size_t p=0;p<r.size();){
int k=send(s,r.data()+p,(int)(r.size()-p),0);
if(k<=0)break;
p+=k;
}
}
static void serve(SOCKET s,fs::path folder,std::string code,unsigned mine){
std::string head;
std::vector<char> b(1<<18);
size_t end;
while((end=head.find("\r\n\r\n"))==std::string::npos){
int k=recv(s,b.data(),4096,0);
if(k<=0||head.size()>16384)return;
head.append(b.data(),k);
}
std::string rest=head.substr(end+4);
head.resize(end);
size_t a=head.find(' '),e=head.find(' ',a+1);
if(a==std::string::npos||e==std::string::npos)return;
std::string method=head.substr(0,a),target=head.substr(a+1,e-a-1),low=head;
for(auto& c:low)c=(char)tolower((unsigned char)c);
long long length=0;
if(size_t p=low.find("\r\ncontent-length:");p!=std::string::npos)length=strtoll(low.c_str()+p+17,nullptr,10);
if(method=="GET"){answer(s,target=="/"?"200 OK":"404 Not Found",target=="/"?page:"",target=="/"?"text/html":"text/plain");return;}
if(method!="POST")return;
if(mine!=turn){answer(s,"403 Forbidden","Open Browser in ApkVR again.");return;}
if(field(target,"c")!=code){
answer(s,"403 Forbidden","That code did not match.");
if(++wrong>=10){
{
std::lock_guard<std::mutex> g(door);
locked=true;
state.on=false;
}
turn++;
note("Too many wrong codes. Leave this screen and come back for a new one.");
}
return;
}
if(target.starts_with("/check?")){answer(s,"200 OK","ok");return;}
if(target.starts_with("/done?")){
{
std::lock_guard<std::mutex> g(door);
ready.insert(ready.end(),arriving.begin(),arriving.end());
arriving.clear();
}
note("Received. Adding it to your library.");
answer(s,"200 OK","ok");
return;
}
std::string name=safe(field(target,"n"));
if(!target.starts_with("/up?")||name.empty()||length<=0){answer(s,"400 Bad Request","Send .apk or .obb files.");return;}
std::error_code ec;
fs::create_directories(folder,ec);
auto space=fs::space(folder,ec);
if(!ec&&space.available<(uintmax_t)length+(1ull<<30)){answer(s,"507 Insufficient Storage","The PC does not have enough free space.");return;}
fs::path to=folder/fs::path((const char8_t*)name.c_str()),part=to;
part+=".part";
uploads++;
long long have=0;
int shown=-1;
{
std::ofstream out(part,std::ios::binary|std::ios::trunc);
auto put=[&](const char* p,long long n){
n=std::min(n,length-have);
out.write(p,n);
have+=n;
touched=now();
if(int part_=(int)(have*100/length);part_!=shown){shown=part_;note("Receiving "+name+", "+std::to_string(part_)+"%");}
};
put(rest.data(),(long long)rest.size());
while(out&&have<length){
int k=recv(s,b.data(),(int)b.size(),0);
if(k<=0)break;
put(b.data(),k);
}
out.close();
if(!out)have=-1;
}
if(have==length){
fs::rename(part,to,ec);
if(!ec){
std::lock_guard<std::mutex> g(door);
if(std::find(arriving.begin(),arriving.end(),to)==arriving.end())arriving.push_back(to);
}
}
if(have!=length||ec){
fs::remove(part,ec);
note(name+" did not arrive whole. Send it again.");
answer(s,"500 Internal Server Error","It did not arrive whole.");
}else answer(s,"200 OK","ok");
uploads--;
}
void sendStart(const fs::path& folder,std::function<void()> changed){
{
std::lock_guard<std::mutex> g(door);
if(state.on||locked)return;
}
static std::once_flag once;
std::call_once(once,[]{WSADATA w;WSAStartup(MAKEWORD(2,2),&w);});
SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
if(s==INVALID_SOCKET)return;
int port=8765;
for(;port<8775;port++){
sockaddr_in a{};
a.sin_family=AF_INET;
a.sin_port=htons(port);
a.sin_addr.s_addr=htonl(INADDR_ANY);
if(!bind(s,(sockaddr*)&a,sizeof(a)))break;
}
if(port==8775||listen(s,8)){closesocket(s);return;}
std::error_code ec;
if(!uploads){
fs::remove_all(folder,ec);
std::lock_guard<std::mutex> g(door);
arriving.clear();
}
std::random_device random;
std::string code=std::to_string(1000+random()%9000),address=here();
unsigned mine=++turn;
wrong=0;
told=std::move(changed);
{
std::lock_guard<std::mutex> g(door);
state={true,address.empty()?"":"http://"+address+":"+std::to_string(port),code,""};
}
std::thread([s,folder,code,mine]{
while(mine==turn){
fd_set set;
FD_ZERO(&set);
FD_SET(s,&set);
timeval wait{0,300000};
if(select((int)s+1,&set,nullptr,nullptr,&wait)<=0)continue;
sockaddr_in from{};
socklen_t n=sizeof(from);
SOCKET c=accept(s,(sockaddr*)&from,&n);
if(c==INVALID_SOCKET)continue;
if(!local(ntohl(from.sin_addr.s_addr))||active>=16){closesocket(c);continue;}
DWORD ms=60000;
setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,(char*)&ms,sizeof(ms));
setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,(char*)&ms,sizeof(ms));
active++;
std::thread([c,folder,code,mine]{
try{serve(c,folder,code,mine);}catch(const std::exception&){}
shutdown(c,SD_SEND);
closesocket(c);
active--;
}).detach();
}
closesocket(s);
}).detach();
}
void sendStop(){
std::lock_guard<std::mutex> g(door);
if(state.on)turn++;
state={};
locked=false;
}
