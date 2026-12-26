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

## 4. HUD on wide screens

### 4.1 Cause

The HUD is a set of 3D elements at camera-space positions (portrait ring and head, hearts, coins, character select
icons), **projected with the world camera**. The world projection narrows with the screen shape (32:9: sx/sy
1.0666/3.7925; 16:9: 1.6523/2.9375), so at 32:9 the HUD was ~29% larger and cut at the top. Found with
`tools/research/find_proj.py` (scan memory for perspective matrices at 32:9 and 16:9). A second matrix
(`0xE5E7A0`, fov 0.75) is never recomputed and changing it does nothing; the HUD layout table scales
(`0xE25148/C`) do nothing either.

Correction for a HUD 3D element: x, y and size × **Ky** (= sy_16:9 / sy_world = tan(fov/2)/tan(0.65625/2), the
same Ky as the stud fix). That reproduces the 16:9 HUD inside a centred 16:9 box. HUD **texts** are in screen units:
x × **(16/9)/ratio**, y × 1.

### 4.2 Spread (user choice)

A strict 16:9 box made "Press F2 to start" cover the stud counter, so the corner groups are pushed outward instead of
scaled: 3D elements `x' = Ky·x + copysign(D, x)` with D = 0.85 · Ky · 0.775 (camera units; 0.775 = portrait x),
texts `x' = (16/9)/ratio·x ± T` (screen units). Scaling x by a spread factor instead broke the offsets between
portrait, hearts and name. General form, tuned at 32:9 and confirmed at 21:9: outward shift in screen units
**Sndc = 0.748 · (1 − (16/9)/ratio)**, 3D shift D = Sndc · 1.455 / sx_world (sx_world = 1/(tan(fov/2)·ratio)),
text shift T = Sndc · 0.886 (player 2 side) / 0.866 (player 1 side). At 32:9: D 0.51, T 0.3315/0.324.

### 4.3 Draw paths and what each one gets

All hooks are at function entry and select by **return address** (a sign-based shift applied to every caller split
centred things in two: the 100% stud bar, the character grid, the aim reticle).

| Function | Caller (return) | What | Correction |
|---|---|---|---|
| `FUN_007c4350` (x arg3, y arg4, size arg6) | `0x9475CA`, `0x44FB71`, `0x9570A3`, `0x957123`, `0x923E57`, `0x923ED3` | corner portraits (HUD, character select, free play) | Ky + shift |
| | `0x7D0EC6`, `0x7D11C7`, `0x7D123D` | select grid icons, cursor, player 2 marker | x × Kx, y/size × Ky (layout uses (4/3)/ratio) |
| | `0x403445` | portrait ↔ grid move animation (`FUN_00403160`, esi: x +0x14→+0x18, y +0x1C→+0x20) | each end mapped, lerp with t from y (`asm/asm_anim.s`) |
| | `0x44FDD9` | big centre preview, flies to the portrait | blend from Ky (y 0.375) to HUD (y 0.745) (`asm_blend.s`) |
| | `0x450A0D` | free play lineup (y 0.19), flies to the portrait | blend from x × Kx to HUD above y 0.3 |
| | `0x7BF4ED` | button prompt icon | none |
| | `0x896CF9`, `0x896D84` | story mode character wheel slots | size × Ky (position from the wheel layout below) |
| `FUN_006ce180` (x, y, z, sx, sy, sz) | HUD function `0x9467C0..0x949000` | stud counter coin | Ky + shift |
| | `0x6EB4D0..0x6EB800` (hub counter), `0x9455C0..0x945A00` (100% stud bar) | | Ky, no shift |
| | others (via `7c4350`, prompts, reticle) | | none |
| `FUN_007cd020` (thiscall; +8 x, +0xC y, +0x10 spacing, +0x14 scale) | HUD function | hearts | x/y Ky + shift, spacing Ky, scale untouched |
| `FUN_005af6b0` (text, x, y, 1, sx, sy, sz) | `0x942000..0x949000` | HUD texts (name on switch, "Press F2", counters) | x × (16/9)/ratio ± shift |

Hooking `FUN_006d97b0` (character head) directly crashed: other callers pass other data.

### 4.3b Story mode character wheel

