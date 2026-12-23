Texture2D art:register(t0);
Texture2D behind:register(t1);
Texture2D artBefore:register(t2);
SamplerState smooth:register(s0);
struct In{float4 p:SV_POSITION;float4 col:COLOR0;float2 uv:TEXCOORD0;};
static const float2 taps[9]={float2(0,0),float2(.27,.25),float2(-.36,.33),float2(.06,-.58),float2(.46,-.49),float2(-.78,-.14),float2(.72,.31),float2(-.28,.88),float2(-.22,-.95)};
float box(float2 p,float2 h,float r){
float2 q=abs(p)-h+r;
return min(max(q.x,q.y),0)+length(max(q,0))-r;
}
float grain(float2 p){return frac(52.9829189*frac(dot(p,float2(.06711056,.00583715))))-.5;}
float grey(float3 c){return dot(c,float3(.3,.59,.11));}
float cloud(Texture2D t,float2 uv){
float s=0;
for(int i=0;i<9;i++)s+=grey(t.SampleLevel(smooth,saturate(uv+taps[i]*.11),4.5).rgb);
return s/9;
}
float folds(float2 p,float t){
p+=.35*float2(sin(p.y*1.7+t*.31),cos(p.x*1.3-t*.23));
p+=.22*float2(sin(p.y*3.1-t*.19+1.3),cos(p.x*2.7+t*.27));
float a=sin(p.x*2.1+p.y*1.4+t*.2),b=sin(p.x*1.1-p.y*2.6-t*.15+2.1);
float r=pow(saturate(1-abs(a)),6)*.95+pow(saturate(1-abs(b)),10)*.85+pow(saturate(1-abs(sin(p.x*3.3+p.y*2.2-t*.13+.7))),14)*.5;
return r+(.5+.5*sin(p.x*1.6-p.y*.9+t*.11))*.22;
}
float3 scenery(float2 px,float2 size,float t,float2 look,float mixing,float amount){
float2 uv=px/size,p=(px-.5*size)/size.y;
float light=folds(p*1.25+look*.12,t);
float2 a=(uv-.5)*float2(min(1,size.x/size.y/1.2),1)*.8+.5+look*.02;
float picture=lerp(cloud(artBefore,a),cloud(art,a),mixing)*amount;
float away=length(p-float2(-.35,-.38)-look*.25);
float v=light*(.15+.26*exp(-away*1.5))+picture*.24+.10*exp(-away*2.2);
float3 dark=float3(.0615,.0615,.0685),silver=float3(.56,.565,.585),dust=float3(.62,.615,.59);
return dark+(silver*(1-picture)+dust*picture)*v;
}
