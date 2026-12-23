#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
struct Vec{float x=0,y=0,z=0;};
struct Quat{float x=0,y=0,z=0,w=1;};
struct Pose{Quat q;Vec p;};
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float length(Vec a){return std::sqrt(dot(a,a));}
inline Quat operator*(Quat a,Quat b){
return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline Quat inverse(Quat q){return {-q.x,-q.y,-q.z,q.w};}
inline Vec rotate(Quat q,Vec v){
Quat r=q*Quat{v.x,v.y,v.z,0}*inverse(q);
return {r.x,r.y,r.z};
}
inline Pose operator*(Pose a,Pose b){return {a.q*b.q,a.p+rotate(a.q,b.p)};}
inline Pose inverse(Pose p){
Quat q=inverse(p.q);
Vec v=rotate(q,p.p);
return {q,{-v.x,-v.y,-v.z}};
}
inline Quat turn(float yaw,float pitch=0){
return Quat{0,std::sin(yaw/2),0,std::cos(yaw/2)}*Quat{std::sin(pitch/2),0,0,std::cos(pitch/2)};
}
inline Quat facing(Vec d){return turn(std::atan2(-d.x,-d.z),std::atan2(d.y,std::hypot(d.x,d.z)));}
inline Vec mix(Vec a,Vec b,float t){
t=std::clamp(t,0.0f,1.0f);
return a+(b-a)*t;
}
inline float ease(float t){
t=std::clamp(t,0.0f,1.0f);
return t*t*(3-2*t);
}
