#pragma once
#include <d3d11.h>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "imgui.h"
struct Look{
float radius=18,edge=16,bend=22,blur=2.1f;
ImVec4 tint{.11f,.11f,.122f,.30f};
float opacity=1,shadow=22,body=1,shine=1;
};
struct Scenery{ID3D11ShaderResourceView *before=nullptr,*now=nullptr;float time=0,mixing=1,lookX=0,lookY=0,amount=1;};
struct Loading{ID3D11ShaderResourceView* art=nullptr;float time=0,open=0,x=0,y=0,half=70,round=34,amount=1,scale=1;};
bool startGlass(ID3D11Device* device,ID3D11DeviceContext* context);
void stopGlass();
void copyBehind(ImDrawList* d);
void drawGlass(ImDrawList* d,ImVec2 a,ImVec2 b,const Look& look);
void drawScenery(ImDrawList* d,ImVec2 size,const Scenery& s);
void drawLoading(ImDrawList* d,ImVec2 size,const Loading& l);
void drawLogo(ImDrawList* d,ImVec2 p,float size,ImU32 colour);
void drawNewsFrame(ImDrawList* d,int frame,ImVec2 centre,float half,float alpha);
struct Icon{ID3D11ShaderResourceView* view=nullptr;float round=.17f;bool loose=false;};
struct Pixels{int side=0;float round=.17f;bool loose=false;std::vector<unsigned char> data;};
Pixels readPicture(const std::wstring& file);
Icon upload(ID3D11Device* device,ID3D11DeviceContext* context,const Pixels& pixels);
Icon loadPicture(ID3D11Device* device,ID3D11DeviceContext* context,const std::wstring& file);
struct Motion{
static float step;
static bool moving,still,plain;
static float glide(const std::string& key,float to,float rate=13,float from=NAN);
static float spring(const std::string& key,float to,float stiff=330,float damp=27);
static void set(const std::string& key,float v);
};
