package refract.app;
import java.io.*;
import java.security.*;
import java.security.cert.Certificate;
import java.security.spec.*;
import java.util.*;
import javax.crypto.*;
import javax.crypto.spec.*;
public final class Keys extends Provider{
static final TreeMap<String,Object> held=new TreeMap<>();
static File file;
public Keys(){
super("AndroidKeyStore","1.0","");
put("KeyStore.AndroidKeyStore",Store.class.getName());
put("KeyGenerator.AES",Maker.class.getName());
put("KeyGenerator.HmacSHA256",MacMaker.class.getName());
put("KeyPairGenerator.RSA",RsaMaker.class.getName());
put("KeyPairGenerator.EC",EcMaker.class.getName());
}
static final class Extra extends Provider{
Extra(){
super("AndroidExtras","1.0","");
put("KeyStore.AndroidCAStore",Roots.class.getName());
put("Cipher.AES/CBC/PKCS7Padding",Cbc.class.getName());
put("Cipher.AES/ECB/PKCS7Padding",Ecb.class.getName());
}
}
static synchronized void load(){
if(file!=null)return;
file=new File(refract.Runtime.hostFile(refract.Runtime.DATA_DIR+"/keystore.bin"));
try(var i=new ObjectInputStream(new FileInputStream(file))){held.putAll((Map<String,Object>)i.readObject());}catch(Exception e){}
}
static synchronized void save(){
load();
try(var o=new ObjectOutputStream(new FileOutputStream(file))){o.writeObject(new TreeMap<>(held));}catch(Exception e){}
}
static synchronized void keep(String n,Object k){load();if(n!=null){held.put(n,k);save();}}
public static void install(){
if(Security.getProvider("AndroidKeyStore")!=null)return;
Security.addProvider(new Keys());
Security.addProvider(new Extra());
}
static class Paper extends Certificate{
final PublicKey k;
Paper(PublicKey p){super("X.509");k=p;}
public byte[] getEncoded(){return k.getEncoded();}
public void verify(PublicKey p){}
public void verify(PublicKey p,String s){}
public String toString(){return "Certificate";}
public PublicKey getPublicKey(){return k;}
}
public static class Store extends KeyStoreSpi{
public Store(){load();}
public Key engineGetKey(String n,char[] p){Object o=held.get(n);return o instanceof KeyPair k?k.getPrivate():(Key)o;}
public Certificate[] engineGetCertificateChain(String n){Certificate c=engineGetCertificate(n);return c==null?null:new Certificate[]{c};}
public Certificate engineGetCertificate(String n){return held.get(n) instanceof KeyPair k?new Paper(k.getPublic()):null;}
public Date engineGetCreationDate(String n){return held.containsKey(n)?new Date(file.lastModified()):null;}
public void engineSetKeyEntry(String n,Key k,char[] p,Certificate[] c){keep(n,k instanceof PrivateKey v&&c!=null&&c.length>0?new KeyPair(c[0].getPublicKey(),v):k);}
public void engineSetKeyEntry(String n,byte[] k,Certificate[] c)throws KeyStoreException{throw new KeyStoreException("not supported");}
public void engineSetCertificateEntry(String n,Certificate c){}
public void engineDeleteEntry(String n){held.remove(n);save();}
public Enumeration<String> engineAliases(){return Collections.enumeration(new ArrayList<>(held.keySet()));}
public boolean engineContainsAlias(String n){return held.containsKey(n);}
public int engineSize(){return held.size();}
public boolean engineIsKeyEntry(String n){return held.containsKey(n);}
public boolean engineIsCertificateEntry(String n){return false;}
public String engineGetCertificateAlias(Certificate c){return null;}
public void engineStore(OutputStream o,char[] p){}
public void engineLoad(InputStream i,char[] p){}
public KeyStore.Entry engineGetEntry(String n,KeyStore.ProtectionParameter p){
Object o=held.get(n);
return o instanceof KeyPair k?new KeyStore.PrivateKeyEntry(k.getPrivate(),new Certificate[]{new Paper(k.getPublic()){}}):o instanceof SecretKey k?new KeyStore.SecretKeyEntry(k):null;
}
}
static String nameOf(AlgorithmParameterSpec s){return s instanceof android.security.keystore.KeyGenParameterSpec k?k.getKeystoreAlias():null;}
static int sizeOf(AlgorithmParameterSpec s,int d){int n=s instanceof android.security.keystore.KeyGenParameterSpec k?k.getKeySize():0;return n>0?n:d;}
public static class Maker extends KeyGeneratorSpi{
String kind="AES",n;
int size=256;
protected void engineInit(SecureRandom r){}
protected void engineInit(int s,SecureRandom r){size=s;}
protected void engineInit(AlgorithmParameterSpec s,SecureRandom r){n=nameOf(s);size=sizeOf(s,256);}
protected SecretKey engineGenerateKey(){byte[] b=new byte[size/8];new SecureRandom().nextBytes(b);SecretKey k=new SecretKeySpec(b,kind);keep(n,k);return k;}
}
public static class MacMaker extends Maker{public MacMaker(){kind="HmacSHA256";}}
public static class PairMaker extends KeyPairGeneratorSpi{
String kind,n;
int size;
AlgorithmParameterSpec curve;
public void initialize(int s,SecureRandom r){size=s;}
public void initialize(AlgorithmParameterSpec s,SecureRandom r){
n=nameOf(s);
size=sizeOf(s,kind.equals("RSA")?2048:256);
if(s instanceof android.security.keystore.KeyGenParameterSpec k)curve=k.getAlgorithmParameterSpec();
}
public KeyPair generateKeyPair(){
try{
KeyPairGenerator g=null;
for(Provider p:Security.getProviders("KeyPairGenerator."+kind))if(!p.getName().startsWith("Android")){g=KeyPairGenerator.getInstance(kind,p);break;}
if(curve instanceof ECGenParameterSpec||curve instanceof RSAKeyGenParameterSpec)g.initialize(curve);else g.initialize(size);
KeyPair k=g.generateKeyPair();
keep(n,k);
return k;
}catch(GeneralSecurityException e){throw new ProviderException(e);}
}
}
public static class RsaMaker extends PairMaker{public RsaMaker(){kind="RSA";size=2048;}}
public static class EcMaker extends PairMaker{public EcMaker(){kind="EC";size=256;}}
public static class Roots extends KeyStoreSpi{
private final Map<String,Certificate> all=new LinkedHashMap<>();
public Roots(){
try(InputStream i=new FileInputStream(System.getProperty("java.home")+"/lib/security/cacerts")){
KeyStore k=KeyStore.getInstance("JKS");
k.load(i,null);
for(String a:Collections.list(k.aliases()))all.put("system:"+Integer.toHexString(a.hashCode())+".0",k.getCertificate(a));
}catch(Exception e){}
}
public Key engineGetKey(String n,char[] p){return null;}
public Certificate[] engineGetCertificateChain(String n){return null;}
public Certificate engineGetCertificate(String n){return all.get(n);}
public Date engineGetCreationDate(String n){return new Date(0);}
public void engineSetKeyEntry(String n,Key k,char[] p,Certificate[] c){}
public void engineSetKeyEntry(String n,byte[] k,Certificate[] c){}
public void engineSetCertificateEntry(String n,Certificate c){}
public void engineDeleteEntry(String n){}
public Enumeration<String> engineAliases(){return Collections.enumeration(all.keySet());}
public boolean engineContainsAlias(String n){return all.containsKey(n);}
public int engineSize(){return all.size();}
public boolean engineIsKeyEntry(String n){return false;}
public boolean engineIsCertificateEntry(String n){return all.containsKey(n);}
public String engineGetCertificateAlias(Certificate c){for(var e:all.entrySet())if(e.getValue().equals(c))return e.getKey();return null;}
public void engineStore(OutputStream o,char[] p){}
public void engineLoad(InputStream i,char[] p){}
}
public static class Pass extends CipherSpi{
final Cipher c;
Pass(String n){try{c=Cipher.getInstance(n);}catch(GeneralSecurityException e){throw new ProviderException(e);}}
protected void engineSetMode(String m){}
protected void engineSetPadding(String p){}
protected int engineGetBlockSize(){return c.getBlockSize();}
protected int engineGetOutputSize(int n){return c.getOutputSize(n);}
protected byte[] engineGetIV(){return c.getIV();}
protected AlgorithmParameters engineGetParameters(){return c.getParameters();}
protected void engineInit(int m,Key k,SecureRandom r)throws InvalidKeyException{c.init(m,k,r);}
protected void engineInit(int m,Key k,AlgorithmParameterSpec s,SecureRandom r)throws InvalidKeyException,InvalidAlgorithmParameterException{c.init(m,k,s,r);}
protected void engineInit(int m,Key k,AlgorithmParameters s,SecureRandom r)throws InvalidKeyException,InvalidAlgorithmParameterException{c.init(m,k,s,r);}
protected byte[] engineUpdate(byte[] b,int o,int n){return c.update(b,o,n);}
protected int engineUpdate(byte[] b,int o,int n,byte[] t,int q)throws ShortBufferException{return c.update(b,o,n,t,q);}
protected byte[] engineDoFinal(byte[] b,int o,int n)throws IllegalBlockSizeException,BadPaddingException{return b==null?c.doFinal():c.doFinal(b,o,n);}
protected int engineDoFinal(byte[] b,int o,int n,byte[] t,int q)throws ShortBufferException,IllegalBlockSizeException,BadPaddingException{return b==null?c.doFinal(t,q):c.doFinal(b,o,n,t,q);}
protected int engineGetKeySize(Key k){byte[] b=k.getEncoded();return b==null?256:b.length*8;}
protected byte[] engineWrap(Key k)throws IllegalBlockSizeException,InvalidKeyException{return c.wrap(k);}
protected Key engineUnwrap(byte[] b,String a,int t)throws InvalidKeyException,NoSuchAlgorithmException{return c.unwrap(b,a,t);}
}
public static class Cbc extends Pass{public Cbc(){super("AES/CBC/PKCS5Padding");}}
public static class Ecb extends Pass{public Ecb(){super("AES/ECB/PKCS5Padding");}}
}
