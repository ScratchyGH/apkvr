import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
import com.googlecode.d2j.dex.Dex2jar;
import com.googlecode.d2j.reader.MultiDexFileReader;
import com.googlecode.dex2jar.tools.BaksmaliBaseDexExceptionHandler;
import org.objectweb.asm.*;
public class Prepare{
record Constructor(String owner,String type){}
static Map<String,byte[]> read(Path jar)throws IOException{
Map<String,byte[]> out=new LinkedHashMap<>();
try(ZipInputStream in=new ZipInputStream(new BufferedInputStream(Files.newInputStream(jar)))){
for(ZipEntry e;(e=in.getNextEntry())!=null;)if(!e.isDirectory())out.putIfAbsent(e.getName(),in.readAllBytes());
}
return out;
}
static void addConstructors(Map<String,byte[]> files){
Map<String,String> parent=new HashMap<>();
Set<Constructor> have=new HashSet<>(),want=new LinkedHashSet<>();
for(var f:files.entrySet())if(f.getKey().endsWith(".class"))new ClassReader(f.getValue()).accept(new ClassVisitor(Opcodes.ASM9){
String name;
public void visit(int v,int a,String n,String s,String p,String[] i){name=n;parent.put(n,p);}
public MethodVisitor visitMethod(int a,String n,String d,String s,String[] x){
if(n.equals("<init>"))have.add(new Constructor(name,d));
return new MethodVisitor(Opcodes.ASM9){
public void visitMethodInsn(int op,String o,String m,String t,boolean i){if(op==Opcodes.INVOKESPECIAL&&m.equals("<init>"))want.add(new Constructor(o,t));}
};
}
},ClassReader.SKIP_DEBUG|ClassReader.SKIP_FRAMES);
Map<String,List<String>> add=new TreeMap<>();
Deque<Constructor> queue=new ArrayDeque<>(want);
while(!queue.isEmpty()){
Constructor c=queue.poll();
if(!parent.containsKey(c.owner)||!have.add(c))continue;
add.computeIfAbsent(c.owner,k->new ArrayList<>()).add(c.type);
queue.add(new Constructor(parent.get(c.owner),c.type));
}
for(var a:add.entrySet()){
String file=a.getKey()+".class";
ClassWriter w=new ClassWriter(ClassWriter.COMPUTE_MAXS);
new ClassReader(files.get(file)).accept(new ClassVisitor(Opcodes.ASM9,w){
public void visitEnd(){
for(String type:a.getValue()){
MethodVisitor m=super.visitMethod(Opcodes.ACC_PUBLIC,"<init>",type,null,null);
m.visitCode();
m.visitVarInsn(Opcodes.ALOAD,0);
int slot=1;
for(Type t:Type.getArgumentTypes(type)){m.visitVarInsn(t.getOpcode(Opcodes.ILOAD),slot);slot+=t.getSize();}
m.visitMethodInsn(Opcodes.INVOKESPECIAL,parent.get(a.getKey()),"<init>",type,false);
m.visitInsn(Opcodes.RETURN);
m.visitMaxs(0,0);
m.visitEnd();
}
super.visitEnd();
}
},0);
files.put(file,w.toByteArray());
}
System.out.println("constructors added to "+add.size()+" classes");
}
static void convert(Path dex,Path zip,Map<String,byte[]> files)throws Exception{
Files.deleteIfExists(zip);
FileSystem fs=FileSystems.newFileSystem(java.net.URI.create("jar:"+zip.toUri()),Map.of("create","true"));
var problems=new BaksmaliBaseDexExceptionHandler();
Dex2jar.from(MultiDexFileReader.open(Files.readAllBytes(dex))).withExceptionHandler(problems).topoLogicalSort().skipDebug(true).to(fs.getPath("/"));
int n=0;
try(var all=Files.walk(fs.getPath("/"))){
for(Path p:(Iterable<Path>)all::iterator)if(Files.isRegularFile(p)&&files.putIfAbsent(p.toString().substring(1),Files.readAllBytes(p))==null)n++;
}
System.out.println(dex.getFileName()+": "+n+" classes"+(problems.hasException()?", some methods could not be converted":""));
}
public static void main(String[] args)throws Exception{
Path work=Path.of(args[0]),out=Path.of(args[1]),driver=Path.of(args[2]);
Map<String,byte[]> files=new LinkedHashMap<>();
for(int i=3;i<args.length;i++)convert(Path.of(args[i]),work.resolve("dex"+i+".zip"),files);
for(var e:read(driver).entrySet())files.putIfAbsent(e.getKey(),e.getValue());
addConstructors(files);
Path merged=work.resolve("merged.jar");
try(ZipOutputStream z=new ZipOutputStream(new BufferedOutputStream(Files.newOutputStream(merged)))){
z.setLevel(1);
for(var e:files.entrySet()){z.putNextEntry(new ZipEntry(e.getKey()));z.write(e.getValue());z.closeEntry();}
}
ShimBuilder.main(new String[]{"app",merged.toString(),out.toString()});
System.out.flush();
Runtime.getRuntime().halt(0);
}
}
