package android.graphics;
import java.io.*;
public class BitmapFactory{
private static Bitmap decode(byte[] d,int at,int n,Options o){
try{
if(o!=null&&o.inJustDecodeBounds){
int[] s=refract.app.Pictures.size(d,at,n);
o.outWidth=s==null?-1:s[0];
o.outHeight=s==null?-1:s[1];
o.outMimeType=s==null?null:s[2]==0?"image/png":"image/jpeg";
return null;
}
int[] s=new int[2];
int[] p=refract.app.Pictures.read(d,at,n,s);
if(p==null)return null;
Bitmap b=Bitmap.createBitmap(p,s[0],s[1],Bitmap.Config.ARGB_8888);
if(o!=null){
o.outWidth=s[0];
o.outHeight=s[1];
if(o.inSampleSize>1)b=Bitmap.createScaledBitmap(b,Math.max(1,s[0]/o.inSampleSize),Math.max(1,s[1]/o.inSampleSize),true);
if(o.inPreferredConfig!=null&&o.inPreferredConfig!=Bitmap.Config.HARDWARE&&o.inPreferredConfig!=b.getConfig())b=b.copy(o.inPreferredConfig,o.inMutable);
b.fixed=!o.inMutable;
}
return b;
}catch(RuntimeException|IOException e){return null;}
}
public static Bitmap decodeByteArray(byte[] d,int at,int n,Options o){return decode(d,at,n,o);}
public static Bitmap decodeByteArray(byte[] d,int at,int n){return decode(d,at,n,null);}
public static Bitmap decodeStream(InputStream i,Rect r,Options o){
if(i==null)return null;
try{
if(i.markSupported())i.mark(1<<26);
byte[] d=i.readAllBytes();
if(o!=null&&o.inJustDecodeBounds&&i.markSupported())i.reset();
return decode(d,0,d.length,o);
}catch(IOException e){return null;}
}
public static Bitmap decodeStream(InputStream i){return decodeStream(i,null,null);}
public static Bitmap decodeFile(String p,Options o){try(InputStream i=new FileInputStream(refract.Runtime.hostFile(p))){return decodeStream(i,null,o);}catch(IOException e){return null;}}
public static Bitmap decodeFile(String p){return decodeFile(p,null);}
public static Bitmap decodeFileDescriptor(FileDescriptor f,Rect r,Options o){return decodeStream(new FileInputStream(f),r,o);}
public static Bitmap decodeFileDescriptor(FileDescriptor f){return decodeFileDescriptor(f,null,null);}
public static Bitmap decodeResourceStream(android.content.res.Resources q,android.util.TypedValue v,InputStream i,Rect r,Options o){return decodeStream(i,r,o);}
public static Bitmap decodeResource(android.content.res.Resources q,int id,Options o){try(InputStream i=q.openRawResource(id)){return decodeStream(i,null,o);}catch(Exception e){return null;}}
public static Bitmap decodeResource(android.content.res.Resources q,int id){return decodeResource(q,id,null);}
public static class Options{
public boolean inJustDecodeBounds,inMutable;
public int inSampleSize,outWidth,outHeight;
public Bitmap.Config inPreferredConfig;
public String outMimeType;
}
}
