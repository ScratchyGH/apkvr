package android.system;
public final class ErrnoException extends Exception{
public final int errno;
public ErrnoException(String f,int e){super(f+" failed: "+(e==2?"ENOENT (No such file or directory)":e==17?"EEXIST (File exists)":"errno "+e));errno=e;}
public ErrnoException(String f,int e,Throwable t){this(f,e);initCause(t);}
}
