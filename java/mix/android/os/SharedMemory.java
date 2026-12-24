package android.os;
import java.nio.ByteBuffer;
public final class SharedMemory{
private ByteBuffer all;
public static SharedMemory create(String n,int size)throws android.system.ErrnoException{
if(size<=0)throw new IllegalArgumentException("Size must be greater than zero");
SharedMemory m=new SharedMemory();
m.all=ByteBuffer.allocateDirect(size);
return m;
}
public boolean setProtect(int p){return true;}
public int getSize(){return all==null?0:all.capacity();}
public ByteBuffer mapReadWrite()throws android.system.ErrnoException{return map(3,0,getSize());}
public ByteBuffer mapReadOnly()throws android.system.ErrnoException{return map(1,0,getSize()).asReadOnlyBuffer();}
public ByteBuffer map(int p,int from,int n)throws android.system.ErrnoException{
if(all==null)throw new IllegalStateException("Closed");
ByteBuffer b=all.duplicate();
b.position(from).limit(from+n);
return b.slice();
}
public void close(){all=null;}
}
