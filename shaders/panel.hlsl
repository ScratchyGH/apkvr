Texture2DArray image:register(t0);
SamplerState smooth:register(s0);
cbuffer P:register(b0){float4 corner[4];float4 rect;float4 edge;float slice;float blend;float straight;float pad;};
struct V{float4 p:SV_Position;float2 uv:TEXCOORD0;};
V vs(uint i:SV_VertexID){
V o;
o.p=corner[(int)i];
float x=i==1u?1.0f:i==3u?1.0f:0.0f;
float y=i>1u?1.0f:0.0f;
o.uv=float2(rect.x+(rect.z-rect.x)*x,rect.y+(rect.w-rect.y)*y);
return o;
}
float4 ps(V v):SV_Target{
float4 c=image.Sample(smooth,float3(clamp(v.uv,edge.xy,edge.zw),slice));
if(blend<0.5f)c.a=1.0f;
else if(straight>0.5f)c.rgb*=c.a;
return c;
}
