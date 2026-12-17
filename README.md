# Beautiful Katamari PC

Unofficial native Windows recompilation of Beautiful Katamari using ReXGlue SDK 0.15.0.

## v0.11.0-alpha

- Migrated to ReXGlue SDK 0.15.0.
- Migrated to DX12.
- Integrated standalone installation wizard.
- RecompLauncher Easy Setup support.
- Support for all seven Xbox LIVE DLC packages (DLC Maps).
- Fixed DLC stage dispatch crashes.
- Improved game timing and world map pacing.
- Selectable 60, 90 and 120 FPS.
- Independent VSync control.
- Resolution scaling and anisotropic filtering.
- Volume and mute controls.
- In-game performance overlay.

## Installation

1. Download the Windows x64 ZIP from Releases.
2. Extract the entire archive into a writable folder.
3. Run beautiful_katamari.exe.
4. Select your extracted USA game folder.
5. Optionally select your original Xbox LIVE DLC packages.

Keep all runtime DLLs alongside the executable.

To reopen installation, run `beautiful_katamari.exe --standalone-setup`.

## If you get a firewall pop up if you want to accept network access or not just press on no,that was for the multiplayer that the old port that I took from had.
## And as a warning please don't mix the game files with the dlcs,keep them both in separate folders and don't extract the dlcs either,keep them in their original xbox live dlc package.
## And one more warning is that u might observe that loading screens when u go into a map might be a bit faster on 90-120 fps but gameplay itself its fine.

## Controls

- F4 - PC settings
- F6 - Performance overlay
- F8 - Advanced settings

## Performance

The default is 60 FPS with VSync enabled. Gameplay supports up to 120 FPS. The world map is limited to 60 FPS to preserve its intended speed.

## Building

See BUILD.md for compilation instructions.

## Credits

- Original recompilation project by elfhuo-Github
- ReXGlue SDK contributors
- Xenia contributors

## Disclaimer

This is an unofficial fan project. You must provide your own compatible game files and optional DLC. No original game assets are distributed.
