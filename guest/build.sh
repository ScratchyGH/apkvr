#!/bin/sh
set -e
cd "$(dirname "$0")"
: "${NDK:?}" "${REFRACT:?unpacked Refract release}" "${VULKAN:?Vulkan-Headers}"
T="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
OUT="${1:?output folder}"
L="$REFRACT/build-native/guest/lib64"
W=$(mktemp -d)
make(){
"$T/llvm-readelf" --dyn-syms -W "$L/$1.so" > "$W/list.txt"
"$T/llvm-objdump" -d "$L/$1.so" > "$W/code.txt"
python3 -I stubs.py "$W/list.txt" "$W/code.txt" $2 "$W/$1.S" "$W/$1.map" HOST
"$T/clang++" --target=aarch64-linux-android29 -std=c++20 -O2 -fPIC -fvisibility=hidden -shared -static-libstdc++ -I"$W" -I"$VULKAN/include" -Wl,-soname,$1.so -Wl,-z,max-page-size=4096 -Wl,--hash-style=both -Wl,--version-script,"$W/$1.map" -Wl,--undefined-version -s $2 "$W/$1.S" -o "$OUT/$1.so" $3
}
grep -o 'HOST(vk[A-Za-z0-9]*)' vulkan.cpp | sed 's/HOST(\(.*\))/X(\1)/' | sort -u > "$W/wrapped.inc"
make libvulkan vulkan.cpp -llog
make libandroid android.cpp
make libjnigraphics bitmap.cpp
