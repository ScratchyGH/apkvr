package android.os;
import java.util.*;
public final class Parcel{
private ArrayList<Object> cells;
private int at;
private ArrayList<Object> cells(){if(cells==null)cells=new ArrayList<>();return cells;}
private void put(Object o){var c=cells();if(at<c.size())c.set(at,o);else c.add(o);at++;}
private Object next(){var c=cells();return at<c.size()?c.get(at++):null;}
public static Parcel obtain(){return new Parcel();}
public static Parcel obtain(IBinder b){return new Parcel();}
public void recycle(){cells=null;at=0;}
public int dataSize(){return cells().size()*4;}
public int dataAvail(){return Math.max(0,cells().size()-at)*4;}
public int dataPosition(){return at*4;}
public int dataCapacity(){return dataSize();}
public void setDataSize(int n){var c=cells();while(c.size()>n/4)c.remove(c.size()-1);at=Math.min(at,c.size());}
public void setDataPosition(int n){at=Math.min(n/4,cells().size());}
public byte[] marshall(){
try{
var b=new java.io.ByteArrayOutputStream();
var o=new java.io.ObjectOutputStream(b);
for(Object x:cells())o.writeObject(x instanceof java.io.Serializable?x:null);
o.close();
return b.toByteArray();
}catch(java.io.IOException e){return new byte[0];}
}
public void unmarshall(byte[] d,int from,int n){
try(var i=new java.io.ObjectInputStream(new java.io.ByteArrayInputStream(d,from,n))){for(;;)put(i.readObject());}catch(Exception e){}
}
public void appendFrom(Parcel p,int from,int n){for(int i=from/4;i<Math.min((from+n+3)/4,p.cells().size());i++)put(p.cells().get(i));}
public boolean hasFileDescriptors(){return false;}
public void writeInterfaceToken(String s){put(s);}
public void enforceInterface(String s){next();}
public void writeByteArray(byte[] b){put(b==null?null:b.clone());}
public void writeByteArray(byte[] b,int o,int n){put(b==null?null:Arrays.copyOfRange(b,o,o+n));}
public void writeBlob(byte[] b){writeByteArray(b);}
public void writeBlob(byte[] b,int o,int n){writeByteArray(b,o,n);}
public byte[] readBlob(){return createByteArray();}
public void writeInt(int v){put(v);}
public void writeLong(long v){put(v);}
public void writeFloat(float v){put(v);}
public void writeDouble(double v){put(v);}
public void writeString(String v){put(v);}
public void writeBoolean(boolean v){put(v?1:0);}
public void writeByte(byte v){put((int)v);}
public void writeStrongBinder(IBinder v){put(v);}
public void writeStrongInterface(IInterface v){put(v==null?null:v.asBinder());}
public void writeFileDescriptor(java.io.FileDescriptor v){put(v);}
public void writeMap(Map v){put(v==null?null:new HashMap<Object,Object>(v));}
public void writeBundle(Bundle v){put(v==null?null:new Bundle(v));}
public void writePersistableBundle(PersistableBundle v){put(v);}
public void writeSize(android.util.Size v){put(v);}
public void writeSizeF(android.util.SizeF v){put(v);}
public void writeList(List v){put(v==null?null:new ArrayList<Object>(v));}
public void writeArray(Object[] v){put(v==null?null:v.clone());}
public <T> void writeSparseArray(android.util.SparseArray<T> v){put(v);}
public void writeSparseBooleanArray(android.util.SparseBooleanArray v){put(v);}
public void writeBooleanArray(boolean[] v){put(v==null?null:v.clone());}
public void writeCharArray(char[] v){put(v==null?null:v.clone());}
public void writeIntArray(int[] v){put(v==null?null:v.clone());}
public void writeLongArray(long[] v){put(v==null?null:v.clone());}
public void writeFloatArray(float[] v){put(v==null?null:v.clone());}
public void writeDoubleArray(double[] v){put(v==null?null:v.clone());}
public void writeStringArray(String[] v){put(v==null?null:v.clone());}
public void writeBinderArray(IBinder[] v){put(v==null?null:v.clone());}
public boolean[] createBooleanArray(){return next() instanceof boolean[] a?a.clone():null;}
public char[] createCharArray(){return next() instanceof char[] a?a.clone():null;}
public int[] createIntArray(){return next() instanceof int[] a?a.clone():null;}
public long[] createLongArray(){return next() instanceof long[] a?a.clone():null;}
public float[] createFloatArray(){return next() instanceof float[] a?a.clone():null;}
public double[] createDoubleArray(){return next() instanceof double[] a?a.clone():null;}
public String[] createStringArray(){return next() instanceof String[] a?a.clone():null;}
public IBinder[] createBinderArray(){return next() instanceof IBinder[] a?a.clone():null;}
public byte[] createByteArray(){return next() instanceof byte[] a?a.clone():null;}
private void into(Object to){Object o=next();if(o!=null&&o.getClass()==to.getClass())System.arraycopy(o,0,to,0,Math.min(java.lang.reflect.Array.getLength(o),java.lang.reflect.Array.getLength(to)));}
public void readBooleanArray(boolean[] v){into(v);}
public void readCharArray(char[] v){into(v);}
public void readIntArray(int[] v){into(v);}
public void readLongArray(long[] v){into(v);}
public void readFloatArray(float[] v){into(v);}
public void readDoubleArray(double[] v){into(v);}
public void readStringArray(String[] v){into(v);}
public void readByteArray(byte[] v){into(v);}
private void each(Collection<? extends Parcelable> v,int flags){
if(v==null){put(-1);return;}
put(v.size());
for(Parcelable p:v)writeTypedObject(p,flags);
}
public <T extends Parcelable> void writeTypedList(List<T> v){each(v,0);}
public <T extends Parcelable> void writeTypedList(List<T> v,int flags){each(v,flags);}
public <T extends Parcelable> void writeTypedArray(T[] v,int flags){each(v==null?null:Arrays.asList(v),flags);}
public <T extends Parcelable> void writeTypedObject(T v,int flags){put(v==null?0:1);if(v!=null)v.writeToParcel(this,flags);}
public <T> T readTypedObject(Parcelable.Creator<T> c){return readInt()!=0?c.createFromParcel(this):null;}
public <T> ArrayList<T> createTypedArrayList(Parcelable.Creator<T> c){
int n=readInt();
if(n<0)return null;
ArrayList<T> l=new ArrayList<>();
while(n-->0)l.add(readTypedObject(c));
return l;
}
public <T> void readTypedList(List<T> l,Parcelable.Creator<T> c){l.clear();var n=createTypedArrayList(c);if(n!=null)l.addAll(n);}
public <T> T[] createTypedArray(Parcelable.Creator<T> c){var l=createTypedArrayList(c);return l==null?null:l.toArray(c.newArray(l.size()));}
public <T> void readTypedArray(T[] v,Parcelable.Creator<T> c){T[] n=createTypedArray(c);if(n!=null)System.arraycopy(n,0,v,0,Math.min(v.length,n.length));}
public void writeStringList(List<String> v){put(v==null?null:new ArrayList<>(v));}
public ArrayList<String> createStringArrayList(){return next() instanceof List l?new ArrayList<String>(l):null;}
public void readStringList(List<String> v){v.clear();if(next() instanceof List l)v.addAll(l);}
public <T extends Parcelable> void writeParcelableList(List<T> v,int flags){put(v==null?null:new ArrayList<>(v));}
public <T extends Parcelable> List<T> readParcelableList(List<T> v,ClassLoader c){v.clear();if(next() instanceof List l)v.addAll(l);return v;}
public void writeValue(Object v){put(v instanceof Bundle b?new Bundle(b):v);}
public Object readValue(ClassLoader c){return next();}
public void writeParcelable(Parcelable v,int flags){put(v);}
public <T extends Parcelable> T readParcelable(ClassLoader c){return (T)(next() instanceof Parcelable p?p:null);}
public <T> T readParcelable(ClassLoader c,Class<T> k){Object o=next();return k.isInstance(o)?k.cast(o):null;}
public <T extends Parcelable> void writeParcelableArray(T[] v,int flags){put(v==null?null:v.clone());}
public Parcelable[] readParcelableArray(ClassLoader c){return next() instanceof Parcelable[] a?a.clone():null;}
public void writeSerializable(java.io.Serializable v){put(v);}
public java.io.Serializable readSerializable(){return next() instanceof java.io.Serializable s?s:null;}
public <T> T readSerializable(ClassLoader c,Class<T> k){Object o=next();return k.isInstance(o)?k.cast(o):null;}
public void writeException(Exception e){put(e);}
public void writeNoException(){put(null);}
public void readException(){if(next() instanceof RuntimeException e)throw e;}
public int readInt(){return next() instanceof Number n?n.intValue():0;}
public long readLong(){return next() instanceof Number n?n.longValue():0;}
public float readFloat(){return next() instanceof Number n?n.floatValue():0;}
public double readDouble(){return next() instanceof Number n?n.doubleValue():0;}
public String readString(){return next() instanceof String s?s:null;}
public boolean readBoolean(){return readInt()!=0;}
public byte readByte(){return (byte)readInt();}
public IBinder readStrongBinder(){return next() instanceof IBinder b?b:null;}
public ParcelFileDescriptor readFileDescriptor(){return next() instanceof ParcelFileDescriptor p?p:null;}
public void readMap(Map m,ClassLoader c){if(next() instanceof Map o)m.putAll(o);}
public void readList(List l,ClassLoader c){if(next() instanceof List o)l.addAll(o);}
public HashMap readHashMap(ClassLoader c){return next() instanceof Map m?new HashMap(m):null;}
public Bundle readBundle(){return next() instanceof Bundle b?b:null;}
public Bundle readBundle(ClassLoader c){return readBundle();}
public PersistableBundle readPersistableBundle(){return next() instanceof PersistableBundle b?b:null;}
public PersistableBundle readPersistableBundle(ClassLoader c){return readPersistableBundle();}
public android.util.Size readSize(){return next() instanceof android.util.Size s?s:null;}
public android.util.SizeF readSizeF(){return next() instanceof android.util.SizeF s?s:null;}
public ArrayList readArrayList(ClassLoader c){return next() instanceof List l?new ArrayList(l):null;}
public Object[] readArray(ClassLoader c){return next() instanceof Object[] a?a.clone():null;}
public <T> android.util.SparseArray<T> readSparseArray(ClassLoader c){return next() instanceof android.util.SparseArray a?a:null;}
public android.util.SparseBooleanArray readSparseBooleanArray(){return next() instanceof android.util.SparseBooleanArray a?a:null;}
}
