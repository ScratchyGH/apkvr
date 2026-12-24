package android.util;
import org.xmlpull.v1.*;
public class Xml{
public static XmlPullParser newPullParser(){
var p=new com.android.org.kxml2.io.KXmlParser();
try{p.setFeature(XmlPullParser.FEATURE_PROCESS_NAMESPACES,true);}catch(XmlPullParserException e){}
return p;
}
public static XmlSerializer newSerializer(){return new com.android.org.kxml2.io.KXmlSerializer();}
}
