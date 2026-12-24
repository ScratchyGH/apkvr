package android.security.keystore;
import java.security.spec.AlgorithmParameterSpec;
public final class KeyGenParameterSpec implements AlgorithmParameterSpec{
String name;
int uses,bits;
String[] modes={},pads={},sums={};
AlgorithmParameterSpec more;
public String getKeystoreAlias(){return name;}
public int getPurposes(){return uses;}
public int getKeySize(){return bits;}
public String[] getBlockModes(){return modes;}
public String[] getEncryptionPaddings(){return pads;}
public String[] getSignaturePaddings(){return new String[0];}
public String[] getDigests(){return sums;}
public boolean isDigestsSpecified(){return sums.length>0;}
public AlgorithmParameterSpec getAlgorithmParameterSpec(){return more;}
public static final class Builder{
private final KeyGenParameterSpec s=(KeyGenParameterSpec)refract.app.Kit.make(KeyGenParameterSpec.class);
public Builder(String n,int u){s.name=n;s.uses=u;}
public Builder setKeySize(int n){s.bits=n;return this;}
public Builder setBlockModes(String... v){s.modes=v;return this;}
public Builder setEncryptionPaddings(String... v){s.pads=v;return this;}
public Builder setDigests(String... v){s.sums=v;return this;}
public Builder setAlgorithmParameterSpec(AlgorithmParameterSpec v){s.more=v;return this;}
public KeyGenParameterSpec build(){
if(s.modes==null)s.modes=new String[0];
if(s.pads==null)s.pads=new String[0];
if(s.sums==null)s.sums=new String[0];
return s;
}
}
}
