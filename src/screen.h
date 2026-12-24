#pragma once
#include "common.h"
#include <functional>
#include <vector>
struct ViewInfo{
float pose[7],left,right,up,down;
};
struct QuadInfo{
float pose[7],width,height;
uint32_t eye,flags;
};
#pragma pack(push,1)
struct FrameHeader{
uint32_t magic;
uint16_t version,type;
uint32_t size,width,height,layers,format,pixel,part;
uint32_t pad;
uint64_t frameNumber,time,frameBytes;
};
struct FrameView{
uint32_t count,flags;
union{ViewInfo views[2];QuadInfo quads[2];};
};
struct SharedFrame{uint64_t session;uint32_t formats[2];};
struct AtlasHeader{uint32_t width,height,count,pad;};
struct AtlasPanel{QuadInfo quad;uint32_t texture,x,y,width,height;};
#pragma pack(pop)
static_assert(sizeof(FrameHeader)==64&&sizeof(FrameView)==96&&sizeof(AtlasPanel)==64);
bool openScreen(HWND window);
void closeScreen();
void resizeScreen();
void clearScreen();
void setScreenArt(const std::wstring& file);
struct Icon;
Icon screenArt();
extern int waitForScreen;
void drawScreen(const std::function<void(float,float)>& hud);
bool acceptFrame(const FrameHeader& h,const FrameView& view,const std::vector<uint8_t>& frameBytes);
extern std::string gameName;
extern std::atomic<bool> pictureDark,pictureLit;
extern HANDLE frameReady;
extern std::atomic<int> shownFrames;
extern std::atomic<bool> pictureBroken,sharing;
