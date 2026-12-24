package refract.app;
import android.content.*;
import android.os.*;
import java.lang.reflect.*;
import java.util.*;
public final class Kit{
private static final sun.misc.Unsafe unsafe=find();
private static sun.misc.Unsafe find(){try{Field f=sun.misc.Unsafe.class.getDeclaredField("theUnsafe");f.setAccessible(true);return (sun.misc.Unsafe)f.get(null);}catch(Throwable e){return null;}}
private static final ThreadLocal<Integer> depth=ThreadLocal.withInitial(()->0);
public static Object make(Class<?> c){
int d=depth.get();
if(d>4)return null;
depth.set(d+1);
try{
Constructor<?> k=c.getDeclaredConstructor();
k.setAccessible(true);
return k.newInstance();
}catch(Throwable e){
try{return unsafe.allocateInstance(c);}catch(Throwable q){return null;}
}finally{depth.set(d);}
}
private static final Map<String,Object> alone=new HashMap<>();
public static synchronized Object single(Class<?> c){return alone.computeIfAbsent(c.getName(),k->make(c));}
private record Listener(BroadcastReceiver r,IntentFilter f,Handler h){}
private static final List<Listener> listeners=new ArrayList<>();
public static Intent listen(Context c,BroadcastReceiver r,IntentFilter f,Handler h){
if(r!=null&&f!=null)synchronized(listeners){listeners.add(new Listener(r,f,h));}
if(f==null)return null;
if(f.hasAction(Intent.ACTION_BATTERY_CHANGED)){
Intent i=new Intent(Intent.ACTION_BATTERY_CHANGED);
i.putExtra("level",100);i.putExtra("scale",100);i.putExtra("status",5);i.putExtra("health",2);i.putExtra("plugged",1);i.putExtra("present",true);i.putExtra("temperature",280);i.putExtra("voltage",4200);i.putExtra("technology","Li-ion");
if(r!=null)deliver(c,r,i,h);
return i;
}
if(f.hasAction("android.intent.action.HEADSET_PLUG")){
Intent i=new Intent("android.intent.action.HEADSET_PLUG");
i.putExtra("state",0);i.putExtra("microphone",0);i.putExtra("name","");
if(r!=null)deliver(c,r,i,h);
return i;
}
return null;
}
private static void deliver(Context c,BroadcastReceiver r,Intent i,Handler h){(h!=null?h:new Handler(Looper.getMainLooper())).post(()->r.onReceive(c,i));}
public static void drop(BroadcastReceiver r){synchronized(listeners){listeners.removeIf(l->l.r==r);}}
public static void send(Context c,Intent i){
if(i==null||i.getAction()==null)return;
List<Listener> now;
synchronized(listeners){now=new ArrayList<>(listeners);}
for(Listener l:now)if(l.f.hasAction(i.getAction()))deliver(c,l.r,i,l.h);
}
private static final Map<String,String> names=new HashMap<>();
static{
String[] s={"vibrator_manager","android.os.VibratorManager","alarm","android.app.AlarmManager","usb","android.hardware.usb.UsbManager","bluetooth","android.bluetooth.BluetoothManager","user","android.os.UserManager","jobscheduler","android.app.job.JobScheduler","download","android.app.DownloadManager","midi","android.media.midi.MidiManager","appops","android.app.AppOpsManager","account","android.accounts.AccountManager","search","android.app.SearchManager","device_policy","android.app.admin.DevicePolicyManager","textclassification","android.view.textclassifier.TextClassificationManager","servicediscovery","android.net.nsd.NsdManager","media_router","android.media.MediaRouter","media_session","android.media.session.MediaSessionManager","captioning","android.view.accessibility.CaptioningManager","accessibility","android.view.accessibility.AccessibilityManager","shortcut","android.content.pm.ShortcutManager","companiondevice","android.companion.CompanionDeviceManager","crossprofileapps","android.content.pm.CrossProfileApps","fingerprint","android.hardware.fingerprint.FingerprintManager","storagestats","android.app.usage.StorageStatsManager","usagestats","android.app.usage.UsageStatsManager","launcherapps","android.content.pm.LauncherApps","dropbox","android.os.DropBoxManager","consumer_ir","android.hardware.ConsumerIrManager","hardware_properties","android.os.HardwarePropertiesManager","game","android.app.GameManager","locale","android.app.LocaleManager","netstats","android.app.usage.NetworkStatsManager","wifip2p","android.net.wifi.p2p.WifiP2pManager","restrictions","android.content.RestrictionsManager","telephony_subscription_service","android.telephony.SubscriptionManager","carrier_config","android.telephony.CarrierConfigManager","systemhealth","android.os.health.SystemHealthManager","wallpaper","android.app.WallpaperManager","print","android.print.PrintManager","appwidget","android.appwidget.AppWidgetManager","tv_input","android.media.tv.TvInputManager","euicc","android.telephony.euicc.EuiccManager","role","android.app.role.RoleManager","connectivity_diagnostics","android.net.ConnectivityDiagnosticsManager","media_metrics","android.media.metrics.MediaMetricsManager","wifiaware","android.net.wifi.aware.WifiAwareManager","wifirtt","android.net.wifi.rtt.WifiRttManager"};
for(int i=0;i<s.length;i+=2)names.put(s[i],s[i+1]);
}
public static Object service(String n){
String c=names.get(n);
if(c==null)return null;
try{return make(Class.forName(c));}catch(Throwable e){return null;}
}
public static Object vibrator(){return new android.os.Vibrator(){};}
public static String serviceName(String c){for(var e:names.entrySet())if(e.getValue().equals(c))return e.getKey();return null;}
}
