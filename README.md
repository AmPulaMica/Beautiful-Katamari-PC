# Beautiful Katamari PC — source build (v0.1.0-alpha)

Unofficial Windows x64 recompilation project. Based on
[elfhuo-Github/beautiful-katamari-recomp](https://github.com/elfhuo-Github/beautiful-katamari-recomp)
and [ReXGlue](https://github.com/rexglue/rexglue-sdk), with local Windows fixes.
Beautiful Katamari belongs to its respective rights holders. No affiliation
or endorsement is implied.

## Status

Experimental source builder; fresh-checkout validation is still required.
The locally developed Windows build has been tested on one PC. This is
not a guarantee of other hardware compatibility.

## Requirements

- Windows 10/11 x64, Vulkan-compatible graphics driver.
- Visual Studio 2022 Build Tools with Desktop development with C++,
  MSVC x64 tools and Windows SDK.
- LLVM (clang, clang++, lld-link), Git, Ninja and CMake 3.29 or newer
  (the pinned SDK may require additional prerequisites).
- Vulkan SDK if required by the pinned SDK configuration.
- Your own compatible extracted game files. Tested game version:
  USA (En,Ja), title ID 4E4D07DC, media ID 2C479157, version 0.0.0.4.

## Build locally

1. Place your game files in `game/` at the repository root, with
   `default.xex`, `d02.dat` through `d05.dat` and `data/` directly inside.
2. Open **x64 Native Tools Command Prompt for VS 2022**, navigate to the
   repository root, and run `Build.bat`.
3. If PowerShell execution is restricted, review the script and follow
   your system's permitted script execution process.
4. The builder checks out the pinned ReXGlue revision, initializes its
   dependencies, applies the local patches, builds the Vulkan SDK and
   generates the game code from your local executable.
5. The output is under `out/build/win-amd64-release/`. Run
   `beautiful_katamari.exe` and select your game folder when prompted.

Build parallelism defaults to 8. Example: `Build.bat -Jobs 4`.

If the builder fails, retain the first error message. Do not ignore a failed
patch or substitute a different SDK revision without checking compatibility.

## Controls and saves

F4: PC settings. F6: performance overlay. F8: advanced SDK settings.
Controller support is provided by the runtime. Default user data is stored
under the Windows Documents folder in `beautiful_katamari`.

## Credits and licensing

The upstream project license is preserved in `LICENSE`; ReXGlue's notice is
in `licenses/ReXGlue.txt`. Local runtime patches include audio, frame pacing,
performance reporting and loopback binding changes. The upstream SDK
checkout contains its dependency license files. FFmpeg and libmspack require
particular care if distributing compiled runtime binaries. This source
builder does not establish permission to redistribute translated game code
or establish binary redistribution compliance. Review the applicable rights
and licenses before publishing or sharing any compiled output.

Do not commit game data, generated guest code, compiled binaries, personal
configurations, save files, or logs.
