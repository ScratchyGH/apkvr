#pragma once
#include "imgui.h"
void startNews();
bool newsShowing();
void drawNews(float dpi,ImFont* head,ImFont* body,ImVec2 logo,float logoSize);