`FUN_00897050` (thiscall) places each wheel slot at centre + (sin · radius x, −cos · radius y); radius x is already
divided by the screen ratio. Hooked at its entry: centre like a HUD portrait (Ky + shift), radius x × Kx, radius y ×
Ky. The slot icons (`7c4350` from `0x896CF9`/`0x896D84`, `6ce180` from `FUN_00896710`) only get size × Ky.

### 4.3c Compass item wheel

Jack's compass (choose what to search for) lays out its wheel with the story wheel's `FUN_00897050`, called from
`FUN_00897da0` (thiscall, `ret 0x44`), which the compass calls at `0x80D4B9`. The story wheel hook placed the centre
like a corner portrait, so the compass wheel ended far to the side. The mod replaces that call with a stub that sets a
flag around it; with the flag set, `0x897050` keeps the game's centre (the wheel is moved next to the character
afterwards) and only scales radius x by Kx and radius y by Ky. The two icons in the middle (ship wheel and pointer,
`6ce180` from `0x80D350`/`0x80D74B`) get size × Ky. Compared with a 1920x1080 capture: same size and shape.

### 4.3d "Find these" row

In story levels the characters or objects to find sit in a row at the top centre. `FUN_007cdb80` (only caller
`0x7CF249`) draws one entry: its ring (`FUN_007cc030` → `6ce180`, ret `0x7CC0B4`) and the head (`6d97b0`, ret
`0x7CDC70`) at x `[esp+0xC]`, y `[esp+0x10]`, sizes `[esp+0x14]`/`[esp+0x18]`. The game lays the row out for the 16:9 HUD
with x already divided by the screen ratio (spacing 0.045 at 32:9, y 0.745, size 0.112). Hooked at the entry: x × Kx,
y and sizes × Ky. Compared with a 1920x1080 capture: same size, spacing and height; it follows the FOV options like the
rest of the HUD.

### 4.3e Hidden character tile

When a character is hidden behind scenery, `FUN_007bf320` draws an arrow over it (text, `FUN_005a8510` from
`0x7BF398`) and the character's tile above the arrow (`7c4350` from `0x7BF4E8`) at the same x; the tile's height offset
and size come from one value. The arrow is in screen units and the tile is a HUD 3D element, so on wide screens the
tile drifted from the arrow as the camera moved (it is the same "x needs Kx" case as the select grid), and it shrank
with the FOV like anything projected with the world camera. Corrections at the two calls: tile x × Kx, y = y0 × Ky +
offset × KF × T, size × KF × T, with y0 the arrow's y (`[edi+4]`) and T = tan(0.65625/2) / tan(fov_game/2) (1 at 16:9,
1.29 at 32:9); arrow size × sqrt(ratio / (16/9)). Compared with 1920x1080 captures at 32:9, FOV 1.0 and 1.4. Scaling
the shared value (the out value of `[[0xF6CE1C]+0x74]`) instead moved size and offset together and did not match.

### 4.3f Results screen

At the end of a level the results screen ("Total studs") shows each player's group at the top with its own code:
portrait `7c4350` from `0x816F55` (in `FUN_00816eb0`, only called by the results routine), coin `6ce180` from
`0x40C7EF`, counter text `5af6b0` from `0x81505A` inside `FUN_00814ff0`. They get the HUD corrections (Ky + shift,
size × Ky; text x × (16/9)/ratio ± text shift). `FUN_00814ff0` also draws many menu texts (ten callers), so its
correction only applies while a flag is set around the players' counter call `0x40C8EA`; the other results call,
`0x40CA93`, draws the centred title (text `0x5C`) and is left alone. Applying it to every call of the function broke
the menu texts; flagging both calls moved the title to the right.

### 4.4 Hub (dock) stud counter

`FUN_006eb4d0` draws the digits at x, then the coins at x ∓ (W·0.5 + gap·size), W = measured text width
`[0xF57640]`, gap `[0xE0D264]`: the same layout as LEGO Star Wars II's cantina counter. W is in screen units, so its
two reads (`0x6EB641`, `0x6EB6E3`) are multiplied by ratio/(16/9). The left/right coin positions are also stored per
player in `[0xF6D1B0]`/`[0xF6D1B4]` (`0x6EB667`, `0x6EB70B`) and copied every frame into the flying stud's target
`+0x40` by `FUN_006bff70`: those stores now write the drawn (Ky-scaled) value, otherwise collected studs flew to the
old position and jumped.

