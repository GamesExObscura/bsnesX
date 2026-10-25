<p align="center">
  <img src=".assets/bsnesX.png" alt="bsnesX" width="320">
</p>

# bsnesX

bsnesX is a Windows fork of [bsnes](https://github.com/bsnes-emu/bsnes) with Miracle Piano support and quality-of-life changes.

**Download:** the latest zip from [Releases](../../releases). Unzip anywhere and run `bsnesX.exe`. No games or system files are included.

## Features

* Miracle Piano support with a separate mouse- and tablet-touch-enabled keyboard.
* Keyboard layout styled to match the fceuX piano window.
* Game-driven piano audio for title music, demonstrations, lessons, and live keyboard input.
* Keyboard volume control up to 400% and toggleable sustain pedal.
* Resizable, maximizable keyboard window with responsive key sizing.
* Saved window positioning with disconnected-monitor fallback.
* One-second delayed focus return to the main game window.
* Configurable Miracle Piano window hotkey.
* Borderless fullscreen with automatically hidden menus revealed at the top mouse edge.
* Update check: a startup pop-up only when a newer release exists (never during a game), Help > Check for Updates, and a Help setting to turn the startup check off.
* bsnesX -v / --version prints the version for front ends such as LaunchBox.

The update check makes one HTTPS request to GitHub's releases API when bsnesX starts (or when you choose Check for Updates) and sends nothing but the request itself. Turn it off under Help.

## Building

Windows, MinGW-w64 (MSYS2): run `build-native.ps1` from PowerShell. It produces `bsnes/out/bsnesX.exe`.

## License and credits

Licensed under GPL-3.0, as bsnes. Thanks to the bsnes developers for the emulator this is built on.
