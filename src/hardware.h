#pragma once
#include "engine.h"
#include "tune.h"
Hardware readHardware();
fs::path softwareDriver();
void useSoftware(const fs::path& driver);
bool videoFull(HANDLE process);
uint64_t memoryLeft();
uint64_t memoryFree();
