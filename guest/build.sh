#!/bin/sh
set -e
cd "$(dirname "$0")"
: "${NDK:?}" "${REFRACT:?unpacked Refract release}" "${VULKAN:?Vulkan-Headers}"
T="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
OUT="${1:-libvulkan.so}"
W=$(mktemp -d)
grep -o 'HOST(vk[A-Za-z0-9]*)' vulkan.cpp | sed 's/HOST(\(.*\))/X(\1)/' | sort -u > "$W/wrapped.inc"
"$T/llvm-objdump" -d "$REFRACT/build-native/guest/lib64/libvulkan.so" > "$W/list.txt"
python3 -I stubs.py "$W/list.txt" "$W/wrapped.inc" "$W/stubs.S" "$W/exports.map"
"$T/clang++" --target=aarch64-linux-android29 -std=c++20 -O2 -fPIC -fvisibility=hidden -shared -static-libstdc++ -I"$W" -I"$VULKAN/include" -Wl,-soname,libvulkan.so -Wl,-z,max-page-size=4096 -Wl,--hash-style=both -Wl,--version-script,"$W/exports.map" -s vulkan.cpp "$W/stubs.S" -o "$OUT" -llog
