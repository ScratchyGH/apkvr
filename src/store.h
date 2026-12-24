#pragma once
#include <string>
enum class Price{unknown,absent,free,paid};
Price storePrice(const std::string& package,std::string& text,std::string* name=nullptr);
std::string deviceCode();
int strikes();
int addStrike(const std::string& games);
void syncStrikes();
bool banned();
bool checkUnban();
std::string webText(const wchar_t* host,const std::wstring& path);
std::string jsonField(const std::string& s,size_t from,size_t to,const char* key);
