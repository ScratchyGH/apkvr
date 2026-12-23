package javax.microedition.khronos.egl;
import javax.microedition.khronos.opengles.GL;
public abstract class EGLContext{
public static EGL getEGL(){return refract.gl.Egl.instance();}
public abstract GL getGL();
}
