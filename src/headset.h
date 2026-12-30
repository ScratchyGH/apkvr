#pragma once
#include <functional>
#include <string>
#include <vector>
enum class Link{none,tool,off,driver,locked,joining,reading,ready};
enum class Grab{waiting,busy,added,removed,flat,paid,unpriced,full,failed};
enum class Proof{owned,other,absent,unset};
Proof headsetProof(const std::string& package,std::string* serial=nullptr);
bool headsetThere(const std::string& serial);
bool headsetKnows(const std::string& package);
bool headsetUnread();
bool headsetPaired();
std::string headsetPair(const std::string& code);
std::string headsetConnect(const std::string& address);
std::string headsetGoWireless();
struct HeadsetGame{
std::string package,name,note;
std::vector<std::pair<std::string,long long>> files;
std::vector<std::pair<std::string,long long>> saves;
long long bytes=0,done=0,code=0,progress=0;
bool vr=true,asked=false,update=false;
Grab state=Grab::waiting;
};
struct Headset{
Link link=Link::none;
std::string name,serial,trouble;
std::vector<HeadsetGame> games;
};
void watchHeadset(std::function<void()> changed,std::function<void(const std::string&)> added);
void headsetEvent();
void headsetOpen(bool open);
void askGrab(const std::string& package);
void askProgress(const std::string& package);
void askSend(const std::string& package);
bool headsetHasSend(const std::string& package);
bool headsetWireless(const std::string& serial);
void headsetKeepAwake(const std::string& serial);
void headsetSleepAgain();
Headset headset();
