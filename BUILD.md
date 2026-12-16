# Building Beautiful Katamari PC

## Requirements

- Windows x64
- Visual Studio 2022 C++ Build Tools and Windows SDK
- LLVM Clang
- Ninja
- CMake 3.25 or newer
- Python 3.10 or newer
- ReXGlue SDK 0.15.0

## Preparation

Place your extracted USA game files inside the game directory.

Configure REX_SDK to point to the SDK installation and REX_CLI to its code generation executable.

Open the x64 Native Tools Command Prompt for VS 2022.

## Compilation

```cmd
python fix_bk_codegen.py --regenerate
cmake --preset win-amd64-release -DCMAKE_PREFIX_PATH="%%REX_SDK%%"
cmake --build out\build\win-amd64-release --parallel 8
```

The executable is produced in out/build/win-amd64-release.

Always apply fix_bk_codegen.py after regenerating game code to retain DLC dispatch and timing fixes.
