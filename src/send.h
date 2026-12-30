#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
struct Sending{
bool on=false;
std::string address,code,status;
};
void sendStart(const std::filesystem::path& folder,std::function<void()> changed);
void sendStop();
bool sendBusy();
Sending sending();
std::vector<std::filesystem::path> sentFiles();
