#include "vr.h"
#include "engine.h"
#include "glass.h"
#include <d3d11_1.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#undef near
#undef far
using Microsoft::WRL::ComPtr;
static XrInstance instance=XR_NULL_HANDLE;
static XrSystemId machine=XR_NULL_SYSTEM_ID;
static XrSession session=XR_NULL_HANDLE;
static XrSpace floorSpace=XR_NULL_HANDLE,headSpace=XR_NULL_HANDLE,gripSpace[2],aimSpace[2];
static XrActionSet actions=XR_NULL_HANDLE;
static XrPath sides[2];
static XrAction gripAct,aimAct,triggerAct,squeezeAct,stickAct,shakeAct,pressAct[4],touchAct[4];
static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11DeviceContext> context;
static ComPtr<ID3D11Query> done;
static std::atomic<bool> active{false},ending{false},running{false},revealed{false};
static std::thread worker;
static std::atomic<bool> wantOrigin{true};
struct Chain{
XrSwapchain chain=XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D11KHR> images;
UINT width=0,height=0,layers=0;
bool bgra=false,flawed=false;
};
static Chain eyesChain,cardChain;
struct Held{
ComPtr<ID3D11Texture2D> texture;
UINT width=0,height=0,sceneWidth=0,sceneHeight=0;
bool bgra=false,quads=false,valid=false;
FrameView view{};
std::vector<AtlasPanel> panels;
};
static Held held;
static std::mutex door;
struct Pair{ComPtr<ID3D11Texture2D> eye[2];int64_t used=0;};
static std::map<uint64_t,Pair> pairs;
static std::mutex cardDoor;
static std::vector<uint32_t> cardPixels;
static bool cardFresh;
static std::atomic<bool> panelOn{false};
static std::string cardText;
static constexpr int cardWide=1024,cardHigh=640;
static std::string trouble(const char* what,XrResult r){
char name[XR_MAX_RESULT_STRING_SIZE]{};
if(instance)xrResultToString(instance,r,name);
if(!*name)snprintf(name,sizeof(name),"%d",(int)r);
fprintf(stderr,"headset: %s: %s\n",what,name);
return name;
}
static bool ok(const char* what,XrResult r){
if(XR_SUCCEEDED(r))return true;
trouble(what,r);
return false;
}
bool vrOn(){return active;}
bool vrInstalled(){
wchar_t b[1024]{};
DWORD n=sizeof(b);
return GetEnvironmentVariableW(L"XR_RUNTIME_JSON",nullptr,0)>0||(!RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Khronos\\OpenXR\\1",L"ActiveRuntime",RRF_RT_REG_SZ,nullptr,b,&n)&&*b);
}
static XrPath path(const char* s){
XrPath p=XR_NULL_PATH;
xrStringToPath(instance,s,&p);
return p;
}
static Pose from(const XrPosef& p){return {{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w},{p.position.x,p.position.y,p.position.z}};}
static Vec from(const XrVector3f& v){return {v.x,v.y,v.z};}
static bool makeActions(){
XrActionSetCreateInfo s{XR_TYPE_ACTION_SET_CREATE_INFO};
strcpy(s.actionSetName,"play");
strcpy(s.localizedActionSetName,"Play");
if(!ok("action set",xrCreateActionSet(instance,&s,&actions)))return false;
sides[0]=path("/user/hand/left");
sides[1]=path("/user/hand/right");
auto make=[&](XrAction& a,XrActionType t,const char* id,const char* name){
XrActionCreateInfo c{XR_TYPE_ACTION_CREATE_INFO};
c.actionType=t;
strcpy(c.actionName,id);
strcpy(c.localizedActionName,name);
c.countSubactionPaths=2;
c.subactionPaths=sides;
return ok(id,xrCreateAction(actions,&c,&a));
};
static const char* press[][2]{{"primary","A or X"},{"secondary","B or Y"},{"menu","Menu"},{"stick_click","Stick click"}};
static const char* touch[][2]{{"primary_touch","A or X touch"},{"secondary_touch","B or Y touch"},{"trigger_touch","Trigger touch"},{"stick_touch","Stick touch"}};
bool good=make(gripAct,XR_ACTION_TYPE_POSE_INPUT,"grip","Hand")&&make(aimAct,XR_ACTION_TYPE_POSE_INPUT,"aim","Pointer")&&make(triggerAct,XR_ACTION_TYPE_FLOAT_INPUT,"trigger","Trigger")&&make(squeezeAct,XR_ACTION_TYPE_FLOAT_INPUT,"squeeze","Grip")&&make(stickAct,XR_ACTION_TYPE_VECTOR2F_INPUT,"stick","Thumbstick")&&make(shakeAct,XR_ACTION_TYPE_VIBRATION_OUTPUT,"shake","Vibration");
for(int i=0;i<4&&good;i++)good=make(pressAct[i],XR_ACTION_TYPE_BOOLEAN_INPUT,press[i][0],press[i][1])&&make(touchAct[i],XR_ACTION_TYPE_BOOLEAN_INPUT,touch[i][0],touch[i][1]);
if(!good)return false;
struct Bind{XrAction a;const char* p;};
auto suggest=[&](const char* profile,const std::vector<Bind>& list){
std::vector<XrActionSuggestedBinding> v;
for(auto& b:list){
std::string p=b.p;
if(p[0]=='L')v.push_back({b.a,path(("/user/hand/left"+p.substr(1)).c_str())});
else if(p[0]=='R')v.push_back({b.a,path(("/user/hand/right"+p.substr(1)).c_str())});
else for(auto side:{"/user/hand/left","/user/hand/right"})v.push_back({b.a,path((side+p).c_str())});
}
XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
s.interactionProfile=path(profile);
s.countSuggestedBindings=(uint32_t)v.size();
s.suggestedBindings=v.data();
return ok(profile,xrSuggestInteractionProfileBindings(instance,&s));
};
std::vector<Bind> base{{gripAct,"/input/grip/pose"},{aimAct,"/input/aim/pose"},{shakeAct,"/output/haptic"}};
auto with=[&](std::vector<Bind> more){more.insert(more.end(),base.begin(),base.end());return more;};
suggest("/interaction_profiles/khr/simple_controller",with({{triggerAct,"/input/select/click"},{pressAct[2],"/input/menu/click"}}));
suggest("/interaction_profiles/oculus/touch_controller",with({{triggerAct,"/input/trigger/value"},{squeezeAct,"/input/squeeze/value"},{stickAct,"/input/thumbstick"},{pressAct[0],"L/input/x/click"},{pressAct[0],"R/input/a/click"},{pressAct[1],"L/input/y/click"},{pressAct[1],"R/input/b/click"},{pressAct[2],"L/input/menu/click"},{pressAct[3],"/input/thumbstick/click"},{touchAct[0],"L/input/x/touch"},{touchAct[0],"R/input/a/touch"},{touchAct[1],"L/input/y/touch"},{touchAct[1],"R/input/b/touch"},{touchAct[2],"/input/trigger/touch"},{touchAct[3],"/input/thumbstick/touch"}}));
suggest("/interaction_profiles/valve/index_controller",with({{triggerAct,"/input/trigger/value"},{squeezeAct,"/input/squeeze/value"},{stickAct,"/input/thumbstick"},{pressAct[0],"/input/a/click"},{pressAct[1],"/input/b/click"},{pressAct[2],"L/input/trackpad/force"},{pressAct[3],"/input/thumbstick/click"},{touchAct[0],"/input/a/touch"},{touchAct[1],"/input/b/touch"},{touchAct[2],"/input/trigger/touch"},{touchAct[3],"/input/thumbstick/touch"}}));
suggest("/interaction_profiles/htc/vive_controller",with({{triggerAct,"/input/trigger/value"},{squeezeAct,"/input/squeeze/click"},{stickAct,"/input/trackpad"},{pressAct[0],"/input/trackpad/click"},{pressAct[2],"L/input/menu/click"},{pressAct[1],"R/input/menu/click"},{touchAct[3],"/input/trackpad/touch"}}));
suggest("/interaction_profiles/microsoft/motion_controller",with({{triggerAct,"/input/trigger/value"},{squeezeAct,"/input/squeeze/click"},{stickAct,"/input/thumbstick"},{pressAct[0],"/input/trackpad/click"},{pressAct[2],"L/input/menu/click"},{pressAct[1],"R/input/menu/click"},{pressAct[3],"/input/thumbstick/click"}}));
XrSessionActionSetsAttachInfo a{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
a.countActionSets=1;
a.actionSets=&actions;
if(!ok("attach",xrAttachSessionActionSets(session,&a)))return false;
for(int i=0;i<2;i++){
XrActionSpaceCreateInfo c{XR_TYPE_ACTION_SPACE_CREATE_INFO};
c.subactionPath=sides[i];
c.poseInActionSpace.orientation.w=1;
c.action=gripAct;
if(!ok("grip space",xrCreateActionSpace(session,&c,&gripSpace[i])))return false;
c.action=aimAct;
if(!ok("aim space",xrCreateActionSpace(session,&c,&aimSpace[i])))return false;
}
return true;
}
static bool pump(){
XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};
while(xrPollEvent(instance,&e)==XR_SUCCESS){
if(e.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)return false;
if(e.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)wantOrigin=true;
if(e.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
auto s=((XrEventDataSessionStateChanged*)&e)->state;
fprintf(stderr,"headset: state %d\n",(int)s);
if(s==XR_SESSION_STATE_READY){
XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};
b.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
if(ok("begin",xrBeginSession(session,&b)))running=true;
}
if(s==XR_SESSION_STATE_STOPPING){running=false;xrEndSession(session);}
if(s==XR_SESSION_STATE_EXITING||s==XR_SESSION_STATE_LOSS_PENDING){running=false;return false;}
}
e={XR_TYPE_EVENT_DATA_BUFFER};
}
return true;
}
static bool emptyFrame(XrFrameState& f){
f={XR_TYPE_FRAME_STATE};
if(!ok("wait",xrWaitFrame(session,nullptr,&f))||!ok("begin frame",xrBeginFrame(session,nullptr)))return false;
XrFrameEndInfo e{XR_TYPE_FRAME_END_INFO};
e.displayTime=f.predictedDisplayTime;
e.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
return ok("end frame",xrEndFrame(session,&e));
}
bool vrOpen(VrEyes& eyes,std::string& why,const std::atomic<bool>& stop){
const std::string wear="Turn the headset on, connect it to the PC, and start SteamVR or Quest Link first. Then press VR headset again.";
uint32_t n=0;
if(!vrInstalled()||XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr))){why="No VR software was found on this PC. Install SteamVR, or the Meta Quest Link app for a Quest, and set it as the active OpenXR runtime.";return false;}
std::vector<XrExtensionProperties> have(n,{XR_TYPE_EXTENSION_PROPERTIES});
xrEnumerateInstanceExtensionProperties(nullptr,n,&n,have.data());
if(std::none_of(have.begin(),have.end(),[](auto& x){return !strcmp(x.extensionName,XR_KHR_D3D11_ENABLE_EXTENSION_NAME);})){why="The VR software on this PC did not answer. Open SteamVR or the Meta Quest Link app, set it as the active OpenXR runtime in its settings, then press VR headset again.";return false;}
XrInstanceCreateInfo c{XR_TYPE_INSTANCE_CREATE_INFO};
strcpy(c.applicationInfo.applicationName,"ApkVR");
strcpy(c.applicationInfo.engineName,"ApkVR");
c.applicationInfo.apiVersion=XR_API_VERSION_1_0;
const char* use[]{XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
c.enabledExtensionCount=1;
c.enabledExtensionNames=use;
XrResult r=xrCreateInstance(&c,&instance);
if(XR_FAILED(r)){why="The VR software did not start ("+trouble("instance",r)+"). "+wear;instance=XR_NULL_HANDLE;return false;}
XrInstanceProperties p{XR_TYPE_INSTANCE_PROPERTIES};
xrGetInstanceProperties(instance,&p);
XrSystemGetInfo g{XR_TYPE_SYSTEM_GET_INFO};
g.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
for(int i=0;(r=xrGetSystem(instance,&g,&machine))==XR_ERROR_FORM_FACTOR_UNAVAILABLE&&i<60&&!stop;i++)Sleep(250);
if(XR_FAILED(r)){why="No headset was found. "+wear;trouble("system",r);return false;}
XrSystemProperties q{XR_TYPE_SYSTEM_PROPERTIES};
if(XR_SUCCEEDED(xrGetSystemProperties(instance,machine,&q)))eyes.name=q.systemName;
fprintf(stderr,"headset: %s through %s\n",eyes.name.c_str(),p.runtimeName);
PFN_xrGetD3D11GraphicsRequirementsKHR ask=nullptr;
xrGetInstanceProcAddr(instance,"xrGetD3D11GraphicsRequirementsKHR",(PFN_xrVoidFunction*)&ask);
XrGraphicsRequirementsD3D11KHR need{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
if(!ask||!ok("graphics",ask(instance,machine,&need))){why="The VR software gave no graphics card.";return false;}
ComPtr<IDXGIFactory1> factory;
ComPtr<IDXGIAdapter1> adapter,one;
CreateDXGIFactory1(IID_PPV_ARGS(&factory));
for(UINT i=0;factory&&factory->EnumAdapters1(i,one.ReleaseAndGetAddressOf())==S_OK;i++){
DXGI_ADAPTER_DESC1 d{};
one->GetDesc1(&d);
if(!memcmp(&d.AdapterLuid,&need.adapterLuid,sizeof(LUID))){adapter=one;fprintf(stderr,"headset: on %ls\n",d.Description);break;}
}
D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
HRESULT h=D3D11CreateDevice(adapter.Get(),adapter?D3D_DRIVER_TYPE_UNKNOWN:D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,levels,2,D3D11_SDK_VERSION,&device,nullptr,&context);
if(FAILED(h)){why="Direct3D 11 could not start on the headset's graphics card.";return false;}
ComPtr<ID3D10Multithread> safe;
if(SUCCEEDED(context.As(&safe)))safe->SetMultithreadProtected(TRUE);
D3D11_QUERY_DESC query{D3D11_QUERY_EVENT,0};
device->CreateQuery(&query,&done);
XrGraphicsBindingD3D11KHR bind{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
bind.device=device.Get();
XrSessionCreateInfo s{XR_TYPE_SESSION_CREATE_INFO};
s.next=&bind;
s.systemId=machine;
r=xrCreateSession(instance,&s,&session);
if(XR_FAILED(r)){why="The headset did not accept ApkVR ("+trouble("session",r)+"). Restart SteamVR or Quest Link and try again.";session=XR_NULL_HANDLE;return false;}
if(!makeActions()){why="The headset's controllers could not be set up.";return false;}
XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
space.poseInReferenceSpace.orientation.w=1;
space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_STAGE;
if(XR_FAILED(xrCreateReferenceSpace(session,&space,&floorSpace))){
space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
space.poseInReferenceSpace.position.y=-1.6f;
if(!ok("space",xrCreateReferenceSpace(session,&space,&floorSpace))){why="The headset gave no play area.";return false;}
}
space.poseInReferenceSpace.position.y=0;
space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
if(!ok("head",xrCreateReferenceSpace(session,&space,&headSpace))){why="The headset gave no head position.";return false;}
XrViewConfigurationView v[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
if(!ok("eyes",xrEnumerateViewConfigurationViews(instance,machine,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&n,v))||n!=2){why="The headset did not say how large its picture is.";return false;}
eyes.width=v[0].recommendedImageRectWidth;
eyes.height=v[0].recommendedImageRectHeight;
int64_t begun=nowNs();
bool seen=false;
while(!seen&&!stop&&nowNs()-begun<45000000000LL){
if(!pump()){why="The VR software closed the game. "+wear;return false;}
if(!running){Sleep(20);continue;}
XrFrameState f;
if(!emptyFrame(f)){why="The headset stopped answering. "+wear;return false;}
XrView view[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
XrViewState state{XR_TYPE_VIEW_STATE};
XrViewLocateInfo l{XR_TYPE_VIEW_LOCATE_INFO};
l.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
l.displayTime=f.predictedDisplayTime;
l.space=headSpace;
if(XR_FAILED(xrLocateViews(session,&l,&state,2,&n,view))||!(state.viewStateFlags&XR_VIEW_STATE_ORIENTATION_VALID_BIT))continue;
if(!(view[0].fov.angleRight>view[0].fov.angleLeft)||!(view[0].fov.angleUp>view[0].fov.angleDown))continue;
if(f.predictedDisplayPeriod>3000000)eyes.refresh=(uint32_t)std::clamp<int64_t>((1000000000+f.predictedDisplayPeriod/2)/f.predictedDisplayPeriod,40,240);
for(int i=0;i<2;i++){
Vec ahead=rotate(from(view[i].pose).q,{0,0,-1});
float yaw=std::atan2(-ahead.x,-ahead.z),grow=std::fabs(yaw)>.01f?1.05f/std::cos(yaw):1;
auto& a=view[i].fov;
eyes.fov[i][0]=std::max(a.angleLeft-yaw,-1.4f);
eyes.fov[i][1]=std::min(a.angleRight-yaw,1.4f);
eyes.fov[i][2]=std::atan(std::tan(a.angleUp)*grow);
eyes.fov[i][3]=std::atan(std::tan(a.angleDown)*grow);
}
float half=std::fabs(view[1].pose.position.x-view[0].pose.position.x)/2;
if(half>.02f&&half<.045f)eyes.half=half;
seen=true;
}
if(!seen){why=stop?"":"The headset is connected but not awake. Put it on, then press VR headset again.";return false;}
fprintf(stderr,"headset: %ux%u per eye, %u Hz, eyes %.1f mm apart, view %.0f to %.0f degrees\n",eyes.width,eyes.height,eyes.refresh,eyes.half*2000,eyes.fov[0][0]*57.3f,eyes.fov[1][1]*57.3f);
return true;
}
static void drop(Chain& c){
if(c.chain)xrDestroySwapchain(c.chain);
c={};
}
static bool fitChain(Chain& c,UINT w,UINT h,UINT layers,bool bgra){
if(c.width>=w&&c.height>=h&&c.width<=w*2&&c.height<=h*2&&c.layers==layers&&c.bgra==bgra)return !c.flawed;
drop(c);
c.width=w;
c.height=h;
c.layers=layers;
c.bgra=bgra;
c.flawed=true;
uint32_t n=0;
xrEnumerateSwapchainFormats(session,0,&n,nullptr);
std::vector<int64_t> list(n);
if(!ok("formats",xrEnumerateSwapchainFormats(session,n,&n,list.data())))return false;
int64_t pick=0;
for(int64_t f:{(int64_t)(bgra?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB),(int64_t)(bgra?DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM)})if(!pick&&std::find(list.begin(),list.end(),f)!=list.end())pick=f;
if(!pick){fprintf(stderr,"headset: no matching picture format\n");return false;}
XrSwapchainCreateInfo i{XR_TYPE_SWAPCHAIN_CREATE_INFO};
i.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_SAMPLED_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
i.format=pick;
i.sampleCount=1;
i.width=w;
i.height=h;
i.faceCount=1;
i.arraySize=layers;
i.mipCount=1;
if(!ok("picture",xrCreateSwapchain(session,&i,&c.chain)))return false;
xrEnumerateSwapchainImages(c.chain,0,&n,nullptr);
c.images.assign(n,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
if(!ok("images",xrEnumerateSwapchainImages(c.chain,n,&n,(XrSwapchainImageBaseHeader*)c.images.data())))return false;
fprintf(stderr,"headset: picture %ux%u, format %d\n",w,h,(int)pick);
c.flawed=false;
return true;
}
template<class F>static bool fill(Chain& c,F f){
uint32_t i=0;
if(!ok("acquire",xrAcquireSwapchainImage(c.chain,nullptr,&i)))return false;
XrSwapchainImageWaitInfo w{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
w.timeout=XR_INFINITE_DURATION;
if(!ok("image wait",xrWaitSwapchainImage(c.chain,&w)))return false;
f(c.images[i].texture);
return ok("release",xrReleaseSwapchainImage(c.chain,nullptr));
}
static DXGI_FORMAT family(DXGI_FORMAT f){
switch(f){
case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:case DXGI_FORMAT_R8G8B8A8_TYPELESS:return DXGI_FORMAT_R8G8B8A8_TYPELESS;
case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:case DXGI_FORMAT_B8G8R8A8_TYPELESS:return DXGI_FORMAT_B8G8R8A8_TYPELESS;
default:return DXGI_FORMAT_UNKNOWN;
}
}
static bool fitHeld(UINT w,UINT h,DXGI_FORMAT f){
bool bgra=f==DXGI_FORMAT_B8G8R8A8_TYPELESS;
if(held.texture&&held.width==w&&held.height==h&&held.bgra==bgra)return true;
held={};
D3D11_TEXTURE2D_DESC t{w,h,1,2,f,{1,0},D3D11_USAGE_DEFAULT,D3D11_BIND_SHADER_RESOURCE,0,0};
if(FAILED(device->CreateTexture2D(&t,nullptr,&held.texture)))return false;
held.width=w;
held.height=h;
held.bgra=bgra;
return true;
}
static void describe(const FrameHeader& h,const FrameView& v,bool quads,const AtlasHeader* a,const std::vector<AtlasPanel>& panels){
held.view=v;
held.quads=quads;
held.sceneWidth=a?a->width:h.width;
held.sceneHeight=a?a->height:h.height;
held.panels=panels;
held.valid=true;
}
bool vrTakeShared(uint64_t id,const FrameHeader& h,const FrameView& v,bool quads,const AtlasHeader* a,const std::vector<AtlasPanel>& panels){
if(!active)return true;
int64_t t=nowNs();
for(auto i=pairs.begin();i!=pairs.end();)if(i->first!=id&&t-i->second.used>5000000000LL)i=pairs.erase(i);else ++i;
auto found=pairs.find(id);
if(found==pairs.end()){
Pair p;
ComPtr<ID3D11Device1> one;
if(FAILED(device.As(&one)))return false;
for(int i=0;i<2;i++){
wchar_t name[64];
swprintf(name,64,L"Local\\REFRACT_GPU_%016llx_%u",(unsigned long long)id,i);
if(FAILED(one->OpenSharedResourceByName(name,DXGI_SHARED_RESOURCE_READ,IID_PPV_ARGS(&p.eye[i])))){fprintf(stderr,"headset: the game draws on another graphics card\n");return false;}
}
found=pairs.emplace(id,std::move(p)).first;
}
Pair& p=found->second;
p.used=t;
D3D11_TEXTURE2D_DESC d{};
p.eye[0]->GetDesc(&d);
DXGI_FORMAT f=family(d.Format);
if(f==DXGI_FORMAT_UNKNOWN||d.Width!=h.width||d.Height!=h.height)return false;
{
std::lock_guard<std::mutex> g(door);
if(!fitHeld(h.width,h.height,f))return false;
for(UINT i=0;i<2;i++)context->CopySubresourceRegion(held.texture.Get(),i,0,0,0,p.eye[i].Get(),0,nullptr);
describe(h,v,quads,a,panels);
context->End(done.Get());
context->Flush();
}
HRESULT s;
for(int n=0;(s=context->GetData(done.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE;n++){
if(nowNs()-t>2000000000LL)return false;
if(n<200)SwitchToThread();else Sleep(0);
}
return SUCCEEDED(s);
}
void vrTakePixels(const FrameHeader& h,const FrameView& v,bool quads,const uint8_t* pixels){
if(!active)return;
size_t row=(size_t)h.width*4,eye=row*h.height;
std::vector<uint8_t> turned;
if(!quads){
turned.resize(eye*2);
for(UINT i=0;i<2;i++)for(UINT y=0;y<h.height;y++)memcpy(turned.data()+eye*i+row*y,pixels+eye*std::min(i,h.layers-1)+row*(h.height-1-y),row);
}
std::lock_guard<std::mutex> g(door);
if(!fitHeld(h.width,h.height,DXGI_FORMAT_R8G8B8A8_TYPELESS))return;
for(UINT i=0;i<2;i++)context->UpdateSubresource(held.texture.Get(),i,nullptr,quads?pixels+eye*std::min(i,h.layers-1):turned.data()+eye*i,(UINT)row,0);
describe(h,v,quads,nullptr,{});
}
void vrReveal(bool on){revealed=on;}
void vrRumble(int hand,float strength,int64_t duration){
if(!active||!running||hand<0||hand>1)return;
XrHapticActionInfo i{XR_TYPE_HAPTIC_ACTION_INFO};
i.action=shakeAct;
i.subactionPath=sides[hand];
if(strength<=0||duration<=0){xrStopHapticFeedback(session,&i);return;}
XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION};
v.amplitude=std::min(1.0f,strength);
v.duration=duration;
v.frequency=XR_FREQUENCY_UNSPECIFIED;
xrApplyHapticFeedback(session,&i,(XrHapticBaseHeader*)&v);
}
static void hand(std::vector<uint32_t>& p);
void vrCard(const std::string& title,const std::string& text,const std::wstring& icon){
if(!active)return;
static Pixels art;
static bool tried;
if(cardText==title+text)return;
cardText=title+text;
if(!tried){tried=true;if(!icon.empty())art=readPicture(icon);}
BITMAPINFO b{};
b.bmiHeader={sizeof(BITMAPINFOHEADER),cardWide,-cardHigh,1,32,BI_RGB,0,0,0,0,0};
void* raw=nullptr;
HDC dc=CreateCompatibleDC(nullptr);
HBITMAP map=CreateDIBSection(dc,&b,DIB_RGB_COLORS,&raw,nullptr,0);
if(!map){DeleteDC(dc);return;}
HGDIOBJ before=SelectObject(dc,map);
RECT all{0,0,cardWide,cardHigh};
HBRUSH dark=CreateSolidBrush(RGB(26,26,29));
FillRect(dc,&all,dark);
DeleteObject(dark);
SetBkMode(dc,TRANSPARENT);
auto say=[&](const std::string& s,int y,int high,int weight,COLORREF c){
HFONT f=CreateFontW(-high,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
HGDIOBJ old=SelectObject(dc,f);
SetTextColor(dc,c);
RECT r{60,y,cardWide-60,y+high*3};
DrawTextW(dc,wide(s).c_str(),-1,&r,DT_CENTER|DT_WORDBREAK|DT_END_ELLIPSIS|DT_NOPREFIX);
SelectObject(dc,old);
DeleteObject(f);
};
say(title,372,58,FW_SEMIBOLD,RGB(233,232,226));
say(text,470,34,FW_NORMAL,RGB(176,175,168));
GdiFlush();
std::vector<uint32_t> p((uint32_t*)raw,(uint32_t*)raw+cardWide*cardHigh);
SelectObject(dc,before);
DeleteObject(map);
DeleteDC(dc);
int side=240,left=(cardWide-side)/2,top=90;
if(art.side>0&&art.data.size()>=(size_t)art.side*art.side*4)for(int y=0;y<side;y++)for(int x=0;x<side;x++){
auto* s=art.data.data()+((size_t)(y*art.side/side)*art.side+x*art.side/side)*4;
uint32_t& o=p[(size_t)(top+y)*cardWide+left+x];
auto blend=[&](int c,int k){return (uint32_t)((c*s[3]+(int)(o>>k&255)*(255-s[3]))/255)<<k;};
o=blend(s[0],16)|blend(s[1],8)|blend(s[2],0);
}
hand(p);
}
static void hand(std::vector<uint32_t>& p){
for(int y=0;y<cardHigh;y++)for(int x=0;x<cardWide;x++){
float dx=std::max({44.0f-x,x-(cardWide-45.0f),0.0f}),dy=std::max({44.0f-y,y-(cardHigh-45.0f),0.0f}),a=std::clamp(44.5f-std::hypot(dx,dy),0.0f,1.0f);
uint32_t& o=p[(size_t)y*cardWide+x];
uint32_t c=0;
for(int k=0;k<24;k+=8)c|=(uint32_t)((o>>k&255)*a)<<k;
o=c|(uint32_t)(a*255)<<24;
}
std::lock_guard<std::mutex> g(cardDoor);
cardPixels=std::move(p);
cardFresh=true;
}
void vrRecentre(){wantOrigin=true;}
void vrPanel(bool on){panelOn=on;}
void vrMenuCard(const std::string& title,const std::string& status,const std::vector<std::string>& rows,int chosen){
if(!active)return;
std::string key="menu\n"+title+"\n"+status+"\n"+std::to_string(chosen);
for(auto& r:rows)key+="\n"+r;
if(cardText==key)return;
cardText=key;
BITMAPINFO b{};
b.bmiHeader={sizeof(BITMAPINFOHEADER),cardWide,-cardHigh,1,32,BI_RGB,0,0,0,0,0};
void* raw=nullptr;
HDC dc=CreateCompatibleDC(nullptr);
HBITMAP map=CreateDIBSection(dc,&b,DIB_RGB_COLORS,&raw,nullptr,0);
if(!map){DeleteDC(dc);return;}
HGDIOBJ before=SelectObject(dc,map);
auto fill=[&](RECT r,COLORREF c){HBRUSH h=CreateSolidBrush(c);FillRect(dc,&r,h);DeleteObject(h);};
fill({0,0,cardWide,cardHigh},RGB(26,26,29));
SetBkMode(dc,TRANSPARENT);
auto say=[&](const std::string& s,RECT r,int high,int weight,COLORREF c,UINT how){
HFONT f=CreateFontW(-high,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
HGDIOBJ old=SelectObject(dc,f);
SetTextColor(dc,c);
DrawTextW(dc,wide(s).c_str(),-1,&r,how|DT_END_ELLIPSIS|DT_NOPREFIX);
SelectObject(dc,old);
DeleteObject(f);
};
say(title,{56,34,cardWide-56,90},46,FW_SEMIBOLD,RGB(233,232,226),DT_CENTER|DT_SINGLELINE);
say(status,{56,96,cardWide-56,rows.empty()?520:132},28,FW_NORMAL,RGB(176,175,168),DT_CENTER|(rows.empty()?DT_WORDBREAK:DT_SINGLELINE));
int step=rows.empty()?0:std::min(64,460/(int)rows.size());
for(int i=0;i<(int)rows.size();i++){
int y=152+i*step;
if(i==chosen){
HBRUSH h=CreateSolidBrush(RGB(233,232,226));
HGDIOBJ o=SelectObject(dc,h),pen=SelectObject(dc,GetStockObject(NULL_PEN));
RoundRect(dc,150,y,cardWide-150,y+step-6,30,30);
SelectObject(dc,pen);
SelectObject(dc,o);
DeleteObject(h);
}
say(rows[i],{170,y,cardWide-170,y+step-6},30,FW_SEMIBOLD,i==chosen?RGB(17,17,19):RGB(233,232,226),DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
GdiFlush();
std::vector<uint32_t> p((uint32_t*)raw,(uint32_t*)raw+cardWide*cardHigh);
SelectObject(dc,before);
DeleteObject(map);
DeleteDC(dc);
hand(p);
}
static float readFloat(XrAction a,int i){
XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};
g.action=a;
g.subactionPath=sides[i];
XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT};
return XR_SUCCEEDED(xrGetActionStateFloat(session,&g,&s))&&s.isActive?s.currentState:0;
}
static bool readPress(XrAction a,int i){
XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};
g.action=a;
g.subactionPath=sides[i];
XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN};
return XR_SUCCEEDED(xrGetActionStateBoolean(session,&g,&s))&&s.isActive&&s.currentState;
}
static uint32_t whereIs(XrSpace s,XrTime t,Pose& p,Vec& move,Vec& spin){
XrSpaceVelocity v{XR_TYPE_SPACE_VELOCITY};
XrSpaceLocation l{XR_TYPE_SPACE_LOCATION,&v};
if(XR_FAILED(xrLocateSpace(s,floorSpace,t,&l)))return 0;
if((l.locationFlags&3)==3)p=from(l.pose);
move=v.velocityFlags&XR_SPACE_VELOCITY_LINEAR_VALID_BIT?from(v.linearVelocity):Vec{};
spin=v.velocityFlags&XR_SPACE_VELOCITY_ANGULAR_VALID_BIT?from(v.angularVelocity):Vec{};
return (uint32_t)l.locationFlags&15;
}
static void readState(VrState& s,XrTime t){
XrActiveActionSet a{actions,XR_NULL_PATH};
XrActionsSyncInfo y{XR_TYPE_ACTIONS_SYNC_INFO};
y.countActiveActionSets=1;
y.activeActionSets=&a;
xrSyncActions(session,&y);
s.headFlags=whereIs(headSpace,t,s.head,s.headMove,s.headTurn);
if(wantOrigin&&(s.headFlags&3)==3){
wantOrigin=false;
Vec ahead=rotate(s.head.q,{0,0,-1});
s.origin={turn(std::atan2(-ahead.x,-ahead.z)),s.head.p};
}
for(int i=0;i<2;i++){
XrActionStateGetInfo g{XR_TYPE_ACTION_STATE_GET_INFO};
g.action=gripAct;
g.subactionPath=sides[i];
XrActionStatePose p{XR_TYPE_ACTION_STATE_POSE};
s.held[i]=XR_SUCCEEDED(xrGetActionStatePose(session,&g,&p))&&p.isActive;
s.gripFlags[i]=s.held[i]?whereIs(gripSpace[i],t,s.grip[i],s.gripMove[i],s.gripTurn[i]):0;
s.aimFlags[i]=s.held[i]?whereIs(aimSpace[i],t,s.aim[i],s.aimMove[i],s.aimTurn[i]):0;
s.trigger[i]=readFloat(triggerAct,i);
s.squeeze[i]=readFloat(squeezeAct,i);
g.action=stickAct;
XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F};
bool on=XR_SUCCEEDED(xrGetActionStateVector2f(session,&g,&v))&&v.isActive;
s.stick[i]={on?v.currentState.x:0,on?v.currentState.y:0};
s.buttons[i]=0;
for(int k=0;k<4;k++){
if(readPress(pressAct[k],i))s.buttons[i]|=1u<<k;
if(readPress(touchAct[k],i))s.buttons[i]|=16u<<k;
}
if(s.trigger[i]>.02f)s.buttons[i]|=triggerTouch;
if(s.stick[i].x||s.stick[i].y)s.buttons[i]|=stickTouch;
}
}
static XrPosef poseOf(const float* p){return {{p[3],p[4],p[5],p[6]},{p[0],p[1],p[2]}};}
static XrPosef poseOf(const Pose& p){return {{p.q.x,p.q.y,p.q.z,p.q.w},{p.p.x,p.p.y,p.p.z}};}
static XrEyeVisibility eyeOf(uint32_t e){return e==1?XR_EYE_VISIBILITY_LEFT:e==2?XR_EYE_VISIBILITY_RIGHT:XR_EYE_VISIBILITY_BOTH;}
static bool frame(VrState& state,const std::function<void(const VrState&)>& move){
XrFrameState f{XR_TYPE_FRAME_STATE};
if(!ok("wait",xrWaitFrame(session,nullptr,&f)))return false;
if(f.predictedDisplayPeriod>=4000000&&f.predictedDisplayPeriod<=25000000)state.period=(uint32_t)f.predictedDisplayPeriod;
readState(state,f.predictedDisplayTime+f.predictedDisplayPeriod);
move(state);
if(!ok("begin frame",xrBeginFrame(session,nullptr)))return false;
XrCompositionLayerProjectionView views[2]{{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
XrCompositionLayerProjection scene{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
std::vector<XrCompositionLayerQuad> quads;
quads.reserve(16);
bool shown=false;
auto panel=[&](const QuadInfo& q,XrSwapchain c,XrRect2Di area,uint32_t slice){
XrCompositionLayerQuad l{XR_TYPE_COMPOSITION_LAYER_QUAD};
l.layerFlags=q.flags&6;
l.space=floorSpace;
l.eyeVisibility=eyeOf(q.eye);
l.subImage={c,area,slice};
l.pose=poseOf(q.pose);
l.size={q.width,q.height};
if(quads.size()<16)quads.push_back(l);
};
if(f.shouldRender&&revealed){
std::lock_guard<std::mutex> g(door);
if(held.valid&&fitChain(eyesChain,held.width,held.height,2,held.bgra)&&fill(eyesChain,[&](ID3D11Texture2D* to){for(UINT i=0;i<2;i++)context->CopySubresourceRegion(to,i,0,0,0,held.texture.Get(),i,nullptr);})){
if(held.quads){
for(uint32_t i=0;i<std::min(held.view.count,2u);i++)panel(held.view.quads[i],eyesChain.chain,{{0,0},{(int)held.width,(int)held.height}},i);
}else{
if(held.sceneWidth&&held.sceneHeight){
for(int i=0;i<2;i++){
auto& v=held.view.views[i];
views[i].pose=poseOf(v.pose);
views[i].fov={v.left,v.right,v.up,v.down};
views[i].subImage={eyesChain.chain,{{0,0},{(int)held.sceneWidth,(int)held.sceneHeight}},(uint32_t)i};
}
scene.space=floorSpace;
scene.viewCount=2;
scene.views=views;
shown=true;
}
for(auto& q:held.panels)panel(q.quad,eyesChain.chain,{{(int)q.x,(int)q.y},{(int)q.width,(int)q.height}},q.texture&1);
}
}
}
static bool wasPanel;
static Pose anchor;
bool panel2=panelOn;
if(panel2&&!wasPanel&&(state.headFlags&3)==3){
Vec look=rotate(state.head.q,{0,0,-1});
anchor={turn(std::atan2(-look.x,-look.z)),state.head.p};
wasPanel=true;
}
if(!panel2)wasPanel=false;
if(f.shouldRender&&(!revealed||panel2)&&fitChain(cardChain,cardWide,cardHigh,1,true)){
std::lock_guard<std::mutex> g(cardDoor);
bool have=!cardPixels.empty();
if(have&&cardFresh){
cardFresh=false;
fill(cardChain,[&](ID3D11Texture2D* to){context->UpdateSubresource(to,0,nullptr,cardPixels.data(),cardWide*4,0);});
}
if(have){
Pose from=panel2&&wasPanel?anchor:state.origin;
Vec ahead=rotate(from.q,{0,0,panel2?-1.3f:-1.8f});
QuadInfo q{};
XrPosef p=poseOf(Pose{from.q,from.p+ahead});
float place[7]{p.position.x,p.position.y,p.position.z,p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w};
memcpy(q.pose,place,sizeof(place));
q.width=panel2?1.0f:1.3f;
q.height=q.width*cardHigh/cardWide;
q.flags=2;
if(quads.size()>14)quads.resize(14);
panel(q,cardChain.chain,{{0,0},{cardWide,cardHigh}},0);
}
}
std::vector<const XrCompositionLayerBaseHeader*> layers;
if(shown)layers.push_back((XrCompositionLayerBaseHeader*)&scene);
for(auto& q:quads)layers.push_back((XrCompositionLayerBaseHeader*)&q);
XrFrameEndInfo e{XR_TYPE_FRAME_END_INFO};
e.displayTime=f.predictedDisplayTime;
e.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
e.layerCount=(uint32_t)layers.size();
e.layers=layers.data();
XrResult r=xrEndFrame(session,&e);
if(XR_SUCCEEDED(r))return true;
trouble("end frame",r);
if(r==XR_ERROR_SESSION_LOST||r==XR_ERROR_INSTANCE_LOST||r==XR_ERROR_RUNTIME_FAILURE||r==XR_ERROR_SESSION_NOT_RUNNING)return false;
e.layerCount=0;
e.layers=nullptr;
xrEndFrame(session,&e);
return true;
}
void vrRun(std::function<void(const VrState&)> move,std::function<void()> gone){
active=true;
worker=std::thread([=]{
SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
VrState state;
state.origin.p.y=1.6f;
int bad=0;
while(!ending){
if(!pump()||bad>20){
if(!ending)gone();
break;
}
if(!running){Sleep(20);continue;}
if(frame(state,move))bad=0;else{bad++;Sleep(10);}
}
});
}
void vrClose(){
ending=true;
if(worker.joinable())worker.join();
active=false;
if(session&&running){
xrRequestExitSession(session);
for(int i=0;i<150&&pump();i++){
XrFrameState f;
if(running)emptyFrame(f);else Sleep(5);
}
}
drop(eyesChain);
drop(cardChain);
if(session)xrDestroySession(session);
session=XR_NULL_HANDLE;
if(instance)xrDestroyInstance(instance);
instance=XR_NULL_HANDLE;
}