### 4.4b Chapter panel (dock)

Standing at a chapter in the dock shows bottle / stud bar / compass with their counters below. `FUN_00819970` draws
each icon with `FUN_006ce3f0` (3D model: x, y, z, sx, sy, sz; the bottle in three layers from `0x81A370..0x81A4B0`)
and its counter with `FUN_005a8510` at the same x (±0.35). The text is already right; the icons get x × Kx, size × Ky,
y × Ky·0.949, and the right one (compass) −0.01 at 32:9 (scaled with the free side space), tuned by eye
(`panel_live.py`, hook for callers `0x819970..0x81A600`). The stud bar is `FUN_009455c0` (Ky, no shift).

### 4.4c Pause screen bottle and the key under a character to buy

- The pause screen draws its bottle with `FUN_0081b120` (`FUN_006ce3f0` from `0x81B396`), a variant of the chapter
  panel's bottle: same correction (hook range `0x81B120..0x81B500`).
- The floating portrait routine `0x41B740` draws the portrait (`7c4350`, ret `0x41AF1C`) and the key "(K)" under a
  character to buy (`FUN_005a8510`, ret `0x41B146`) at the same x. The record is corrected for the portrait, so the
  key text gets the inverse: x × KF/Kx, y × KF/Ky (KF: field of view change, below).
- The counters floating over a dock area are the same case: text with `FUN_005a8510` at the area's effect record, so
  they get the same inverse. Bottles (minikits) "1/10": called from `0x7E4721` (element routine). Gold bricks counters
  ("17/24", every gold brick pile in the dock): called from `0x6F9A24`.

### 4.5 Flying effect records: studs, auto-aim marker, button prompts

The flying-stud start hook (`0x7E3698`, end of `FUN_007e3590`) runs for every record of the effect table (`0x80`
records of `0xE0`, pointer at `[0xF78ACC]`). The same records draw the auto-aim marker and the button prompts
("(K)" above the character: `FUN_007e4770` draws the text with `FUN_005a8510`). Applying Kx/Ky to all of them made
the prompts follow the character at wide ratios (fixed at 16:9). Kind = flags `[+0x90] & 0xFFF`:

| Kind | Records | Correction |
|---|---|---|
| `0x12D` | studs | Kx/Ky start + target mapping |
| `0x0C7` | auto-aim marker (`0x5010C7`, `0x4110C7`) | same as studs (without it the marker is off the target) |
| `0x087` | button prompts (`0x1087` text with no draw routine, `0x2301087` glyph with routine `0x7BF320`) | none |
| | floating portraits: character to buy (`0x401087`, routine `0x41B740`), donkey's carrot (`0x12011087`, routine `0x40DE80`) | same as studs |

Selector in the hook: skip when the draw routine `+0xD0` is `0x7BF320`, or when there is no routine and bit
`0x400000` is clear; correct everything else.

### 4.5b Flying stud target

For HUD counters the target `+0x40/+0x44` gets the same mapping as the coin (x: Ky + shift, y: Ky), except when it
is 0 (set later) or equal to a hub coin global (already mapped).

### 4.6 Open items


### 4.7 Live patch layout (`.text` slack after `0xA313EA`, all below `0xA32000`)

`0xA31400` 7c4350 dispatcher · `0xA317E0` blend constants, `0xA317F0` 0.6 · `0xA31800` stud cave · `0xA318F0`
Kx/Ky · `0xA319E8..` HUD factors (`0xA319EC` shift, `0xA319F0` size Ky, `0xA319F4` position Ky, `0xA319F8` text x)
· `0xA31A70` text shift P2/P1, `0xA31A78` text y · `0xA31A80` text hook · `0xA31B00` hearts · `0xA31C00` W stub,
`0xA31C20/40` hub target stubs, `0xA31CF0` W factor · `0xA31D00` 6ce180 dispatcher · `0xA31F00` prompt test.
Lesson: a cave that grew into a factor slot crashed the game; keep the map.

## 4.8 Camera field of view (option)

