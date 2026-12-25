#pragma once
#include "screen.h"
#include <memory>
struct VrState{
Pose head,origin,grip[2],aim[2];
Vec headMove,headTurn,gripMove[2],gripTurn[2],aimMove[2],aimTurn[2];
uint32_t headFlags=0,gripFlags[2]{},aimFlags[2]{},period=11111111,buttons[2]{};
bool held[2]{};
float trigger[2]{},squeeze[2]{};
struct{float x,y;}stick[2]{};
};
struct VrEyes{uint32_t width=0,height=0,refresh=90;float fov[2][4]{},half=.0315f;std::string name;};
bool vrInstalled();
bool vrOpen(VrEyes& eyes,std::string& why,const std::atomic<bool>& stop);
void vrRun(std::function<void(const VrState&)> move,std::function<void()> gone);
void vrClose();
bool vrOn();
bool vrTakeShared(uint64_t session,const FrameHeader& h,const FrameView& v,bool quads,const AtlasHeader* a,const std::vector<AtlasPanel>& panels);
void vrTakePixels(const FrameHeader& h,const FrameView& v,bool quads,const uint8_t* pixels);
void vrCard(const std::string& title,const std::string& text,const std::wstring& icon);
void vrReveal(bool on);
void vrPanel(bool on);
void vrMenuCard(const std::string& title,const std::string& status,const std::vector<std::string>& rows,int chosen);
void vrRecentre();
void vrRumble(int hand,float strength,int64_t duration);
