package android.os;
import java.io.*;
public class ParcelFileDescriptor{
private RandomAccessFile file;
private Closeable end;
private FileDescriptor own;
private long size=-1;
public static ParcelFileDescriptor open(File f,int mode)throws FileNotFoundException{
String host=refract.Runtime.hostFile(f.getPath());
File h=new File(host);
if((mode&0x08000000)==0&&!h.exists())throw new FileNotFoundException(f.getPath()+": open failed: ENOENT (No such file or directory)");
ParcelFileDescriptor p=new ParcelFileDescriptor();
p.file=new RandomAccessFile(h,(mode&0x30000000)==0x10000000?"r":"rw");
try{
if((mode&0x04000000)!=0)p.file.setLength(0);
if((mode&0x02000000)!=0)p.file.seek(p.file.length());
p.own=p.file.getFD();
}catch(IOException e){throw new FileNotFoundException(e.getMessage());}
p.end=p.file;
return p;
}
public static ParcelFileDescriptor[] createPipe()throws IOException{throw new IOException("Too many open files");}
public static ParcelFileDescriptor dup(FileDescriptor d)throws IOException{ParcelFileDescriptor p=new ParcelFileDescriptor();p.own=d;return p;}
public ParcelFileDescriptor dup()throws IOException{ParcelFileDescriptor p=new ParcelFileDescriptor();p.own=own;p.file=file;return p;}
public FileDescriptor getFileDescriptor(){return own;}
public long getStatSize(){try{return file==null?-1:file.length();}catch(IOException e){return -1;}}
public void close()throws IOException{if(end!=null)end.close();end=null;}
public static int parseMode(String m){
return switch(m){
case "r"->0x10000000;
case "w","wt"->0x20000000|0x08000000|0x04000000;
case "wa"->0x20000000|0x08000000|0x02000000;
case "rw"->0x30000000|0x08000000;
case "rwt"->0x30000000|0x08000000|0x04000000;
default->throw new IllegalArgumentException("Bad mode '"+m+"'");
};
}
public static class AutoCloseInputStream extends FileInputStream{
private final ParcelFileDescriptor p;
public AutoCloseInputStream(ParcelFileDescriptor d){super(d.getFileDescriptor());p=d;}
public void close()throws IOException{try{p.close();}finally{super.close();}}
}
public static class AutoCloseOutputStream extends FileOutputStream{
private final ParcelFileDescriptor p;
public AutoCloseOutputStream(ParcelFileDescriptor d){super(d.getFileDescriptor());p=d;}
public void close()throws IOException{try{p.close();}finally{super.close();}}
}
}
