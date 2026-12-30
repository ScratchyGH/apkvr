#pragma once
#include "engine.h"
void shrinkFolder(const fs::path& folder);
long long diskUse(const fs::path& folder);
long long gameUse(const std::string& package);
long long cleanUp();
void backUp(const Game& game,const fs::path& target,const Tell& tell);
void restore(const Game& game,const fs::path& from,const Tell& tell);
bool hasSave(const std::string& package);
fs::path autoSaves(const std::string& package);
void autoBackUp(const Game& game);
bool putOnDesktop(const Game& game);
std::string describeGame(const Game& game);
struct Release{std::string version,digest;std::wstring link;uint64_t size=0;};
std::string ownVersion();
bool newerRelease(Release& out);
void installRelease(const Release& r,const Tell& tell);
void sweepUpdate();
void preferFastCard();
