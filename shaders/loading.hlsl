#include "common.hlsl"
cbuffer P:register(b0){float2 size;float time;float open;float2 centre;float half0;float round0;float amount;float scale;float2 pad;};
float melt(float a,float b,float k){
float h=saturate(.5+.5*(b-a)/k);
return lerp(b,a,h)-k*h*(1-h);
}
float shape(float2 p){
float2 q=p-centre;
float grow=open*open*(3-2*open);
float big=length(max(centre,size-centre))+60;
float r=lerp(round0,big,grow),h=lerp(half0,big,grow);
float d=box(q,float2(h,h),min(r,h));
float out0=1-smoothstep(0,.25,open);
for(int i=0;i<3;i++){
float a=time*(1.05+.23*i)+i*2.0944,b=half0*(1.20+.24*sin(time*(.9+.17*i)+i*1.9));
float2 at=float2(cos(a),sin(a))*b*1.12;
d=melt(d,length(q-at)-half0*(.19+.05*sin(time*1.3+i*2.4))*out0,half0*.42*out0+.001);
}
return d;
}
float4 main(In i):SV_Target{
float2 p=i.p.xy;
float d=shape(p);
float2 n=float2(shape(p+float2(1,0))-shape(p-float2(1,0)),shape(p+float2(0,1))-shape(p-float2(0,1)));
n/=max(length(n),.001);
float width=lerp(26,70,saturate(open*2))*scale,t=saturate(1+d/width),lens=1-sqrt(saturate(1-t*t));
float2 way=-n*lens*width*1.5;
float3 ground=scenery(p,size,time,float2(0,0),1,amount);
ground*=1-.30*exp(-max(d-6*scale,0)*max(d-6*scale,0)/(900*scale*scale));
float3 through;
if(open>0){
through.r=behind.SampleLevel(smooth,(p+way*.95)/size,lens*1.5).r;
through.g=behind.SampleLevel(smooth,(p+way)/size,lens*1.5).g;
through.b=behind.SampleLevel(smooth,(p+way*1.05)/size,lens*1.5).b;
}else through=0;
float3 glass=scenery(p+way*1.6,size,time,float2(0,0),1,amount)*1.35+.035;
through=lerp(glass,through,smoothstep(.02,.22,open));
float facing=dot(n,normalize(float2(-.5,-.85)));
float rim=exp(-(d+1)*(d+1)*1.6);
through+=rim*(pow(saturate(facing),3)*.85+pow(saturate(-facing),4)*.5+.10)+pow(t,3)*(.02+.12*pow(saturate(facing),2)+.05*pow(saturate(-facing),3));
float cover=saturate(.5-d);
float3 c=lerp(ground,through,cover)+grain(p)/160;
return float4(c,1);
}
