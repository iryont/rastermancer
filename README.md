# Rastermancer

**Play old Windows games on today's computers.**

Many games from about 1996 to 2006 have trouble on a modern PC: they do not start, show wrong colors or run much too fast. They draw with the help of files which were made for the computers of their time. This project replaces these files with new ones for today's graphics cards, much like dgVoodoo2 does. It is free, and its source code is open.

## Installation

This is an alpha version for testers: most old games have not been tried yet, so some will not start or will look wrong. Please [tell us](../../issues) how yours run, above all when something does not work.

1. Download the newest `Rastermancer` ZIP file from the [releases page](../../releases), not the *Source code*.
2. Open it and copy all files into the folder of your game, beside the `.exe` file of the game.
3. Start the game as usual.

That is all. Nothing has to be installed, and no settings are needed. Only [games for DOS](#games-for-dos) need other steps.

- **Where is the folder of the game?** Right-click the icon of the game on the desktop and choose *Open file location*. In Steam, right-click the game and choose *Manage*, then *Browse local files*. In GOG Galaxy, open the menu of the game and choose *Manage installation*, then *Show folder*.
- **Windows asks whether to replace files?** The game has its own version of them. Make a copy of the old ones, then replace them.
- **You already use an older Rastermancer with this game?** Replace all files except `rastermancer.ini`, which has your settings. `rastermancer-settings.exe` adds new settings to it when you change them.
- **How do I remove it?** Delete its files, also `rastermancer-report.txt`. If the game had its own version of them, put your copy back.

You need Windows 10 or 11 and a graphics card with DirectX 11, which almost every PC of the last ten years has.

## What you get

- **A sharp picture:** the game is drawn with more pixels than in its time.
- **The whole monitor:** the picture is as large as possible without being stretched, so there can be black bars beside it. The mouse still points to the right place.
- **The right speed:** a faster monitor does not make the game run too fast.
- **The right colors**, also in games with only 256 of them.
- **Games for 3dfx cards** run without such a card, also [games for DOS](#games-for-dos) in DOSBox-X.

## Settings

To change something, start `rastermancer-settings.exe` in the folder of the game. *Defaults* selects the original settings, and *Save* writes your choices to `rastermancer.ini`, which you can also open with the text editor. Changes count from the next start of the game.

| In the window | In the file | Meaning |
| --- | --- | --- |
| Display | `FullScreen` | *Full screen* (`1`): the game fills the monitor. *Window* (`0`): it runs in a window, which you can move and resize. |
| Sharpness | `Scale` | `1` has as many pixels as the game had in its time and is the fastest, `2` has twice as many in each direction and so on. *Automatic* (`0`) picks what fits your monitor. |
| Smooth edges | `Antialiasing` | Smooths jagged edges. *Off* is `1`, while `2`, `4` and `8` are smoother and slower. Turn it off if the shadows of a game are missing. |
| Sharp floors and walls | `Anisotropy` | Keeps textures sharp on floors and walls which you see from the side. *Off* is `1`, the best is `16`. |
| Brightness | `Brightness` | *Normal* (`100`) is what the game shows. `130` makes dark places brighter, `80` darker. The lowest number is `50`, the highest `200`. |
| Frames per second (FPS) | `MaxFPS` | `0` leaves the speed to the game. `60` holds back a game which runs too fast, `30` even more. A number above 60, up to the hertz (Hz) of your monitor, makes some games smoother, but many run too fast then. |
| Show the FPS | `ShowFPS` | `1` shows in the upper left corner how many frames per second the game draws. `0` is off. |

## If it does not work

- **Nothing has changed?** The program you start is sometimes only a launcher. The files have to be beside the one which really runs, often in a subfolder like `Bin` or `System`. To find out whether the game uses them, let it show the FPS (`ShowFPS=1`): a yellow number then appears in the upper left corner. The game also writes a new file `rastermancer-report.txt`, *Something else?* below tells where.
- **The game shows no picture?** Choose *Restart* in the start menu and try it again. Some old games fail when Windows has been running for weeks, and *Shut down* does not end that, because Windows goes on where it was.
- **The game offers several kinds of graphics?** Choose Direct3D or Glide in its options or in its setup program. OpenGL does not use these files.
- **The game is too slow?** Choose `1x` for the sharpness (`Scale=1`).
- **The game runs too fast?** Choose 60 frames per second (`MaxFPS=60`), or 30 if that is not enough.
- **The picture is too dark?** Choose a higher brightness (`Brightness=130`).
- **The game is on the wrong monitor?** In full screen it usually takes the main one. Choose *Window* for the display (`FullScreen=0`), then you can move it.
- **The mouse does not leave the window of the game?** Some games hold it while you play. Press the Windows key or Alt+Tab to get it back, then you can also move the window.
- **Windows warns you about `rastermancer-settings.exe`?** It does that with downloaded programs which it does not know yet. If you have it from this page, choose *More info* and *Run anyway*. You can also change `rastermancer.ini` with the text editor instead.
- **Windows asks after *Save* whether the program may change your device?** The folder of the game is protected, so choose *Yes*.
- **Windows says that it has blocked a part of the app?** That is *Smart App Control* of Windows 11. It blocks files which it does not know and which have no paid signature, and these have none. It has no exception for a single game, you can only turn it off for the whole computer, so decide for yourself whether the game is worth the risk.
- **Something else?** [Tell us](../../issues) the name of the game and what you see, and add the file `rastermancer-report.txt`, which every start of the game writes anew beside its `.exe` file, or beside `dosbox-x.exe`. It has your version of Windows, your graphics card and your settings, but neither your name nor the names of your folders. If the game is in `Program Files`, Windows often keeps the file in another place: press the Windows key and R, enter `%LOCALAPPDATA%\VirtualStore` and look for the folder of the game there. If there is no such file at all, Windows does not let the game write into its folder, or the game does not use Rastermancer.

Games which only know OpenGL cannot be helped. Rastermancer only draws the picture, so it does not help when the installer, the copy protection or the sound of a game fails.

## Games for DOS

Some games for DOS can use a 3dfx card. They run in [DOSBox-X](https://joncampbell123.github.io/dosbox-x/), and Rastermancer draws them:

1. The ZIP file has a folder `DOSBox-X`. Copy the `glide2x.dll` in it beside your `dosbox-x.exe`. Only a DOSBox-X with 32 bits needs the other `glide2x.dll`. If you do not know yours, try the other one when the game does not find the 3dfx card.
2. Open `dosbox-x.conf`, which is beside `dosbox-x.exe`, with the text editor. Look for `[voodoo]`, go down to the line which begins with `glide` and change `false` to `true`.
3. If the folder of the game has a file `GLIDE2X.OVL`, give it another name, because DOSBox-X brings its own.
4. Choose 3dfx in the setup program of the game, or start its 3dfx version.

To change the [settings](#settings), copy `rastermancer-settings.exe` and `rastermancer.ini` beside `dosbox-x.exe` as well. Other games for DOS do not need Rastermancer.

## Only the files you need

A game only takes the files which it knows, so copying all of them is fine. If you want to keep its folder tidy, these are enough:

| The game needs | Files |
| --- | --- |
| DirectX 7 or older | `ddraw.dll` |
| DirectX 8 | `d3d8.dll` |
| DirectX 9 | `d3d9.dll` |
| a 3dfx card (Glide) | `glide.dll`, `glide2x.dll`, `glide3x.dll` |
| DOS and a 3dfx card | `glide2x.dll` from the folder `DOSBox-X` |

The system requirements of the game tell you which DirectX it needs. `rastermancer-settings.exe` and `rastermancer.ini` are only necessary when you change a setting.

---

## For developers

### Build

Visual Studio 2026 is needed, with the workload *Desktop development with C++* and its options *C++ Clang tools for Windows* and *C++ CMake tools for Windows*. In the Developer Command Prompt:

```
cmake --preset x86
cmake --build --preset x86
ctest --preset x86
```

The libraries are in `build/x86/bin/Release` then. The ZIP file for a release also has the library for DOSBox-X, which has 64 bits:

```
cmake --preset x64
cmake --build --preset x64
cpack --preset x86
```

The ZIP file is in `build/x86` then, and `cpack` fails without the build with 64 bits. The version is in `CMakeLists.txt`. Old games always need the libraries with 32 bits, also on a Windows with 64 bits. The build preset `x86-debug` turns on the debug layer of Direct3D, which needs the optional feature *Graphics Tools* of Windows.

### Tests

There is a test program for every interface, which calls the library as a game does and compares the pixels it reads back. Those for DirectX also run with the libraries of Windows, which shows whether the test itself is right. The monitor has to be on, because some checks look at what a window shows.

The programs are beside the libraries. An argument selects a setting or the library of Windows, for example `d3d9test Scale=2` or `d3d9test d3d9.dll`.

### Structure

Windows looks for a library in the folder of the program before it takes its own, so a game finds the one from here. It has the same functions as the original and does their work with Direct3D 11.

| Folder | Content |
| --- | --- |
| `src/core` | what all libraries share: the Direct3D 11 device, the window, the pixel formats, the settings and the report file |
| `src/glide` | Glide 2.1 (`glide.dll`), 2.2 to 2.6 (`glide2x.dll`) and 3 (`glide3x.dll`) with the emulated Voodoo card |
| `src/d3d9` | Direct3D 9 (`d3d9.dll`), with a translator for the shaders of the games |
| `src/d3d8` | Direct3D 8 (`d3d8.dll`), which passes its calls on to `src/d3d9` |
| `src/ddraw` | DirectDraw and Direct3D 1 to 7 (`ddraw.dll`), which draw with `src/d3d9` |
| `src/settings` | `rastermancer-settings.exe`, the window for the settings |
| `tests` | the test programs |
| `release` | what the ZIP file contains besides the libraries |

### Known gaps

- DirectDraw has no overlays, does not rotate images and cannot compress them.
- A game which creates DirectDraw through COM instead of calling `ddraw.dll` gets the one of Windows.
- The position of the mouse can be wrong when a game uses DirectDraw and Direct3D 8 or 9 in full screen at the same time.
- Fog and depth bias are slightly off when a game only uses a part of the depth range.
- With `Antialiasing`, games for Direct3D 9 get no depth textures, which some of them need for shadows.
- `MaxFPS` does not hold back a DirectDraw game which copies its picture to the screen in small pieces or with GDI.
- The waiting for the monitor needs Windows 10 from version 1803 on.

## License

Everybody may use, change and share Rastermancer under the terms of the [MIT license](LICENSE).
