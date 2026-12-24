#include "../src/apk.h"
#include <cstdio>
int main(int c,char** v){
int bad=0;
auto want=[&](const char* s,Move m){auto r=classify(s);if(r.move!=m){printf("FAIL %s -> %s\n",s,moveKey(r.move));bad++;}};
want("xx GorillaLocomotion OVRPlayerController",Move::arms);
want("Player maxArmLength unStickDistance",Move::arms);
want("ContinuousMoveProvider TeleportationProvider",Move::sticks);
want("TeleportationProvider",Move::teleport);
want("ArmSwinger",Move::swing);
want("Saber NoteCut",Move::room);
want("PlayerRig leftHandColliding pushOffForce OVRPlayerController",Move::arms);
want("MyApeMovement moveSpeed",Move::arms);
want("JoystickMoveScript TeleportationProvider",Move::sticks);
want("RunInPlaceDetector moveSpeed",Move::swing);
want("handTouch leftHandTouching",Move::mixed);
for(int i=1;i<c;i++)try{
auto a=readApk(v[i]);
printf("%s | %s | %s (%lld) | icon %s | engine %s | %s%s %s | arm %d vr %d\n",a.label.c_str(),a.package.c_str(),a.version.c_str(),(long long)a.code,a.icon.c_str(),a.engine.c_str(),moveKey(a.move),a.detected?" detected":"",a.reason.c_str(),a.arm,a.vr);
}catch(const std::exception& e){printf("%s: %s\n",v[i],e.what());}
printf("bad %d\n",bad);
return bad;
}
