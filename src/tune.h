#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
struct Quality{const char* name;int scale,texture,filter,samples;};
inline const Quality qualities[]{{"Original",100,0,0,0},{"High",85,2048,4,2},{"Medium",75,1024,2,1},{"Low",65,1024,1,1},{"Lower",55,512,1,1},{"Very low",45,512,1,1},{"Minimum",35,256,1,1}};
inline constexpr int lowest=6;
inline std::string describe(int level){
auto& q=qualities[std::clamp(level,0,lowest)];
std::string s=q.name;
if(!level)return s+" graphics";
s+=" graphics: textures up to "+std::to_string(q.texture)+", "+std::to_string(q.scale)+"% resolution";
return s+(q.samples<2?", no edge smoothing":"");
}
struct Hardware{
std::string name;
bool vulkan=false,software=false,borrowed=false;
uint64_t video=0,memory=0;
int level=0;
};
inline int startLevel(const Hardware& h){
if(h.software)return 5;
double v=h.video/1073741824.0,m=h.memory/1073741824.0;
int n=v>=5.5?0:v>=3.5?1:v>=1.7?2:v>=0.9?3:4;
if(m<7.5)n=std::max(n,2);
if(m<5.5)n=std::max(n,4);
return n;
}
struct Tuner{
int level=0,refresh=90;
double clock=0,windowStart=-1,settle=8;
int frames=0,slow=0,flat=0,flatFrom=0;
double before=0;
bool done=false,limited=false,leap=false,strict=false;
double goal()const{return strict?refresh*0.75:std::min(45.0,refresh*0.6);}
void restart(int n){
level=n;
windowStart=-1;
settle=8;
slow=flat=0;
before=0;
done=n>=lowest;
}
int update(double now,int shown,double gap){
if(done||shown<=0)return -1;
if(windowStart<0){windowStart=now+settle;frames=shown;return -1;}
if(now<windowStart){frames=shown;return -1;}
if(gap>1.5){windowStart=now+2;frames=shown;slow=0;return -1;}
if(now-windowStart<4)return -1;
double fps=(shown-frames)/(now-windowStart);
windowStart=now;
frames=shown;
if(before>0){
if(fps<before*1.08){
if(!flat++)flatFrom=wasLevel;
if(flat>=2&&fps<goal()){
done=limited=true;
before=0;
level=flatFrom;
return level;
}
}else flat=0;
before=0;
}
if(fps>=goal()){slow=0;return -1;}
if(++slow<2)return -1;
slow=0;
before=fps;
wasLevel=level;
level=std::min(lowest,level+(fps<goal()*0.5?2:1)+leap);
windowStart=now+4;
if(level==lowest)done=true;
return level;
}
int wasLevel=0;
};
