# ApkVR

Runs Quest VR games from their `.apk` on a Windows PC, on a normal monitor with mouse and keyboard. No headset, no Android emulator, no account.

[Website](https://scratchygh.github.io/apkvr/) | [Download](https://github.com/ScratchyGH/apkvr/releases/latest)

Based on Refract: https://github.com/MIXIDtheSilly/Refract

## Use

1. Open `apkvr.exe` and press **Download** once. It fetches Android 14 system files from Google (700 MB, 480 MB kept).
2. Drop an `.apk` on it, with its `.obb` files if it has any. Folders and `.zip` files work too.
3. Press **Play**, and the mouse goes to the game. `Esc` frees it, a click takes it back. The keys are on the Controls page.

## Folders

**New folder** makes one. Drag a game onto a folder to move it, drag one game onto another to make a folder of both, and drag it onto the back arrow to take it out. The **Folder** button on a game does the same.

**Test Apks** is there from the start with two entries. Arm Test is built in. Open Brush is a free painting app (Apache-2.0) that downloads from its own GitHub release, 294 MB.

## Movement

apkvr reads the game's code names to find out how it moves, then drives the virtual controllers to match. The APK itself is not modified.

| Type | What W A S D does |
| --- | --- |
| Thumbsticks | Pushes the stick |
| Arm movement | Swings both hands along the floor, Space jumps, W + Space climbs |
| Teleport | Aims at the floor and pulses the stick |
| Arm swinging | Pumps both arms with the grips held |
| Room-scale | Walks the headset itself |

Change it in the app or with `M` while playing.

## Weak or missing graphics card

With **Graphics** on Auto, apkvr checks the graphics card and memory, starts at a level that fits, and keeps lowering things until the game holds a playable frame rate. If a game crashes from lack of memory it restarts it one or two levels lower, by itself. The result is remembered per game.

| Level | Largest texture | Resolution |
| --- | --- | --- |
| Original | unchanged | 100% |
| High | 2048 | 85% |
| Medium | 1024 | 75% |
| Low | 1024 | 65% |
| Lower | 512 | 55% |
| Very low | 512 | 45% |
| Minimum | 256 | 35% |

Every game gets smaller textures, cheaper filtering and a lower resolution. In Unity games apkvr also lowers the game's own shadows, lights, anti-aliasing and detail distance, live while it runs. Other engines need a restart to change level, which apkvr only does on its own in the first 90 seconds.

`F5` lowers and `F6` raises the level by hand. Settings has a fixed choice for all games.

With no Vulkan graphics card, apkvr draws with the processor using the renderer that comes with Edge or Chrome. It is slow and only suits light games.

The `.apk` is never changed.

## Look and speed

Settings, Glass effects switches between full glass and a light version. Auto uses the light one when the graphics card is slow. Every launched game shows a small "Launched With ApkVR" mark in the bottom left corner.

`logs/start.txt` holds how long the app took to open, `logs/<game>.screen.txt` how long the game window and the engine took.

## How it works

The game's ARM code runs directly in a Windows process and its graphics calls go to your card's Vulkan driver. There is no virtual machine. `apkvr.exe` is the launcher, the installer and the game window; it sends head and hand poses to the engine and shows the frames it returns.

## Limits

- 64-bit Windows 10 or 11.
- Lowering graphics does not help when the processor is the limit. apkvr notices and leaves the graphics alone.
- Games must use Vulkan. OpenGL-only games do not run.
- Games that ask Meta for proof of purchase or real Quest hardware close themselves. apkvr does not skip those checks.
- Arm movement is simulated input. Online games can treat it as cheating.
- No hand tracking or passthrough.

Everything is kept in `%LOCALAPPDATA%\apkvr`. Delete that folder to remove it.

## Build

Needs mingw-w64 with zlib, a JDK 27, the NDK and:

- [Dear ImGui](https://github.com/ocornut/imgui) and [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers)
- the unpacked [Refract 1.0.2 win64 release](https://github.com/MIXIDtheSilly/Refract/releases/tag/v1.0.2)
- Refract's source at `ddef6e6` with `patches/refract.patch`
- [dex2jar 2.4.38](https://github.com/ThexXTURBOXx/dex2jar/tree/2.4.38) with `patches/dex2jar.patch`

`parts/` holds the files made from the patched sources: `libopenxr_runtime.so` and `libvrapiimpl.so` (Refract's `android-runtime` for arm64-v8a), `refract-android.jar` (Refract's `native/java`, then `java/Stubs.java`), `libvulkan.so` (`guest/build.sh`), `driver.jar` and `prepare.jar` (`java/Prepare.java`, Refract's `ShimBuilder.java` and the patched dex2jar class).

`IMGUI=... VULKAN=... REFRACT=... PARTS=parts ./build.sh`

The build changes one constant in the packed `refract_native.exe`: a 5 second start-up wait becomes 100 ms. `patches/refract.patch` has the same change in source form.

`src/shaders.h` is generated from `shaders/` by `shaders/compile.cpp`, a Windows program that needs `d3dcompiler_47.dll`. `parts/samples/ArmTest.apk` is Khronos's hello_xr with `patches/armtest.patch`.

`tests/motion.cpp` runs the movement against a Gorilla-style physics model, `tests/apk.cpp` checks detection, `tests/tune.cpp` simulates the automatic graphics.

## Licence

GPL-3.0-or-later. Third-party notices are in `licences/`.
