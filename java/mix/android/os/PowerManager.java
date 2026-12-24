package android.os;
public final class PowerManager{
public boolean isInteractive(){return true;}
public boolean isScreenOn(){return true;}
public boolean isIgnoringBatteryOptimizations(String p){return true;}
public float getThermalHeadroom(int s){return .3f;}
public final class WakeLock{
private boolean held;
WakeLock(){}
public void acquire(){held=true;}
public void acquire(long t){held=true;}
public void release(){held=false;}
public void release(int f){held=false;}
public boolean isHeld(){return held;}
public String toString(){return "WakeLock{held="+held+"}";}
}
public WakeLock newWakeLock(int l,String t){return new WakeLock();}
}
