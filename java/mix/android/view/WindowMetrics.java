package android.view;
public final class WindowMetrics{
private android.graphics.Rect box;
private WindowInsets in;
public WindowMetrics(android.graphics.Rect r,WindowInsets i){box=r;in=i;}
public android.graphics.Rect getBounds(){return new android.graphics.Rect(box);}
public WindowInsets getWindowInsets(){return in;}
public float getDensity(){return 1;}
}
