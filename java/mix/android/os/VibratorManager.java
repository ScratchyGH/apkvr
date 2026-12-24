package android.os;
public abstract class VibratorManager{
public int[] getVibratorIds(){return new int[]{0};}
public Vibrator getVibrator(int i){return getDefaultVibrator();}
public Vibrator getDefaultVibrator(){return (Vibrator)refract.app.Kit.vibrator();}
}
