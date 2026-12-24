#pragma once
#include <winsock2.h>
#include <windows.h>
#include <atomic>
#include "apk.h"
struct Game{
std::string name,package,version,engine,reason,move,found,group;
bool offered=false,account=false,old=false;
std::string state,kept;
bool lacksObb=false;
fs::path folder,icon;
int64_t played=0;
long long bytes=0;
};
using Tell=std::function<void(const std::string&,float)>;
struct Outcome{bool failed=false;std::string text;};
std::wstring wide(const std::string& s);
std::string narrow(const std::wstring& s);
fs::path home();
fs::path core();
fs::path android();
fs::path logFile(const std::string& package);
int setting(const wchar_t* key,int fallback);
void saveSetting(const wchar_t* key,int value);
void resetSettings();
void forget();
void saveGame(const std::string& package,const wchar_t* key,const std::string& value);
std::string loadGame(const std::string& package,const wchar_t* key);
std::string readLog(const fs::path& file);
bool download(const wchar_t* host,const std::wstring& path,uint64_t size,const std::string& what,const fs::path& target,const Tell& tell);
void addObb(const std::string& package,const std::vector<fs::path>& files,const Tell& tell);
std::string playerName();
void setPlayerName(const std::string& name);
fs::path cloudRoot();
std::string cloudName(const fs::path& root);
void keepGame(const Game& g,const fs::path& root,const Tell& tell);
std::string bringBack(const std::string& package,const Tell& tell);
void forgetKept(const std::string& package);
std::string fileHash(const fs::path& file);
bool elevated();
bool ready();
void setup(const Tell& tell);
void unpackAndroid(const fs::path& image,const fs::path& target,const Tell& tell);
std::vector<Game> library();
std::vector<std::string> addGames(const std::vector<fs::path>& picked,const Tell& tell,std::vector<std::string>& gripes,const std::string& target="");
std::string checkLibrary();
Outcome play(const Game& game,const std::function<void()>& shown,bool headset=false);
void stopGame();
void removeGame(const Game& game);
const char* sampleNote(const std::string& package);
std::string getSample(const std::string& package,const Tell& tell);
std::vector<std::string> folders();
std::string newFolder(const std::string& name="New folder");
std::string renameFolder(const std::string& from,const std::string& to);
void deleteFolder(const std::string& name);
void putInFolder(const std::string& package,const std::string& folder);
std::string directName();
std::string directFolder();
bool usbToolReady();
fs::path usbTool();
void getUsbTool(const Tell& tell);
bool gamePaid(const std::string& package,std::string& price,std::string& name,bool& known);
long long libraryCode(const std::string& package);
bool severalFiles(const Game& game);
void keepSplits(const std::string& package,const std::vector<fs::path>& splits);
void saveApk(const Game& game,const fs::path& target,const Tell& tell);
struct Child{HANDLE running=nullptr,job=nullptr;};
Child start(std::wstring command,const fs::path& folder,const fs::path& log,bool hidden=true);
void finish(Child& c);
