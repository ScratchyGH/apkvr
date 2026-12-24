package android.text.format;
public final class Formatter{
private static String size(long n,boolean brief){
String[] u={"B","kB","MB","GB","TB","PB"};
double v=Math.abs((double)n);
int i=0;
while(v>900&&i<5){v/=1000;i++;}
return (n<0?"-":"")+(i==0?String.valueOf((long)v):String.format(java.util.Locale.US,v>=100||brief&&v>=10?"%.0f":v>=10?"%.1f":"%.2f",v))+" "+u[i];
}
public static String formatFileSize(android.content.Context c,long n){return size(n,false);}
public static String formatShortFileSize(android.content.Context c,long n){return size(n,true);}
}
