#include "common.hlsl"
cbuffer P:register(b0){float4 rect;float radius;float edge;float bend;float blur;float4 tint;float2 size;float2 light;float opacity;float shadow;float body;float shine;};
float4 main(In i):SV_Target{
float2 q=i.p.xy-rect.xy;
float d=box(q,rect.zw,radius);
float2 n=float2(box(q+float2(1,0),rect.zw,radius)-box(q-float2(1,0),rect.zw,radius),box(q+float2(0,1),rect.zw,radius)-box(q-float2(0,1),rect.zw,radius));
n/=max(length(n),.001);
float t=saturate(1+d/edge),lens=1-sqrt(saturate(1-t*t));
float2 way=-n*lens*bend;
float3 c=0;
float lod=blur*(1-.55*lens),spread=exp2(lod)*1.15;
for(int k=0;k<9;k++){
float2 o=taps[k]*spread;
c.r+=behind.SampleLevel(smooth,(i.p.xy+way*.93+o)/size,lod).r;
c.g+=behind.SampleLevel(smooth,(i.p.xy+way+o)/size,lod).g;
c.b+=behind.SampleLevel(smooth,(i.p.xy+way*1.07+o)/size,lod).b;
}
c/=9;
c=lerp(c*1.22+.010,tint.rgb,tint.a);
float facing=dot(n,light);
float rim=exp(-(d+.95)*(d+.95)*1.9);
float glow=pow(saturate(facing),4)*.72+pow(saturate(-facing),5)*.46+.085;
float inner=pow(t,3)*(.012+.075*pow(saturate(facing),2)+.04*pow(saturate(-facing),3));
float top=saturate(.5-q.y/(2*rect.w))*.022;
float3 lit=c+(rim*glow+inner+top)*shine;
float cover=saturate(.5-d);
float a=cover*lerp(saturate((rim*glow+inner)*shine),1,body);
float3 rgb=lerp(float3(1,1,.97),lit,body);
float2 s=q-float2(0,shadow*.35);
float ds=box(s,rect.zw,radius);
float under=shadow>0?.42*exp(-max(ds,0)*max(ds,0)/(shadow*shadow*.30))*(1-cover)*body:0;
float all=a+under*(1-a);
return float4(rgb*a/max(all,.0001),all*opacity*i.col.a);
}
