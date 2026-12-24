package android.system;
import java.io.File;
public final class Os{
public static StructUtsname uname(){return new StructUtsname("Linux","localhost","5.10.198-android","#1 SMP PREEMPT","aarch64");}
private static StructStat look(String p,String f)throws ErrnoException{
File h=new File(refract.Runtime.hostFile(p));
if(!h.exists())throw new ErrnoException(f,2);
long t=h.lastModified()/1000,n=h.length();
return new StructStat(1,Math.abs(h.getPath().hashCode()),h.isDirectory()?040771:0100660,1,10100,10100,0,n,t,t,t,4096,(n+511)/512);
}
public static StructStat stat(String p)throws ErrnoException{return look(p,"stat");}
public static StructStat lstat(String p)throws ErrnoException{return look(p,"lstat");}
public static boolean access(String p,int m)throws ErrnoException{look(p,"access");return true;}
public static void mkdir(String p,int m)throws ErrnoException{if(!new File(refract.Runtime.hostFile(p)).mkdir())throw new ErrnoException("mkdir",17);}
public static void remove(String p)throws ErrnoException{if(!new File(refract.Runtime.hostFile(p)).delete())throw new ErrnoException("remove",2);}
public static void rename(String a,String b)throws ErrnoException{if(!new File(refract.Runtime.hostFile(a)).renameTo(new File(refract.Runtime.hostFile(b))))throw new ErrnoException("rename",2);}
}
