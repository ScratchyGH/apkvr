#pragma once
#include "imgui.h"
void startNews();
void startChanges();
bool newsShowing();
bool drawNews(float dpi,ImFont* head,ImFont* body,ImFont* strong,ImFont* icons,ImVec2 logo,float logoSize);
