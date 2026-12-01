# PiratesTweaks

> **Made with AI.** The reverse engineering, the patch, and this documentation were done by an AI assistant
> (Claude, by Anthropic), working live on the game with the author, who tested every step in-game and decided how
> the result should look. The author is a programmer, but not a low-level/x86 or game modding specialist. Everything
> needed to check, rebuild or improve the work is in this repository, so that someone with that expertise can verify
> it or take it further. See [docs/RESEARCH.md](docs/RESEARCH.md).

Fixes for **LEGO Pirates of the Caribbean: The Video Game** (PC, Steam version, `LEGOPirates.exe` 1.1.0.0) on screens
wider than 16:9.

## Status: work in progress

| Problem on wide screens | State |
|---|---|
| A collected stud **jumps** before it flies to the counter (any screen wider than 16:9) | **Fixed** in this version. Tested at 1920x1080, 2560x1080 and 3840x1080 |
| HUD (portraits, hearts, counters, texts) too large and cut at the top of the screen (32:9) | Solved and tested live at 3840x1080 and 2560x1080, not yet in the `.asi` |
| Hub (dock) stud counter: coins on top of the digits | Solved live, not yet in the `.asi` |
| 100% stud bar cut at the top | Solved live, not yet in the `.asi` |
| Dock chapter panel: bottle and compass beside their counters instead of above | Solved live, not yet in the `.asi` |
| Character select (grid, cursor, animations, free play lineup) and the story mode character wheel | Solved live, not yet in the `.asi` |
| Pause screen bottle; button prompts (compass key, buy, ride), floating portraits (character to buy, the donkey's carrot) and the auto-aim marker and cursor | Solved live, not yet in the `.asi` |
| The stud counter's number is drawn below its coin (inside levels, also at 21:9) | Solved by the HUD fix |
| Stutter above 60 fps in the dock, in some level areas and in loading transitions: the game capped itself to 60 fps during every area preload | Fixed live, not yet in the `.asi` |

The game runs fine above 60 fps; frame rate is not in scope.

Planned option: camera field of view multiplier (zoom out), default 1.0 = original.

## Installation

Requirements:
- The **Steam** version, `LEGOPirates.exe` 1.1.0.0. Other versions are detected and left alone (see the log).
- An ASI loader: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), Win32 build, renamed to
  **`dinput8.dll`** (the game loads DirectInput 8).

Steps:
1. Copy `dinput8.dll` and `PiratesTweaks.asi` into the game folder, next to `LEGOPirates.exe`.
2. **Linux / Steam Deck (Proton):** Wine only uses a native `dinput8.dll` when asked. Steam launch options:
   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
   If your resolution is missing from the game's list (Proton offers its own list of fullscreen modes), GE-Proton can
   add it, for example:
   ```
   WINE_FULLSCREEN_FSR=1 WINE_FULLSCREEN_FSR_CUSTOM_MODE=3840x1080 WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
3. Start the game. `PiratesTweaks.log` appears next to the `.asi` and says `Installed`; the first collected studs are
   logged with the factors used.

To uninstall, delete `PiratesTweaks.asi`. There is nothing to configure.

## Building from source

On Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc python
make          # builds PiratesTweaks.asi
make dist     # dist/PiratesTweaks-0.1.zip: PiratesTweaks.asi, README.md, LICENSE
```

Any i686 MinGW-w64 toolchain works on other systems. The whole mod is `src/piratestweaks.c`.

## How the stud fix works (short version)

- A collected stud flies to the counter. Its start point and size are computed with the **world camera**, but it is
  drawn in the **HUD**, which uses a fixed 16:9 space and the engine's 16:9 field of view (0.65625 rad).
- The game narrows the world camera's field of view as the screen gets wider (16:9 0.65625, 21:9 0.5859, 32:9 0.5156),
  so on wide screens the two do not match and the stud jumped (sideways and down).
- At the end of the start-point function (`0x7E3698`) the mod corrects the start point and size:
  - Ky = tan(world fov / 2) / tan(0.65625 / 2) for the vertical position;
  - Kx = Ky × ratio / (16/9) for the horizontal position and the size.
- The factors are computed for every stud from the live camera, because right after a resolution change the
  camera values are briefly stale. At 16:9 both factors are 1 (the original behaviour).
- The code is decrypted at start (SteamStub): the mod waits for the original bytes before patching.

Details in [docs/RESEARCH.md](docs/RESEARCH.md).

## Related

The same kind of fixes for other LEGO games: StudGrab and StutterFix (LEGO Star Wars: The Complete Saga),
TrilogyTweaks (LEGO Star Wars II), Lego Star Wars (2005) Fix – Widescreen Extra Fix.

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG.
- Tools: Ghidra, capstone, gdb, GNU binutils / MinGW-w64.

## License

GPL-3.0-only, see [LICENSE](LICENSE). LEGO, Pirates of the Caribbean and the game belong to their respective owners.
This repository contains no game files.
