# pirates-tweaks

> **Made with AI.** All the technical work in this repository was done by Claude, Anthropic's AI assistant: the
> reverse engineering, the code and the documentation. We worked on the live game together: I tested every step and
> decided how it had to turn out, and the result is what I was after. I did not review the code in detail; I am a
> programmer, but not a specialist in low-level/x86 or game modding. That is why I left everything needed to check,
> rebuild or improve the work here, in case someone with that experience wants to review it or take it further. See
> [docs/RESEARCH.md](docs/RESEARCH.md).

**English** · [Español](README.es.md)

**pirates-tweaks** fixes **LEGO Pirates of the Caribbean: The Video Game** (PC, Steam version, `LEGOPirates.exe`
1.1.0.0) on wide screens from 16:9 up to 32:9, and removes the stutter above 60 fps.

## What it fixes

### Wide screens

Tested by the author at 3840x1080 (32:9), 2560x1080 (21:9) and 1920x1080 (16:9).

| Problem | With pirates-tweaks |
|---|---|
| HUD (portraits, hearts, counters, texts) too large and cut at the top on wide screens; the counter's number below its coin | Same size as at 16:9, the player groups pushed towards the screen sides |
| Collected studs jump before they fly to the counter | They fly from where they were to the coin |
| Dock (hub) stud counter: coins on top of the digits | Coin, digits, coin |
| Dock chapter panel and pause screen: bottle and compass beside their counters | Above their counters |
| 100% stud bar cut at the top | Visible, centred |
| Character select (dock, free play) and the story mode character wheel: icons too large and overlapping, animations jumping | Laid out as at 16:9, smooth animations |
| Story levels, "find these characters/objects" row at the top: too high, cut at the top and overlapping | As at 16:9 |
| Dock, counter over the bottles (minikits) area: drifted towards the centre as the character got closer | Fixed over the bottles |
| Dock, gold bricks counters (for example "17/24" on the beach): drifted towards the centre as the character got closer | Fixed over the bricks |
| Character hidden behind scenery: its tile drifted away from the arrow over it as the camera moved, and shrank with the FOV | Above the arrow, as at 16:9, same size with any FOV |
| End of a level, results screen: the players' portrait, coin and counter at the top cut off and out of place | In a row as at 16:9 |
| Jack's compass: the wheel to choose what to search for ended far to the side of the character and flattened | Next to the character, round, as at 16:9 |
| Floating portraits (character to buy, the donkey's carrot) follow the player instead of staying over their object | Fixed over their object |
| Auto-aim: cursor and target out of step | The target locks as in the original game |

Optional: **camera field of view** multipliers (see Settings), one for playing, one for cutscenes and one for the title
screen. On wide screens the game narrows the vertical view, and a value like 1.2 shows more of the level. The HUD and
effects follow it; menus, texts and loading screens keep their size.

Not supported: screens wider than 32:9 (the levels are not modelled that far to the sides). Screens narrower than 16:9
are left as the game draws them.

### Stuttering

> [!NOTE]
> **The hitches have nothing to do with the frame rate itself**, but with how the game works inside: its frame limiter
> lowers its target while something loads. That is what the mod fixes. In this game the drop is to 60 fps, so if you
> play at 60 you do not notice it; above that it happens at any rate, be it 75, 200 or 400, and the higher the rate,
> the more you notice it.
>
> Tested between 60 and 120 fps. At higher rates it should work just the same, as long as the game supports them: we
> know of no documented limit, and if some very high rate causes problems, that will depend on the game and not on
> this fix.

#### Hitches when walking between areas

When you walk between areas (the dock, some levels, the loading transitions), the game loads the next one in the
background. Meanwhile **its frame limiter stayed at 60**, so the game dropped to 60 again and again and climbed back
up.

With pirates-tweaks the limiter keeps its target while loading. Loading works just the same; the game simply no longer
slows down meanwhile.

## Planned

An option to choose how far towards the screen edges the HUD groups go (portraits, hearts, counters). On very
wide screens they sit far apart, and some players prefer them closer to the centre.

## Store versions

The goal is for it to work with both the **Steam** and the **GOG** versions. For now it has only been tested with the
Steam one. The GOG version usually ships the same game without Steam's protection, but its executable is not
necessarily identical, so that is still to be checked. If the mod does not recognise the executable, it changes
nothing and says so in the log.

For any other version, the code is open: the addresses and how each one was found are in
[docs/RESEARCH.md](docs/RESEARCH.md), so it can be adapted, by hand or with the help of an AI.

**Pending:** make the mod find the code it fixes by its shape (its byte "fingerprint") instead of using fixed
positions in the executable, so it works with other builds of the game, such as GOG's, without being adapted. It is
already done in [indy-adventures-tweaks](https://github.com/MathiusSolis/indy-adventures-tweaks).

## Installation

Download `PiratesTweaks-1.0.zip` from the [latest release](https://github.com/MathiusSolis/pirates-tweaks/releases/latest). You can also build it yourself (see
[Building from source](#building-from-source)).

Requirements:
- The **Steam** version, `LEGOPirates.exe` 1.1.0.0. Other versions are detected and left alone (see the log).
- An ASI loader, not included in the zip: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/latest), the 32-bit build
  ([direct download](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/latest/download/Ultimate-ASI-Loader.zip)). Its `dinput8.dll` goes in the game folder (the game loads
  DirectInput 8); if the file has another name, rename it to **`dinput8.dll`**.
- In the game's options, the aspect ratio must be the automatic one (from the screen), the default, unless you set
  one with `AspectRatio`.

Steps:
1. Copy `dinput8.dll`, `PiratesTweaks.asi` and `PiratesTweaks.ini` into the game folder, next to `LEGOPirates.exe`.
   On Linux, copy `PiratesTweaks-launch.sh` too.
2. **Linux / Steam Deck (Proton):** use the script as the Steam launch option, with the path of the game folder:
   ```
   "/path/to/the/game/folder/PiratesTweaks-launch.sh" %command%
   ```
   The script does two things: it tells Wine to use the `dinput8.dll` in the folder (without that the mod does not
   load) and, if you set a `Resolution` in the `.ini`, it adds it to Proton's list of resolutions. Proton only offers
   its own list in full screen, so without the script a resolution like 2560x720 cannot be used. If you would rather
   not use the script, `WINEDLLOVERRIDES="dinput8=n,b" %command%` is enough, but you only get the resolutions Proton
   already offers.
3. Start the game. `PiratesTweaks.log` appears next to the `.asi`, for example:
   ```
   PiratesTweaks 1.0
   Resolution: 3840x1080 (game setting), desktop 3840x1080
   Menu: "Pirates Tweaks" row added to the pause menu
   Title menu: "Pirates Tweaks" entry added to the title screen menu
   Camera field of view: gameplay x1.00, cutscenes x1.00, title screen x1.00
   Installed: wide-screen HUD, menus and effects (16:9..32:9), stutter fix (frame limiter)
   Screen ratio 3.5556: wide-screen fixes on
   ```

The screen shape is read from the game all the time, so changing the resolution in game needs no restart. To
uninstall, delete `PiratesTweaks.asi`.

## In-game menu

The mod's options are in the **game's own menus**: choose **Pirates Tweaks** in the title screen menu (below Options)
or in the pause menu (just before the last row). It opens a page of the game's menu, with the same font, sounds and
controls.

| Option | What it does |
|---|---|
| Fix stutter | Turns the stutter fix on or off. |
| Aspect ratio | `Auto` or a fixed shape: 16:9, 21:9 or 32:9. If you put another one in the `.ini`, for example `2.37`, it shows as it is. |
| Resolution | `Auto` or a wide resolution. On `Auto` it shows the one the game is using. |
| World FOV | Moves the camera out while playing, from 1.00 to 1.50. |
| Cutscene FOV | The same for cutscenes, from 1.00 to 3.00: their cameras are much closer. |
| Title screen FOV | The same for the title screen and its menus, from 1.00 to 3.00. |

Left and right change the value. **Every change applies at once and is saved to the `.ini`**; there is nothing to
accept. If a resolution cannot be applied now (on Linux, one the script has not added to Proton yet), the row says
"restart to apply" and it will be used when you restart the game. The FOV and the picture shape may only be seen once
you return to the game.

## Settings (`PiratesTweaks.ini`)

Everything can also be changed from the in-game menu. The menu and the `.ini` always match: a change in the menu is
written to the file at once, and the file is read when the game starts. If you change the resolution in the game's video
menu, the `.ini` is updated too, so a restart does not bring the old one back.

```ini
[PiratesTweaks]
Resolution = auto
AspectRatio = auto
WorldFOV = 1.0
CutsceneFOV = 1.0
TitleFOV = 1.0
FixStutter = on
```

| Key | Meaning |
|---|---|
| `Resolution` | `auto` (whatever the game has) or `WIDTHxHEIGHT`, e.g. `2560x720`. Used only if it fits the screen and the system offers it; otherwise the game starts with its own and the `.ini` is left alone. So if you unplug an external monitor, the game does not stay on a resolution the screen cannot show. |
| `AspectRatio` | `auto` (from the resolution) or a fixed shape: `16:9`, `21:9`, `32:9`, any `width:height`, or a number such as `2.37`. `21:9` is 64:27, the real shape of 2560x1080 and 5120x2160 monitors. |
| `WorldFOV` | Camera field of view multiplier while playing, 0.5 to 2.0 (the menu offers 1.00 to 1.50). `1.0` = the game's camera. Higher values move the view out. It depends on taste and on the screen's physical height: 1.2 suits a 32:9 screen of 1080 pixels height, and a taller screen of the same shape may need nothing. |
| `CutsceneFOV` | The same for cutscenes, 0.5 to 3.0. |
| `TitleFOV` | The same for the title screen and its menus, 0.5 to 3.0. |
| `FixStutter` | `on` (default): the game keeps its frame rate while it preloads the next area. `off`: as the original game. |

A `[Debug]` section with `LogCameras = on` lists in the log the cameras the game draws with, once per second. It is
only for bug reports and development, and the log keeps growing while it is on.

## Building from source

On Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc python
make          # builds PiratesTweaks.asi
make dist     # dist/PiratesTweaks-1.0.zip: PiratesTweaks.asi, PiratesTweaks.ini, PiratesTweaks-launch.sh, README.md, README.es.md, LICENSE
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
- Menu: in the pause menu the row is drawn in the game's pause page (id 2), before its last row, and opens a page of
  our own appended to the game's page table. That page reads the same left, right, select and back flags the game uses,
  so the controls are the game's. The title screen menus are another system (widgets): there the mod adds a new entry
  with the game's own functions, a copy of "Options", and it opens the same page.
- FOV: every camera's projection is built in one place. The mod multiplies the field of view there, only for the
  cameras that draw the 3D scene, and picks the value from two game flags: title screen and cutscene playing.
- Stutter: while the next area is preloaded, the frame limiter changed its target to 60 fps. One byte removes that.
- The fixes were first tested live on the running game; the mod writes the same code (`src/caves.h`, generated by
  `tools/research/dump_caves.py`) into the empty end of the executable's code section, and recomputes the correction
  factors each time the game sets its world camera. The code is decrypted at start (SteamStub): the mod waits for the
  original bytes before patching and patches nothing if they never match.

Details in [docs/RESEARCH.md](docs/RESEARCH.md).

## Bugs and contributing

If you find a bug, something that does not work well or a new problem in the game, for example at high frame rates, open
an [issue](https://github.com/MathiusSolis/pirates-tweaks/issues) in this repository. It helps a lot to say:
- in which level it happens, and when;
- your frame rate, and whether you play on Windows or Linux;
- whether it also happens without the mod;
- the mod's log file (`PiratesTweaks.log`).

If you want to fix it yourself, pull requests are welcome. The idea is to gather the improvements here, so that they
are useful to everyone.

## Related

The same kind of fixes for other LEGO games:
- LEGO Star Wars: The Complete Saga: [complete-tweaks](https://github.com/MathiusSolis/complete-tweaks).
- LEGO Star Wars II: [trilogy-tweaks](https://github.com/MathiusSolis/trilogy-tweaks).
- LEGO Star Wars (2005): [lsw-tweaks](https://github.com/MathiusSolis/lsw-tweaks).
- LEGO Indiana Jones: The Original Adventures: [indy-tweaks](https://github.com/MathiusSolis/indy-tweaks).
- LEGO Indiana Jones 2: The Adventure Continues: [indy-adventures-tweaks](https://github.com/MathiusSolis/indy-adventures-tweaks).
- LEGO Batman 2: DC Super Heroes: [lego-batman2-tweaks](https://github.com/MathiusSolis/lego-batman2-tweaks).
- The LEGO Movie Videogame: [lego-movie-tweaks](https://github.com/MathiusSolis/lego-movie-tweaks).
- LEGO Jurassic World: [lego-jurassic-world-tweaks](https://github.com/MathiusSolis/lego-jurassic-world-tweaks).
- LEGO Marvel's Avengers: [lego-marvel-avengers-tweaks](https://github.com/MathiusSolis/lego-marvel-avengers-tweaks).
- LEGO Marvel Super Heroes: [lego-marvel-super-heroes-tweaks](https://github.com/MathiusSolis/lego-marvel-super-heroes-tweaks).
- LEGO Harry Potter: Years 5-7: [lego-harry-potter-years-5-7-tweaks](https://github.com/MathiusSolis/lego-harry-potter-years-5-7-tweaks).
- LEGO Harry Potter Collection: [lego-harry-potter-collection-tweaks](https://github.com/MathiusSolis/lego-harry-potter-collection-tweaks).

## Credits

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG.
- [SagaTweaks](https://github.com/rootBrz/SagaTweaks) by rootBrz (GPL-3.0), for LEGO Star Wars: The Complete Saga: the
  native menu follows its method.
- Tools: Ghidra, capstone, gdb, perf, GNU binutils / MinGW-w64.

## License

GPL-3.0-only, see [LICENSE](LICENSE). LEGO, Pirates of the Caribbean and the game belong to their respective owners.
This repository contains no game files.
