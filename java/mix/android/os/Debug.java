package android.os;
public class Debug{
public static class MemoryInfo{public int dalvikPrivateDirty,dalvikPss,dalvikSharedDirty,nativePrivateDirty,nativePss,nativeSharedDirty,otherPrivateDirty,otherPss,otherSharedDirty;}
public static void getMemoryInfo(MemoryInfo m){
MemoryInfo n=new MemoryInfo();
m.dalvikPss=n.dalvikPss;
m.dalvikPrivateDirty=n.dalvikPrivateDirty;
m.nativePss=n.nativePss;
m.nativePrivateDirty=n.nativePrivateDirty;
}
public static long getNativeHeapSize(){return 256L<<20;}
public static long getNativeHeapAllocatedSize(){return 128L<<20;}
public static long getNativeHeapFreeSize(){return 128L<<20;}
public static long getPss(){return (java.lang.Runtime.getRuntime().totalMemory()>>10)+300000;}
public static boolean isDebuggerConnected(){return false;}
public static boolean waitingForDebugger(){return false;}
public static void waitForDebugger(){}
public static long threadCpuTimeNanos(){return SystemClock.currentThreadTimeMillis()*1000000;}
public static String getRuntimeStat(String s){return "0";}
public static java.util.Map<String,String> getRuntimeStats(){return new java.util.HashMap<>();}
public static int getLoadedClassCount(){return 5000;}
public static int getBinderDeathObjectCount(){return 0;}
public static void startMethodTracing(){}
public static void startMethodTracing(String s){}
public static void stopMethodTracing(){}
public static void dumpHprofData(String s)throws java.io.IOException{throw new java.io.IOException("not available");}
}
