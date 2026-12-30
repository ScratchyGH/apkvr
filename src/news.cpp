#include "news.h"
#include "engine.h"
#include "glass.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
struct Feature{const char *name,*text;};
static const Feature features[]{
{"Headset chip lock","Paid games you own run here while the Quest that bought them is plugged in. After one plug-in ApkVR remembers what you own, so it won't strike you for it. Games that check with Meta while running still need the headset itself."},
{"A menu inside VR","Playing in a PC headset? Click both thumbsticks to recentre, take pictures, record, change graphics or close the game."},
{"Favourites","Mark a game as a favourite and it stays at the top of your library."},
{"Time played","ApkVR now counts your hours in each game. Open More on a game to see them."}};
static constexpr int count=4;
static constexpr float gather=1.5f,shown=1.9f,change=1.3f,slide=.75f,stay=16.0f,back=.65f,each=slide+stay+back,loop=5.8f,pause=1.2f,fly=1.25f;
static constexpr float first=gather+shown+change,lastIn=first+count*(each+change),rest=lastIn+pause,rate=30,span=2.0f;
static float at=-1;
static float clamped(float v){return std::clamp(v,0.0f,1.0f);}
static float soften(float v){v=clamped(v);return v<.5f?4*v*v*v:1-std::pow(-2*v+2,3)/2;}
static float settle(float v){v=clamped(v);return 1-std::pow(1-v,4.0f);}
static float mixed(float a,float b,float t){return a+(b-a)*t;}
static int frameAt(float when){
const int opening=(int)(first*rate+.5f),held=(int)(loop*rate+.5f),turn=(int)(change*rate+.5f),part=held+turn;
if(when<first)return std::min((int)(when*rate+.5f),opening-1);
if(when>=lastIn)return opening+count*part+(int)((when-lastIn)*rate+.5f);
int i=std::min(count-1,(int)((when-first)/(each+change)));
float u=when-first-i*(each+change);
if(u<each)return opening+i*part+(int)(u*rate+.5f)%held;
return opening+i*part+held+std::min((int)((u-each)*rate),turn-1);
}
static ImU32 colour(int r,int g,int b,float a){return IM_COL32(r,g,b,(int)(255*clamped(a)+.5f));}
static std::vector<std::string> wrap(ImFont* f,float size,const std::string& s,float width){
std::vector<std::string> out{""};
for(size_t p=0;p<s.size();){
size_t e=std::min(s.find(' ',p),s.size());
std::string word=s.substr(p,e-p),joined=out.back().empty()?word:out.back()+" "+word;
if(!out.back().empty()&&f->CalcTextSizeA(size,FLT_MAX,0,joined.c_str()).x>width)out.push_back(word);
else out.back()=joined;
p=e+1;
}
return out;
}
static void centred(ImDrawList* d,ImFont* f,float size,float x,float y,ImU32 c,const char* s){
float n=f->CalcTextSizeA(size,FLT_MAX,0,s).x;
d->AddText(f,size,{std::round(x-n/2),std::round(y)},c,s);
}
static void story(ImDrawList* d,const Feature& f,ImFont* head,ImFont* body,float x,float wide,float middle,float dpi,float in,float out){
float big=42*dpi,mild=18*dpi,move=Motion::still?0:1.0f;
auto names=wrap(head,big,f.name,wide);
auto lines=wrap(body,mild,f.text,wide);
float y=middle-(names.size()*big*1.15f+18*dpi+lines.size()*mild*1.6f)/2,gone=soften(out/.35f),drift=-gone*24*dpi*move;
float n=0;
for(auto& s:names){
float e=settle((in-.18f-n*.07f)/.6f);
d->PushClipRect({x-30*dpi,y-2*dpi},{x+wide+40*dpi,y+big*1.2f},true);
d->AddText(head,big,{std::round(x+drift),std::round(y+(1-e)*big*1.2f*move)},colour(233,232,226,(Motion::still?e:1)*(e>0)*(1-gone)),s.c_str());
d->PopClipRect();
y+=big*1.15f;
n++;
}
y+=18*dpi;
n=0;
for(auto& s:lines){
float e=settle((in-.34f-n*.06f)/.6f);
d->AddText(body,mild,{std::round(x+drift),std::round(y+(1-e)*14*dpi*move)},colour(176,175,168,e*(1-gone)),s.c_str());
y+=mild*1.6f;
n++;
}
}
struct Change{unsigned icon;const char *name,*text;};
struct Release{const char *version;std::vector<Change> changes;};
static const Release releases[]{
{"2.1.0",{
{0xE701,"Wi-Fi DirectLoad","Pair with a code or type the headset's address. No data cable needed."},
{0xE898,"Send from a browser","Upload game files to this PC from the headset or a phone."},
{0xE714,"Setup videos","Ways to connect link to a tutorial."},
{0xE706,"Headset stays awake","While a paid game runs over Wi-Fi with the headset on its charger."},
{0xE895,"Wi-Fi drops","A paid game waits a minute before it pauses."},
{0xE724,"Send progress to Quest","Put the save from this PC back on your headset."},
{0xE81C,"Automatic save backups","Made before a launch. The last five are kept."},
{0xE916,"Instant replay","F7 saves the last 30 seconds. Turn it on in Settings."},
{0xE71B,"Desktop shortcuts","Start a game straight from your desktop."},
{0xE90F,"Fix this game","Tries other settings until the game runs."}}},
{"2.0.0",{
{0xE72E,"Headset chip lock","Paid games you own run while the Quest that bought them is connected."},
{0xE700,"Menu inside VR","Click both thumbsticks in a PC headset."},
{0xE734,"Favourites","Keep games at the top of your library."},
{0xE823,"Time played","Hours for each game, under More."},
{0xE73E,"Remembers what you own","No false strike when you add a game again."}}},
{"1.9.0",{
{0xE72C,"Starts again by itself","A game that won't start is retried with a more exact translator."},
{0xE713,"How it runs","Choose Fast, Exact or Careful for each game."},
{0xE950,"More Android parts","Fills in missing functions that games expect."}}},
{"1.8.0",{
{0xE95B,"PC VR headsets","Play through SteamVR, Windows Mixed Reality or Quest Link."},
{0xE896,"Get progress","Bring a game's save over from the headset."},
{0xE721,"Library search","Type to find a game in any folder."},
{0xE8B7,"Drop .obb files","In any order, they find their game."},
{0xE945,"Quicker later starts","Compiled shaders are kept."},
{0xE77B,"Your name","Shown by games that use Meta names."}}},
{"1.6.0",{
{0xE720,"Microphone","Games can hear you. N mutes."},
{0xE722,"Pictures and clips","F8 takes a picture, F9 records."},
{0xE765,"Your own controls","Change keys and gamepad buttons, per game too."},
{0xE74E,"Save backup","Back up a game's progress and restore it."},
{0xE753,"Cloud keeping","Move a removed game to OneDrive or another drive."},
{0xE74D,"Saves disk space","Compression and a Clean up button."},
{0xE8EC,"Game tags","Works, Has problems or Needs a real Quest."},
{0xE8C8,"Copy report","Everything needed when a game doesn't work."}}},
{"1.5.0",{
{0xE88E,"DirectLoad","Plug in a Quest or Pico and its games land in your library."},
{0xE74E,"Save APK","Write a game back out unchanged."},
{0xE7FC,"More test apps","Free games and apps to try ApkVR with."}}},
{"1.4.0",{
{0xE805,"Keyboard and mouse movement","Walk, sprint, teleport and reach with your arms."},
{0xE7F4,"OpenGL games","They run alongside Vulkan games."},
{0xE950,"32-bit games","Early Quest games work too."},
{0xE8F1,"More file types","Folders, .zip, .xapk, .apks and .apkm."},
{0xEA18,"Free games check","Paid copies are removed with a strike."}}}};
static float opened=-1,scrolled=0,wanted=0;
static int picked=-1;
void startChanges(){at=-1;opened=0;scrolled=wanted=0;picked=-1;}
static std::string glyph(unsigned c){return {(char)(0xE0|(c>>12)),(char)(0x80|((c>>6)&63)),(char)(0x80|(c&63))};}
static bool inside(ImVec2 a,ImVec2 b){
ImVec2 m=ImGui::GetIO().MousePos;
return ImGui::IsMousePosValid()&&m.x>=a.x&&m.y>=a.y&&m.x<b.x&&m.y<b.y;
}
static bool drawChanges(float dpi,ImFont* head,ImFont* body,ImFont* strong,ImFont* icons){
auto& io=ImGui::GetIO();
ImDrawList* d=ImGui::GetForegroundDrawList();
opened+=std::min(io.DeltaTime,.05f);
float a=Motion::still?1:settle(opened/.3f);
float W=io.DisplaySize.x,H=io.DisplaySize.y,w=std::min(880*dpi,W-56*dpi),h=std::min(660*dpi,H-48*dpi);
ImVec2 p{std::round((W-w)/2),std::round((H-h)/2+(1-a)*18*dpi)},q{p.x+w,p.y+h};
bool click=ImGui::IsMouseClicked(0)&&opened>.25f,close=ImGui::IsKeyPressed(ImGuiKey_Escape,false);
auto ink=[&](float v){return colour(233,232,226,v*a);};
auto soft=[&](float v){return colour(176,175,168,v*a);};
auto dim=[&](float v){return colour(17,17,19,v*a);};
d->AddRectFilled({0,0},io.DisplaySize,colour(8,8,9,.74f*a));
d->AddRectFilled(p,q,colour(27,28,31,a),22*dpi);
d->AddRect(p,q,colour(255,255,255,.09f*a),22*dpi);
d->AddText(head,28*dpi,{p.x+28*dpi,p.y+20*dpi},ink(1),"What's new");
d->AddText(body,14*dpi,{p.x+28*dpi,p.y+56*dpi},soft(.85f),"Every update from 1.4.0 to 2.1.0");
{
ImVec2 m{q.x-34*dpi,p.y+34*dpi};
bool over=inside({m.x-16*dpi,m.y-16*dpi},{m.x+16*dpi,m.y+16*dpi});
if(over)d->AddCircleFilled(m,16*dpi,colour(255,255,255,.1f*a));
float s=6*dpi;
d->AddLine({m.x-s,m.y-s},{m.x+s,m.y+s},ink(over?1:.7f),1.6f*dpi);
d->AddLine({m.x-s,m.y+s},{m.x+s,m.y-s},ink(over?1:.7f),1.6f*dpi);
if(over&&click)close=true;
}
constexpr int total=(int)std::size(releases);
ImVec2 va{p.x+152*dpi,p.y+90*dpi},vb{q.x-20*dpi,q.y-72*dpi};
float room=vb.y-va.y,wide=vb.x-va.x-10*dpi;
int columns=wide>=520*dpi?2:1;
float column=(wide-(columns-1)*18*dpi)/columns,tops[total],y=0;
d->PushClipRect(va,vb,true);
for(int r=0;r<total;r++){
const Release& v=releases[r];
tops[r]=y;
float top=va.y+y-scrolled;
d->AddText(head,22*dpi,{va.x,top},ink(1),v.version);
float n=head->CalcTextSizeA(22*dpi,FLT_MAX,0,v.version).x;
if(!r){
ImVec2 t=body->CalcTextSizeA(12*dpi,FLT_MAX,0,"Latest");
ImVec2 b{va.x+n+12*dpi,top+3*dpi};
d->AddRectFilled(b,{b.x+t.x+18*dpi,b.y+20*dpi},ink(.92f),10*dpi);
d->AddText(body,12*dpi,{b.x+9*dpi,b.y+10*dpi-t.y/2},dim(1),"Latest");
n+=t.x+30*dpi;
}
d->AddLine({va.x+n+14*dpi,top+13*dpi},{va.x+wide,top+13*dpi},colour(255,255,255,.08f*a));
y+=40*dpi;
int count=(int)v.changes.size();
for(int i=0;i<count;i+=columns){
float tall=0;
for(int c=0;c<columns&&i+c<count;c++){
const Change& k=v.changes[i+c];
float x=va.x+c*(column+18*dpi),cy=va.y+y-scrolled;
auto lines=wrap(body,13*dpi,k.text,column-52*dpi);
ImVec2 s{x,cy},e{x+40*dpi,cy+40*dpi},mid{x+20*dpi,cy+20*dpi};
d->AddRectFilled(s,e,r?colour(255,255,255,.07f*a):ink(.92f),12*dpi);
ImU32 mark=r?ink(.9f):dim(1);
if(icons){
std::string g=glyph(k.icon);
ImVec2 z=icons->CalcTextSizeA(18*dpi,FLT_MAX,0,g.c_str());
d->AddText(icons,18*dpi,{std::round(mid.x-z.x/2),std::round(mid.y-z.y/2)},mark,g.c_str());
}else d->AddCircleFilled(mid,4*dpi,mark);
d->AddText(strong,15*dpi,{x+52*dpi,cy},ink(1),k.name);
float ly=cy+20*dpi;
for(auto& l:lines){d->AddText(body,13*dpi,{x+52*dpi,ly},soft(1),l.c_str());ly+=17*dpi;}
tall=std::max({tall,40*dpi,ly-cy});
}
y+=tall+16*dpi;
}
y+=14*dpi;
}
d->PopClipRect();
float most=std::max(0.0f,y-14*dpi-room);
if(io.MouseWheel!=0){wanted-=io.MouseWheel*90*dpi;picked=-1;}
float step=ImGui::IsKeyPressed(ImGuiKey_DownArrow)?60*dpi:ImGui::IsKeyPressed(ImGuiKey_UpArrow)?-60*dpi:ImGui::IsKeyPressed(ImGuiKey_PageDown)?room*.85f:ImGui::IsKeyPressed(ImGuiKey_PageUp)?-room*.85f:0;
if(step!=0){wanted+=step;picked=-1;}
int on=0;
for(int r=0;r<total;r++)if(tops[r]<=scrolled+60*dpi)on=r;
if(most>0&&scrolled>=most-2*dpi)on=total-1;
if(picked>=0)on=picked;
float vy=p.y+90*dpi;
for(int r=0;r<total;r++,vy+=36*dpi){
ImVec2 s{p.x+22*dpi,vy},e{p.x+128*dpi,vy+30*dpi};
bool over=inside(s,e);
if(r==on)d->AddRectFilled(s,e,ink(.92f),15*dpi);
else if(over)d->AddRectFilled(s,e,colour(255,255,255,.08f*a),15*dpi);
d->AddText(strong,14*dpi,{s.x+14*dpi,s.y+15*dpi-strong->CalcTextSizeA(14*dpi,FLT_MAX,0,releases[r].version).y/2},r==on?dim(1):soft(1),releases[r].version);
if(over&&click){picked=r;wanted=tops[r];}
}
wanted=std::clamp(wanted,0.0f,most);
scrolled=Motion::still?wanted:mixed(scrolled,wanted,clamped(io.DeltaTime*14));
if(std::fabs(scrolled-wanted)<.5f)scrolled=wanted;
if(most>0){
float part=room/(most+room),bar=room*part,by=va.y+(room-bar)*(scrolled/most);
d->AddRectFilled({vb.x-3*dpi,by},{vb.x,by+bar},colour(255,255,255,.18f*a),2*dpi);
}
d->AddLine({p.x+1,q.y-64*dpi},{q.x-1,q.y-64*dpi},colour(255,255,255,.07f*a));
{
ImVec2 t=body->CalcTextSizeA(14*dpi,FLT_MAX,0,"Replay the 2.0 intro"),s{p.x+28*dpi,q.y-32*dpi-t.y/2};
bool over=inside({s.x-6*dpi,s.y-6*dpi},{s.x+t.x+6*dpi,s.y+t.y+6*dpi});
d->AddText(body,14*dpi,s,over?ink(1):soft(.85f),"Replay the 2.0 intro");
d->AddLine({s.x,s.y+t.y},{s.x+t.x,s.y+t.y},over?ink(.6f):soft(.35f));
if(over&&click){opened=-1;at=0;return true;}
}
{
ImVec2 s{q.x-148*dpi,q.y-50*dpi},e{q.x-24*dpi,q.y-14*dpi};
bool over=inside(s,e);
d->AddRectFilled(s,e,ink(over?1:.9f),18*dpi);
ImVec2 t=strong->CalcTextSizeA(15*dpi,FLT_MAX,0,"Got it");
d->AddText(strong,15*dpi,{(s.x+e.x-t.x)/2,(s.y+e.y-t.y)/2},dim(1),"Got it");
if(over&&click)close=true;
}
if(click&&!inside(p,q))close=true;
if(close){opened=-1;saveSetting(L"news",210);return true;}
return opened<.4f||scrolled!=wanted;
}
void startNews(){opened=-1;at=0;}
bool newsShowing(){return at>=0||opened>=0;}
bool drawNews(float dpi,ImFont* head,ImFont* body,ImFont* strong,ImFont* icons,ImVec2 logo,float logoSize){
if(at<0)return opened>=0&&drawChanges(dpi,head,body,strong,icons);
auto& io=ImGui::GetIO();
at+=std::min(io.DeltaTime,.05f);
if(ImGui::IsKeyPressed(ImGuiKey_Escape,false))at=std::max(at,rest);
if(ImGui::IsMouseClicked(0)&&at>.6f&&at<rest){
float next=rest;
for(int i=count-1;i>=0;i--){float start=first+i*(each+change);if(at<start+slide+.5f)next=start+slide+.5f;}
if(at<first-change)next=first-change;
at=std::max(at,next);
}
if(at>=rest+fly){if(setting(L"news",0)<200)saveSetting(L"news",200);startChanges();return true;}
ImDrawList* d=ImGui::GetForegroundDrawList();
ImVec2 size=io.DisplaySize;
float W=size.x,H=size.y,R=std::min(W*.19f,H*.225f);
ImVec2 mid{W*.5f,H*.45f},side{W*.29f,H*.47f},centre=mid;
float away=clamped((at-rest)/fly),veil=clamped(at/.45f),r=R,out=0,local=0;
float alpha=clamped((at-.1f)/.6f),when=std::min(at,rest);
int index=-1;
if(at>=first&&at<lastIn){
int i=std::min(count-1,(int)((at-first)/(each+change)));
float u=at-first-i*(each+change);
if(u<each){
index=i;
local=u;
float m=soften(u/slide)*(1-soften((u-slide-stay)/back));
out=clamped(u-slide-stay);
centre={mixed(mid.x,side.x,m),mixed(mid.y,side.y,m)};
r=R*(1-.08f*m);
}
}
if(Motion::still){
auto settled=[&](int shape){return shape==0?gather+shown-.05f:shape>count?rest:first+(shape-1)*(each+change)+1.6f;};
int step=at<first?0:at<lastIn?1+(int)((at-first)/(each+change)):count+1;
float begin=step==0?gather+shown:first+(step-1)*(each+change)+each,p=(at-begin)/change;
if(step<=count&&p>0){
when=settled(p<.5f?step:step+1);
alpha=std::fabs(p*2-1);
}else when=settled(step);
}
ImVec2 flat{0,0},shot=centre;
float flatW=0,cross=0,hole=0;
if(at>=rest){
float e=soften(away/.7f),w=mixed(R*2.043f,logoSize,e);
ImVec2 from{mid.x,mid.y+.048f*R},to{logo.x+logoSize/2,logo.y+logoSize*.3684f},now{mixed(from.x,to.x,e),mixed(from.y,to.y,e)};
flatW=w;
flat={now.x-w/2,now.y-w*.3684f};
r=w/2.043f;
shot={now.x,now.y-.048f*r};
cross=soften((away-.25f)/.3f);
alpha=1-cross;
float g=clamped((away-.5f)/.5f);
hole=g*g*std::hypot(W,H)*1.1f;
}
if(hole<1)d->AddRectFilled({0,0},size,colour(17,17,19,veil));
else d->AddCircle({logo.x+logoSize/2,logo.y+logoSize*.37f},hole+std::hypot(W,H)*.55f,colour(17,17,19,1),160,std::hypot(W,H)*1.1f);
drawNewsFrame(d,frameAt(when),shot,r*span,alpha);
if(at>gather*.5f&&at<first){
float a=settle((at-gather*.7f)/.8f)*(1-clamped((at-gather-shown)/.35f));
centred(d,head,34*dpi,mid.x,H*.80f+(1-a)*(Motion::still?0:16*dpi),colour(233,232,226,a),"New in ApkVR 2.0");
}
if(index>=0){
float x=W*.52f,wide=std::min(W*.42f,500*dpi);
story(d,features[index],head,body,x,wide,H*.47f,dpi,local,out);
}
if(at>first&&at<lastIn){
int now=std::min(count-1,(int)((at-first)/(each+change)));
float wide=34*dpi,gap=8*dpi,x=W/2-(count*wide+(count-1)*gap)/2,y=H-44*dpi,done=clamped((at-first-now*(each+change))/each);
for(int i=0;i<count;i++,x+=wide+gap){
d->AddRectFilled({x,y},{x+wide,y+3*dpi},colour(233,232,226,.16f),2*dpi);
float fill=i<now?1:i==now?done:0;
if(fill>0)d->AddRectFilled({x,y},{x+wide*fill,y+3*dpi},colour(233,232,226,.9f),2*dpi);
}
}
if(at>=lastIn){
if(cross>0)drawLogo(d,flat,flatW,colour(233,232,226,cross));
float a=clamped((at-lastIn-.3f)/.5f)*(1-clamped(away*4));
centred(d,head,36*dpi,mid.x,mid.y+R*1.08f,colour(233,232,226,a),"ApkVR");
}
if(at<rest){
const char* hint="Click for the next one, Esc to skip";
float px=14*dpi,n=body->CalcTextSizeA(px,FLT_MAX,0,hint).x;
d->AddText(body,px,{std::round(W-n-24*dpi),std::round(H-34*dpi)},colour(146,147,149,veil*.8f),hint);
}
return true;
}
