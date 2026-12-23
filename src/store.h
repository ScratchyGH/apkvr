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
