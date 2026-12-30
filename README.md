# ApkVR

Runs Quest VR games from their `.apk` on a Windows PC, on a normal monitor with mouse and keyboard, or in a PC VR headset. No Android emulator, no account.

[Website](https://scratchygh.github.io/apkvr/) | [Download](https://github.com/ScratchyGH/apkvr/releases/latest)

Based on Refract: https://github.com/MIXIDtheSilly/Refract

## Use

1. Open `apkvr.exe` and press **Download** once. It fetches Android 14 system files from Google (700 MB, 480 MB kept).
2. Drop an `.apk` on it. If the game has an `.obb`, drop both together or one after the other, in any order: the `.obb` finds its game by its name, and a renamed one goes to the game it comes with. **More**, **Add .obb file** does it by hand. Folders, `.zip`, `.xapk`, `.apks` and `.apkm` files work too.
3. Press **Flat monitor** and the mouse goes to the game, or press **VR headset** to play in one. `Esc` frees it, a click takes it back. The keys are on the Controls page.

## In a VR headset

**VR headset** plays the game in any PC VR headset with an OpenXR runtime: SteamVR headsets like the Index and Vive, Windows Mixed Reality, and a Quest through Quest Link, Air Link or Steam Link.

1. Connect the headset and start SteamVR or Quest Link. It has to be the active OpenXR runtime, which both have a button for in their settings.
2. Press **VR headset**. A loading card floats in front of you until the game draws something.

The game gets the real position of your head and hands, the buttons, sticks and triggers, and vibration goes back to the controllers. It draws for the headset's own lenses, eye distance and refresh rate, and every picture is shown with the head position it was drawn for, so the headset can correct for delay. Movement types are not used there, you move the way the game was made. The window on the PC shows the left eye. Graphics are remembered separately for monitor and headset.

Click both thumbsticks in a game for the ApkVR menu: time, frame rate and memory, recentre, take a picture, record a clip, raise or lower graphics, or close the game. Move with a stick and pick with a trigger or A.

## DirectLoad

Plug a Quest or Pico into the PC with a USB cable and its games land in your library, in the folder **Directly Loaded Games**.

1. Turn on developer mode for the headset in the Meta Horizon app.
2. Open the **DirectLoad** tab and press **Download** once. It fetches Google's USB tool (adb, 8 MB) from Google.
3. Plug the headset in, put it on and choose **Always allow from this computer**.

After that apkvr copies new games and updates by itself whenever the headset is plugged in. The switch on the page turns that off. If Windows has no driver for the headset, the page says so and links to Meta's.

A new game brings its progress along when the headset hands it out: the files in `Android/data` on its storage. **Get progress** fetches them again later and keeps the ones from the PC in `save-before`. Progress a game keeps in its private storage or online can't be copied.

**Save APK** writes a game back out as an unchanged `.apk`. A game with several files is saved as a folder with its `.apk` files and its `.obb` data.

Games that cost money on the Meta store come over only if this headset installed them from the store, and they run only while it is plugged in. Others stay on the headset and give no strike. Nothing on the headset is changed.

Once a headset has been plugged in, apkvr remembers the games it bought, so adding one of them again later gives no strike. It still only runs while that headset is plugged in. If a Quest is connected but apkvr cannot read it yet (USB debugging not allowed), a paid game is not added and gives no strike.

### Without a data cable

**Get games over**, at the top of the DirectLoad page, has four ways:

- **Cable**: a USB data cable.
- **Code**: wireless debugging on the headset, paired with its six-digit code. Some Quest software versions don't show that screen.
- **Address**: type the headset's address, or press **Go wireless** while it is plugged in. Paid games don't run this way.
- **Browser**: open the address ApkVR shows, on the headset or a phone on the same network, and upload the game files.

Paid games run over the cable or a paired connection. Over Wi-Fi the headset is kept awake on its charger while the game runs, and the game waits a minute for a lost connection before it pauses.

**Send progress** puts a game's save from this PC back on the headset, after copying the headset's own save to the PC.

## Search

Type in the library and it shows matching games from all folders. `Enter` starts the first one, `Esc` clears it.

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

Turn on **Instant replay** in Settings and `F7` saves the last 30 seconds.

`F8` saves a picture to `Pictures\ApkVR`. `F9` starts and stops an MP4 with the PC's sound in `Videos\ApkVR`.

## You and your Meta account

The round button next to the tabs holds your name for games that show Meta names, the state of your headset and a link to Meta's website, where you can pick free games for the headset.

Games on the PC don't see a Meta sign-in. Meta gives it to a game only inside the headset, and a game's server checks it with Meta. ApkVR doesn't imitate it, so online games that check it may turn you away.

## Saves, space and updates

- **More** on a game backs up its save to one file and restores it.
- A backup is also made before a launch when the save has changed. The last five are kept, for games with up to 256 MB of data.
- **More**, **Desktop shortcut** starts a game from your desktop.
- **Remove** offers **Delete, keep it in OneDrive**. The game's files move to `ApkVR games` in that folder, OneDrive frees the space after uploading, and **Get back** in the library brings the game back. Without OneDrive you choose the folder of another service, like Google Drive or Dropbox. Nothing goes to a public site.
- Windows compresses apkvr's copies of games on the disk. Settings can turn that off. Your own files are not touched.
- **Clean up** in Settings removes old logs, caches and leftovers of deleted games.
- apkvr asks GitHub for a newer release when it starts. It installs one only when you press **Update**, after checking its SHA-256.
- Missing or damaged engine files are put back by themselves.

## When a game doesn't run

**More**, then **Fix this game** tries up to seven setups and keeps the one that shows a picture. Close the game to stop.

If a game stops before its first picture, ApkVR starts it again by itself with a more exact ARM translator, then with a careful one, and keeps the one that works. More, then How it runs, sets it by hand:

- Fast: the normal way.
- Exact: closest to a real Quest, loads slower.
- Careful: slowest, for games that crash in the other two.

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
- Costs money, and a Quest plugged in by USB installed it from the Meta store: it runs, locked to that headset. Unplug the headset and the game pauses until it is back. ApkVR does not answer Meta's ownership question for these, so games that ask while running close themselves.
- Costs money and no Quest you have plugged in is known to own it: apkvr removes it from its library and gives a strike. Your own files stay.

The headset lock needs developer mode and USB debugging, and the USB tool from the DirectLoad tab. It is a check over USB, not copy protection that cannot be broken.

Adding several paid games at once is one strike. The third one bans the PC. Strikes are tied to the PC's hardware ID. They are kept on a small server (`server/worker.js`, a Cloudflare Worker) and on the PC, in the games folder, in `%ProgramData%\ApkVR` and in the registry under `HKCU\Software\ApkVR`. Without internet a strike counts on the PC and reaches the server later.

apkvr asks the server at every start. It sends a SHA-256 hash of the hardware ID and, for a strike, the package names of the paid games. The server looks up the price itself before it counts anything.

The ban screen shows a code. Adding that code to `unban.txt` in this repository sets the PC back to no strikes. While the code is in the file, the server gives that PC no new strikes, so take it out again afterwards.

## Favourites and time played

Press **Favourite** on a game to keep it at the top of the library. **More** shows how long you have played it.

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

Settings, Glass effects switches between full glass and a light version. Auto uses the light one when the graphics card is slow. While a game starts, the loading screen stays until the game draws something, up to two minutes. A click looks behind it. Compiled shaders of 64-bit games are kept, so later starts are quicker.

Every launched game shows a small "Launched With ApkVR" mark in the bottom left corner. A speed and memory counter can be turned on in Settings.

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
- [OpenXR-SDK](https://github.com/KhronosGroup/OpenXR-SDK) 1.1.65, fetched by the script when `OPENXR` is not set
- [dex2jar 2.4.38](https://github.com/ThexXTURBOXx/dex2jar/tree/2.4.38) with `patches/dex2jar.patch`

`parts/` holds the files made from the patched sources: `libopenxr_runtime.so` and `libvrapiimpl.so` (Refract's `android-runtime` for arm64-v8a), `apkvr_audio.dll` (`src/audio.cpp`), `refract-android.jar` (`java/build.sh`: Refract's `native/java` and `java/gl`, then `java/Fill.java` with `java/mix` and kXML 2.3.0, then `java/Stubs.java`), `libvulkan.so`, `libandroid.so` and `libjnigraphics.so` (`guest/build.sh <folder>`), `gl/` (`guest/gl/build.sh` with the arm64 ANGLE libraries from Google's Android 14 emulator image), `runtime32/` (`libarm32.so`, `proxy`, `libvulkan.so` and `libGLES*.so` from arm32on64-lite, the other system libraries from the arm32on64 0.5.0 release with their debug symbols stripped, and Refract's `android-runtime`, `platform-sdk/native` and driver built for armeabi-v7a), `driver.jar` and `prepare.jar` (`java/Prepare.java`, Refract's `ShimBuilder.java` and the patched dex2jar class).

`IMGUI=... VULKAN=... REFRACT=... PARTS=parts ./build.sh`

The build changes one constant in the packed `refract_native.exe`: a 5 second start-up wait becomes 100 ms. `patches/refract.patch` has the same change in source form.

`src/shaders.h` is generated from `shaders/` by `shaders/compile.cpp`, a Windows program that needs `d3dcompiler_47.dll`. `apps/ArmTest.apk` and `apps/ArmTest32.apk` are Khronos's hello_xr with `patches/armtest.patch`.

`tests/motion.cpp` runs the movement against a Gorilla-style physics model, `tests/apk.cpp` checks detection, `tests/tune.cpp` simulates the automatic graphics.

## Licence

GPL-3.0-or-later. Third-party notices are in `licences/`.
