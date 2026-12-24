#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "motion.h"
namespace fs=std::filesystem;
struct Entry{std::string name;uint64_t offset=0,packed=0,size=0;int method=0;};
class Zip{
std::ifstream in;
uint64_t base=0;
public:
std::vector<Entry> entries;
explicit Zip(const fs::path& file);
const Entry* find(const std::string& name)const;
void read(const Entry& e,const std::function<bool(const char*,size_t)>& sink);
std::string text(const Entry& e,uint64_t limit=256u<<20);
};
struct ApkInfo{
std::string package,version,label,icon,engine,reason;
int64_t code=0;
Move move=Move::sticks;
bool detected=false,arm=false,old=false,vr=false,mic=false,obb=false;
int target=32;
std::map<std::string,std::string> properties;
};
std::string utf8(const fs::path& p);
fs::path path8(const std::string& s);
ApkInfo readApk(const fs::path& file);
struct ApkHead{std::string package,split;};
ApkHead readHead(const fs::path& file);
struct Verdict{Move move;std::string reason;bool sure;};
Verdict classify(const std::string& names);
Move learnMove(const std::string& log,Move now);
