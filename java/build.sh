#!/bin/bash
set -e
: "${JDK27:?JDK 27}" "${SHIM:?Refract native/java, patched}" "${ORIG:?refract-android.jar from Refract 1.0.2}" "${LIBS:?folder with asm-9.8, asm-tree, asm-commons, kxml2 and prepare.jar}" "${DEX2JAR:?dex2jar lib folder}" "${OUT:?output jar}"
HERE="$(cd "$(dirname "$0")" && pwd)"
J=$JDK27; P=$(mktemp -d); S=$SHIM; M=$HERE/mix
A="$S/tools/lib/asm-9.8.jar:$LIBS/asm-tree.jar:$LIBS/asm-commons.jar"; F="-nowarn -encoding UTF-8 --release 21 -proc:none -XDstringConcat=inline"
O=$(mktemp -d $P/w.XXXX); X=$(mktemp -d $P/x.XXXX); T=$(mktemp -d $P/t.XXXX)
$J/bin/javac -nowarn -cp "$A" -d $T $HERE/Fill.java $HERE/Move.java
$J/bin/java -cp "$T:$A" Move $LIBS/kxml2.jar $X
K=$M/refract/app
$J/bin/javac ${F/--release 21/--source 21 --target 21} -cp ${BASE:-$ORIG} -d $X $K/Kit.java $K/Pictures.java 2>&1 | grep -v -i "warning\|unsafe\|\^\|^ *$\|note:" || true
$J/bin/javac $F -cp $X:${BASE:-$ORIG} -d $X $K/Keys.java $M/android/security/keystore/KeyGenParameterSpec.java
$J/bin/javac $F -cp $X:${BASE:-$ORIG} -d $X $M/android/graphics/Bitmap.java $M/android/graphics/BitmapFactory.java $M/android/graphics/Canvas.java
N=$(mktemp -d $P/y.XXXX)
for f in $(cd $M; find android -name "*.java" | grep -v "Bitmap\|Canvas\|KeyGenP"); do Y=$(mktemp -d $P/y.XXXX); $J/bin/javac $F -cp $X:${BASE:-$ORIG} -d $Y $M/$f || echo "-- $f"; cp -r $Y/. $N/; done
rm -f $N/android/os/Debug\$MemoryInfo.class $N/android/app/ActivityManager\$*.class
cp -r $N/. $X/
C="$S/src/refract/Runtime.java $S/src/android/view/InputDevice.java $S/src/android/hardware/input/InputManager.java $S/src/refract/app/SystemServices.java $S/src/refract/view/WindowManagerImpl.java $S/src/android/os/Environment.java $S/src/android/app/Activity.java $S/src/refract/view/WindowImpl.java $S/src/android/view/LayoutInflater.java $S/src/android/preference/PreferenceManager.java $(find $HERE/gl -name *.java | tr '\n' ' ') $EXTRA"
$J/bin/javac $F -cp $ORIG:$X -d $O $C
$J/bin/java -cp $A $S/tools/ShimBuilder.java merge $ORIG $P/none.jar $O $P/patched-android.jar
$J/bin/java -cp "$T:$A" Fill $P/patched-android.jar $X $S/src $P/filled-android.jar
$J/bin/java -cp "$LIBS/prepare.jar:$DEX2JAR/*:$S/tools/lib/asm-9.8.jar" Stubs $P/filled-android.jar $P/android.jar
cp $P/android.jar "$OUT"
rm -r $P
