# Reverse-engineering notes

Addresses are for **LEGO Pirates of the Caribbean: The Video Game**, Steam, `LEGOPirates.exe` 1.1.0.0 (built
2011-05-27, image base `0x400000`). No symbols; meanings are inferred from code and live experiments. Work done on
Linux (Steam, Proton) with the game running; every visible change was checked in-game by a human player.

## 1. Setup

- The exe has a `.bind` section: **SteamStub**. `.text` is encrypted on disk and decrypted at start.
  `tools/research/dump_text.py PID EXE OUT` copies the decrypted `.text`, `.rdata` and `.data` from the running game
  into a copy of the exe (section-table based), which was then imported into Ghidra
  (`GHIDRA_HEADLESS_MAXMEM=8G`; `tools/ghidra/Decomp.java` decompiles given addresses).
- A TT Games "Patch Installer" (2011-06-13) found online embeds a retail `LEGOPirates.exe` 1.1.0.0 built 2011-06-07
  with the disc version's protection; it looks up the retail install and is not meant for Steam. This work targets
  the Steam exe.

## 2. Aspect ratio in this engine

Same family as The Complete Saga:
- Aspect option at `[0xDB7840 + 0x430]` (getter `FUN_0052d5e0`; returns 3 if `[0xF46070] == 1`): 0 4:3, 1 16:9,
  2 16:10, 3 from the screen. With 3, the ratio getter `0x416980` returns the real ratio (device `+0x630`, also at
  `[0xF46540]`).
- 13 callers of that getter scale UI by (4/3)/ratio horizontally and 0.875 vertically (e.g. `0x420351`, `0x7CE8DE`,
  `0x7D09CC` = the character select grid layout, `0x9214CD`, `0x964120`).
- World camera structs (static copies at `0xE06F18`, `0xE58F28`, ...): field of view at `+0x08` from the start of
  `{..., 1.0, fov, 0, aspect, near 0.14, far 255}`, so `[0xE06F20]` = fov and `[0xE06F28]` = aspect (1/ratio).
  The fov depends on the screen shape: 16:9 0.65625, 21:9 0.5859, 32:9 0.5156.

## 3. Flying studs

How it was found:
1. The stud counter was found by value (62280 → 62480 after collecting): `[0x380B660]`.
2. A hardware write watchpoint on it (`tools/research/watch_multi.py`) gave the writer `0x6B1BD1`, reached from the
   stud's arrival callback `FUN_00729810`, called by a generic object event dispatcher `FUN_007e3280` (callbacks at
   object `+0xC4/+0xC8/+0xD4`). `FUN_00729810` only adds the value and plays sounds: the stud object itself flies.
3. A breakpoint at `0x729810` (`tools/research/catch_stud.py`) captured stud objects: **0xE0-byte records with the
   same layout as LEGO Star Wars II's flying effects, shifted by 0x10**:

   | Field | LSW II | Pirates |
   |---|---|---|
   | world start | `+0x24` | `+0x34` |
   | HUD target | `+0x30` | `+0x40` |
   | world start copy | `+0x3C` | `+0x4C` |
   | start in camera units (x, y) | `+0x48` | `+0x58`, `+0x5C` |
   | start size | `+0x60` | `+0x70` |
   | flags (`0x12D` = stud) | `+0x7C` | `+0x90` (e.g. `0x0072012D`) |
   | arrival callback | | `+0xD4` = `0x729810` |

   The LSW II byte patterns were not found because of the shifted offsets and different compiler output.
4. A hardware watchpoint on `+0x58` of recently freed records found the writer `0x462A18` (point × matrix,
   `FUN_00462970`), called from **`FUN_007e3590`** (esi = record): start x/y into `+0x58/+0x5C`, then a second
   projected point gives the size into `+0x70` (`0x7E3695`). Every path ends at **`0x7E3698`**
   `test byte [esi+0x90], 2` (`f6 86 90 00 00 00 02`), followed by a `jne`.

Tuning, then the formula:
- Live hook at `0x7E3698` (`tools/research/stud_flight_live.py`, cave in the zero-filled `.text` slack
  `0xA31800`). Scaling x and size (Kx) and y (Ky), tuned by eye: 3840x1080 Kx 1.54, Ky 0.75; 2560x1080 Kx 1.17,
  Ky 0.88. K = 2.0 or 2.667 (16:9 or 4:3 HUD assumptions on x only) were wrong.
- Kx / Ky ≈ ratio / (16/9) at both points: the HUD is a 16:9 space. Ky is the ratio of the world and HUD vertical
  scales: with fov_hud = 0.65625, **Ky = tan(fov_world/2) / tan(0.65625/2)**, **Kx = Ky × ratio / (16/9)**.
  Predicted 1.182/0.886 (21:9) and 1.549/0.775 (32:9), confirmed by the user; at 16:9 both are 1.0, also confirmed.
- Pitfall: right after a resolution change the camera copies are stale for a moment (one read gave the 32:9 fov at
  16:9, and the stud jumped). The mod computes the factors for every stud from the live values.

## 4. Open items

- **Character select** (`FUN_007d09cc` lays out the grid; spacing uses (4/3)/ratio and 0.875): icons too large and
  overlapping at 32:9.
- **HUD** too large and cut at the top at 32:9; portrait and counter spread to the screen sides.
- **Stud counter number below its coin**, also at 21:9 (text and icon placed in different spaces; see TrilogyTweaks'
  text-width fix for LSW II).
- Globals that change by exactly 1.5x between 3840x1080 and 2560x1080 (camera aspect copies, text x scale
  `[0xC9AFA0]` = (4/3)/ratio written at `0x49D6B4`, the grid at `0xF7671C/0xF76724`); `0xE06FCC`, `0xF7DC80`,
  `0xF53880` change every frame and are not a UI scale.
- **Stutter**: not yet investigated (see StutterFix for the methods used in The Complete Saga).

## 4b. HUD findings so far (not fixed)

- The HUD is NOT drawn with the world camera: forcing the world FOV to 0.65625 at 32:9 made the world flicker between
  two zooms while the HUD did not change. Per-viewport camera params live at `0x3811028` (stride `0x2C4`).
- HUD layout table at `0xE25140` (scale per axis at `0xE25148`/`0xE2514C` = 1.0, then per-player blocks of `0x6C`
  bytes from `0xE25158`: P1 top-left -0.775, 0.745, ...). Drawn by `FUN_009467c0`; each element through
  `FUN_007c4350` -> `FUN_006ce180` (icons) / `FUN_006d97b0` (character head) at a camera-space position and a fixed
  size. Sizes and positions are constant, so the growth at 32:9 comes from the HUD projection set by the renderer.
- Next: find that projection (compare candidate 4x4 matrices at 32:9 and 16:9, or read the active projection when
  `FUN_006ce180` runs).

## 5. Tools

| File | Purpose |
|---|---|
| `tools/research/dump_text.py PID EXE OUT` | Copy decrypted sections from the running game into an exe copy. |
| `tools/research/watch_multi.py` | gdb: hardware write watchpoints on up to 4 addresses, logs writer and stack. |
| `tools/research/catch_stud.py` | gdb: breakpoint on the stud arrival callback, dumps the stud record. |
| `tools/research/stud_flight_live.py PID apply K [KY] \| k \| ky \| revert \| status` | Flying-stud fix, live. |
| `tools/ghidra/Decomp.java` | Headless Ghidra post-script. |

Never commit game executables or dumps.
