cbuffer vertexBuffer:register(b0){float4x4 ProjectionMatrix;};
struct I{float2 pos:POSITION;float4 col:COLOR0;float2 uv:TEXCOORD0;};
struct O{float4 pos:SV_POSITION;float4 col:COLOR0;float2 uv:TEXCOORD0;};
O main(I i){O o;o.pos=mul(ProjectionMatrix,float4(i.pos.xy,0,1));o.col=i.col;o.uv=i.uv;return o;}
