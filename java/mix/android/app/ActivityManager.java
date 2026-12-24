package android.app;
import java.util.*;
public class ActivityManager{
public List<ApplicationExitInfo> getHistoricalProcessExitReasons(String p,int i,int n){return new ArrayList<>();}
public List<RunningTaskInfo> getRunningTasks(int n){return new ArrayList<>();}
public List<RunningServiceInfo> getRunningServices(int n){return new ArrayList<>();}
public List<RecentTaskInfo> getRecentTasks(int n,int f){return new ArrayList<>();}
public List<ProcessErrorStateInfo> getProcessesInErrorState(){return null;}
public List<AppTask> getAppTasks(){return new ArrayList<>();}
public static class RunningTaskInfo{}
public static class RunningServiceInfo{}
public static class RecentTaskInfo{}
public static class ProcessErrorStateInfo{}
public static class AppTask{}
}
