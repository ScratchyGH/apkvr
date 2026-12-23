#include <windows.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
int main(){
struct Item{const char *name,*file,*entry,*profile;};
Item list[]{{"guiVs","gui_vs.hlsl","main","vs_4_0"},{"guiPs","gui_ps.hlsl","main","ps_4_0"},{"backdropPs","backdrop.hlsl","main","ps_4_0"},{"glassPs","glass.hlsl","main","ps_4_0"},{"loadingPs","loading.hlsl","main","ps_4_0"},{"frameVs","frame.hlsl","vs","vs_5_0"},{"framePs","frame.hlsl","ps","ps_5_0"},{"panelVs","panel.hlsl","vs","vs_5_0"},{"panelPs","panel.hlsl","ps","ps_5_0"}};
auto make=(decltype(&D3DCompile))(void*)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"),"D3DCompile");
std::ofstream out("../src/shaders.h",std::ios::binary);
out<<"#pragma once\n";
std::ifstream c("common.hlsl");
std::stringstream shared;
shared<<c.rdbuf();
for(auto& i:list){
std::ifstream f(i.file);
std::stringstream s;
s<<f.rdbuf();
std::string code=s.str(),mark="#include \"common.hlsl\"";
if(size_t p=code.find(mark);p!=std::string::npos)code.replace(p,mark.size(),shared.str());
ID3DBlob *b=nullptr,*e=nullptr;
if(FAILED(make(code.data(),code.size(),i.file,nullptr,nullptr,i.entry,i.profile,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&b,&e))){printf("%s: %s\n",i.name,e?(char*)e->GetBufferPointer():"failed");return 1;}
out<<"inline constexpr unsigned char "<<i.name<<"[]{";
auto* p=(unsigned char*)b->GetBufferPointer();
for(size_t k=0;k<b->GetBufferSize();k++)out<<(k?",":"")<<(int)p[k];
out<<"};\n";
printf("%s %zu\n",i.name,b->GetBufferSize());
}
}
