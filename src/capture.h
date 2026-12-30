#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
extern std::atomic<bool> wantPicture,recording,replaying,wantReplay;
void startReplay(const std::string& name);
void stopReplay();
void grabPicture(const uint8_t* pixels,int pitch,int w,int h,const std::string& name);
bool startClip(const std::string& name);
void clipFrame(const uint8_t* pixels,int pitch,int w,int h);
void stopClip();
