import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.stream.*;
import java.util.zip.*;
import org.objectweb.asm.*;
import org.objectweb.asm.tree.*;
public class Fill{
static final Set<String> lists=Set.of("java/util/List","java/util/ArrayList","java/util/Collection","java/lang/Iterable","java/util/Set","java/util/Map","java/util/HashMap","java/util/HashSet");
static final String[] skip={"android/bluetooth/","android/nfc/","android/hardware/camera2/","android/hardware/Camera","android/hardware/HardwareBuffer","android/media/Image","android/media/MediaCodec","android/media/MediaDrm","android/media/MediaPlayer","android/webkit/WebView","java/","javax/","org/"};
static final String[] hush={"android/os/Debug","android/graphics/","android/hardware/Camera","android/util/EventLog","android/media/SoundPool","android/media/ToneGenerator","android/media/MediaRecorder","android/media/audiofx/","android/util/PathParser","android/text/Hyphenator"};
static Map<String,ClassNode> all=new HashMap<>();
static int empty,chain,made,quiet,mixed;
static Map<String,byte[]> read(Path p)throws IOException{
Map<String,byte[]> m=new LinkedHashMap<>();
try(ZipFile z=new ZipFile(p.toFile())){for(var e:Collections.list(z.entries()))if(!e.isDirectory())m.put(e.getName(),z.getInputStream(e).readAllBytes());}
return m;
}
static ClassNode node(byte[] b){ClassNode n=new ClassNode();ClassReader r=new ClassReader(b);r.accept(n,(r.readUnsignedShort(6)<50)?ClassReader.SKIP_FRAMES:0);return n;}
static boolean bare(MethodNode m){
int k=0;
for(var i:m.instructions){
int o=i.getOpcode();
if(o<0)continue;
k++;
if(k==1&&o!=Opcodes.ACONST_NULL||k==2&&o!=Opcodes.ARETURN||k>2)return false;
}
return k==2;
}
static void body(MethodNode m,java.util.function.Consumer<InsnList> f){
InsnList l=new InsnList();
f.accept(l);
m.instructions=l;
m.tryCatchBlocks=new ArrayList<>();
m.localVariables=null;
m.maxStack=4;
m.maxLocals=Type.getArgumentsAndReturnSizes(m.desc)>>2;
}
static void make(MethodNode m,String t,boolean once){
body(m,l->{
l.add(new LdcInsnNode(Type.getObjectType(t)));
l.add(new MethodInsnNode(Opcodes.INVOKESTATIC,"refract/app/Kit",once?"single":"make","(Ljava/lang/Class;)Ljava/lang/Object;",false));
l.add(new TypeInsnNode(Opcodes.CHECKCAST,t));
l.add(new InsnNode(Opcodes.ARETURN));
});
}
static boolean starts(String s,String... p){for(String x:p)if(s.startsWith(x))return true;return false;}
static final Set<String> whole=Set.of("android/os/VibratorManager","android/app/job/JobScheduler","android/view/WindowMetrics");
static void hushed(MethodNode m){
m.access&=~Opcodes.ACC_NATIVE;
Type r=Type.getReturnType(m.desc);
body(m,l->{
switch(r.getSort()){
case Type.VOID->l.add(new InsnNode(Opcodes.RETURN));
case Type.LONG->{l.add(new InsnNode(Opcodes.LCONST_0));l.add(new InsnNode(Opcodes.LRETURN));}
case Type.FLOAT->{l.add(new InsnNode(Opcodes.FCONST_0));l.add(new InsnNode(Opcodes.FRETURN));}
case Type.DOUBLE->{l.add(new InsnNode(Opcodes.DCONST_0));l.add(new InsnNode(Opcodes.DRETURN));}
case Type.ARRAY,Type.OBJECT->{l.add(new InsnNode(Opcodes.ACONST_NULL));l.add(new InsnNode(Opcodes.ARETURN));}
default->{l.add(new InsnNode(Opcodes.ICONST_0));l.add(new InsnNode(Opcodes.IRETURN));}
}
});
}
static void flesh(ClassNode c){
c.access&=~Opcodes.ACC_ABSTRACT;
for(MethodNode m:c.methods)if((m.access&Opcodes.ACC_ABSTRACT)!=0){m.access=m.access&~Opcodes.ACC_ABSTRACT|Opcodes.ACC_NATIVE;hushed(m);}
}
static void fill(ClassNode c){
if(whole.contains(c.name))flesh(c);
boolean builder=c.name.endsWith("Builder");
for(MethodNode m:c.methods){
if((m.access&Opcodes.ACC_NATIVE)!=0&&starts(c.name,hush)){
hushed(m);
quiet++;
}
if(c.sourceFile==null||(m.access&(Opcodes.ACC_ABSTRACT|Opcodes.ACC_NATIVE))!=0)continue;
Type r=Type.getReturnType(m.desc);
if(r.getSort()<Type.ARRAY||!bare(m))continue;
boolean still=(m.access&Opcodes.ACC_STATIC)!=0;
String n=m.name,t=r.getInternalName();
if(r.getSort()==Type.ARRAY){
if(n.equals("values")||n.startsWith("$"))continue;
Type e=Type.getType(r.getDescriptor().substring(1));
body(m,l->{
l.add(new InsnNode(Opcodes.ICONST_0));
int s=e.getSort();
if(s>=Type.ARRAY)l.add(new TypeInsnNode(Opcodes.ANEWARRAY,e.getInternalName()));
else l.add(new IntInsnNode(Opcodes.NEWARRAY,s==Type.BOOLEAN?4:s==Type.CHAR?5:s==Type.FLOAT?6:s==Type.DOUBLE?7:s==Type.BYTE?8:s==Type.SHORT?9:s==Type.INT?10:11));
l.add(new InsnNode(Opcodes.ARETURN));
});
empty++;
}else if(lists.contains(t)){
String k=t.endsWith("Map")?"java/util/HashMap":t.endsWith("Set")?"java/util/HashSet":"java/util/ArrayList";
body(m,l->{
l.add(new TypeInsnNode(Opcodes.NEW,k));
l.add(new InsnNode(Opcodes.DUP));
l.add(new MethodInsnNode(Opcodes.INVOKESPECIAL,k,"<init>","()V",false));
l.add(new InsnNode(Opcodes.ARETURN));
});
empty++;
}else{
ClassNode k=all.get(t);
boolean solid=k!=null&&(k.access&(Opcodes.ACC_ABSTRACT|Opcodes.ACC_INTERFACE|Opcodes.ACC_ENUM))==0;
if(!still&&t.equals(c.name)&&!starts(n,"get","find","peek","next","copy","clone","create","read","last","first","parent")){
body(m,l->{l.add(new VarInsnNode(Opcodes.ALOAD,0));l.add(new InsnNode(Opcodes.ARETURN));});
chain++;
}else if(solid&&!starts(c.name,skip)&&!starts(t,skip)&&(builder&&!still&&!n.startsWith("get")||still&&t.equals(c.name)&&starts(n,"get","obtain","from","of","create","new","make","build","open","default")||!still&&starts(n,"new","create","build","obtain","open","edit","compute"))){
make(m,t,still&&(n.equals("getInstance")||n.equals("get")||n.equals("getDefault")));
made++;
}
}
}
}
static void mix(ClassNode c,ClassNode x){
mixed++;
c.access=(c.access&~Opcodes.ACC_FINAL)|(c.access&Opcodes.ACC_FINAL);
Map<String,MethodNode> have=new LinkedHashMap<>();
for(MethodNode m:c.methods)have.put(m.name+m.desc,m);
if((x.access&Opcodes.ACC_ENUM)!=0)return;
for(FieldNode f:x.fields){
c.fields.removeIf(g->g.name.equals(f.name)&&g.desc.equals(f.desc));
c.fields.add(f);
}
for(MethodNode m:x.methods){
if(m.name.equals("<clinit>")){
MethodNode old=have.get("<clinit>()V");
if(old!=null){
for(FieldNode f:c.fields)if((f.access&Opcodes.ACC_STATIC)!=0&&f.value==null)f.access&=~Opcodes.ACC_FINAL;
have.remove("<clinit>()V");
old.name="before";
old.access=Opcodes.ACC_STATIC|Opcodes.ACC_PRIVATE;
have.put("before()V",old);
m.instructions.insert(new MethodInsnNode(Opcodes.INVOKESTATIC,c.name,"before","()V",false));
}
}else if(m.name.equals("<init>")&&(m.access&Opcodes.ACC_SYNTHETIC)!=0&&have.containsKey(m.name+m.desc))continue;
have.put(m.name+m.desc,m);
}
c.methods=new ArrayList<>(have.values());
c.version=Math.max(c.version,x.version);
for(var i:x.innerClasses)if(c.innerClasses.stream().noneMatch(j->j.name.equals(i.name)))c.innerClasses.add(i);
if(x.nestMembers!=null)for(String n:x.nestMembers){if(c.nestMembers==null)c.nestMembers=new ArrayList<>();if(!c.nestMembers.contains(n))c.nestMembers.add(n);}
if(c.nestHostClass==null)c.nestHostClass=x.nestHostClass;
for(String i:x.interfaces)if(!c.interfaces.contains(i))c.interfaces.add(i);
if(x.superName!=null&&!x.superName.equals("java/lang/Object")&&c.superName.equals("java/lang/Object"))c.superName=x.superName;
}
public static void main(String[] a)throws Exception{
Map<String,byte[]> files=read(Path.of(a[0]));
Set<String> own;
try(var w=Files.walk(Path.of(a[2]))){own=w.filter(p->p.toString().endsWith(".java")).map(p->Path.of(a[2]).relativize(p).toString().replace('\\','/').replace(".java","")).collect(Collectors.toSet());}
for(var e:files.entrySet())if(e.getKey().endsWith(".class")){ClassNode n=node(e.getValue());all.put(n.name,n);}
for(ClassNode c:all.values()){String top=c.name.contains("$")?c.name.substring(0,c.name.indexOf('$')):c.name;if(!own.contains(top)&&!top.startsWith("refract/"))fill(c);}
Path m=Path.of(a[1]);
List<Path> l;
try(var w=Files.walk(m)){l=w.filter(p->p.toString().endsWith(".class")).toList();}
for(Path p:l){
ClassNode x=node(Files.readAllBytes(p));
ClassNode c=all.get(x.name);
if(c==null||x.name.startsWith("refract/")||x.name.startsWith("com/android/org/kxml2"))all.put(x.name,x);
else mix(c,x);
}
ClassNode host=null;
try(ZipOutputStream z=new ZipOutputStream(new BufferedOutputStream(Files.newOutputStream(Path.of(a[3]))))){
for(var e:files.entrySet())if(!e.getKey().endsWith(".class")){z.putNextEntry(new ZipEntry(e.getKey()));z.write(e.getValue());z.closeEntry();}
for(ClassNode c:new TreeMap<>(all).values()){
ClassWriter w=new ClassWriter(ClassWriter.COMPUTE_MAXS);
c.accept(w);
z.putNextEntry(new ZipEntry(c.name+".class"));
z.write(w.toByteArray());
z.closeEntry();
}
}
System.out.println("lists and arrays "+empty+", chained "+chain+", made "+made+", unlinked "+quiet+", mixed "+mixed);
}
}
