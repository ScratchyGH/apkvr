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
void startNews(){at=0;}
bool newsShowing(){return at>=0;}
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
void drawNews(float dpi,ImFont* head,ImFont* body,ImVec2 logo,float logoSize){
if(at<0)return;
auto& io=ImGui::GetIO();
at+=std::min(io.DeltaTime,.05f);
if(ImGui::IsKeyPressed(ImGuiKey_Escape,false))at=std::max(at,rest);
if(ImGui::IsMouseClicked(0)&&at>.6f&&at<rest){
float next=rest;
for(int i=count-1;i>=0;i--){float start=first+i*(each+change);if(at<start+slide+.5f)next=start+slide+.5f;}
if(at<first-change)next=first-change;
at=std::max(at,next);
}
if(at>=rest+fly){at=-1;saveSetting(L"news",200);return;}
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
}
