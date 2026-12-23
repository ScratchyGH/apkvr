#include "engine.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <optional>
#include <stdexcept>
template<class T>static T at(const std::string& s,size_t i){
T v{};
if(i<=s.size()&&s.size()-i>=sizeof(T))memcpy(&v,s.data()+i,sizeof(T));
return v;
}
[[noreturn]] static void broken(){throw std::runtime_error("The Android files are damaged. Try the download again.");}
struct Node{
uint32_t id=0;
int mode=0;
uint64_t size=0;
uint32_t flags=0;
std::string blocks;
bool folder()const{return (mode&0xf000)==0x4000;}
bool file()const{return (mode&0xf000)==0x8000;}
bool link()const{return (mode&0xf000)==0xa000;}
};
class Volume{
std::ifstream in;
uint64_t base=0;
uint32_t block=0,perGroup=0,inodeSize=0,descriptor=0,first=0;
struct Run{uint64_t from,to,count;};
std::string raw(uint64_t p,size_t n){
std::string s(n,0);
in.clear();
in.seekg((std::streamoff)(base+p));
if(!in.read(s.data(),(std::streamsize)n))broken();
return s;
}
void extents(const std::string& s,std::vector<Run>& out,int depth){
if(at<uint16_t>(s,0)!=0xf30a||depth>5)broken();
int count=at<uint16_t>(s,2),level=at<uint16_t>(s,6);
for(int i=0;i<count;i++){
size_t p=12+i*12;
if(p+12>s.size())broken();
if(level){extents(raw(((uint64_t)at<uint16_t>(s,p+8)<<32|at<uint32_t>(s,p+4))*block,block),out,depth+1);continue;}
uint32_t n=at<uint16_t>(s,p+4);
if(n>32768)continue;
out.push_back({at<uint32_t>(s,p),(uint64_t)at<uint16_t>(s,p+6)<<32|at<uint32_t>(s,p+8),n});
}
}
public:
Volume(const fs::path& file,uint64_t offset):in(file,std::ios::binary),base(offset){
if(!in)broken();
std::string s=raw(1024,1024);
if(at<uint16_t>(s,56)!=0xef53)broken();
block=1024u<<at<uint32_t>(s,24);
perGroup=at<uint32_t>(s,40);
inodeSize=at<uint16_t>(s,88);
first=at<uint32_t>(s,20);
descriptor=at<uint32_t>(s,96)&0x80?std::max<uint32_t>(32,at<uint16_t>(s,254)):32;
if(!perGroup||inodeSize<128||block>65536)broken();
}
Node node(uint32_t id){
uint32_t g=(id-1)/perGroup,i=(id-1)%perGroup;
std::string d=raw((uint64_t)(first+1)*block+(uint64_t)g*descriptor,descriptor);
uint64_t table=at<uint32_t>(d,8);
if(descriptor>=64)table|=(uint64_t)at<uint32_t>(d,40)<<32;
std::string s=raw(table*block+(uint64_t)i*inodeSize,inodeSize);
return {id,at<uint16_t>(s,0),(uint64_t)at<uint32_t>(s,108)<<32|at<uint32_t>(s,4),at<uint32_t>(s,32),s.substr(40,60)};
}
void read(const Node& n,const std::function<void(const char*,size_t)>& sink){
if(n.link()&&n.size<60){sink(n.blocks.data(),(size_t)n.size);return;}
if(n.flags&0x10000000||!(n.flags&0x80000))broken();
std::vector<Run> runs;
extents(n.blocks,runs,0);
std::sort(runs.begin(),runs.end(),[](auto& a,auto& b){return a.from<b.from;});
uint64_t done=0;
std::string b(1<<20,0);
auto blank=[&](uint64_t until){
until=std::min(until,n.size);
while(done<until){
size_t k=(size_t)std::min<uint64_t>(until-done,b.size());
std::fill_n(b.data(),k,0);
sink(b.data(),k);
done+=k;
}
};
for(auto& r:runs){
blank(r.from*block);
uint64_t left=std::min(r.count*block,n.size-std::min(n.size,done)),p=r.to*block;
in.clear();
in.seekg((std::streamoff)(base+p));
while(left){
size_t k=(size_t)std::min<uint64_t>(left,b.size());
if(!in.read(b.data(),(std::streamsize)k))broken();
sink(b.data(),k);
left-=k;
done+=k;
}
}
blank(n.size);
}
std::string text(const Node& n){
if(n.size>64u<<20)broken();
std::string s;
read(n,[&](const char* p,size_t k){s.append(p,k);});
return s;
}
std::vector<std::pair<std::string,uint32_t>> list(const Node& n){
std::vector<std::pair<std::string,uint32_t>> out;
std::string s=text(n);
for(size_t p=0;p+8<=s.size();){
uint32_t id=at<uint32_t>(s,p),size=at<uint16_t>(s,p+4),length=at<uint8_t>(s,p+6);
if(size<8||p+8+length>s.size())break;
std::string name=s.substr(p+8,length);
if(id&&name!="."&&name!="..")out.push_back({name,id});
p+=size;
}
return out;
}
std::optional<Node> find(const std::string& path){
std::deque<std::string> queue;
auto split=[](const std::string& s){
std::deque<std::string> v;
for(size_t p=0;p<=s.size();){size_t e=std::min(s.find('/',p),s.size());if(e>p)v.push_back(s.substr(p,e-p));p=e+1;}
return v;
};
queue=split(path);
std::vector<Node> trail{node(2)};
for(int hops=0;!queue.empty();){
std::string part=queue.front();
queue.pop_front();
if(part==".")continue;
if(part==".."){if(trail.size()>1)trail.pop_back();continue;}
if(!trail.back().folder())return {};
uint32_t id=0;
for(auto& e:list(trail.back()))if(e.first==part)id=e.second;
if(!id)return {};
Node n=node(id);
if(n.link()){
if(++hops>40)return {};
std::string to=text(n);
if(!to.empty()&&to[0]=='/')trail.resize(1);
auto more=split(to);
queue.insert(queue.begin(),more.begin(),more.end());
}else trail.push_back(n);
}
return trail.back();
}
};
static void write(Volume& v,const Node& n,const fs::path& to){
fs::create_directories(to.parent_path());
std::ofstream f(to,std::ios::binary|std::ios::trunc);
v.read(n,[&](const char* p,size_t k){f.write(p,(std::streamsize)k);});
f.close();
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
static int copyTree(Volume& v,const std::string& from,const fs::path& to,const std::string& only,const std::function<void()>& tick){
auto root=v.find(from);
if(!root||!root->folder())return 0;
int count=0;
for(auto& e:v.list(*root)){
if(e.first=="hwasan"||e.first.find_first_of("\\/:*?\"<>|")!=std::string::npos)continue;
std::optional<Node> n=v.node(e.second);
if(n->link())n=v.find(from+"/"+e.first);
if(!n)continue;
if(n->folder())count+=copyTree(v,from+"/"+e.first,to/path8(e.first),only,tick);
else if(n->file()&&(only.empty()||e.first.ends_with(only))){write(v,*n,to/path8(e.first));count++;tick();}
}
return count;
}
static uint64_t systemOffset(const fs::path& image){
std::ifstream in(image,std::ios::binary);
auto raw=[&](uint64_t p,size_t n){
std::string s(n,0);
in.clear();
in.seekg((std::streamoff)p);
if(!in.read(s.data(),(std::streamsize)n))broken();
return s;
};
std::string h=raw(512,92);
if(h.compare(0,8,"EFI PART"))broken();
uint64_t table=at<uint64_t>(h,72)*512,start=0;
uint32_t count=std::min(at<uint32_t>(h,80),256u),size=at<uint32_t>(h,84);
if(size<128||size>4096)broken();
std::string wanted;
for(char c:std::string("super")){wanted+=c;wanted+='\0';}
wanted+=std::string(2,'\0');
for(uint32_t i=0;i<count;i++){
std::string e=raw(table+(uint64_t)i*size,size);
if(!e.compare(56,wanted.size(),wanted))start=at<uint64_t>(e,32)*512;
}
if(!start)broken();
std::string m=raw(start+12288,256);
if(at<uint32_t>(m,0)!=0x414c5030)broken();
uint32_t head=at<uint32_t>(m,8),tables=at<uint32_t>(m,44),parts=at<uint32_t>(m,80),partCount=at<uint32_t>(m,84),partSize=at<uint32_t>(m,88),runs=at<uint32_t>(m,92),runSize=at<uint32_t>(m,100);
if(tables>16u<<20)broken();
std::string t=raw(start+12288+head,tables);
for(uint32_t i=0;i<partCount&&i<256;i++){
size_t p=parts+(size_t)i*partSize;
if(p+48>t.size())broken();
std::string name(t.c_str()+p,strnlen(t.c_str()+p,36));
if(name!="system")continue;
uint32_t firstRun=at<uint32_t>(t,p+40);
if(at<uint32_t>(t,p+44)!=1)broken();
size_t r=runs+(size_t)firstRun*runSize;
if(at<uint32_t>(t,r+8))broken();
return start+at<uint64_t>(t,r+12)*512;
}
broken();
}
static void unzipOne(const fs::path& zip,const std::string& name,const fs::path& to){
Zip z(zip);
auto* e=z.find(name);
if(!e)broken();
std::ofstream f(to,std::ios::binary|std::ios::trunc);
z.read(*e,[&](const char* p,size_t n){f.write(p,(std::streamsize)n);return (bool)f;});
f.close();
if(!f)throw std::runtime_error("The disk is full or not writable.");
}
void buildAndroid(const fs::path& image,const fs::path& target,const Progress& progress){
Volume system(image,systemOffset(image));
int done=0;
auto tick=[&]{progress("Setting up Android files",std::min(1.0f,++done/1700.0f));};
if(copyTree(system,"/system/lib64",target/L"system"/L"lib64",".so",tick)<100)broken();
for(const char* d:{"etc/security","fonts"})copyTree(system,std::string("/system/")+d,target/L"system"/path8(d),"",tick);
for(const char* f:{"system/etc/fonts.xml","system/framework/framework-res.apk","system/framework/framework.jar","system/build.prop"})if(auto n=system.find(f))write(system,*n,target/path8(f));
fs::path package=target/L"package.tmp",inner=target/L"inner.tmp",payload=target/L"payload.tmp";
std::error_code ec;
for(const char* name:{"runtime","art","i18n","tzdata","os.statsd","conscrypt"}){
std::string id=std::string("com.android.")+name;
auto n=system.find("/system/apex/"+id+".apex");
if(!n)n=system.find("/system/apex/"+id+".capex");
if(!n)broken();
write(system,*n,package);
bool wrapped=Zip(package).find("original_apex");
if(wrapped)unzipOne(package,"original_apex",inner);
unzipOne(wrapped?inner:package,"apex_payload.img",payload);
{
Volume v(payload,0);
for(const char* part:{"lib64","bin","etc","javalib","cacerts"})copyTree(v,std::string("/")+part,target/L"apex"/path8(id)/path8(part),"",tick);
}
fs::remove(package,ec);
fs::remove(inner,ec);
fs::remove(payload,ec);
}
fs::create_directories(target/L"system"/L"bin");
fs::copy_file(target/L"apex"/L"com.android.runtime"/L"bin"/L"linker64",target/L"system"/L"bin"/L"linker64",fs::copy_options::overwrite_existing);
for(const char* d:{"system/app","vendor/lib64","product/lib64","system_ext/lib64","odm"})fs::create_directories(target/path8(d));
for(const char* d:{"system","vendor","product"}){
fs::path to=target/path8(d)/L"etc"/L"openxr"/L"1";
fs::create_directories(to);
for(const char* f:{"active_runtime.json","active_runtime.arm64-v8a.json"})std::ofstream(to/path8(f),std::ios::binary)<<"{\"file_format_version\":\"1.0.0\",\"runtime\":{\"name\":\"apkvr\",\"library_path\":\"libopenxr_runtime.so\"}}\n";
}
std::ofstream(target/L"refract_symlinks.txt");
}
