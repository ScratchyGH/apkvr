import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
import org.objectweb.asm.*;
public class Stubs{
static Map<String,byte[]> files;
static Map<String,Set<String>> missing=new TreeMap<>();
static Set<String> faces=new HashSet<>(),throwables=new HashSet<>();
static void need(String n){
while(n!=null&&n.startsWith("["))n=n.startsWith("[L")?n.substring(2,n.length()-1):n.length()<3?null:n.substring(1);
if(n==null||n.startsWith("java/")||n.startsWith("jdk/")||n.startsWith("sun/")||files.containsKey(n+".class")||ClassLoader.getSystemResource(n+".class")!=null)return;
missing.computeIfAbsent(n,k->new TreeSet<>());
}
static void type(Type t){
if(t.getSort()==Type.METHOD){type(t.getReturnType());for(Type a:t.getArgumentTypes())type(a);}
else if(t.getSort()==Type.ARRAY)type(t.getElementType());
else if(t.getSort()==Type.OBJECT)need(t.getInternalName());
}
public static void main(String[] a)throws Exception{
files=Prepare.read(Path.of(a[0]));
for(var f:List.copyOf(files.entrySet()))if(f.getKey().endsWith(".class"))new ClassReader(f.getValue()).accept(new ClassVisitor(Opcodes.ASM9){
public void visit(int v,int x,String n,String s,String p,String[] i){need(p);for(String q:i){need(q);if(missing.containsKey(q))faces.add(q);}}
public FieldVisitor visitField(int x,String n,String d,String s,Object v){type(Type.getType(d));return null;}
public MethodVisitor visitMethod(int x,String n,String d,String s,String[] e){
type(Type.getMethodType(d));
if(e!=null)for(String q:e){need(q);throwables.add(q);}
return new MethodVisitor(Opcodes.ASM9){
public void visitMethodInsn(int op,String o,String m,String t,boolean i){if(!o.startsWith("[")){need(o);if(i)faces.add(o);}}
public void visitTryCatchBlock(Label p,Label q,Label r,String t){if(t!=null){need(t);throwables.add(t);}}
};
}
},ClassReader.SKIP_DEBUG|ClassReader.SKIP_FRAMES);
for(String n:missing.keySet()){
ClassWriter w=new ClassWriter(0);
boolean face=faces.contains(n);
String up=throwables.contains(n)?"java/lang/Exception":"java/lang/Object";
w.visit(Opcodes.V17,Opcodes.ACC_PUBLIC|(face?Opcodes.ACC_INTERFACE|Opcodes.ACC_ABSTRACT:Opcodes.ACC_SUPER),n,null,face?"java/lang/Object":up,null);
if(!face){
var m=w.visitMethod(Opcodes.ACC_PUBLIC,"<init>","()V",null,null);
m.visitCode();
m.visitVarInsn(Opcodes.ALOAD,0);
m.visitMethodInsn(Opcodes.INVOKESPECIAL,up,"<init>","()V",false);
m.visitInsn(Opcodes.RETURN);
m.visitMaxs(1,1);
m.visitEnd();
}
w.visitEnd();
files.put(n+".class",w.toByteArray());
}
try(ZipOutputStream z=new ZipOutputStream(new BufferedOutputStream(Files.newOutputStream(Path.of(a[1]))))){
for(var e:files.entrySet()){z.putNextEntry(new ZipEntry(e.getKey()));z.write(e.getValue());z.closeEntry();}
}
System.out.println(missing.size()+" missing classes filled in, e.g. "+missing.keySet().stream().limit(8).toList());
}
}
