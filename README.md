# Beautiful Katamari PC

**Unofficial Windows x64 recompilation • Vulkan • v0.1.0-alpha**

A Windows-focused derivative of [beautiful-katamari-recomp](https://github.com/elfhuo-Github/beautiful-katamari-recomp), powered by [ReXGlue](https://github.com/rexglue/rexglue-sdk). This project builds a PC executable locally from your own compatible Xbox 360 game files.

## Features

- Windows x64 build with Vulkan graphics.
- Custom in-game settings menu with resolution, graphics and performance options.
- Adjustable host FPS limit and display synchronization.
- Performance overlay with host FPS and frame-time graph.
- Master volume and mute controls.
- Game folder selection with remembered location.
- Fixes for missing menu tiles and looping XMA audio.
- Local-only binding for the game's startup UDP socket.
- Automated source builder using a pinned SDK revision.

## Status

Early alpha. A clean local build and gameplay smoke test have succeeded on a Windows 11 PC with a Ryzen 5 5500, Radeon RX 580 (8 GB) and 32 GB RAM. Full-game completion, other game revisions and broader hardware compatibility have not yet been verified. Host presentation FPS is not necessarily the game's simulation FPS.

## Screenshots

Screenshots from the tested Windows alpha build.

| Save selection | PC settings (F4) |
| :---: | :---: |
| ![Save selection](screenshots/save-selection.webp) | ![PC settings menu](screenshots/pc-settings.webp) |
| **Gameplay** | **Host performance overlay (F6)** |
| ![Gameplay](screenshots/gameplay.webp) | ![Host performance overlay](screenshots/performance-overlay.webp) |

The performance overlay measures host presentation FPS and frame times, not necessarily unique game frames or simulation speed.

## Build requirements

- Windows 10/11 x64 with a Vulkan-capable GPU and driver.
- Visual Studio 2022 Build Tools: Desktop development with C++, MSVC x64 tools and Windows SDK.
- LLVM (clang, clang++, lld-link), Git, Ninja and CMake 3.29 or newer (the pinned SDK may require additional prerequisites).
- Vulkan SDK if required by the SDK configuration.
- Your own compatible extracted game files.

Tested game revision: USA (En,Ja), title ID `4E4D07DC`, media ID `2C479157`, version `0.0.0.4`.

Tested `default.xex` SHA-256:

```text
562E25174593942B4A6425CAE9AFA0E45C64D3711DE58CD1A6772CDD916279F1
```

## Build from source

Clone the repository after obtaining access:

```cmd
git clone https://github.com/AmPulaMica/Beautiful-Katamari-PC.git
cd Beautiful-Katamari-PC
```

Create a `game` folder in the repository root and place your extracted game files inside it, retaining the original directory layout. Required entries include:

```text
game/
  default.xex
  d02.dat
  d03.dat
  d04.dat
  d05.dat
  data/
```

Open **x64 Native Tools Command Prompt for VS 2022**, navigate to the repository root, and run:

```cmd
Build.bat -Jobs 8
```

The builder downloads the pinned ReXGlue SDK and dependencies, applies the local patches, builds the Vulkan runtime, generates the game code and compiles the executable. If Windows blocks script execution, review the script and follow your system's permitted script execution process.

After a successful build, open `out/build/win-amd64-release/` and run `beautiful_katamari.exe`. Select your game folder if prompted. Keep the two runtime DLLs alongside the executable.

If a build fails, retain the first error message. Do not ignore a failed patch or substitute an untested SDK revision.

## Controls and settings

| Shortcut | Function |
| --- | --- |
| F4 | PC settings |
| F6 | Host performance overlay |
| F8 | Advanced SDK settings |

Some graphics settings require a restart. Default user data is stored in `Documents/beautiful_katamari/`. Controller support is provided by the runtime.

## Reporting issues

Include your Windows version, CPU, GPU, graphics driver, game revision, build commit and steps to reproduce the issue. For build failures, include the first error message. Remove personal paths and other private information from logs. Do not attach game files or generated guest code.

## Credits and licensing

- [Original Beautiful Katamari recompilation project](https://github.com/elfhuo-Github/beautiful-katamari-recomp).
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and Xenia contributors.
- Bandai Namco and the original game developers.

The upstream project license is preserved in [LICENSE](LICENSE); ReXGlue's notice is in [licenses/ReXGlue.txt](licenses/ReXGlue.txt). SDK dependencies retain their respective licenses. The local patches do not change the rights in the original game. FFmpeg and libmspack have additional obligations for binary redistribution; see [FFmpeg's licensing guidance](https://ffmpeg.org/legal.html).

This is an unofficial project, not affiliated with or endorsed by the game's rights holders. No game files or generated guest code are included in this repository. The source builder does not establish permission to redistribute compiled translations of the game or establish binary redistribution compliance.
