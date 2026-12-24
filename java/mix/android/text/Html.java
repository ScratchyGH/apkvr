package android.text;
public class Html{
private static Spanned plain(String s){
if(s==null)s="";
s=s.replaceAll("(?i)<br\\s*/?>|</p>|</div>|</h\\d>","\n").replaceAll("(?s)<[^>]*>","").replace("&nbsp;","\u00a0").replace("&lt;","<").replace("&gt;",">").replace("&quot;","\"").replace("&#39;","'").replace("&amp;","&");
return new SpannableString(s);
}
public static Spanned fromHtml(String s){return plain(s);}
public static Spanned fromHtml(String s,int f){return plain(s);}
public static Spanned fromHtml(String s,ImageGetter g,TagHandler h){return plain(s);}
public static Spanned fromHtml(String s,int f,ImageGetter g,TagHandler h){return plain(s);}
public interface ImageGetter{}
public interface TagHandler{}
}
