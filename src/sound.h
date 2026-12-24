#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
struct SoundBoard{
uint32_t magic;
std::atomic<uint32_t> muted,volume,gate,open,level;
wchar_t device[256];
};
inline constexpr uint32_t soundMagic=0x4d565041;
inline const wchar_t* soundName=L"Local\\apkvr-sound";
struct MicDevice{std::wstring id;std::string name;};
std::vector<MicDevice> microphones();
void openSound(const std::wstring& device,int volume,int gate,bool on);
void watchSound(DWORD engine);
bool toggleMic();
void closeSound();
