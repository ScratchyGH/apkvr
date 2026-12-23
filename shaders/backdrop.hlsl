#include "common.hlsl"
cbuffer P:register(b0){float2 size;float time;float mixing;float2 look;float amount;float pad;};
float4 main(In i):SV_Target{return float4(scenery(i.p.xy,size,time,look,mixing,amount)+grain(i.p.xy)/160,i.col.a);}
