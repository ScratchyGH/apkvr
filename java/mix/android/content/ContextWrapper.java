package android.content;
import android.database.*;
import android.database.sqlite.*;
import android.os.*;
import java.io.File;
public class ContextWrapper extends Context{
private SQLiteDatabase data(String n,SQLiteDatabase.CursorFactory f,DatabaseErrorHandler h){
String p=n.startsWith("/")?n:getDatabasePath(n).getPath().replace('\\','/');
new File(refract.Runtime.hostFile(p.substring(0,p.lastIndexOf('/')))).mkdirs();
return SQLiteDatabase.openOrCreateDatabase(p,f,h);
}
public SQLiteDatabase openOrCreateDatabase(String n,int m,SQLiteDatabase.CursorFactory f){return data(n,f,null);}
public SQLiteDatabase openOrCreateDatabase(String n,int m,SQLiteDatabase.CursorFactory f,DatabaseErrorHandler h){return data(n,f,h);}
public boolean deleteDatabase(String n){
String p=refract.Runtime.hostFile(getDatabasePath(n).getPath());
boolean gone=new File(p).delete();
for(String s:new String[]{"-journal","-shm","-wal"})gone|=new File(p+s).delete();
return gone;
}
public String[] databaseList(){String[] l=new File(refract.Runtime.hostFile(getDatabasePath("x").getParent())).list();return l==null?new String[0]:l;}
public Intent registerReceiver(BroadcastReceiver r,IntentFilter f){return refract.app.Kit.listen(this,r,f,null);}
public Intent registerReceiver(BroadcastReceiver r,IntentFilter f,int g){return refract.app.Kit.listen(this,r,f,null);}
public Intent registerReceiver(BroadcastReceiver r,IntentFilter f,String p,Handler h){return refract.app.Kit.listen(this,r,f,h);}
public Intent registerReceiver(BroadcastReceiver r,IntentFilter f,String p,Handler h,int g){return refract.app.Kit.listen(this,r,f,h);}
public void unregisterReceiver(BroadcastReceiver r){refract.app.Kit.drop(r);}
public void sendBroadcast(Intent i){refract.app.Kit.send(this,i);}
public void sendBroadcast(Intent i,String p){refract.app.Kit.send(this,i);}
public void sendBroadcast(Intent i,String p,Bundle o){refract.app.Kit.send(this,i);}
public void sendOrderedBroadcast(Intent i,String p){refract.app.Kit.send(this,i);}
}
