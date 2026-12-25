#include "glass.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "shaders.h"
using Microsoft::WRL::ComPtr;
struct GlassData{float rect[4],radius,edge,bend,blur,tint[4],size[2],light[2],opacity,shadow,body,shine;};
struct SceneryData{float size[2],time,mixing,look[2],amount,pad;ID3D11ShaderResourceView *before,*now;};
struct LoadingData{float size[2],time,open,centre[2],half,round,amount,scale,pad[2];ID3D11ShaderResourceView* art;};
static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11DeviceContext> context;
static ComPtr<ID3D11PixelShader> glassShader,sceneryShader,loadingShader;
static ComPtr<ID3D11Texture2D> reel;
static ComPtr<ID3D11ShaderResourceView> reelView;
static int reelShown=-1;
static ComPtr<ID3D11Buffer> constants;
static ComPtr<ID3D11SamplerState> sampler;
static ComPtr<ID3D11Texture2D> copy;
static ComPtr<ID3D11ShaderResourceView> behind,blank;
static UINT copyWidth,copyHeight;
static DXGI_FORMAT copyFormat;
float Motion::step=1/60.0f;
bool Motion::moving=false,Motion::still=false,Motion::plain=false;
static std::unordered_map<std::string,float> values;
static std::unordered_map<std::string,ImVec2> springs;
float Motion::glide(const std::string& key,float to,float rate,float from){
auto [i,fresh]=values.try_emplace(key,std::isnan(from)?to:from);
float& v=i->second;
if(still)v=to;
v+=(to-v)*(1-std::exp(-rate*step));
if(std::fabs(to-v)<.002f*std::max(1.0f,std::fabs(to)*.02f))v=to;else moving=true;
return v;
}
float Motion::spring(const std::string& key,float to,float stiff,float damp){
auto [i,fresh]=springs.try_emplace(key,ImVec2(to,0));
auto& s=i->second;
if(still)s={to,0};
int n=std::max(4,(int)std::ceil(step/.005f));
for(int k=0;k<n;k++){
float h=step/n;
s.y+=((to-s.x)*stiff-s.y*damp)*h;
s.x+=s.y*h;
}
if(std::fabs(to-s.x)<.05f&&std::fabs(s.y)<.5f)s={to,0};else moving=true;
return s.x;
}
void Motion::set(const std::string& key,float v){values[key]=v;springs[key]={v,0};}
bool startGlass(ID3D11Device* d,ID3D11DeviceContext* c){
device=d;
context=c;
D3D11_BUFFER_DESC b{sizeof(GlassData),D3D11_USAGE_DYNAMIC,D3D11_BIND_CONSTANT_BUFFER,D3D11_CPU_ACCESS_WRITE,0,0};
D3D11_SAMPLER_DESC s{};
s.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
s.AddressU=s.AddressV=s.AddressW=D3D11_TEXTURE_ADDRESS_MIRROR;
s.MaxLOD=D3D11_FLOAT32_MAX;
UINT pixel=0xff1a1a1a;
D3D11_TEXTURE2D_DESC t{1,1,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE,0,0};
D3D11_SUBRESOURCE_DATA data{&pixel,4,0};
ComPtr<ID3D11Texture2D> x;
return SUCCEEDED(d->CreatePixelShader(glassPs,sizeof(glassPs),nullptr,&glassShader))&&SUCCEEDED(d->CreatePixelShader(backdropPs,sizeof(backdropPs),nullptr,&sceneryShader))&&SUCCEEDED(d->CreateBuffer(&b,nullptr,&constants))&&SUCCEEDED(d->CreateSamplerState(&s,&sampler))&&SUCCEEDED(d->CreateTexture2D(&t,&data,&x))&&SUCCEEDED(d->CreateShaderResourceView(x.Get(),nullptr,&blank));
}
void stopGlass(){
glassShader.Reset();sceneryShader.Reset();loadingShader.Reset();reel.Reset();reelView.Reset();reelShown=-1;constants.Reset();sampler.Reset();copy.Reset();behind.Reset();blank.Reset();context.Reset();device.Reset();
}
static void bind(ID3D11PixelShader* shader,const void* data,size_t size,std::initializer_list<ID3D11ShaderResourceView*> views){
D3D11_MAPPED_SUBRESOURCE m;
if(SUCCEEDED(context->Map(constants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m))){memcpy(m.pData,data,size);context->Unmap(constants.Get(),0);}
context->PSSetShader(shader,nullptr,0);
context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
context->PSSetSamplers(0,1,sampler.GetAddressOf());
UINT n=0;
for(auto* v:views){
ID3D11ShaderResourceView* one=v?v:blank.Get();
if(n)context->PSSetShaderResources(n,1,&one);
n++;
}
}
static void reset(ImDrawList* d){
d->AddCallback([](const ImDrawList*,const ImDrawCmd*){ID3D11ShaderResourceView* none[2]{};context->PSSetShaderResources(1,2,none);},nullptr);
d->AddCallback(ImGui::GetPlatformIO().DrawCallback_ResetRenderState,nullptr);
}
static void quad(ImDrawList* d,ImVec2 a,ImVec2 b,ID3D11ShaderResourceView* first){d->AddImage((ImTextureID)(intptr_t)(first?first:blank.Get()),a,b);}
void copyBehind(ImDrawList* d){
if(Motion::plain)return;
d->AddCallback([](const ImDrawList*,const ImDrawCmd*){
ComPtr<ID3D11RenderTargetView> target;
ComPtr<ID3D11Resource> r;
ComPtr<ID3D11Texture2D> from;
context->OMGetRenderTargets(1,&target,nullptr);
if(!target)return;
target->GetResource(&r);
if(FAILED(r.As(&from)))return;
D3D11_TEXTURE2D_DESC t{};
from->GetDesc(&t);
if(!copy||copyWidth!=t.Width||copyHeight!=t.Height||copyFormat!=t.Format){
D3D11_TEXTURE2D_DESC n{t.Width,t.Height,6,1,t.Format,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,0,D3D11_RESOURCE_MISC_GENERATE_MIPS};
behind.Reset();
copy.Reset();
if(FAILED(device->CreateTexture2D(&n,nullptr,&copy))||FAILED(device->CreateShaderResourceView(copy.Get(),nullptr,&behind)))return;
copyWidth=t.Width;
copyHeight=t.Height;
copyFormat=t.Format;
}
context->CopySubresourceRegion(copy.Get(),0,0,0,0,from.Get(),0,nullptr);
context->GenerateMips(behind.Get());
},nullptr);
}
void drawGlass(ImDrawList* d,ImVec2 a,ImVec2 b,const Look& l){
if(l.opacity<=.003f||b.x-a.x<2||b.y-a.y<2)return;
if(Motion::plain){
float r=std::min({l.radius,(b.x-a.x)/2,(b.y-a.y)/2});
if(l.body>0)d->AddRectFilled(a,b,ImGui::GetColorU32(ImVec4(l.tint.x,l.tint.y,l.tint.z,std::max(l.tint.w,.86f)*l.opacity)),r);
d->AddRect(a,b,ImGui::GetColorU32(ImVec4(1,1,.97f,.20f*l.opacity)),r);
return;
}
ImVec2 s=ImGui::GetIO().DisplaySize;
float hx=(b.x-a.x)/2,hy=(b.y-a.y)/2;
GlassData g{{a.x+hx,a.y+hy,hx,hy},std::min({l.radius,hx,hy}),std::min({l.edge,hx,hy}),l.bend,l.blur,{l.tint.x,l.tint.y,l.tint.z,l.tint.w},{s.x,s.y},{-.66f,-.75f},l.opacity,l.shadow,l.body,l.shine};
d->AddCallback([](const ImDrawList*,const ImDrawCmd* c){bind(glassShader.Get(),c->UserCallbackData,sizeof(GlassData),{nullptr,behind.Get()});},&g,sizeof(g));
float m=l.shadow*1.8f+2;
quad(d,{a.x-m,a.y-m},{b.x+m,b.y+m},nullptr);
reset(d);
}
void drawScenery(ImDrawList* d,ImVec2 size,const Scenery& s){
SceneryData v{{size.x,size.y},s.time,s.mixing,{s.lookX,s.lookY},s.amount,0,s.before,s.now};
d->AddCallback([](const ImDrawList*,const ImDrawCmd* c){auto* v=(const SceneryData*)c->UserCallbackData;bind(sceneryShader.Get(),v,32,{nullptr,nullptr,v->before});},&v,sizeof(v));
quad(d,{0,0},size,s.now);
reset(d);
}
void drawLoading(ImDrawList* d,ImVec2 size,const Loading& l){
if(!loadingShader)device->CreatePixelShader(loadingPs,sizeof(loadingPs),nullptr,&loadingShader);
LoadingData v{{size.x,size.y},l.time,l.open,{l.x,l.y},l.half,l.round,l.amount,l.scale,{0,0},l.art};
d->AddCallback([](const ImDrawList*,const ImDrawCmd* c){auto* v=(const LoadingData*)c->UserCallbackData;bind(loadingShader.Get(),v,48,{nullptr,behind.Get(),v->art});},&v,sizeof(v));
quad(d,{0,0},size,l.art);
reset(d);
}
static bool decodeReel(int frame){
static const unsigned char* pack=nullptr;
static IWICImagingFactory* factory=nullptr;
if(!pack){
HRSRC r=FindResourceW(nullptr,L"NEWS",(LPCWSTR)RT_RCDATA);
HGLOBAL h=r?LoadResource(nullptr,r):nullptr;
pack=h?(const unsigned char*)LockResource(h):nullptr;
if(!pack)return false;
}
if(!factory){
CoInitializeEx(nullptr,COINIT_MULTITHREADED);
if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))return false;
}
uint32_t count,from,to;
memcpy(&count,pack,4);
if(!count)return false;
frame=std::clamp(frame,0,(int)count-1);
memcpy(&from,pack+4+frame*4,4);
memcpy(&to,pack+8+frame*4,4);
ComPtr<IWICStream> stream;
ComPtr<IWICBitmapDecoder> decoder;
ComPtr<IWICBitmapFrameDecode> picture;
ComPtr<IWICFormatConverter> turned;
UINT w=0,h=0;
if(FAILED(factory->CreateStream(&stream))||FAILED(stream->InitializeFromMemory((BYTE*)pack+from,to-from))||FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))||FAILED(decoder->GetFrame(0,&picture))||FAILED(picture->GetSize(&w,&h))||FAILED(factory->CreateFormatConverter(&turned))||FAILED(turned->Initialize(picture.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
if(!reel){
D3D11_TEXTURE2D_DESC t{w,h,1,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_DYNAMIC,D3D11_BIND_SHADER_RESOURCE,D3D11_CPU_ACCESS_WRITE,0};
if(FAILED(device->CreateTexture2D(&t,nullptr,&reel))||FAILED(device->CreateShaderResourceView(reel.Get(),nullptr,&reelView))){reel.Reset();return false;}
}
D3D11_MAPPED_SUBRESOURCE m;
if(FAILED(context->Map(reel.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)))return false;
bool fine=SUCCEEDED(turned->CopyPixels(nullptr,m.RowPitch,m.RowPitch*h,(BYTE*)m.pData));
context->Unmap(reel.Get(),0);
return fine;
}
void drawNewsFrame(ImDrawList* d,int frame,ImVec2 centre,float half,float alpha){
if(alpha<=0||!device)return;
if(frame!=reelShown){
if(!decodeReel(frame))return;
reelShown=frame;
}
const float cut[4]{0,.06f,.94f,1};
d->PushTexture((ImTextureID)(intptr_t)reelView.Get());
d->PrimReserve(54,16);
unsigned base=d->_VtxCurrentIdx;
for(int y=0;y<4;y++)for(int x=0;x<4;x++){
bool inner=x>0&&x<3&&y>0&&y<3;
d->PrimWriteVtx({centre.x+(cut[x]*2-1)*half,centre.y+(cut[y]*2-1)*half},{cut[x],cut[y]},IM_COL32(255,255,255,inner?(int)(255*std::min(alpha,1.0f)):0));
}
for(int y=0;y<3;y++)for(int x=0;x<3;x++){
unsigned a=base+y*4+x;
for(unsigned i:{a,a+1,a+5,a,a+5,a+4})d->PrimWriteIdx((ImDrawIdx)i);
}
d->PopTexture();
}
void drawLogo(ImDrawList* d,ImVec2 p,float s,ImU32 colour){
auto at=[&](float x,float y){return ImVec2(p.x+(x-52)/152*s,p.y+(y-72)/152*s);};
d->PathClear();
d->PathLineTo(at(52,94));
d->PathBezierCubicCurveTo(at(52,78),at(62,72),at(78,72));
d->PathLineTo(at(178,72));
d->PathBezierCubicCurveTo(at(194,72),at(204,78),at(204,96));
d->PathLineTo(at(204,158));
d->PathBezierCubicCurveTo(at(204,177),at(194,184),at(178,184));
d->PathLineTo(at(162,184));
d->PathBezierCubicCurveTo(at(146,184),at(146,156),at(128,156));
d->PathBezierCubicCurveTo(at(110,156),at(110,184),at(94,184));
d->PathLineTo(at(78,184));
d->PathBezierCubicCurveTo(at(62,184),at(52,177),at(52,158));
d->PathFillConcave(colour);
}
Pixels readPicture(const std::wstring& file){
ComPtr<IWICImagingFactory> f;
ComPtr<IWICBitmapDecoder> d;
ComPtr<IWICBitmapFrameDecode> frame;
ComPtr<IWICBitmapScaler> scale;
ComPtr<IWICFormatConverter> c;
Pixels out;
UINT w=0,h=0;
if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)))||FAILED(f->CreateDecoderFromFilename(file.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&d))||FAILED(d->GetFrame(0,&frame))||FAILED(frame->GetSize(&w,&h))||!w||!h||FAILED(f->CreateBitmapScaler(&scale)))return out;
UINT most=std::min(512u,std::max(w,h)),tw=std::max(1u,w*most/std::max(w,h)),th=std::max(1u,h*most/std::max(w,h));
if(FAILED(scale->Initialize(frame.Get(),tw,th,WICBitmapInterpolationModeFant))||FAILED(f->CreateFormatConverter(&c))||FAILED(c->Initialize(scale.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return out;
std::vector<BYTE> p((size_t)tw*th*4);
if(FAILED(c->CopyPixels(nullptr,tw*4,(UINT)p.size(),p.data())))return out;
int x0=tw,y0=th,x1=0,y1=0;
uint64_t sum[3]{},seen=0;
for(int y=0;y<(int)th;y++)for(int x=0;x<(int)tw;x++){
BYTE* q=&p[(y*tw+x)*4];
if(q[3]<140)continue;
x0=std::min(x0,x);x1=std::max(x1,x+1);y0=std::min(y0,y);y1=std::max(y1,y+1);
if(q[3]>200){for(int k=0;k<3;k++)sum[k]+=q[k];seen++;}
}
if(x1<=x0||y1<=y0)return out;
auto alpha=[&](int x,int y){return p[(y*tw+x)*4+3];};
int bw=x1-x0,bh=y1-y0,m=std::max(1,std::min(bw,bh)/40);
bool solid=alpha(x0+m,y0+m)>128&&alpha(x1-1-m,y0+m)>128&&alpha(x0+m,y1-1-m)>128&&alpha(x1-1-m,y1-1-m)>128;
int side=solid?std::min(bw,bh):std::max(bw,bh),ox=x0+(bw-side)/2,oy=y0+(bh-side)/2;
std::vector<BYTE> t((size_t)side*side*4);
for(int y=0;y<side;y++)for(int x=0;x<side;x++){
BYTE* q=&t[(y*side+x)*4];
int sx=ox+x,sy=oy+y;
if(sx>=x0&&sx<x1&&sy>=y0&&sy<y1)memcpy(q,&p[(sy*tw+sx)*4],4);
if(!q[3]&&seen)for(int k=0;k<3;k++)q[k]=(BYTE)(sum[k]/seen);
}
if(!solid){
float cut=0;
for(int k=0;k<4;k++){
int n=0;
while(n<side/2){int x=k&1?side-1-n:n,y=k&2?side-1-n:n;if(t[(y*side+x)*4+3]>128)break;n++;}
cut+=n/4.0f/side;
}
out.round=std::clamp(cut/.2929f,.02f,.5f);
int wrong=0;
float r=out.round*side,half=side/2.0f;
for(int y=0;y<side;y++)for(int x=0;x<side;x++){
float qx=std::fabs(x+.5f-half)-half+r,qy=std::fabs(y+.5f-half)-half+r,d=std::min(std::max(qx,qy),0.0f)+std::hypot(std::max(qx,0.0f),std::max(qy,0.0f))-r;
wrong+=(d<0)!=(t[(y*side+x)*4+3]>128);
}
out.loose=wrong>side*side*.045f;
}
out.side=side;
out.data=std::move(t);
return out;
}
Icon upload(ID3D11Device* dev,ID3D11DeviceContext* ctx,const Pixels& p){
Icon out{nullptr,p.round,p.loose};
if(!p.side)return out;
D3D11_TEXTURE2D_DESC n{(UINT)p.side,(UINT)p.side,0,1,DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,0,D3D11_RESOURCE_MISC_GENERATE_MIPS};
ComPtr<ID3D11Texture2D> x;
if(FAILED(dev->CreateTexture2D(&n,nullptr,&x))||FAILED(dev->CreateShaderResourceView(x.Get(),nullptr,&out.view)))return out;
ctx->UpdateSubresource(x.Get(),0,nullptr,p.data.data(),p.side*4,0);
ctx->GenerateMips(out.view);
return out;
}
Icon loadPicture(ID3D11Device* dev,ID3D11DeviceContext* ctx,const std::wstring& file){return upload(dev,ctx,readPicture(file));}
