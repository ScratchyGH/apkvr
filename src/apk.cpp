#include "apk.h"
#include <zlib.h>
#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
std::string utf8(const fs::path& p){auto s=p.u8string();return {s.begin(),s.end()};}
fs::path path8(const std::string& s){return fs::path(std::u8string(s.begin(),s.end()));}
template<class T>static T at(const std::string& s,size_t i){
T v{};
if(i<=s.size()&&s.size()-i>=sizeof(T))std::memcpy(&v,s.data()+i,sizeof(T));
return v;
}
Zip::Zip(const fs::path& file):in(file,std::ios::binary){
if(!in)throw std::runtime_error("The file could not be opened.");
in.seekg(0,std::ios::end);
uint64_t total=(uint64_t)in.tellg(),span=std::min<uint64_t>(total,66000);
std::string tail(span,0);
in.seekg((std::streamoff)(total-span));
in.read(tail.data(),(std::streamsize)span);
size_t end=tail.rfind("PK\5\6");
if(end==std::string::npos)throw std::runtime_error("This is not a valid APK or ZIP file.");
uint64_t count=at<uint16_t>(tail,end+10),size=at<uint32_t>(tail,end+12),offset=at<uint32_t>(tail,end+16),place=total-span+end;
if(end>=20&&at<uint32_t>(tail,end-20)==0x07064b50&&(offset==0xffffffff||count==0xffff||size==0xffffffff)){
uint64_t z=at<uint64_t>(tail,end-12);
std::string h(56,0);
in.clear();
in.seekg((std::streamoff)z);
in.read(h.data(),56);
if(at<uint32_t>(h,0)==0x06064b50){count=at<uint64_t>(h,32);size=at<uint64_t>(h,40);offset=at<uint64_t>(h,48);place=z;}
}
if(size>place||size>(512u<<20))throw std::runtime_error("The file is damaged or incomplete.");
base=place-size>=offset?place-size-offset:0;
std::string dir(size,0);
in.clear();
in.seekg((std::streamoff)(base+offset));
if(!in.read(dir.data(),(std::streamsize)size))throw std::runtime_error("The file is damaged or incomplete.");
for(size_t p=0;p+46<=dir.size()&&at<uint32_t>(dir,p)==0x02014b50;){
Entry e;
size_t n=at<uint16_t>(dir,p+28),x=at<uint16_t>(dir,p+30),c=at<uint16_t>(dir,p+32);
if(p+46+n+x+c>dir.size())break;
e.method=at<uint16_t>(dir,p+10);
e.packed=at<uint32_t>(dir,p+20);
e.size=at<uint32_t>(dir,p+24);
e.offset=at<uint32_t>(dir,p+42);
e.name=dir.substr(p+46,n);
for(size_t q=p+46+n,stop=q+x;q+4<=stop;){
size_t id=at<uint16_t>(dir,q),len=at<uint16_t>(dir,q+2),v=q+4;
if(id==1){
if(e.size==0xffffffff){e.size=at<uint64_t>(dir,v);v+=8;}
if(e.packed==0xffffffff){e.packed=at<uint64_t>(dir,v);v+=8;}
if(e.offset==0xffffffff)e.offset=at<uint64_t>(dir,v);
}
q+=4+len;
}
entries.push_back(std::move(e));
p+=46+n+x+c;
}
}
const Entry* Zip::find(const std::string& name)const{
for(auto& e:entries)if(e.name==name)return &e;
return nullptr;
}
void Zip::read(const Entry& e,const std::function<bool(const char*,size_t)>& sink){
std::string h(30,0);
in.clear();
in.seekg((std::streamoff)(base+e.offset));
if(!in.read(h.data(),30)||at<uint32_t>(h,0)!=0x04034b50)throw std::runtime_error("The file is damaged or incomplete.");
in.seekg(at<uint16_t>(h,26)+at<uint16_t>(h,28),std::ios::cur);
std::vector<char> from(1<<18),to(1<<18);
uint64_t left=e.packed,made=0;
if(e.method==0){
while(left){
size_t n=(size_t)std::min<uint64_t>(left,from.size());
if(!in.read(from.data(),(std::streamsize)n))throw std::runtime_error("The file is damaged or incomplete.");
if(!sink(from.data(),n))return;
left-=n;
}
return;
}
if(e.method!=8)throw std::runtime_error("The file uses an unsupported compression type.");
z_stream z{};
if(inflateInit2(&z,-15)!=Z_OK)throw std::runtime_error("Out of memory.");
std::unique_ptr<z_stream,decltype(&inflateEnd)> guard(&z,inflateEnd);
int state=Z_OK;
while(state!=Z_STREAM_END){
if(!z.avail_in){
size_t n=(size_t)std::min<uint64_t>(left,from.size());
if(!n||!in.read(from.data(),(std::streamsize)n))throw std::runtime_error("The file is damaged or incomplete.");
left-=n;
z.next_in=(Bytef*)from.data();
z.avail_in=(uInt)n;
}
z.next_out=(Bytef*)to.data();
z.avail_out=(uInt)to.size();
state=inflate(&z,Z_NO_FLUSH);
if(state!=Z_OK&&state!=Z_STREAM_END)throw std::runtime_error("The file is damaged or incomplete.");
size_t n=to.size()-z.avail_out;
made+=n;
if(made>e.size)throw std::runtime_error("The file is damaged or incomplete.");
if(n&&!sink(to.data(),n))return;
}
}
std::string Zip::text(const Entry& e,uint64_t limit){
std::string out;
if(e.size>limit)return out;
out.reserve((size_t)e.size);
read(e,[&](const char* p,size_t n){out.append(p,n);return true;});
return out;
}
struct Strings{
std::vector<std::string> list;
Strings()=default;
Strings(const std::string& s,size_t p){
size_t head=at<uint16_t>(s,p+2),size=at<uint32_t>(s,p+4),count=at<uint32_t>(s,p+8),flags=at<uint32_t>(s,p+16),start=at<uint32_t>(s,p+20);
if(count>(size>>2)||p+size>s.size())return;
for(size_t i=0;i<count;i++){
size_t q=p+start+at<uint32_t>(s,p+head+i*4);
std::string out;
if(flags&0x100){
if(at<uint8_t>(s,q)&0x80)q++;
q++;
size_t n=at<uint8_t>(s,q++);
if(n&0x80)n=(n&0x7f)<<8|at<uint8_t>(s,q++);
if(q<s.size())out=s.substr(q,n);
}else{
size_t n=at<uint16_t>(s,q);
q+=2;
if(n&0x8000){n=(n&0x7fff)<<16|at<uint16_t>(s,q);q+=2;}
for(size_t k=0;k<n&&q+1<s.size();k++,q+=2){
uint32_t c=at<uint16_t>(s,q);
if(c>=0xd800&&c<0xdc00&&k+1<n){c=0x10000+((c-0xd800)<<10)+(at<uint16_t>(s,q+2)-0xdc00);q+=2;k++;}
if(c<0x80)out+=(char)c;
else if(c<0x800){out+=(char)(0xc0|c>>6);out+=(char)(0x80|(c&63));}
else if(c<0x10000){out+=(char)(0xe0|c>>12);out+=(char)(0x80|(c>>6&63));out+=(char)(0x80|(c&63));}
else{out+=(char)(0xf0|c>>18);out+=(char)(0x80|(c>>12&63));out+=(char)(0x80|(c>>6&63));out+=(char)(0x80|(c&63));}
}
}
list.push_back(std::move(out));
}
}
std::string operator[](size_t i)const{return i<list.size()?list[i]:"";}
};
struct Attribute{std::string name,word;uint32_t id=0,type=0,number=0;};
using Element=std::function<void(const std::string&,const std::vector<Attribute>&)>;
static void readXml(const std::string& s,const Element& element,const std::function<void()>& leave=nullptr){
Strings names;
std::vector<uint32_t> ids;
for(size_t p=8;p+8<=s.size();){
size_t type=at<uint16_t>(s,p),head=at<uint16_t>(s,p+2),size=at<uint32_t>(s,p+4);
if(size<8||p+size>s.size())break;
if(type==1)names=Strings(s,p);
else if(type==0x180)for(size_t q=p+head;q+4<=p+size;q+=4)ids.push_back(at<uint32_t>(s,q));
else if(type==0x102){
size_t b=p+head,start=at<uint16_t>(s,b+8),step=at<uint16_t>(s,b+10),count=at<uint16_t>(s,b+12);
std::vector<Attribute> list;
for(size_t i=0;i<count&&step>=20;i++){
size_t q=b+start+i*step;
Attribute a;
uint32_t n=at<uint32_t>(s,q+4),raw=at<uint32_t>(s,q+8);
a.name=names[n];
a.id=n<ids.size()?ids[n]:0;
a.type=at<uint8_t>(s,q+15);
a.number=at<uint32_t>(s,q+16);
if(a.type==3)a.word=names[a.number];
else if(raw!=0xffffffff)a.word=names[raw];
list.push_back(std::move(a));
}
element(names[at<uint32_t>(s,b+4)],list);
}else if(type==0x103&&leave)leave();
p+=size;
}
}
struct Value{int density=0;std::string text;uint32_t reference=0;};
class Table{
std::string s;
Strings pool;
public:
explicit Table(std::string gameText):s(std::move(gameText)){}
std::vector<Value> values(uint32_t id,int depth=0){
std::vector<Value> out;
if(!id||depth>6)return out;
for(size_t p=at<uint16_t>(s,2);p+8<=s.size();){
size_t type=at<uint16_t>(s,p),size=at<uint32_t>(s,p+4);
if(size<8||p+size>s.size())break;
if(type==1&&pool.list.empty())pool=Strings(s,p);
if(type==0x200&&at<uint32_t>(s,p+8)==id>>24)package(p,size,id,out);
p+=size;
}
std::vector<Value> done;
for(auto& v:out){
if(!v.reference){done.push_back(v);continue;}
for(auto& r:values(v.reference,depth+1)){done.push_back(r);if(!r.density)done.back().density=v.density;}
}
return done;
}
private:
void package(size_t p,size_t size,uint32_t id,std::vector<Value>& out){
uint32_t want=id>>16&255,index=id&0xffff;
for(size_t q=p+at<uint16_t>(s,p+2);q+8<=p+size;){
size_t type=at<uint16_t>(s,q),head=at<uint16_t>(s,q+2),length=at<uint32_t>(s,q+4);
if(length<8||q+length>p+size)break;
if(type==0x201&&at<uint8_t>(s,q+8)==want){
int flags=at<uint8_t>(s,q+9);
uint32_t count=at<uint32_t>(s,q+12),start=at<uint32_t>(s,q+16),place=0xffffffff;
if(flags&1){
for(uint32_t i=0;i<count;i++)if(at<uint16_t>(s,q+head+i*4)==index)place=at<uint16_t>(s,q+head+i*4+2)*4u;
}else if(index<count){
if(flags&2){uint16_t o=at<uint16_t>(s,q+head+index*2);if(o!=0xffff)place=o*4u;}
else place=at<uint32_t>(s,q+head+index*4);
}
if(place!=0xffffffff){
size_t e=q+start+place;
int mode=at<uint16_t>(s,e+2);
Value v;
v.density=at<uint16_t>(s,q+20+14);
uint32_t kind=0,gameText=0;
if(mode&8){kind=mode>>8;gameText=at<uint32_t>(s,e+4);}
else if(!(mode&1)){kind=at<uint8_t>(s,e+8+3);gameText=at<uint32_t>(s,e+8+4);}
if(kind==3)v.text=pool[gameText];
else if(kind==1)v.reference=gameText;
if(kind==3||kind==1){
uint16_t language=at<uint16_t>(s,q+20+8);
if(language&&language!=0x6e65)v.density=-1;
out.push_back(v);
}
}
}
q+=length;
}
}
};
static std::string lower(std::string s){
for(auto& c:s)c=(char)std::tolower((unsigned char)c);
return s;
}
static bool image(const std::string& name){
auto s=lower(name);
return s.ends_with(".png")||s.ends_with(".jpg")||s.ends_with(".webp");
}
struct Hint{const char* word;Move move;int weight;};
static const Hint hints[]{
{"GorillaLocomotion",Move::arms,12},{"GorillaTagger",Move::arms,10},{"GorillaPlayer",Move::arms,8},{"unStickDistance",Move::arms,10},{"denormalizedVelocityAverage",Move::arms,12},{"leftHandFollower",Move::arms,8},{"wasLeftHandTouching",Move::arms,10},{"IterativeCollisionSphereCast",Move::arms,12},{"CollisionsSphereCast",Move::arms,10},{"defaultSlideFactor",Move::arms,8},{"minimumRaycastDistance",Move::arms,6},{"maxArmLength",Move::arms,5},{"jumpMultiplier",Move::arms,3},{"maxJumpSpeed",Move::arms,3},{"velocityLimit",Move::arms,2},{"leftHandTouching",Move::arms,6},{"isLeftHandColliding",Move::arms,6},{"wasLeftHandColliding",Move::arms,8},{"leftHandColliding",Move::arms,6},{"HandPushOff",Move::arms,8},{"PushOffGround",Move::arms,8},{"pushOffForce",Move::arms,5},{"HandPropulsion",Move::arms,8},{"ArmLocomotion",Move::arms,9},{"ArmMovement",Move::arms,7},{"HandLocomotion",Move::arms,8},{"HandBasedMovement",Move::arms,8},{"HandWalk",Move::arms,7},{"KnuckleWalk",Move::arms,9},{"MonkeMovement",Move::arms,9},{"MonkeyMovement",Move::arms,9},{"MonkeLocomotion",Move::arms,9},{"ApeLocomotion",Move::arms,9},{"ApeMovement",Move::arms,9},{"handSurfaceVelocity",Move::arms,6},{"SurfaceGrip",Move::arms,3},{"groundPushForce",Move::arms,5},{"PalmPush",Move::arms,7},
{"ArmSwing",Move::swing,9},{"SwingLocomotion",Move::swing,9},{"HandSwingMovement",Move::swing,9},{"SwingToMove",Move::swing,9},{"SwingToWalk",Move::swing,9},{"WalkInPlace",Move::swing,8},{"RunInPlace",Move::swing,8},{"JogInPlace",Move::swing,8},{"ArmPump",Move::swing,8},{"swingSpeedThreshold",Move::swing,6},
{"SmoothLocomotion",Move::sticks,8},{"OVRPlayerController",Move::sticks,8},{"DynamicMoveProvider",Move::sticks,8},{"HVRPlayerController",Move::sticks,8},{"AutoHandPlayer",Move::sticks,8},{"HexaBody",Move::sticks,9},{"BNGPlayerController",Move::sticks,8},{"ContinuousMoveProvider",Move::sticks,8},{"ContinuousMovement",Move::sticks,8},{"CharacterControllerDriver",Move::sticks,7},{"SimpleCapsuleWithStickMovement",Move::sticks,8},{"movement_direct",Move::sticks,8},{"JoystickMove",Move::sticks,8},{"JoystickLocomotion",Move::sticks,8},{"ThumbstickMove",Move::sticks,8},{"ThumbstickLocomotion",Move::sticks,8},{"StickMovement",Move::sticks,8},{"StickLocomotion",Move::sticks,8},{"AnalogMove",Move::sticks,6},{"moveInputSource",Move::sticks,5},{"LocomotionController",Move::sticks,4},{"PlayerLocomotion",Move::sticks,4},{"VRMovement",Move::sticks,4},{"PlayerMovement",Move::sticks,4},{"FirstPersonController",Move::sticks,4},{"PlayerMotor",Move::sticks,3},{"sprintSpeed",Move::sticks,3},{"strafeSpeed",Move::sticks,3},{"moveSpeed",Move::sticks,3},{"walkSpeed",Move::sticks,3},{"CharacterController",Move::sticks,3},
{"TeleportationProvider",Move::teleport,5},{"LocomotionTeleport",Move::teleport,6},{"PlayerTeleport",Move::teleport,5},{"TeleportController",Move::teleport,5},{"function_teleport",Move::teleport,6},{"TeleportArc",Move::teleport,5},{"TeleportBeam",Move::teleport,5},{"TeleportMarker",Move::teleport,4},{"TeleportPoint",Move::teleport,4},{"BlinkLocomotion",Move::teleport,7},{"DashTeleport",Move::teleport,7}};
Verdict classify(const std::string& names){
std::string s=lower(names);
int sum[(int)Move::count]{},best[(int)Move::count]{};
const char* why[(int)Move::count]{};
for(auto& h:hints){
if(s.find(lower(h.word))==std::string::npos)continue;
int m=(int)h.move;
sum[m]+=h.weight;
if(h.weight>best[m]){best[m]=h.weight;why[m]=h.word;}
}
auto say=[&](Move m){return Verdict{m,why[(int)m],true};};
int arms=sum[(int)Move::arms],swing=sum[(int)Move::swing],sticks=sum[(int)Move::sticks],teleport=sum[(int)Move::teleport];
if(arms>=8&&arms>=swing)return say(Move::arms);
if(swing>=6)return say(Move::swing);
if(sticks>=6||(sticks>=3&&teleport<5))return say(Move::sticks);
if(teleport>=4)return say(Move::teleport);
if(sticks>=3)return say(Move::sticks);
if(arms>=5)return {Move::mixed,why[(int)Move::arms],true};
return {Move::room,"",false};
}
Move learnMove(const std::string& log,Move now){
bool stick=false,walk=false,hop=false,any=false;
for(size_t p=0;(p=log.find("binding action=",p))!=std::string::npos;){
size_t e=log.find('\n',p);
std::string row=lower(log.substr(p+15,(e==std::string::npos?log.size():e)-p-15));
p+=15;
any=true;
if(row.find("/input/thumbstick")==std::string::npos)continue;
stick=true;
std::string name=row.substr(0,row.find(' '));
for(auto w:{"teleport","blink"})hop|=name.find(w)!=std::string::npos;
for(auto w:{"move","walk","locomot","strafe","run"})walk|=name.find(w)!=std::string::npos;
}
if(!any)return now;
if(!stick&&(now==Move::sticks||now==Move::teleport||now==Move::mixed))return Move::room;
if(walk&&now!=Move::arms&&now!=Move::swing)return Move::sticks;
if(hop&&now!=Move::arms&&now!=Move::swing)return Move::teleport;
return now;
}
struct Part{std::string tag;std::vector<Attribute> list;std::vector<Part> inside;};
static const Attribute* pick(const Part& e,uint32_t id){
for(auto& a:e.list)if(a.id==id)return &a;
return nullptr;
}
static std::string named(const Part& e){auto* a=pick(e,0x01010003);return a?a->word:"";}
static std::string whole(const std::string& name,const std::string& package){
if(name.empty())return name;
if(name[0]=='.')return package+name;
return name.find('.')==std::string::npos?package+"."+name:name;
}
static std::string typed(const Attribute& a,bool resource){
char b[64];
float f;
std::memcpy(&f,&a.number,4);
switch(a.type){
case 1:snprintf(b,64,resource?"int:0x%08x":"ref:0x%08x",a.number);return b;
case 4:snprintf(b,64,"float:%.9g",f);return b;
case 16:snprintf(b,64,"int:%d",(int)a.number);return b;
case 17:snprintf(b,64,"int:0x%08x",a.number);return b;
case 18:return a.number?"boolean:true":"boolean:false";
}
std::string s="string:"+a.word;
for(auto& c:s)if(c=='\n'||c=='\r')c=' ';
return s;
}
static void meta(const Part& e,const std::string& prefix,std::map<std::string,std::string>& out){
for(auto& m:e.inside)if(m.tag=="meta-data"&&!named(m).empty()){
if(auto* r=pick(m,0x01010025);r&&r->type==1)out[prefix+named(m)]=typed(*r,true);
else if(auto* v=pick(m,0x01010024))out[prefix+named(m)]=typed(*v,false);
}
}
static std::string style(const Part& e){
auto* a=pick(e,0x01010000);
char b[16];
if(!a||a->type!=1)return "";
snprintf(b,16,"0x%08x",a->number);
return b;
}
static void describe(const Part& root,ApkInfo& a){
a.target=32;
const Part* app=nullptr;
std::string allowed;
for(auto& e:root.inside){
if((e.tag=="uses-permission"||e.tag=="uses-permission-sdk-23")&&!named(e).empty())allowed+=(allowed.empty()?"":",")+named(e);
if(e.tag=="uses-sdk")if(auto* t=pick(e,0x01010270);t&&t->type==16)a.target=(int)t->number;
if(e.tag=="application")app=&e;
}
if(!app)return;
auto& p=a.properties;
p["targetSdk"]=std::to_string(a.target);
if(!allowed.empty())p["permissions"]=allowed;
a.mic=allowed.find("android.permission.RECORD_AUDIO")!=std::string::npos;
if(!named(*app).empty())p["application"]=whole(named(*app),a.package);
if(!style(*app).empty())p["theme"]=style(*app);
meta(*app,"meta.",p);
const Part* launch=nullptr;
int best=0;
std::string kinds;
for(auto& e:app->inside)if(e.tag=="activity"||e.tag=="activity-alias")for(auto& f:e.inside)if(f.tag=="intent-filter"){
bool main=false;
int score=0;
std::string list;
for(auto& x:f.inside){
std::string n=named(x);
main|=x.tag=="action"&&n=="android.intent.action.MAIN";
if(x.tag!="category")continue;
list+=(list.empty()?"":",")+n;
if(n=="android.intent.category.LAUNCHER")score=std::max(score,2);
if(n=="com.oculus.intent.category.VR"||n=="org.khronos.openxr.intent.category.IMMERSIVE_HMD")score=std::max(score,1);
}
if(main&&score>best){best=score;launch=&e;kinds=list;}
}
if(!launch)return;
std::string name=whole(named(*launch),a.package);
const Part* real=launch;
if(launch->tag=="activity-alias")if(auto* t=pick(*launch,0x01010202)){
name=whole(t->word,a.package);
for(auto& e:app->inside)if(e.tag=="activity"&&whole(named(e),a.package)==name)real=&e;
}
p["activity"]=name;
if(!style(*real).empty())p["activity.theme"]=style(*real);
if(!kinds.empty())p["activity.categories"]=kinds;
meta(*real,"activity.meta.",p);
if(real!=launch)meta(*launch,"activity.meta.",p);
for(auto& e:app->inside){
if(e.tag=="activity-alias"){
if(auto* t=pick(e,0x01010202);t&&!named(e).empty())p["alias."+whole(named(e),a.package)]=whole(t->word,a.package);
continue;
}
if(e.tag!="activity"||named(e).empty())continue;
std::string own="activity@"+whole(named(e),a.package)+".";
if(auto* m=pick(e,0x0101001d);m&&m->number)p[own+"mode"]=std::to_string(m->number);
if(&e==real)continue;
if(!style(e).empty())p[own+"theme"]=style(e);
meta(e,own+"meta.",p);
}
}
ApkHead readHead(const fs::path& file){
ApkHead h;
Zip zip(file);
if(auto* manifest=zip.find("AndroidManifest.xml"))readXml(zip.text(*manifest,16u<<20),[&](const std::string& tag,const std::vector<Attribute>& list){
if(tag=="manifest")for(auto& t:list){
if(t.name=="package")h.package=t.word;
if(t.name=="split")h.split=t.word;
}
});
return h;
}
ApkInfo readApk(const fs::path& file){
Zip zip(file);
auto* manifest=zip.find("AndroidManifest.xml");
if(!manifest)throw std::runtime_error("No AndroidManifest.xml inside, so this is not an APK.");
ApkInfo a;
uint32_t label=0,icon=0,major=0;
Part root;
std::vector<Part> open;
readXml(zip.text(*manifest,16u<<20),[&](const std::string& tag,const std::vector<Attribute>& list){
open.push_back({tag,list,{}});
for(auto& t:list){
if(tag=="manifest"){
if(t.name=="package")a.package=t.word;
if(t.id==0x0101021b)a.code=t.number;
if(t.id==0x01010576)major=t.number;
if(t.id==0x0101021c)a.version=t.word;
}
if(tag=="application"){
if(t.id==0x01010001){if(t.type==1)label=t.number;else a.label=t.word;}
if(t.id==0x01010002&&t.type==1)icon=t.number;
}
if(t.word.find("com.oculus.intent.category.VR")!=std::string::npos||t.word.find("IMMERSIVE_HMD")!=std::string::npos||t.word=="com.samsung.android.vr.application.mode"||t.word=="android.hardware.vr.headtracking")a.vr=true;
}
},[&]{
if(open.empty())return;
Part done=std::move(open.back());
open.pop_back();
if(open.empty())root=std::move(done);
else open.back().inside.push_back(std::move(done));
});
a.code|=(int64_t)major<<32;
if(a.package.empty()||a.package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._")!=std::string::npos)throw std::runtime_error("The APK's manifest could not be read.");
if(auto* e=zip.find("resources.arsc")){
Table table(zip.text(*e,128u<<20));
int best=-2;
for(auto& v:table.values(label))if(!v.text.empty()&&v.density>best){best=v.density;a.label=v.text;}
best=-2;
std::string xml;
auto pick=[&](uint32_t id){
for(auto& v:table.values(id)){
if(image(v.text)&&v.density<0xfff0&&v.density>best&&zip.find(v.text)){best=v.density;a.icon=v.text;}
else if(lower(v.text).ends_with(".xml"))xml=v.text;
}
};
pick(icon);
if(a.icon.empty()&&!xml.empty())if(auto* x=zip.find(xml)){
uint32_t front=0;
readXml(zip.text(*x,1u<<20),[&](const std::string& tag,const std::vector<Attribute>& list){
if(tag=="foreground")for(auto& t:list)if(t.type==1)front=t.number;
});
pick(front);
}
}
if(auto* e=zip.find("assets/bin/Data/settings.xml")){
std::string x=lower(zip.text(*e,4u<<20));
size_t p=x.find("useobb");
a.obb=p!=std::string::npos&&x.substr(p,40).find(">true")!=std::string::npos;
}
bool arm64=false,arm32=false,native=false;
uint64_t largest=0;
std::string names;
const Entry* gameText=nullptr;
const Entry* script=nullptr;
for(auto& e:zip.entries){
arm64|=e.name.starts_with("lib/arm64-v8a/");
arm32|=e.name.starts_with("lib/armeabi");
native|=e.name.starts_with("lib/")&&e.name.ends_with(".so");
if(a.icon.empty()||!largest){
if(!a.icon.empty())largest=1;
}
if(e.name.ends_with("/libunity.so"))a.engine="Unity";
else if(e.name.ends_with("/libUE4.so")||e.name.ends_with("/libUnreal.so"))a.engine="Unreal";
else if(e.name.ends_with("/libgodot_android.so"))a.engine="Godot";
else if(e.name.ends_with("/libcocos2djs.so")||e.name.ends_with("/libcocos2dcpp.so"))a.engine="Cocos2d-x";
else if(e.name.ends_with("/libdefoldextension.so")||e.name.ends_with("/libdmengine.so"))a.engine="Defold";
else if(e.name.ends_with("/libgdx.so"))a.engine="libGDX";
else if(e.name.ends_with("/libCryEngine.so")||e.name.ends_with("/libAndroidLauncher.so"))a.engine="CRYENGINE";
else if(e.name.ends_with("/libStride.so")||e.name.ends_with("/libxenko.so"))a.engine="Stride";
else if(e.name.ends_with("/libo3de.so")||e.name.ends_with("/libLY.so"))a.engine="O3DE";
if(e.name.ends_with("Metadata/global-metadata.dat"))gameText=&e;
if(e.name.ends_with("Managed/Assembly-CSharp.dll"))script=&e;
if(e.name.find("godot-xr-tools")!=std::string::npos)names+=e.name+"\n";
}
a.arm=arm64;
a.old=arm32&&!arm64;
describe(root,a);
if(a.icon.empty())for(auto& e:zip.entries)if(image(e.name)&&lower(e.name).find("icon")!=std::string::npos&&e.size>largest){largest=e.size;a.icon=e.name;}
bool readable=false;
if(gameText){
std::string s=zip.text(*gameText);
readable=at<uint32_t>(s,0)==0xfab11baf;
names+=s;
}else if(script){
names+=zip.text(*script);
readable=true;
}else if(!names.empty())readable=true;
Verdict v=classify(names);
if(v.sure){a.move=v.move;a.reason=v.reason;a.detected=true;}
else{
std::string id=lower(a.package+" "+a.label);
bool ape=false;
for(const char* s:{"gorilla","monke","chimp","baboon","gtag"," ape","ape "})ape|=id.find(s)!=std::string::npos;
if(ape){a.move=Move::arms;a.reason="name";}
else a.move=a.engine!="Unity"?Move::sticks:readable?Move::room:Move::mixed;
}
if(a.label.empty())a.label=a.package;
for(auto& [k,v]:a.properties)if(k.ends_with("bHasOBBFiles"))a.obb|=v.find("true")!=std::string::npos;
return a;
}