The gameplay camera's vertical field of view is **(1/ratio + 0.75) × 0.5** (`0x7F8D80`, `0x7F9EA0`; the `× 0.5` at
`0x7F8D9B` / `0x7F9EB5`): 0.656 at 16:9, 0.586 at 21:9, 0.516 at 32:9, so wide screens see less vertically. A
multiplier on that value zooms the camera out (`fovmul_live.py`; tested ×1.15 to ×1.4 at 32:9). `[0xE06F20]`
follows it, and every HUD factor is computed from the live value, so the HUD keeps its size. With KF = tan(fov/2) / tan(fov_game/2) (fov_game = the
game's own value, KF = 1 with the multiplier at 1), tested at 32:9 with ×1.0 and ×1.4:
- button prompts follow the camera by themselves: no correction;
- studs and the auto-aim marker: Kx/Ky computed from the live fov (as always);
- auto-aim cursor (`6ce180`, ret `0x70E5CF`): x × ratio/(16/9) × KF, y × KF. Even with the original camera the cursor
  needs x × ratio/(16/9): without it the target locked too early at wide ratios;
- auto-aim arrows (`6ce180`, ret `0x410904`): size × KF².
Reference: in the original game (16:9, no patch) the arrows appear when the cursor is about half over the object.
INI option, default 1.0 (taste and screen height; the author prefers ×1.2 on a 32:9 1080p-tall screen). `0x81F050` writes another camera that is not the visible one.
The game's own aspect option must be "screen": with "16:9" the camera uses the 16:9 fov at any resolution.

## 5. Stutter

### 5.1 Area preloads slow the game down (fixed)

Found at the dock beach with `tools/research/stutter/record2.sh` (perf + non-intrusive PE stacks, from the complete-tweaks
work): two loader threads spike every 1-2 s while the player walks, and the main thread keeps running.
- The level streams its neighbour areas: `FUN_007cadd0` (every frame) asks `FUN_007c8520` for the nearest exit
  (`FUN_00732620` builds the exit list, distance at entry `+4`, exit index `+0x14`) and preloads that exit's area on a
  thread (`FUN_007cacf0`) into the one spare area buffer (`[0xF766F0]` / `+0x580`, current area `[0xF76554]`, flags
  `+4`, id `+8`; in-flight exit `[0xF76548]`). On the beach the player really walks from one exit to the other, so
  the two neighbour areas are loaded in turn (gdb trace of `FUN_007f0e90`: the same ~25 object types every 1-2 s).
- The slowdown is not the loading itself: the frame limiter `FUN_00477850` changes its target to **60 fps** (30 when
  `[0xF457D4] < 6`) while the loader is busy (`[0xE55A60]`), eased in with a 0.15 factor. Above 60 fps every preload
  drops the frame rate (120 -> ~80); with a 60 fps cap nothing is visible.
- **Fix**: `0x477904` `je` -> `jmp` (`74 31` -> `eb 31`): the loader no longer changes the target. Checked at 120 fps
  by the user: the three dock spots (left, central beach, right), the level that stuttered in some areas, and the
  loading transitions (entering a level, returning to the dock with the character icons animation) are now smooth.
- A distance hysteresis like complete-tweaks' (`stutter/hyst_live.py`, `asm/asm_hyst.s`, hook `0x7328A4`) keeps the
  buffered exit while standing still, but does not help when walking and is not needed with the limiter fix. Note:
  `0x7328AE` is a jump target inside that loop; a first hook covering it crashed the game.

## 6. The mod (`src/piratestweaks.c`)

- `src/caves.h` is generated by `tools/research/dump_caves.py` from the running game with every live patch applied
  at FOV 1.0 (`tools/research/apply_all.sh`): the cave block `0xA31400..0xA32000` byte for byte, and the 13 hook sites
  with their original and patched bytes. The live scripts remain the source of the cave code.
- At start the mod waits until every site holds its original bytes (SteamStub), checks that the block is empty,
  makes it writable (it also holds the factor slots), copies it and sets the hooks. The FOV options are applied
  where each camera's projection is built (7.3); the first versions changed the `* 0.5` of the gameplay camera's fov
  formula (`0x7F8D9B`, `0x7F9EB5`) instead.
- The factors are recomputed from the camera (`[0xE06F28]` aspect, `[0xE06F20]` fov) each time the game copies a camera
  into the world camera (hook on `0x493BE0`, only when the destination is `0xE06EE0` and the values changed), so
  resolution changes and cutscene cameras need nothing else. The ratio is the camera's own: with the game's aspect option set to
  16:9 the game draws 16:9 and the mod corrects nothing. Outside 16:9..32:9 the factors are neutral (logged).

## 7. Settings and in-game menu (1.1)

- **Resolution at start-up**: the game reads `ScreenWidth`/`ScreenHeight` from
  `%APPDATA%\DisneyInteractiveStudios\LEGOPirates\pcconfig.txt` after the DLL is loaded. The mod rewrites them when
  `Resolution` fits the desktop and `EnumDisplaySettings` offers it; with `auto` only when the game's own value no
  longer fits or is not offered. Under Proton the "desktop" is the current mode, and full-screen modes come from
  Proton's list: `PiratesTweaks-launch.sh` reads `Resolution` and sets `WINE_FULLSCREEN_FSR_CUSTOM_MODE` (one mode).
  Without it, an unlisted mode makes the game fall back to the nearest one (tested: 2560x720 -> 2560x1080).
- **Aspect ratio**: the ratio getter `0x416980` (thiscall) is replaced by `fld dword [ratio]; ret` when forced.
- **Factors follow the camera**: instead of a polling thread, a hook at `FUN_00493be0` (copies a camera; the world
  camera's destination is `0xE06EE0`) recomputes them when its fov or aspect changes.
- **Runtime resolution**: display object `0xF45F10`: mode list `[0xF4652C]` (count `[0xF46528]`, 16-byte entries
  width, height, refresh, format), mode in use `[0xF46530]`, video menu selection `[0xF46574]`. The video menu applies
  with `FUN_00535a10(display, 1)`: it takes the selection, sets the size and resets the device. The mod's page sets the
  selection and calls it; a change made in the video menu is seen at the next camera change and written to the INI.
  **Crash and fix**: `0x535A10` is **thiscall with one argument** (the game does `push 1; mov ecx,0xF45F10;
  call 0x535A10` at `0x5A9561`, and the function returns with `ret 4`). Called without the argument, the stack was left
  4 bytes off and the game crashed after a resolution change. Calling it from a menu page's update is fine: the game's
  video menu does the same.
- **Stutter fix toggle**: the byte at `0x477904` (`74` original, `EB` fixed).

### 7.1 Native menu (pause)

A "Pirates Tweaks" row in the game's own pause menu opens a page of the game's menu system, so navigation, highlight,
sounds, gamepad and mouse handling are the game's. The method is the one
[SagaTweaks](https://github.com/rootBrz/SagaTweaks) (rootBrz, `src/menus.c`, GPL-3.0) uses for LEGO Star Wars: The
Complete Saga. The title screen uses another, widget-based system (`.gix`): see 7.2.

**The game's menu system**

- **Page table** `0xDFF220`: 28-byte entries `{id, open, draw, update, close, saved row, saved cursor, flags}` (saved
  values -1: not remembered; flags 0, 1, 1 as the stock option pages), count at `0xDFF1D0`, room for 128. The game has
  37 entries, copied from `0xE23DF8` at start-up (call at `0x6CC255`).
- **Depth** of the open pages: `0xDFF1C8`. **Menu objects**: `0xF56780`, `0xE0` bytes each; `+0x14` holds the table
  index, not the page id.
- **Row positions** in the menu object, the same as in The Complete Saga: `+0x0A`, `+0x12`, `+0x34` (cursor row),
  `+0x5C` left, `+0x60` right, `+0x64` select, `+0x68` back, `+0x8C` index of the row being drawn.
- A page's draw function prints one row per call of `0x7E0B60(menu, text)`, which counts them for the cursor
  (`0x5B4520(menu, text, alpha)` is another row function, not used by the mod).
- `0x5A5D30(id, row, call_open)` opens a page, `0x5A5E40()` closes the top one.
- **Sounds**: a page writes `[0xDFF1D8]` (select) or `[0xDFF1DC]` (cancel) into `[0xDFF1C4]` (pending).
- **Pause page**: id 2, draw `0x9351A0`, update `0x934F20`. Its last row (leave the level / quit, only in some areas)
  starts at `0x935323`. Options is page id 4, video `0x3E8`.

**What the mod does**

- **Draw**: a jump at `0x935323` (7 bytes displaced, `cmp dword [0xF6D258], 2`; resumes at `0x93532A`; `esi` = menu)
  notes the row index from `+0x8C` and draws our row, before the last row, or at the end where that row does not exist.
- **Update**: a jump at `0x934F20` (5 bytes: `push esi; mov esi, [esp+8]`; resumes at `0x934F25`). Rows above ours go
  to the game unchanged; select on ours opens our page; the rows below are passed to the game with the row index minus
  1.
- **Our page**: id `0x406` (not used by the game), appended at entry 37 the first time it is opened, after checking
  that the table holds the pause page with its expected functions. The unused entries in the table are left alone.
- **Page rows**: Fix stutter, Aspect ratio, Resolution, World FOV (1.00 to 1.50), Cutscene FOV and Title screen FOV
  (1.00 to 3.00), steps of 0.05, Back (plays the game's back sound, `[0xDFF1DC]`). Its update reads
  `+0x5C/+0x60/+0x64/+0x68`; every change applies at once and is written to the INI.

**Checked bytes** (if any differs, the menu is not installed and the log says so):

| Address | What | Bytes |
|---|---|---|
| `0x934F20` | pause update (patched) | `56 8B 74 24 08 83 7E 64 00` |
| `0x935323` | pause draw, before the last row (patched) | `83 3D 58 D2 F6 00 02 74 22` |
| `0x7E0B60` | row draw (called) | `A1 14 7A F6 00 83 B8` |
| `0x5A5D30` | open page (called) | `53 55 56 57 6A 01 33 F6` |
| `0x5A5E40` | close page (called) | `53 57 8B 3D C8 F1 DF 00` |

**History**: the first 1.1 menu was an overlay of the mod's own, opened with a key, drawn over the game's menus and fed
by input hooks. The native page replaced it. It called `0x535A10` without its argument too, and survived by chance.

### 7.2 Title screen menu entry

The front end is an "APIMenu" page flow over `.gix` widgets (`data\GUI\APIMenu.gix`, packed). Each screen holds a
`GUIMenu` (RTTI vtable `0xBC648C`); its entries are `GUIMenuEntry` objects (vtable `0xBC5EA4`, `0xC0` bytes).

- **Entry list**: intrusive linked list at menu `+0x78` (head `+0x7C`, tail `+0x80`, count `+0x84`; node `+4` prev,
  `+8` next). Entry: name CString `+0x0C` (chars at `[+0x10]+2`), platform mask `+0x58` (`[0xE000E4]` = 5 on PC;
  ShowControls, OnlineGame and ViewTrailer have 0, hidden), label CString `+0x78` (a localisation key), page to go to
  `+0x80`, visual instance `+0x8C`, owned object `+0xA0`, flags `+0xA4`.
- **Functions**: find by name `0x5ABC20` (thiscall menu, name; ret 4); alloc `0x5A5840` (cdecl size); copy constructor
  `0x5C1420` (thiscall memory, source); set string `0x678BA0` (thiscall string, text; ret 4); insert `0x67A9D0`
  (thiscall menu+0x78, entry, after; ret 8; after 0 = append); entry under the cursor `0x5B7370` (thiscall menu, -1);
  child widget by name `0x5B0780` (thiscall widget, name).
- **Events**: every GUIMenu event goes through vtable slot `0xBC649C` (`0x5C61B0`, thiscall menu, event, data; ret 8).
  Event 5 (show) lays the entries out and creates their visuals (`0x5C4A80`): a new entry is placed, drawn and
  navigated by the game. 0x11 is select; 0xB..0x14 are navigation and the events passed on at `0x5C2FF0`.
- **What the mod does**: replaces the slot (keeping the previous pointer, so other mods can chain it). On event 5 of the
  menu named `MainMenu`, if its entry is not there yet: clone "Options", clear `+0xA0` (else a double free), set the
  name `PiratesTweaks.Menu`, the label, an empty page to go to and mask `0xFFFFFFFF`, and insert it after Options.
  After the game's event 5 the label is a missing localisation key (" "), so the text widget `"Text"` of the entry's
  visual gets a pointer to our string at `+0xF8`. On select of our entry it opens page `0x406` with the page system
  (`0x5A5D30`), which the front end also draws and updates; the title menu's input is turned off with
  `[menu+0xE4] &= ~0x600` (as at `0x660BFF`) and back on when the page closes (`(x & ~0x400) | 0x200`, as at
  `0x670151`), and its navigation events are dropped meanwhile, or its cursor would follow ours.
- **On the title screen only**: the rows start 0.32 screen units lower (row y at menu object `+0x98`, screen -1..1,
  up positive; the game centres them and they covered the logo); the colour of the rows that are not selected
  (`[0xF57704]`, `[0xDFF206]`, `[0xDFF207]`, cycled every frame by `0x40C0F0`) is set to the title menus' light blue
  while they are drawn; the page's select/back hints (table entry `+0x19`/`+0x1A`, drawn by `0x5AE9D0`) are off.
- **More entries**: any number of mods can add their own the same way (own entry name, looked up by name every time,
  since the menus are rebuilt). The screen has room for a few more before the list would need scrolling.

### 7.3 Field of view per kind of camera

- Every camera is applied by `0x496ED0`, the only caller of the projection builder `0x495F40`. At `0x495F66` it runs
  `fld [esi+0x40]; fmul [0xC96684]` (a constant 1.0). The mod jumps from there to a stub that picks the multiplier.
- A global multiplier there is wrong: menus, texts and the loading screen are also drawn with cameras, and they shrank.
  The scene cameras are told apart by who applies them (`[Debug] LogCameras` logs them): the caller of `0x496ED0`, or,
  through the shared wrapper `0x467F90` (return `0x467FAB`), its caller. Scene: `825D8C`, `68E94C`, `498D97`, `499D44`,
  `760399`, `49A434`, `8AD2BC`, `8B9E17`, `8B9E4C`, `689625`, `689EB4`, `693C24`. Loading screen:
  `[[0xF6CE1C]+0x20E4] != 0`, left alone.
- The same cameras draw the title screen, cutscenes and gameplay. Two flags found by comparing memory snapshots pick
  the value: `[0xF7DE60] == 1` on the title screen and its menus, `[0xE59380] == 1` while a cutscene plays.
- **WorldFOV stays in the gameplay camera's own formula** (`0x7F8D9B`/`0x7F9EB5`, both `* 0.5` read a double
  0.5 × WorldFOV at `0xA317D0`), so the camera object itself carries it. A first version applied it only at the
  projection: the parts of the game that read the camera's fov directly kept the old value, and the resting seagulls
  in the dock jumped when WorldFOV changed (their positions, written by `0x5D6EB9` in a generic animation routine,
  depend on it; found by comparing memory at FOV 1.0 / 1.4 / 1.0 and a write watch). In gameplay the projection hook
  therefore multiplies by 1.
- Title screen and cutscene cameras do not use that formula: they get their multiplier at the projection, and after
  the game copies a scene camera into the world camera (`0xE06EE0`) the mod writes the multiplied fov to `[0xE06F20]`,
  since prompts, studs and the aim marker are projected with it. `0x496D10` (what the camera sees, reads the fov at
  `0x496D33`) gets the same multiplier.

## 8. Tools

| File | Purpose |
|---|---|
| `tools/research/dump_text.py PID EXE OUT` | Copy decrypted sections from the running game into an exe copy. |
| `tools/research/watch_multi.py` | gdb: hardware write watchpoints on up to 4 addresses, logs writer and stack. |
| `tools/research/catch_stud.py` | gdb: breakpoint on the stud arrival callback, dumps the stud record. |
| `tools/research/stud_flight_live.py PID apply K [KY] \| k \| ky \| revert \| status` | Flying-stud fix, live. |
| `tools/research/find_proj.py PID OUT.json` | Find perspective matrices in memory (compare two resolutions). |
| `tools/research/apply_all.sh` | Apply every live HUD/stud patch at the current resolution (runs the scripts below). |
| `tools/research/hud_live.py PID KPOS SHIFT` | Stud cave, 6ce180 and 7c4350 dispatchers, hub counter. Needs `asm/build.sh`. |
| `tools/research/hud_text_live.py`, `hud_hearts_live.py`, `prompt_text_live.py` | Text, hearts, prompt hooks. |
| `tools/research/asm/` | x86 snippets (anim, blend, hyst) and their build script. |
| `tools/research/limiter_live.py PID apply\|revert` | Frame limiter fix (stutter during area preloads). |
| `tools/research/hyst_live.py`, `tools/research/stutter/` | Preload hysteresis (not used) and the perf / stack recording tools. |
| `tools/ghidra/Decomp.java` | Headless Ghidra post-script. |

Never commit game executables or dumps.
