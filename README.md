# MOTHER 3 Recomp

MOTHER 3 for Windows, Linux and Android, built with gbarecomp and recomp-ui.
Bring your own ROM and game files.

## Download

| Platform | Version | Download |
| --- | --- | --- |
| **Windows x64, HD Remaster** | 2.1.0 | [Windows ZIP](https://github.com/josiahg2502-glitch/Mother3Recomp/releases/download/v2.1.0/Mother3Recomp-v2.1.0-windows-x64.zip) |
| Linux x86_64 / Steam Deck | 1.0.8 | [Linux archive](https://github.com/josiahg2502-glitch/Mother3Recomp/releases/download/v1.0.8/Mother3Recomp-v1.0.8-linux-x86_64.tar.gz) |
| Android (ARM64 and x86_64) | 1.0.8 | [Android APK](https://github.com/josiahg2502-glitch/Mother3Recomp/releases/download/v1.0.8/Mother3Recomp-v1.0.8-android.apk) |

**v2.1.0, for Windows:** the HD Remaster, now closer to the original: its own colors and sprites are the standard, and three art styles to choose from. Towns, fields, rooms, battles and menus in HD, eight languages built in, bonus features on the title and START menus, save anywhere, and the 2006 look one button away. [What's new](https://github.com/josiahg2502-glitch/Mother3Recomp/releases/tag/v2.1.0)

**v1.0.8, for Linux and Android:** smooth motion at your screen's full refresh rate (144, 165, 240 Hz), save import from other emulators, a newer engine, a MOTHER 3-styled in-game menu, widescreen fixes, the launcher for the Japanese ROM and every translation, and RetroAchievements on Android. [What's new](https://github.com/josiahg2502-glitch/Mother3Recomp/releases/tag/v1.0.8)

## Features

**HD Remaster (Windows, 2.0)**

- Everything in HD and full 16:9, at 540p, 1080p or 4K; the characters keep the game's own sprites. F12 switches to the 2006 look
- Three art styles: Original (the game's own pixels, wider), Faithful (its own colors with soft light) and Vivid (the bold look of 2.0)
- English, Japanese, Spanish, Brazilian Portuguese, German, Italian, Russian and French from one copy of the game, thanks to [the fan translation teams](assets/languages/CREDITS.md)
- Music Room, Scene Theater, Battle Memory, Boss Rush, Combo Practice and more under Bonus Features, on the title menu and in the START menu
- Save anywhere, fast-forward, rewind, battle speed, combo help and photo mode

**Every version**

- MOTHER 3's own launcher: the party walks through the crossroads outside Tazmily, drawn from your ROM (no game art ships); it also handles first-time setup
- On-screen buttons in the game's text match your controller (Xbox, PlayStation or Nintendo) or keyboard
- Controls page for keyboard and controller; the left stick always moves
- Mods: drop `.ips`, `.bps` or `.ups` patches in the `mods` folder and tick them in the launcher
- 16:9 widescreen in the field (drawn from the real map), in battles and in cutscenes
- Window flavors, display, scaling and screen-color options; a Windows bezel built from your ROM
- Built-in high-quality audio mixing

## Screenshots

| MOTHER 3's own launcher | Widescreen in Tazmily |
| --- | --- |
| ![The launcher: the party walks through the crossroads outside Tazmily](docs/screenshots/launcher.png) | ![Tazmily in 16:9](docs/screenshots/widescreen-tazmily.png) |
| **Settings** | **Controls** |
| ![Launcher settings](docs/screenshots/launcher-settings.png) | ![Launcher controls](docs/screenshots/launcher-controls.png) |
| **Widescreen fields** | **Widescreen rooms** |
| ![A field in 16:9](docs/screenshots/widescreen-field.png) | ![A room in 16:9](docs/screenshots/widescreen-interior.png) |
| **Widescreen battles** | **Widescreen cutscenes** |
| ![A battle in 16:9](docs/screenshots/widescreen-battle.png) | ![The opening in 16:9](docs/screenshots/widescreen-opening.png) |

Everything in these pictures is drawn from the player's own ROM; none of it ships with the download.

## Start playing

1. Download and extract your platform's package, or install the Android APK.
2. Open the game; on first launch it asks for your BIOS and ROM (and a translation patch for the Japanese ROM).
3. Choose **Play**.

[Setup, patches and controls](docs/PLAYER-README.md) · [Release history](https://github.com/josiahg2502-glitch/Mother3Recomp/releases) · [Report a problem](https://github.com/josiahg2502-glitch/Mother3Recomp/issues)

## Project status

Released and actively maintained. Project metadata follows the [recomp.board outline](https://recomp.fyi/spec) in [`.recomp.json`](.recomp.json).

Language patches include Spanish; compatibility and speed vary by patch.
HQ Audio mixing is built in and applies automatically to the Japanese ROM and supported fan translations. It changes the game's RNG and moves sound buffers in RAM, so it can be turned off under Settings > HQ audio (Android: the HQ audio switch) for speedruns or RAM tools.
Android has separate controls for system bars, display fill and on-screen buttons. Device-specific performance reports remain under investigation.

[Building from source](docs/BUILDING.md) · [Android source](android/) · [Credits](CREDITS.md) · [License](LICENSE)
