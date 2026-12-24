package android.hardware.display;
public final class DisplayManager{
public android.view.Display getDisplay(int i){return i==0?refract.view.WindowManagerImpl.get().getDefaultDisplay():null;}
public android.view.Display[] getDisplays(){return new android.view.Display[]{getDisplay(0)};}
public android.view.Display[] getDisplays(String c){return c==null?getDisplays():new android.view.Display[0];}
}
