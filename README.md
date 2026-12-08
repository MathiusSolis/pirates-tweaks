# pirates-tweaks

> **Made with AI.** The reverse engineering, the patch and this documentation were done by an AI assistant
> (Claude, by Anthropic), working on the game live with the author. The author tested every step in the game and
> decided how the result should look. He is a programmer, but not a specialist in low-level/x86 or game modding.
> Everything needed to check, rebuild or improve the work is in this repository, so someone with that experience can
> verify it or take it further. See [docs/RESEARCH.md](docs/RESEARCH.md).

**English** · [Español](README.es.md)

**pirates-tweaks** fixes **LEGO Pirates of the Caribbean: The Video Game** (PC, Steam version, `LEGOPirates.exe`
1.1.0.0) on wide screens from 16:9 up to 32:9, and removes the stutter above 60 fps.

## What it fixes

Tested by the author at 3840x1080 (32:9), 2560x1080 (21:9) and 1920x1080 (16:9).

| Problem | With pirates-tweaks |
|---|---|
| HUD (portraits, hearts, counters, texts) too large and cut at the top on wide screens; the counter's number below its coin | Same size as at 16:9, the player groups pushed towards the screen sides |
| Collected studs jump before they fly to the counter | They fly from where they were to the coin |
| Dock (hub) stud counter: coins on top of the digits | Coin, digits, coin |
| Dock chapter panel and pause screen: bottle and compass beside their counters | Above their counters |
| 100% stud bar cut at the top | Visible, centred |
| Character select (dock, free play) and the story mode character wheel: icons too large and overlapping, animations jumping | Laid out as at 16:9, smooth animations |
| Floating portraits (character to buy, the donkey's carrot) follow the player instead of staying over their object | Fixed over their object |
| Auto-aim: cursor and target out of step | The target locks as in the original game |
| **Stutter** above 60 fps when walking between areas (dock, some levels, loading transitions): the game capped itself to 60 fps during every area preload | Smooth at any frame rate |

Optional: a **camera field of view** multiplier (see Settings). On wide screens the game narrows the vertical view, and
a value like 1.2 shows more of the level. The HUD and effects follow it.

Not supported: screens wider than 32:9 (the levels are not modelled that far to the sides). Screens narrower than 16:9
are left as the game draws them.

## Known issues

These problems are still open on wide screens and will be fixed later:

- At the end of a chapter, the stud/coin results screen is drawn as it is without the mod: too large, with a broken
  layout.
- Jack Sparrow's compass treasure finder is not centred and goes off the HUD.
- In some levels the "find these characters/objects" icons at the top of the screen are stacked vertically and go off
  the top, instead of sitting in a row.
- In the dock, the text of the bottles (minikits) area does not stay in place: it drifts towards the centre as the
  character gets closer. It is the same thing that used to happen with the key prompt for buying a character.
- The same happens in the dock with the gold bricks counter (for example "4/20", in the beach area): it moves towards
  the centre as the character gets closer.

## Installation

There are no releases to download yet, so for now you have to build it from source (see
[Building from source](#building-from-source)). Ready-to-use releases are planned.

Requirements:
- The **Steam** version, `LEGOPirates.exe` 1.1.0.0. Other versions are detected and left alone (see the log).
- An ASI loader: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), Win32 build, renamed to
  **`dinput8.dll`** (the game loads DirectInput 8).
- In the game's options, the aspect ratio must be the automatic one (from the screen), the default.

Steps:
1. Copy `dinput8.dll`, `PiratesTweaks.asi` and `PiratesTweaks.ini` into the game folder, next to `LEGOPirates.exe`.
2. **Linux / Steam Deck (Proton):** Wine only uses a native `dinput8.dll` if you tell it to. Steam launch options:
   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
   If your resolution is missing from the game's list (Proton offers its own list of fullscreen modes), GE-Proton can
   add it, for example:
   ```
   WINE_FULLSCREEN_FSR=1 WINE_FULLSCREEN_FSR_CUSTOM_MODE=3840x1080 WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
3. Start the game. `PiratesTweaks.log` shows up next to the `.asi`, for example:
   ```
   PiratesTweaks 1.0
   Installed: wide-screen HUD, menus and effects (16:9..32:9), stutter fix (frame limiter)
   Screen ratio 3.5556: wide-screen fixes on
   ```

The screen shape is read from the game continuously, so changing the resolution in the game needs no restart.
To uninstall, delete `PiratesTweaks.asi`.

## Settings (`PiratesTweaks.ini`)

```ini
[PiratesTweaks]
FOV = 1.0
```

| Key | Meaning |
|---|---|
| `FOV` | Camera field of view multiplier, 0.5 to 2.0. `1.0` = the game's camera. Higher values move the view out. The right value depends on taste and on the physical height of the screen: 1.2 suits a 32:9 screen that is 1080 pixels high, while a taller screen of the same shape may not need any. |

## Building from source

On Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc python
make          # builds PiratesTweaks.asi
make dist     # dist/PiratesTweaks-1.0.zip: PiratesTweaks.asi, PiratesTweaks.ini, README.md, LICENSE
```

On other systems any i686 MinGW-w64 toolchain works. All of pirates-tweaks is in `src/piratestweaks.c`.

## How it works (short version)

- The game draws its HUD, menus and on-screen effects as small 3D objects through the **world camera**. On wide screens
  the game narrows that camera's field of view (16:9 0.656, 21:9 0.586, 32:9 0.516 rad), so all of them grew, went off
  screen or drifted away from the thing they belong to. The mod scales them back to their 16:9 look with factors computed
  from the live camera: Ky = tan(fov/2) / tan(0.65625/2) for sizes and heights, Kx = Ky × ratio/(16/9) where the
  game already squeezes widths, and screen-space texts by (16/9)/ratio.
- Each draw function is hooked at its entry and corrects only the callers that need it (selected by return address);
  everything else is left as the game draws it.
- Stutter: while the next area is preloaded, the frame limiter changed its target to 60 fps. One byte removes that.
- The fixes were first tested live on the running game; the mod writes the same code (`src/caves.h`, generated by
  `tools/research/dump_caves.py`) into the empty end of the executable's code section, and a thread updates the
  correction factors. The code is decrypted at start (SteamStub): the mod waits for the original bytes before
  patching and patches nothing if they never match.

Details in [docs/RESEARCH.md](docs/RESEARCH.md).

## Related

The same kind of fixes for other LEGO games:
- LEGO Star Wars: The Complete Saga: [complete-tweaks](https://github.com/MathiusSolis/complete-tweaks).
- LEGO Star Wars II: [trilogy-tweaks](https://github.com/MathiusSolis/trilogy-tweaks).
- LEGO Star Wars (2005): [lsw-tweaks](https://github.com/MathiusSolis/lsw-tweaks).

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG.
- Tools: Ghidra, capstone, gdb, perf, GNU binutils / MinGW-w64.

## License

GPL-3.0-only, see [LICENSE](LICENSE). LEGO, Pirates of the Caribbean and the game belong to their respective owners.
This repository contains no game files.
