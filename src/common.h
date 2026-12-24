#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include "math.h"
inline int64_t nowNs(){
static LARGE_INTEGER f=[]{LARGE_INTEGER x;QueryPerformanceFrequency(&x);return x;}();
LARGE_INTEGER c;
QueryPerformanceCounter(&c);
return (c.QuadPart/f.QuadPart)*1000000000+(c.QuadPart%f.QuadPart)*1000000000/f.QuadPart;
}
enum Button:uint32_t{primary=1,secondary=2,menu=4,stickClick=8,primaryTouch=16,secondaryTouch=32,triggerTouch=64,stickTouch=128};
struct Stick{float x=0,y=0;};
struct Input{
Pose head{{},{0,1.6f,0}};
Pose grip[2]{{{},{-0.2f,1.3f,-0.35f}},{{},{0.2f,1.3f,-0.35f}}};
Pose aim[2]{{{},{-0.2f,1.3f,-0.35f}},{{},{0.2f,1.3f,-0.35f}}};
Vec velocity[2],spin[2];
Stick stick[2];
float trigger[2]{},squeeze[2]{};
uint32_t buttons[2]{};
};
struct Controls{
HWND window=nullptr;
float sensitivity=1,reach=0.95f,padSpeed=1,height=1.6f,vibration=1;
bool flip=false,swap=false,crouchToggle=false,sprintToggle=false,clickReach=true;
std::atomic<bool> captured{false};
std::atomic<long> mouseX{0},mouseY{0},wheel{0};
std::atomic<int> mode{0};
int keys[256]{};
WORD pads[16]{};
};
extern Controls controls;
void loadKeys(const std::string& package);
int askedKey(int pressed);
void saveKeys(const std::string& package);
void bindKey(int action,int pressed);
void bindPad(int action,int pressed);
int pressedPad();
Input sampleInput();
void rumble(int hand,float strength,int64_t duration);
int playGame(const std::string& package,bool headset);
