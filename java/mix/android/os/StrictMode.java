package android.os;
public final class StrictMode{
public static final int NETWORK_POLICY_ACCEPT=0,NETWORK_POLICY_LOG=1,NETWORK_POLICY_REJECT=2;
public static ThreadPolicy getThreadPolicy(){return ThreadPolicy.LAX;}
public static void setThreadPolicy(ThreadPolicy p){}
public static VmPolicy getVmPolicy(){return VmPolicy.LAX;}
public static void setVmPolicy(VmPolicy p){}
public static ThreadPolicy allowThreadDiskReads(){return ThreadPolicy.LAX;}
public static ThreadPolicy allowThreadDiskWrites(){return ThreadPolicy.LAX;}
public static void enableDefaults(){}
public static final class ThreadPolicy{
public static final ThreadPolicy LAX=new ThreadPolicy();
public static final class Builder{
public Builder(){}
public Builder(ThreadPolicy p){}
public Builder detectAll(){return this;}
public Builder permitAll(){return this;}
public Builder detectNetwork(){return this;}
public Builder permitNetwork(){return this;}
public Builder detectDiskReads(){return this;}
public Builder permitDiskReads(){return this;}
public Builder detectDiskWrites(){return this;}
public Builder permitDiskWrites(){return this;}
public Builder detectCustomSlowCalls(){return this;}
public Builder permitCustomSlowCalls(){return this;}
public Builder detectResourceMismatches(){return this;}
public Builder permitResourceMismatches(){return this;}
public Builder detectUnbufferedIo(){return this;}
public Builder permitUnbufferedIo(){return this;}
public Builder detectExplicitGc(){return this;}
public Builder permitExplicitGc(){return this;}
public Builder penaltyLog(){return this;}
public Builder penaltyDeath(){return this;}
public Builder penaltyDialog(){return this;}
public Builder penaltyFlashScreen(){return this;}
public Builder penaltyDropBox(){return this;}
public Builder penaltyDeathOnNetwork(){return this;}
public Builder penaltyListener(java.util.concurrent.Executor e,OnThreadViolationListener l){return this;}
public ThreadPolicy build(){return LAX;}
}
}
public static final class VmPolicy{
public static final VmPolicy LAX=new VmPolicy();
public static final class Builder{
public Builder(){}
public Builder(VmPolicy p){}
public Builder detectAll(){return this;}
public Builder setClassInstanceLimit(Class c,int n){return this;}
public Builder detectActivityLeaks(){return this;}
public Builder detectLeakedSqlLiteObjects(){return this;}
public Builder detectLeakedClosableObjects(){return this;}
public Builder detectLeakedRegistrationObjects(){return this;}
public Builder detectFileUriExposure(){return this;}
public Builder detectCleartextNetwork(){return this;}
public Builder detectContentUriWithoutPermission(){return this;}
public Builder detectUntaggedSockets(){return this;}
public Builder detectNonSdkApiUsage(){return this;}
public Builder permitNonSdkApiUsage(){return this;}
public Builder detectCredentialProtectedWhileLocked(){return this;}
public Builder detectImplicitDirectBoot(){return this;}
public Builder detectIncorrectContextUse(){return this;}
public Builder detectUnsafeIntentLaunch(){return this;}
public Builder permitUnsafeIntentLaunch(){return this;}
public Builder penaltyLog(){return this;}
public Builder penaltyDeath(){return this;}
public Builder penaltyDropBox(){return this;}
public Builder penaltyDeathOnCleartextNetwork(){return this;}
public Builder penaltyDeathOnFileUriExposure(){return this;}
public Builder penaltyListener(java.util.concurrent.Executor e,OnVmViolationListener l){return this;}
public VmPolicy build(){return LAX;}
}
}
public interface OnThreadViolationListener{void onThreadViolation(android.os.strictmode.Violation v);}
public interface OnVmViolationListener{void onVmViolation(android.os.strictmode.Violation v);}
}
