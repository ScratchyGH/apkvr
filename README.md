# ApkVR

Runs Quest VR games from their `.apk` on a Windows PC, on a normal monitor with mouse and keyboard. No headset, no Android emulator, no account.

[Website](https://scratchygh.github.io/apkvr/) | [Download](https://github.com/ScratchyGH/apkvr/releases/latest)

Based on Refract: https://github.com/MIXIDtheSilly/Refract

## Use

1. Open `apkvr.exe` and press **Download** once. It fetches Android 14 system files from Google (700 MB, 480 MB kept).
2. Drop an `.apk` on it, with its `.obb` files if it has any. Folders, `.zip`, `.xapk`, `.apks` and `.apkm` files work too.
3. Press **Play**, and the mouse goes to the game. `Esc` frees it, a click takes it back. The keys are on the Controls page.

## DirectLoad

Plug a Quest or Pico into the PC with a USB cable and its games land in your library, in the folder **Directly Loaded Games**.

1. Turn on developer mode for the headset in the Meta Horizon app.
2. Open the **DirectLoad** tab and press **Download** once. It fetches Google's USB tool (adb, 8 MB) from Google.
3. Plug the headset in, put it on and choose **Always allow from this computer**.

After that apkvr copies new games and updates by itself whenever the headset is plugged in. The switch on the page turns that off. If Windows has no driver for the headset, the page says so and links to Meta's.

**Save APK** writes a game back out as an unchanged `.apk`. A game with several files is saved as a folder with its `.apk` files and its `.obb` data.

Games that cost money on the Meta store are not copied. They stay on the headset and give no strike. Nothing on the headset is changed.

## Folders

**New folder** makes one. Drag a game onto a folder to move it, drag one game onto another to make a folder of both, and drag it onto the back arrow to take it out. The **Folder** button on a game does the same.

**Test Apks** is there from the start with four entries. None of them is installed or built in: each one downloads from GitHub when you press **Download**.

| Test app | Size | From |
| --- | --- | --- |
| Arm Test | 1 MB | This repository, `apps` |
| Arm Test 32, a 32-bit game | 1 MB | This repository, `apps` |
| [QuakeQuest](https://github.com/DrBeef/QuakeQuest) (GPL-2.0), Quake's free first episode in VR, a 32-bit game | 11 MB | Its own release |
| Open Brush (Apache-2.0), a free painting app | 294 MB | Its own release |

## Movement

apkvr reads the game's code names to find out how it moves, then drives the virtual controllers to match. The APK itself is not modified.

| Type | What W A S D does |
| --- | --- |
| Thumbsticks | Pushes the stick |
| Arm movement | Swings both hands along the floor, Space jumps, W + Space climbs |
| Teleport | Aims at the floor and pulses the stick |
| Arm swinging | Pumps both arms with the grips held |
| Room-scale | Walks the headset itself |
| Custom mix | Arms, thumbstick and jump together, for games with their own style |

The search covers the script names of many movement kits and of a game's own scripts. When nothing is found, apkvr watches which controls the game asks for and picks from that.

Change it in the app or with `M` while playing. `Shift` sprints, `Ctrl` walks slowly. To teleport, hold `W`, look at the spot and let go. `B` keeps walking by itself, `T` turns around.

Left click sends the right arm to where you look and pulls its trigger, right click does the same with the left arm. `E` and `Q` reach out, grab and come back. Settings can turn the reaching off.

**Controls** shows every key and gamepad button. Click one to change it. For one game only, open **More** on that game and choose **Keys for this game**.

## Microphone

Games that ask for the microphone get it. Settings has the device, volume and a noise gate, and can turn it off. `N` mutes it while you play; the window title says so. apkvr records through its own small WASAPI library, `src/audio.cpp`.

## Pictures and clips

`F8` saves a picture to `Pictures\ApkVR`. `F9` starts and stops an MP4 with the PC's sound in `Videos\ApkVR`.

## Your Meta account

The round button next to the tabs opens Meta's website, where you can sign in and get free games onto your headset. DirectLoad then copies them to the PC. Games on the PC don't see that sign-in: Meta gives it to games through the headset's own system only.

## Saves, space and updates

- **More** on a game backs up its save to one file and restores it.
- **Remove** offers **Delete, keep it in OneDrive**. The game's files move to `ApkVR games` in that folder, OneDrive frees the space after uploading, and **Get back** in the library brings the game back. Without OneDrive you choose the folder of another service, like Google Drive or Dropbox. Nothing goes to a public site.
- Windows compresses apkvr's copies of games on the disk. Settings can turn that off. Your own files are not touched.
- **Clean up** in Settings removes old logs, caches and leftovers of deleted games.
- apkvr asks GitHub for a newer release when it starts. It installs one only when you press **Update**, after checking its SHA-256.
- Missing or damaged engine files are put back by themselves.

## When a game doesn't run

A game gets a tag after you played it: **Works**, **Has problems** or **Needs a real Quest**. **More**, then **Copy report** copies the log, the game's version and the PC's hardware without your Windows name. Games that let Meta check the headset itself only run on a headset; apkvr doesn't get around that check.

## OpenGL games

Games draw with Vulkan or OpenGL ES. For OpenGL games apkvr loads ANGLE, Google's OpenGL ES driver that runs on top of Vulkan, inside the game. Finished frames stay on the graphics card.

## 32-bit games

Games from the first Quest years are 32-bit. apkvr repacks them while adding them: each 32-bit library gets a small 64-bit stand-in that starts a translator inside the game. The translator is [arm32on64-lite](https://github.com/ScratchyGH/arm32on64-lite), a smaller and faster rework of the runtime of [arm32on64](https://github.com/kanggu12/arm32on64) (MIT) with Vulkan added; the packing is apkvr's own. OpenGL ES and Vulkan games both work. They need more processor time, and their floating panels are left out while a 3D scene is shown.

## Games with a Meta account

These get a **No purchases** tag. You play as a local guest, with no sign-in. The store answers every purchase with an error, so nothing can be bought.

## Free games only

When a game is added, apkvr looks up its package name in [MetaMetadata](https://github.com/threethan/MetaMetadata), a daily copy of the Meta store's listings on GitHub. That lookup sends nothing else.

- Free on the store: it runs, and its question whether you own it is answered with yes.
- Not on the store, like games from SideQuest or your own: it runs.
- Costs money: apkvr removes it from its library and gives a strike. Your own files stay.

Adding several paid games at once is one strike. The third one bans the PC. Strikes are tied to the PC's hardware ID. They are kept on a small server (`server/worker.js`, a Cloudflare Worker) and on the PC, in the games folder, in `%ProgramData%\ApkVR` and in the registry under `HKCU\Software\ApkVR`. Without internet a strike counts on the PC and reaches the server later.

apkvr asks the server at every start. It sends a SHA-256 hash of the hardware ID and, for a strike, the package names of the paid games. The server looks up the price itself before it counts anything.

The ban screen shows a code. Adding that code to `unban.txt` in this repository sets the PC back to no strikes. While the code is in the file, the server gives that PC no new strikes, so take it out again afterwards.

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

Settings, Glass effects switches between full glass and a light version. Auto uses the light one when the graphics card is slow. Every launched game shows a small "Launched With ApkVR" mark in the bottom left corner. A speed and memory counter can be turned on in Settings.

`logs/start.txt` holds how long the app took to open, `logs/<game>.screen.txt` how long the game window and the engine took.

## How it works

The game's ARM code runs directly in a Windows process and its graphics calls go to your card's Vulkan driver. There is no virtual machine. `apkvr.exe` is the launcher, the installer and the game window; it sends head and hand poses to the engine and shows the frames it returns.

## Limits

- 64-bit Windows 10 or 11.
- Lowering graphics does not help when the processor is the limit. apkvr notices and leaves the graphics alone.
- Games that ask for proof of purchase and are not listed as free, or that ask for real Quest hardware, close themselves.
- Arm movement is simulated input. Online games can treat it as cheating.
- Mixed-reality games open, with black where the camera picture would be.

Everything is kept in `%LOCALAPPDATA%\apkvr`. Delete that folder to remove it.

## Build

Needs mingw-w64 with zlib, a JDK 27, the NDK and:

- [Dear ImGui](https://github.com/ocornut/imgui) and [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers)
- the unpacked [Refract 1.0.2 win64 release](https://github.com/MIXIDtheSilly/Refract/releases/tag/v1.0.2)
- Refract's source at `ddef6e6` with `patches/refract.patch`
- [dex2jar 2.4.38](https://github.com/ThexXTURBOXx/dex2jar/tree/2.4.38) with `patches/dex2jar.patch`

`parts/` holds the files made from the patched sources: `libopenxr_runtime.so` and `libvrapiimpl.so` (Refract's `android-runtime` for arm64-v8a), `apkvr_audio.dll` (`src/audio.cpp`), `refract-android.jar` (Refract's `native/java` and `java/gl`, then `java/Stubs.java`), `libvulkan.so` (`guest/build.sh`), `gl/` (`guest/gl/build.sh` with the arm64 ANGLE libraries from Google's Android 14 emulator image), `runtime32/` (`libarm32.so`, `proxy`, `libvulkan.so` and `libGLES*.so` from arm32on64-lite, the other system libraries from the arm32on64 0.5.0 release with their debug symbols stripped, and Refract's `android-runtime`, `platform-sdk/native` and driver built for armeabi-v7a), `driver.jar` and `prepare.jar` (`java/Prepare.java`, Refract's `ShimBuilder.java` and the patched dex2jar class).

`IMGUI=... VULKAN=... REFRACT=... PARTS=parts ./build.sh`

The build changes one constant in the packed `refract_native.exe`: a 5 second start-up wait becomes 100 ms. `patches/refract.patch` has the same change in source form.

`src/shaders.h` is generated from `shaders/` by `shaders/compile.cpp`, a Windows program that needs `d3dcompiler_47.dll`. `apps/ArmTest.apk` and `apps/ArmTest32.apk` are Khronos's hello_xr with `patches/armtest.patch`.

`tests/motion.cpp` runs the movement against a Gorilla-style physics model, `tests/apk.cpp` checks detection, `tests/tune.cpp` simulates the automatic graphics.

## Licence

GPL-3.0-or-later. Third-party notices are in `licences/`.
