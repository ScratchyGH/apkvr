#!/bin/sh
set -e
cd "$(dirname "$0")"
: "${NDK:?}" "${ANGLE:?folder with libEGL_angle.so, libGLESv2_angle.so and libGLESv1_CM_angle.so from the vendor image of arm64-v8a-34_r04.zip}"
CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang --target=aarch64-linux-android29 -O2 -fPIC -shared -s -Wl,--no-as-needed -Wl,-z,max-page-size=4096 -L$ANGLE"
O="${1:-.}"
mkdir -p "$O"
cp "$ANGLE"/libEGL_angle.so "$ANGLE"/libGLESv2_angle.so "$ANGLE"/libGLESv1_CM_angle.so "$O/"
echo > "$O/empty.c"
$CC -Wl,-soname,libEGL.so egl.c -lEGL_angle -o "$O/libEGL.so"
for n in GLESv2:GLESv2 GLESv3:GLESv2 GLESv1_CM:GLESv1_CM; do $CC -Wl,-soname,lib${n%:*}.so "$O/empty.c" -l${n#*:}_angle -o "$O/lib${n%:*}.so"; done
$CC -Wl,-soname,libapkvr_gl.so java.c -L"$O" -lEGL -lEGL_angle -o "$O/libapkvr_gl.so"
rm "$O/empty.c"
