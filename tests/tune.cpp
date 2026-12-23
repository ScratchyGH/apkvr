#include "../src/tune.h"
#include <cstdio>
int main(){
int bad=0;
auto run=[&](const char* name,int start,auto speed,int wanted,int tolerance,bool limited){
Tuner t;
t.restart(start);
double shown=0;
int changes=0;
for(double now=0;now<240;now+=0.016){
double f=speed(t.level,now);
shown+=f*0.016;
if(t.update(now,(int)shown,f<0.7?5:1/f)>=0)changes++;
}
bool ok=std::abs(t.level-wanted)<=tolerance&&t.limited==limited;
bad+=!ok;
printf("%s %s: level %d after %d changes, %.0f fps%s\n",ok?"ok":"FAIL",name,t.level,changes,speed(t.level,239.0),t.limited?", processor limited":"");
};
auto pixels=[](double base){return [base](int l,double){double s=qualities[l].scale/100.0;return std::min(90.0,base/(0.25+0.75*s*s));};};
run("fast card",0,pixels(200),0,0,false);
run("middling card",0,pixels(33),2,1,false);
run("weak card",0,pixels(18),5,1,false);
run("hopeless card",0,pixels(5),6,0,false);
run("slow processor",0,[](int,double){return 30.0;},0,0,true);
run("slow loading screen",0,[](int,double t){return t<40?0.2:88.0;},0,0,false);
run("one short stutter",0,[](int,double t){return t>60&&t<65?20.0:88.0;},0,0,false);
Hardware h;
auto start=[&](double video,double memory,bool software,int wanted){
h.video=(uint64_t)(video*1073741824);h.memory=(uint64_t)(memory*1073741824);h.software=software;
if(startLevel(h)!=wanted){bad++;printf("FAIL start %g GB: %d\n",video,startLevel(h));}
};
start(12,32,false,0);start(4,16,false,1);start(2,16,false,2);start(1,8,false,3);start(8,4,false,4);start(0,16,true,5);
printf("bad %d\n",bad);
return bad;
}
