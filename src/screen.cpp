#include "screen.h"
#include <d3d11_1.h>
#include "shaders.h"
#include "glass.h"
#include "capture.h"
#include "vr.h"
#include <dxgi1_3.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include "imgui.h"
#include "imgui_impl_dx11.h"
using Microsoft::WRL::ComPtr;
HANDLE frameReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
std::atomic<int> shownFrames{0};
std::atomic<bool> pictureBroken{false},sharing{false};
int waitForScreen;
std::atomic<bool> pictureDark{true},pictureLit{false};
static ComPtr<ID3D11Texture2D> strip;
static UINT stripWide;
static bool stripFull;
std::string gameName;
static ComPtr<ID3D11Texture2D> peek[3];
static UINT peekW,peekH;
static int peekAt;
struct Atlas{
FrameView view{};
AtlasHeader header{};
std::vector<AtlasPanel> panels;
};
struct Picture{
ComPtr<ID3D11Texture2D> texture;
ComPtr<ID3D11ShaderResourceView> view;
UINT width=0,height=0;
DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
bool flip=false,valid=false;
float aspect=1;
int64_t time=0;
std::shared_ptr<Atlas> atlas;
};
struct Bridge{
ComPtr<ID3D11Texture2D> copy,draw;
ComPtr<IDXGIKeyedMutex> copyLock,drawLock;
};
struct Relay{
Bridge slots[3];
UINT width=0,height=0;
DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
int next=0,latest=-1;
bool queued=false;
};
struct SharedPair{
ComPtr<ID3D11Texture2D> eye[2];
int64_t used=0;
};
struct SceneParams{float slice,flip,scaleX,scaleY;};
struct PanelParams{float corner[4][4],rect[4],edge[4],slice,blend,straight,pad;};
static HWND host;
static std::mutex lock;
static std::vector<ComPtr<IDXGIAdapter1>> adapters;
static size_t adapterIndex;
static bool adapterProven;
static ComPtr<ID3D11Device> device,copyDevice;
static ComPtr<ID3D11DeviceContext> context,copyContext;
static ComPtr<ID3D11Query> finished;
static ComPtr<IDXGISwapChain1> chain;
static ComPtr<ID3D11RenderTargetView> target;
static ComPtr<ID3D11VertexShader> sceneVs,panelShader;
static ComPtr<ID3D11PixelShader> scenePs,panelPixel;
static ComPtr<ID3D11Buffer> sceneBuffer,panelBuffer;
static ComPtr<ID3D11SamplerState> sampler;
static ComPtr<ID3D11BlendState> blend;
static ComPtr<ID3D11RasterizerState> raster;
static UINT width,height;
static Picture scene,flat;
static Relay relay[2];
static std::map<uint64_t,SharedPair> pairs;
static bool guiReady;
static Icon artView;
static std::wstring artFile;
Icon screenArt(){
if(!artView.view&&!artFile.empty()){
artView=loadPicture(device.Get(),context.Get(),artFile);
if(!artView.view)artFile.clear();
}
return artView;
}
void setScreenArt(const std::wstring& file){artFile=file;}
static void listAdapters(){
ComPtr<IDXGIFactory1> f;
if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f))))return;
struct Item{ComPtr<IDXGIAdapter1> a;int64_t rank;};
std::vector<Item> list;
ComPtr<IDXGIAdapter1> a;
for(UINT i=0;f->EnumAdapters1(i,a.ReleaseAndGetAddressOf())!=DXGI_ERROR_NOT_FOUND;i++){
DXGI_ADAPTER_DESC1 d{};
a->GetDesc1(&d);
if(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
list.push_back({a,(int64_t)(d.DedicatedVideoMemory>>20)+(d.VendorId==0x10de?1LL<<40:0)});
}
std::stable_sort(list.begin(),list.end(),[](auto& x,auto& y){return x.rank>y.rank;});
for(auto& i:list)adapters.push_back(i.a);
}
static bool makeDevice(IDXGIAdapter1* a,ComPtr<ID3D11Device>& d,ComPtr<ID3D11DeviceContext>& c){
D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
auto make=[&](IDXGIAdapter1* from,D3D_DRIVER_TYPE t){
HRESULT r=D3D11CreateDevice(from,t,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,levels,2,D3D11_SDK_VERSION,&d,nullptr,&c);
if(r==E_INVALIDARG)r=D3D11CreateDevice(from,t,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,levels+1,1,D3D11_SDK_VERSION,&d,nullptr,&c);
return SUCCEEDED(r);
};
if(!(a&&make(a,D3D_DRIVER_TYPE_UNKNOWN))&&!make(nullptr,D3D_DRIVER_TYPE_HARDWARE)&&!make(nullptr,D3D_DRIVER_TYPE_WARP))return false;
ComPtr<ID3D10Multithread> m;
if(SUCCEEDED(c.As(&m)))m->SetMultithreadProtected(TRUE);
return true;
}
static void bindTarget(){
RECT r{};
GetClientRect(host,&r);
width=std::max<LONG>(1,r.right);
height=std::max<LONG>(1,r.bottom);
target.Reset();
context->OMSetRenderTargets(0,nullptr,nullptr);
chain->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0);
ComPtr<ID3D11Texture2D> back;
if(SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(&back))))device->CreateRenderTargetView(back.Get(),nullptr,&target);
}
static bool create(){
IDXGIAdapter1* a=adapterIndex<adapters.size()?adapters[adapterIndex].Get():nullptr;
if(!makeDevice(a,device,context)||!makeDevice(a,copyDevice,copyContext))return false;
if(a){
DXGI_ADAPTER_DESC1 d{};
a->GetDesc1(&d);
fprintf(stderr,"screen: %ls\n",d.Description);
}
D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};
copyDevice->CreateQuery(&q,&finished);
ComPtr<IDXGIDevice> dxgi;
ComPtr<IDXGIAdapter> parent;
ComPtr<IDXGIFactory2> factory;
if(FAILED(device.As(&dxgi))||FAILED(dxgi->GetAdapter(&parent))||FAILED(parent->GetParent(IID_PPV_ARGS(&factory))))return false;
DXGI_SWAP_CHAIN_DESC1 s{};
s.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
s.SampleDesc.Count=1;
s.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
s.BufferCount=2;
s.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
if(FAILED(factory->CreateSwapChainForHwnd(device.Get(),host,&s,nullptr,nullptr,&chain))){
s.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
if(FAILED(factory->CreateSwapChainForHwnd(device.Get(),host,&s,nullptr,nullptr,&chain)))return false;
}
factory->MakeWindowAssociation(host,DXGI_MWA_NO_ALT_ENTER|DXGI_MWA_NO_WINDOW_CHANGES);
if(FAILED(device->CreateVertexShader(frameVs,sizeof(frameVs),nullptr,&sceneVs))||FAILED(device->CreatePixelShader(framePs,sizeof(framePs),nullptr,&scenePs))||FAILED(device->CreateVertexShader(::panelVs,sizeof(::panelVs),nullptr,&panelShader))||FAILED(device->CreatePixelShader(::panelPs,sizeof(::panelPs),nullptr,&panelPixel)))return false;
D3D11_BUFFER_DESC u{sizeof(SceneParams),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER,0,0,0};
device->CreateBuffer(&u,nullptr,&sceneBuffer);
u.ByteWidth=sizeof(PanelParams);
device->CreateBuffer(&u,nullptr,&panelBuffer);
D3D11_SAMPLER_DESC m{};
m.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
m.AddressU=m.AddressV=m.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
m.MaxLOD=D3D11_FLOAT32_MAX;
device->CreateSamplerState(&m,&sampler);
D3D11_BLEND_DESC l{};
l.RenderTarget[0]={TRUE,D3D11_BLEND_ONE,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,D3D11_BLEND_ONE,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,D3D11_COLOR_WRITE_ENABLE_ALL};
device->CreateBlendState(&l,&blend);
D3D11_RASTERIZER_DESC r{};
r.FillMode=D3D11_FILL_SOLID;
r.CullMode=D3D11_CULL_NONE;
r.DepthClipEnable=TRUE;
device->CreateRasterizerState(&r,&raster);
bindTarget();
guiReady=ImGui_ImplDX11_Init(device.Get(),context.Get())&&startGlass(device.Get(),context.Get());
return target!=nullptr;
}
static void destroy(){
for(auto& p:peek)p.Reset();
strip.Reset();
stripFull=false;
if(guiReady)ImGui_ImplDX11_Shutdown();
guiReady=false;
stopGlass();
if(artView.view)artView.view->Release();
artView={};
scene={};
flat={};
relay[0]={};
relay[1]={};
pairs.clear();
target.Reset();
if(context){context->ClearState();context->Flush();}
chain.Reset();
sceneVs.Reset();panelShader.Reset();scenePs.Reset();panelPixel.Reset();sceneBuffer.Reset();panelBuffer.Reset();sampler.Reset();blend.Reset();raster.Reset();finished.Reset();
context.Reset();device.Reset();copyContext.Reset();copyDevice.Reset();
}
bool openScreen(HWND h){
std::lock_guard<std::mutex> g(lock);
host=h;
listAdapters();
return create();
}
void closeScreen(){
std::lock_guard<std::mutex> g(lock);
destroy();
}
void resizeScreen(){
std::lock_guard<std::mutex> g(lock);
if(chain)bindTarget();
}
void clearScreen(){
std::lock_guard<std::mutex> g(lock);
scene={};
flat={};
}
static bool rgba(DXGI_FORMAT f){return f==DXGI_FORMAT_R8G8B8A8_UNORM||f==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB||f==DXGI_FORMAT_R8G8B8A8_TYPELESS;}
static bool bgra(DXGI_FORMAT f){return f==DXGI_FORMAT_B8G8R8A8_UNORM||f==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB||f==DXGI_FORMAT_B8G8R8A8_TYPELESS;}
static bool prepare(Picture& p,UINT w,UINT h,DXGI_FORMAT f){
if(p.texture&&p.width==w&&p.height==h&&p.format==f)return true;
p={};
D3D11_TEXTURE2D_DESC t{w,h,1,2,f,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};
if(FAILED(device->CreateTexture2D(&t,nullptr,&p.texture)))return false;
D3D11_SHADER_RESOURCE_VIEW_DESC v{};
v.Format=f==DXGI_FORMAT_B8G8R8A8_TYPELESS?DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM;
v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
v.Texture2DArray.MipLevels=1;
v.Texture2DArray.ArraySize=2;
if(FAILED(device->CreateShaderResourceView(p.texture.Get(),&v,&p.view))){p={};return false;}
p.width=w;
p.height=h;
p.format=f;
return true;
}
static bool prepare(Relay& r,UINT w,UINT h,DXGI_FORMAT f){
if(r.slots[0].copy&&r.width==w&&r.height==h&&r.format==f)return true;
r={};
D3D11_TEXTURE2D_DESC t{w*2,h,1,1,f,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX};
for(auto& b:r.slots){
ComPtr<IDXGIResource> x;
HANDLE s=nullptr;
if(FAILED(copyDevice->CreateTexture2D(&t,nullptr,&b.copy))||FAILED(b.copy.As(&x))||FAILED(x->GetSharedHandle(&s))||FAILED(device->OpenSharedResource(s,IID_PPV_ARGS(&b.draw)))||FAILED(b.copy.As(&b.copyLock))||FAILED(b.draw.As(&b.drawLock))){r={};return false;}
}
r.width=w;
r.height=h;
r.format=f;
return true;
}
static bool openPair(ID3D11Device* d,uint64_t session,SharedPair& out){
ComPtr<ID3D11Device1> one;
if(!d||FAILED(d->QueryInterface(IID_PPV_ARGS(&one))))return false;
for(int i=0;i<2;i++){
wchar_t name[64];
swprintf(name,64,L"Local\\REFRACT_GPU_%016llx_%u",(unsigned long long)session,i);
if(FAILED(one->OpenSharedResourceByName(name,DXGI_SHARED_RESOURCE_READ,IID_PPV_ARGS(&out.eye[i]))))return false;
}
return true;
}
static SharedPair* sharedPair(uint64_t session){
int64_t t=nowNs();
for(auto i=pairs.begin();i!=pairs.end();)if(i->first!=session&&t-i->second.used>5000000000LL)i=pairs.erase(i);else ++i;
auto i=pairs.find(session);
if(i==pairs.end()){
SharedPair p;
if(!openPair(copyDevice.Get(),session,p)){
if(adapterProven)return nullptr;
bool found=false;
for(size_t k=0;k<adapters.size()&&!found;k++)if(k!=adapterIndex){
ComPtr<ID3D11Device> d;
ComPtr<ID3D11DeviceContext> c;
SharedPair q;
if(makeDevice(adapters[k].Get(),d,c)&&openPair(d.Get(),session,q)){adapterIndex=k;found=true;}
}
if(!found)return nullptr;
destroy();
if(!create()||!openPair(copyDevice.Get(),session,p))return nullptr;
}
adapterProven=true;
if(pairs.size()>31)pairs.clear();
i=pairs.emplace(session,std::move(p)).first;
}
i->second.used=t;
return &i->second;
}
static bool finite(const float* f,int n){
for(int i=0;i<n;i++)if(!std::isfinite(f[i]))return false;
return true;
}
static float aspectOf(const ViewInfo& v,float fallback){
if(!finite(&v.left,4)||v.left>=v.right||v.down>=v.up||v.left<-1.56f||v.right>1.56f||v.down<-1.56f||v.up>1.56f)return fallback;
return std::clamp((std::tan(v.right)-std::tan(v.left))/(std::tan(v.up)-std::tan(v.down)),0.2f,5.0f);
}
static void publish(Picture& p,bool flip,float aspect,std::shared_ptr<Atlas> atlas,bool main){
p.flip=flip;
p.aspect=aspect;
p.atlas=std::move(atlas);
p.valid=true;
p.time=nowNs();
if(main)shownFrames++;
SetEvent(frameReady);
}
bool acceptFrame(const FrameHeader& h,const FrameView& view,const std::vector<uint8_t>& frameBytes){
bool atlas=h.version==10,quads=h.version==4||h.version==5||h.version==7,gpu=atlas||h.version==3||h.version==5||h.version==6||h.version==7;
if(h.version>7&&!atlas)return false;
sharing=gpu;
float square=h.height?(float)h.width/h.height:1,aspect=quads||h.version==1?square:aspectOf(view.views[0],square);
std::unique_lock<std::mutex> g(lock);
if(!device)return false;
if(quads&&((h.version==7&&(h.part&0xffff)>1)||(scene.valid&&nowNs()-scene.time<1000000000)))return true;
Picture& p=quads?flat:scene;
Relay& r=relay[quads];
if(!gpu){
uint64_t eye=(uint64_t)h.width*h.height*4;
if(h.format!=1||!h.layers||frameBytes.size()<eye*std::min(h.layers,2u)||!prepare(p,h.width,h.height,DXGI_FORMAT_R8G8B8A8_TYPELESS))return false;
r.queued=false;
if(vrOn())vrTakePixels(h,view,quads,frameBytes.data());
for(UINT i=0;i<std::min(h.layers,2u);i++)context->UpdateSubresource(p.texture.Get(),i,nullptr,frameBytes.data()+eye*i,h.width*4,0);
publish(p,!quads,aspect,nullptr,!quads);
return true;
}
SharedFrame f;
if(frameBytes.size()<sizeof(f))return false;
memcpy(&f,frameBytes.data(),sizeof(f));
std::shared_ptr<Atlas> layout;
if(atlas){
layout=std::make_shared<Atlas>();
layout->view=view;
size_t at=sizeof(f);
if(frameBytes.size()<at+sizeof(AtlasHeader))return false;
memcpy(&layout->header,frameBytes.data()+at,sizeof(AtlasHeader));
at+=sizeof(AtlasHeader);
auto& a=layout->header;
if(a.count>15||frameBytes.size()!=at+a.count*sizeof(AtlasPanel)||a.width>h.width||a.height>h.height)return false;
layout->panels.resize(a.count);
if(a.count)memcpy(layout->panels.data(),frameBytes.data()+at,a.count*sizeof(AtlasPanel));
for(auto& q:layout->panels)if(!finite(q.quad.pose,9)||(q.texture&~3u)||!q.width||!q.height||(uint64_t)q.x+q.width>h.width||(uint64_t)q.y+q.height>h.height)return false;
aspect=aspectOf(view.views[0],a.height?(float)a.width/a.height:square);
}
SharedPair* pair=sharedPair(f.session);
if(!pair){pictureBroken=true;return false;}
D3D11_TEXTURE2D_DESC t{};
pair->eye[0]->GetDesc(&t);
DXGI_FORMAT plain=bgra(t.Format)?DXGI_FORMAT_B8G8R8A8_TYPELESS:rgba(t.Format)?DXGI_FORMAT_R8G8B8A8_TYPELESS:DXGI_FORMAT_UNKNOWN;
if(t.Width!=h.width||t.Height!=h.height||plain==DXGI_FORMAT_UNKNOWN||!prepare(r,h.width,h.height,t.Format)||!prepare(p,h.width,h.height,plain)){pictureBroken=true;return false;}
int slot=r.next=(r.next+1)%3;
Bridge b=r.slots[slot];
SharedPair hold=*pair;
auto c=copyContext;
auto q=finished;
g.unlock();
if(vrOn()&&!vrTakeShared(f.session,h,view,quads,layout?&layout->header:nullptr,layout?layout->panels:std::vector<AtlasPanel>())){pictureBroken=true;return false;}
if(b.copyLock->AcquireSync(0,1000)!=S_OK)return false;
for(UINT i=0;i<2;i++)c->CopySubresourceRegion(b.copy.Get(),0,i*h.width,0,0,hold.eye[i].Get(),0,nullptr);
b.copyLock->ReleaseSync(0);
c->End(q.Get());
c->Flush();
int64_t limit=nowNs()+2500000000LL;
HRESULT state;
for(int n=0;(state=c->GetData(q.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE;n++){
if(nowNs()>limit)return false;
if(n<200)SwitchToThread();else Sleep(0);
}
if(FAILED(state))return false;
g.lock();
if(!r.slots[slot].copy||r.slots[slot].copy.Get()!=b.copy.Get())return true;
r.latest=slot;
r.queued=true;
publish(p,false,aspect,layout,!quads);
return true;
}
static void feelLight(const Picture& p){
constexpr UINT rows=24;
static int64_t last;
int64_t t=nowNs();
if(stripFull){
D3D11_MAPPED_SUBRESOURCE m{};
if(FAILED(context->Map(strip.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return;
int bright=0,all=0;
for(UINT y=0;y<rows;y++){
auto* q=(const uint8_t*)m.pData+(size_t)y*m.RowPitch;
for(UINT x=0;x<stripWide;x+=3,all++)bright+=std::max({q[x*4],q[x*4+1],q[x*4+2]})>26;
}
context->Unmap(strip.Get(),0);
stripFull=false;
bool dark=bright*400<all;
pictureDark=dark;
if(!dark)pictureLit=true;
}
if(t-last<200000000||!p.texture||p.width<16||p.height<rows)return;
last=t;
if(!strip||stripWide!=p.width){
D3D11_TEXTURE2D_DESC s{p.width,rows,1,1,p.format==DXGI_FORMAT_B8G8R8A8_TYPELESS?DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM,{1,0},D3D11_USAGE_STAGING,0,D3D11_CPU_ACCESS_READ,0};
strip.Reset();
if(FAILED(device->CreateTexture2D(&s,nullptr,&strip))){pictureDark=false;pictureLit=true;return;}
stripWide=p.width;
}
UINT high=p.atlas&&p.atlas->header.height?std::min<UINT>(p.atlas->header.height,p.height):p.height;
for(UINT i=0;i<rows;i++){
UINT y=(UINT)((i+.5f)*high/rows);
D3D11_BOX b{0,y,0,p.width,y+1,1};
context->CopySubresourceRegion(strip.Get(),0,0,i,0,p.texture.Get(),0,&b);
}
stripFull=true;
}
static void record(){
bool shot=wantPicture,film=recording||replaying;
if(!shot&&!film){if(peek[0]){for(auto& p:peek)p.Reset();peekAt=0;}return;}
ComPtr<ID3D11Texture2D> back;
if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(&back))))return;
if(!peek[0]||peekW!=width||peekH!=height){
D3D11_TEXTURE2D_DESC t{};
back->GetDesc(&t);
t.BindFlags=0;
t.MiscFlags=0;
t.Usage=D3D11_USAGE_STAGING;
t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
for(auto& p:peek){p.Reset();if(FAILED(device->CreateTexture2D(&t,nullptr,&p)))return;}
peekW=width;
peekH=height;
peekAt=0;
}
context->CopyResource(peek[peekAt%3].Get(),back.Get());
peekAt++;
auto look=[&](ID3D11Texture2D* p,auto use){
D3D11_MAPPED_SUBRESOURCE m{};
if(FAILED(context->Map(p,0,D3D11_MAP_READ,0,&m)))return;
use((const uint8_t*)m.pData,(int)m.RowPitch);
context->Unmap(p,0);
};
if(shot){
wantPicture=false;
look(peek[(peekAt-1)%3].Get(),[&](const uint8_t* p,int pitch){grabPicture(p,pitch,(int)width,(int)height,gameName);});
}
if(film&&peekAt>2)look(peek[peekAt%3].Get(),[&](const uint8_t* p,int pitch){clipFrame(p,pitch,(int)width,(int)height);});
}
static void drawPanels(const Picture& p,const Atlas& a){
auto& v=a.view.views[0];
Pose eye{{v.pose[3],v.pose[4],v.pose[5],v.pose[6]},{v.pose[0],v.pose[1],v.pose[2]}};
if(!finite(v.pose,11))return;
float left=std::tan(v.left),right=std::tan(v.right),up=std::tan(v.up),down=std::tan(v.down);
if(right-left<1e-4f||up-down<1e-4f)return;
context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
context->VSSetShader(panelShader.Get(),nullptr,0);
context->PSSetShader(panelPixel.Get(),nullptr,0);
context->VSSetConstantBuffers(0,1,panelBuffer.GetAddressOf());
context->PSSetConstantBuffers(0,1,panelBuffer.GetAddressOf());
context->OMSetBlendState(blend.Get(),nullptr,~0u);
context->RSSetState(raster.Get());
for(auto& q:a.panels){
if(q.quad.eye==2)continue;
Pose place{{q.quad.pose[3],q.quad.pose[4],q.quad.pose[5],q.quad.pose[6]},{q.quad.pose[0],q.quad.pose[1],q.quad.pose[2]}};
PanelParams c{};
bool front=false;
for(int i=0;i<4;i++){
Vec local{(i&1?0.5f:-0.5f)*q.quad.width,(i&2?-0.5f:0.5f)*q.quad.height,0};
Vec e=rotate(inverse(eye.q),place.p+rotate(place.q,local)-eye.p);
float w=-e.z;
front|=w>0.01f;
c.corner[i][0]=(2*e.x-w*(right+left))/(right-left);
c.corner[i][1]=(2*e.y-w*(up+down))/(up-down);
c.corner[i][2]=(w-0.01f)*1.00001f;
c.corner[i][3]=w;
}
if(!front)continue;
float u=1.0f/p.width,t=1.0f/p.height;
c.rect[0]=q.x*u;
c.rect[1]=q.y*t;
c.rect[2]=(q.x+q.width)*u;
c.rect[3]=(q.y+q.height)*t;
c.edge[0]=c.rect[0]+u/2;
c.edge[1]=c.rect[1]+t/2;
c.edge[2]=c.rect[2]-u/2;
c.edge[3]=c.rect[3]-t/2;
if(q.texture&2)std::swap(c.rect[1],c.rect[3]);
c.slice=(float)(q.texture&1);
c.blend=q.quad.flags&2?1:0;
c.straight=q.quad.flags&4?1:0;
context->UpdateSubresource(panelBuffer.Get(),0,nullptr,&c,0,0);
context->Draw(4,0);
}
context->OMSetBlendState(nullptr,nullptr,~0u);
context->RSSetState(nullptr);
}
void drawScreen(const std::function<void(float,float)>& hud){
std::lock_guard<std::mutex> g(lock);
if(!target)return;
for(int k=0;k<2;k++){
auto& r=relay[k];
auto& p=k?flat:scene;
if(!r.queued||r.latest<0||!p.texture)continue;
auto& b=r.slots[r.latest];
if(b.drawLock->AcquireSync(0,100)!=S_OK)continue;
for(UINT i=0;i<2;i++){
D3D11_BOX box{i*r.width,0,0,(i+1)*r.width,r.height,1};
context->CopySubresourceRegion(p.texture.Get(),i,0,0,0,b.draw.Get(),0,&box);
}
b.drawLock->ReleaseSync(0);
r.queued=false;
}
const float dark[]{22/255.f,22/255.f,24/255.f,1},black[]{0,0,0,1};
bool stale=!scene.valid||nowNs()-scene.time>1000000000;
Picture& p=stale&&flat.valid&&flat.time>scene.time?flat:scene;
context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
context->ClearRenderTargetView(target.Get(),p.valid?black:dark);
if(p.valid){
float w=(float)width,h=w/p.aspect;
if(h>height){h=(float)height;w=h*p.aspect;}
D3D11_VIEWPORT v{(width-w)/2,(height-h)/2,w,h,0,1};
context->RSSetViewports(1,&v);
context->IASetInputLayout(nullptr);
context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
context->VSSetShader(sceneVs.Get(),nullptr,0);
context->PSSetShader(scenePs.Get(),nullptr,0);
context->PSSetShaderResources(0,1,p.view.GetAddressOf());
context->PSSetSamplers(0,1,sampler.GetAddressOf());
context->PSSetConstantBuffers(0,1,sceneBuffer.GetAddressOf());
SceneParams c{0,p.flip?1.0f:0.0f,1,1};
if(p.atlas){c.scaleX=(float)p.atlas->header.width/p.width;c.scaleY=(float)p.atlas->header.height/p.height;}
context->UpdateSubresource(sceneBuffer.Get(),0,nullptr,&c,0,0);
if(!p.atlas||p.atlas->header.width)context->Draw(3,0);
if(p.atlas&&!p.atlas->panels.empty())drawPanels(p,*p.atlas);
ID3D11ShaderResourceView* none=nullptr;
context->PSSetShaderResources(0,1,&none);
feelLight(p);
}
if(guiReady){
ImGui_ImplDX11_NewFrame();
hud((float)width,(float)height);
context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
record();
chain->Present(p.valid?waitForScreen:1,0);
}
