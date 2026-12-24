#!/bin/sh
set -e
cd "$(dirname "$0")"
: "${IMGUI:?path to Dear ImGui}" "${VULKAN:?path to Vulkan-Headers}"
CXX="x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -s -ffile-prefix-map=$IMGUI=imgui"
mkdir -p build
if [ -z "$OPENXR" ]; then
OPENXR=$PWD/build/openxr
[ -d "$OPENXR" ] || git clone -q --depth 1 -b release-1.1.65 https://github.com/KhronosGroup/OpenXR-SDK "$OPENXR"
fi
x86_64-w64-mingw32-windres -I src src/apkvr.rc build/apkvr.o
$CXX -DD3DCompile=readyShader -I"$IMGUI" -I"$IMGUI/backends" -c "$IMGUI"/backends/imgui_impl_dx11.cpp -o build/dx11.o
FLAGS="-municode -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -I$IMGUI -I$IMGUI/backends -I$VULKAN/include -I$OPENXR/include"
XR="x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -s -DUNICODE -D_UNICODE -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DXR_OS_WINDOWS -DXR_USE_PLATFORM_WIN32 -DXR_USE_GRAPHICS_API_D3D11 -DJSON_USE_EXCEPTION=0 -I$OPENXR/include -I$OPENXR/src -I$OPENXR/src/common -I$OPENXR/src/loader -I$OPENXR/src/external/jsoncpp/include -ffile-prefix-map=$OPENXR=openxr"
rm -rf build/o
mkdir -p build/o build/xr
ls "$OPENXR"/src/loader/*.cpp "$OPENXR"/src/common/*.cpp "$OPENXR"/src/xr_generated_dispatch_table_core.c "$OPENXR"/src/external/jsoncpp/src/lib_json/*.cpp | grep -v android_utilities | while read -r f; do [ -f "build/xr/$(basename "$f").o" ] || echo "$f"; done | xargs -r -P "$(nproc)" -I{} sh -c "$XR -c {} -o build/xr/\$(basename {}).o"
ls src/*.cpp "$IMGUI"/imgui.cpp "$IMGUI"/imgui_draw.cpp "$IMGUI"/imgui_tables.cpp "$IMGUI"/imgui_widgets.cpp "$IMGUI"/backends/imgui_impl_win32.cpp | grep -v src/audio.cpp | xargs -P "$(nproc)" -I{} sh -c "$CXX $FLAGS -c {} -o build/o/\$(basename {} .cpp).o"
$CXX -municode -mwindows build/o/*.o build/xr/*.o build/dx11.o build/apkvr.o -o build/app.exe -ld3d11 -ldxgi -ldwmapi -lws2_32 -lwinmm -lshell32 -lole32 -luuid -lgdi32 -luser32 -ladvapi32 -lz -lcfgmgr32 -lpsapi -lwindowscodecs
: "${REFRACT:?path to an unpacked Refract 1.0.2 win64 release}" "${PARTS:?folder with refract-android.jar, prepare.jar, driver.jar, libopenxr_runtime.so, libvrapiimpl.so, libvulkan.so, libandroid.so, libjnigraphics.so, gl and samples}"
rm -rf build/pack
P=build/pack/core
mkdir -p $P/build-native/java $P/convert $P/runtime $P/licences
cp -r "$REFRACT"/build-native/refract_native.exe "$REFRACT"/build-native/*.dll "$REFRACT"/build-native/guest $P/build-native/
E=$P/build-native/refract_native.exe
O=$((0x565483))
[ "$(od -An -tx1 -j $O -N 8 $E | tr -d ' \n')" = 00f2052a01000000 ] || { echo "error: this is not the refract_native.exe from Refract 1.0.2"; exit 1; }
printf '\000\341\365\005\000\000\000\000' | dd of=$E bs=1 seek=$O conv=notrunc 2>/dev/null
cp "$PARTS/refract-android.jar" $P/build-native/java/
cp "$PARTS/apkvr_audio.dll" $P/build-native/
cp "$PARTS/libvulkan.so" "$PARTS/libandroid.so" "$PARTS/libjnigraphics.so" "$PARTS"/gl/*.so $P/build-native/guest/lib64/
cp -r "$REFRACT/build-windows-gpu-layer" $P/
cp -r "$REFRACT/jdk" $P/jdk
rm -f $P/jdk/lib/ct.sym $P/jdk/lib/jvm.lib $P/jdk/lib/jrt-fs.jar
rm -f $P/jdk/bin/javac.exe $P/jdk/bin/keytool.exe $P/jdk/bin/k*.exe $P/jdk/bin/serialver.exe
cp "$REFRACT"/tools/dex2jar/lib/*.jar "$REFRACT/native/java/tools/lib/asm-9.8.jar" "$PARTS/prepare.jar" "$PARTS/driver.jar" $P/convert/
cp "$PARTS/libopenxr_runtime.so" "$PARTS/libvrapiimpl.so" "$REFRACT/build-android-runtime-windows-arm64-v8a/systemdriver/package/lib/arm64-v8a/librefract_driver.so" "$REFRACT/build-platform-sdk/package/lib/arm64-v8a/librefract_ovrplatform.so" $P/runtime/
mkdir -p $P/runtime32
cp "$PARTS"/runtime32/* $P/runtime32/
cp LICENSE $P/LICENSE
cp licences/* $P/licences/
cp "$REFRACT/tools/dex2jar/lib/open-source-license.txt" $P/licences/dex2jar.txt
cp "$REFRACT/prebuilts/digitalis/NOTICE" $P/licences/digitalis.txt
mkdir -p build/pack/samples
rm -f build/pack/samples/*.apk
cp "$PARTS"/samples/*.png build/pack/samples/
rm -f build/core.zip
(cd build/pack && zip -qr9 ../core.zip samples core)
cat build/app.exe build/core.zip > apkvr.exe
ls -l apkvr.exe
