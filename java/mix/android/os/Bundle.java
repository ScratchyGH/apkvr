package android.os;
public final class Bundle extends BaseBundle implements Parcelable{
public static final Parcelable.Creator<Bundle> CREATOR=new Parcelable.Creator<>(){public Bundle createFromParcel(Parcel p){return p.readBundle();}public Bundle[] newArray(int n){return new Bundle[n];}};
public int describeContents(){return 0;}
public void writeToParcel(Parcel p,int f){p.writeBundle(this);}
}
