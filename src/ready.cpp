#include <windows.h>
#include <d3dcommon.h>
#include <cstring>
#include "shaders.h"
struct Ready:ID3DBlob{
const void* data;
SIZE_T size;
Ready(const void* d,SIZE_T n):data(d),size(n){}
HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**)override{return E_NOINTERFACE;}
ULONG STDMETHODCALLTYPE AddRef()override{return 1;}
ULONG STDMETHODCALLTYPE Release()override{return 1;}
LPVOID STDMETHODCALLTYPE GetBufferPointer()override{return (LPVOID)data;}
SIZE_T STDMETHODCALLTYPE GetBufferSize()override{return size;}
};
extern "C" HRESULT WINAPI readyShader(LPCVOID,SIZE_T,LPCSTR,const D3D_SHADER_MACRO*,ID3DInclude*,LPCSTR,LPCSTR profile,UINT,UINT,ID3DBlob** out,ID3DBlob**){
static Ready vertex(guiVs,sizeof(guiVs)),pixel(guiPs,sizeof(guiPs));
*out=!strncmp(profile,"vs",2)?(ID3DBlob*)&vertex:&pixel;
return S_OK;
}
