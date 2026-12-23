Texture2DArray image:register(t0);
SamplerState smooth:register(s0);
cbuffer P:register(b0){float slice;float flip;float2 scale;};
struct V{float4 p:SV_Position;float2 uv:TEXCOORD0;};
V vs(uint i:SV_VertexID){
V o;
o.uv=float2(i==1u?2.0f:0.0f,i==2u?2.0f:0.0f);
o.p=float4(o.uv*float2(2.0f,-2.0f)+float2(-1.0f,1.0f),0.0f,1.0f);
return o;
}
float4 ps(V v):SV_Target{
float2 uv=v.uv;
if(flip>0.5f)uv.y=1.0f-uv.y;
return float4(image.Sample(smooth,float3(uv*scale,slice)).rgb,1.0f);
}
