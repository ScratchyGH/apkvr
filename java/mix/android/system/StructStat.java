package android.system;
public final class StructStat{
public final long st_atime,st_blksize,st_blocks,st_ctime,st_dev,st_ino,st_mtime,st_nlink,st_rdev,st_size;
public final int st_gid,st_mode,st_uid;
public StructStat(long d,long i,int m,long n,int u,int g,long r,long s,long a,long t,long c,long k,long b){st_dev=d;st_ino=i;st_mode=m;st_nlink=n;st_uid=u;st_gid=g;st_rdev=r;st_size=s;st_atime=a;st_mtime=t;st_ctime=c;st_blksize=k;st_blocks=b;}
}
