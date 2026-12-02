# LEGO Pirates of the Caribbean (Steam, LEGOPirates.exe): widescreen above 21:9 + stutter

## Scope (user, 2026-11-30): ONLY these two
1. Widescreen: fine at 2560x1080 (21:9); above it collected studs jump ("teleport") and some texts look compressed.
2. Stutter in specific areas.
Not in scope: frame rate (works fine above 60 fps).

## Facts so far
- Exe: steamapps/common/LEGO® Pirates of the Caribbean The Video Game/LEGOPirates.exe, image base 0x400000,
  .bind section = SteamStub (code encrypted on disk, decrypted at run time) -> analyse the running process.
- .rdata: aspect table candidates 0xA740A8 = 1.3333, 1.6, 1.7778 (4:3, 16:10, 16:9); 0.5625 at 0xA72AE0 next to
  2.375 at 0xA72AEC (unverified meaning). No public PC fix to start from.
- Method expected to transfer from LSW II / TCS: camera aspect, flying-to-HUD effect start x/size, text x and measured
  text width; stutter: preload ping-pong / preload sleep / shader compile under render lock (StutterFix).

## Session 2026-11-30
- Exe 1.1.0.0 built 2011-05-27 (Steam, SteamStub). Patch from patches-scrolls (TTGames "Patch Installer", 2011-06-13)
  embeds a retail LEGOPirates.exe 1.1.0.0 built 2011-06-07 (12 sections, retail DRM): for the CD version (looks up the
  retail install), not usable on Steam. Decided: work on the Steam exe.
- Decrypted dump: `~/re/lpotc/LEGOPirates_unp.exe` (tool `~/re/lpotc/dump_text.py PID EXE OUT`, section-table based).
- Aspect: same engine family as TCS. Option `[0xDB7840+0x430]` (getter `FUN_0052d5e0`, returns 3 if [0xF46070]==1):
  0 4:3, 1 16:9, 2 16:10, 3 = from screen (real ratio [dev+0x630] / [0xF46540]). Live: option 3, real ratio 3.5556.
  Ratio getter `0x416980` (switch at 0x4169A3). Two users at 0x7CEFC1 and 0x897E97 compute (4/3)/ratio (double
  [0xA748D8]=4/3) and 0.875 ([0xA748D0]) scales: candidates for "compressed text" (but same formula at 21:9).
- LSW1/LSW2 flying-effect code shapes (push 0x12D, `8d 7e 0c 56 57 e8`, `c7 46 14 00 00 80 3f`) NOT present: engine
  rewritten there. Need another way in (stud counter value -> watchpoint -> award -> effect).
- Stud counter (hub): int at 0x380B660 (62280 -> 62480). Written at 0x6B1BD1, call chain 0x729B7A <- 0x7E32CF <-
  0x7CB900 <- ... (virtual calls, not yet followed to the flying effect). 0x174C4B4 was a false positive.
- The 13 callers of the ratio getter 0x416980 scale UI by (4/3)/ratio horizontally and 0.875 vertically
  (0x420351, 0x422659, 0x42E1F9, 0x450738, 0x7CE8DE, 0x7D09CC, 0x80DA92, 0x81F05C, 0x9214CD, 0x964120, ...); no clamp
  near 21:9 found yet. Next: user screenshots at 3840x1080 (HUD partly off-screen, compressed text); Ghidra import.

## Widescreen symptoms (user screenshots 2026-11-30, `/tmp/.../images/2.png`, `3.png`)
- In level at 3840x1080: HUD elements (portrait, hearts) are very LARGE and cut at the TOP of the screen; spread to
  the screen sides (P1 near the left edge, P2 right). Counter next to the portrait and flying studs look fine IN LEVELS.
- Character select (hold U in Free Play): icons too large and overlapping; grid spacing is compressed.
- At 2560x1080 everything is fine. Hypothesis: UI element SIZE grows with width (or with ratio) while positions are
  corrected by (4/3)/ratio -> overlap / off-screen. Possibly the HUD camera keeps a horizontal FOV (Vert- for the HUD).
- Character grid layout = `FUN_007d09cc` (Ghidra decomp `~/re/lpotc/decomp/0x7d09cc.c`): spacing local_4c *=
  (4/3)/ratio and *0.875 when flag [0xF6BAEE]; grid origin/spacing stored at 0xF76718..0xF7672C.
- Globals diff 3840 vs 2560 (`data_3840.bin`, `data_2560.bin`, .data 0xC8D000..0xFA3000): x1.5 / x0.667 values =
  camera aspect copies (0xE06F28, 0xE58F38, ...= 1/ratio), text x scale 0xC9AFA0 = (4/3)/ratio (written 0x49D6B4),
  widths 3840 at 0xDB7C4C, 0xE5A2C8, 0xF34D2C, 0xF46050, 0xF46090, grid 0xF7671C/0xF76724. 0xE06FCC, 0xF7DC80,
  0xF53880 change every frame (camera/animation), NOT a UI scale (watchpoints: writers 0x493C8E, 0x89D677).
- Ghidra project `~/re/lpotc/ghidra_proj` (analysed), decompile with `~/re/lpotc/dec.sh ADDR...`.
- Next: find how HUD/sprite SIZE is computed (HUD camera projection or a sprite size scale); compare one HUD sprite
  draw at 2560 vs 3840. Flying studs in levels look fine per user; the "teleport" may only be in the hub.

## Problem list (user, corrected 2026-11-30)
1. Collected studs "teleport" (in levels too), same as LSW1/LSW2.
2. Character select icons overlap (32:9).
3. HUD icons pushed up and cut at the top (32:9).
4. Even at 2560x1080: the stud counter NUMBER appears below the coin icon instead of beside it (text vs icon placed
   in different spaces, like LSW II's text fix).
- Stud award chain: generic object event dispatcher `FUN_007e3280` (callbacks at obj+0xC4/+0xC8/+0xD4) calls the
  stud's callback `FUN_00729810(stud)`: adds stud value (stud+0x98/+0x9C, 64-bit) to counters via `FUN_006b1a60`
  (struct 0xF77600 etc.), plays sounds (`FUN_006d9fa0`). NO flying effect spawned there: in Pirates the stud object
  itself probably flies to the HUD and this runs on arrival. Next: catch a stud object (breakpoint at 0x729810 gives
  `param_1`), then watch its position fields while another stud is collected to find the fly-to-HUD update (where the
  world -> HUD conversion and the jump happen).
- FLYING STUDS FOUND: effect records 0xE0 bytes (heap, e.g. 0x372AB70): +0x34 world start, +0x40 HUD target,
  +0x4C world copy, +0x58 start x/y in camera units, +0x70 start size, +0x90 flags (low 0x12D = stud), +0xC1 state,
  +0xD4 arrival callback (0x729810 = award). Same layout as LSW II shifted by +0x10. Start computed in
  `FUN_007e3590` (esi = record): call 0x462970 (point x matrix, writes at 0x462A18), size at 0x7E3695.
  Hook site 0x7E3698 `f6 86 90 00 00 00 02` (all paths). Tool `~/re/lpotc/stud_flight_live.py` (cave 0xA31800,
  .text slack 0xA313EA..0xA32000 is zero). K unknown: guess ratio / 2.3704 (HUD adapts up to 21:9?).
- Flying-stud fix tuned by eye at 3840x1080 (ratio 3.5556): Kx = 1.54 (start x +0x58 and size +0x70),
  Ky = 0.75 (start y +0x5C). User: "this is the ideal point" even watching closely. K=2.0/2.667 made it worse
  (outward), K=1 (original) small inward jump; Ky 1 -> jumps down, 0.875 not enough, 0.8 better, 0.75 good.
- Camera structs: world camera copies (0xE06F28, 0xE58F38, 0xE5FB78, 0xE5FF18): ... 1, FOV 0.5156, 0, aspect 0.28125
  (=1/ratio), near 0.14, far 255. Another camera type (0xE5EDA8, 0xE68248): aspect 0.2667, FOV 0.4741 -> its
  ratios to the world projection are ~0.92-0.97, NOT the tuned factors: the HUD is not drawn with it.
- Plan for an exact formula: tune again at 2560x1080 (user reports a small jump there too), fit Kx(r), Ky(r), verify
  at a third ratio.
- 2560x1080 tuned by eye: Kx 1.17, Ky 0.88. Formula found: world camera FOV changes with ratio ([0xE06F20]: 0.5859 at
  2.3704, 0.5156 at 3.5556). Ky = tan(fov_world/2) / tan(0.65625/2) (0.65625 = engine 16:9 HUD FOV),
  Kx = Ky * ratio / (16/9). Predicts 1.182/0.886 (21:9) and 1.550/0.775 (32:9), within 1-3 % of the eye tuning.
- FLYING STUDS SOLVED (2026-11-30): formula verified by the user at 2560x1080 ("no error at all") and 3840x1080
  ("perfect"): Ky = tan(fov_world/2)/tan(0.65625/2), Kx = Ky*ratio/(16/9); scale +0x58 and +0x70 by Kx, +0x5C by Ky
  at hook 0x7E3698. Inputs: ratio [0xF46540], world FOV [0xE06F20] (static .data camera; confirm it is the active one
  in other levels/cutscenes before packaging). The .asi can compute the factors inside the hook each time.
- Still open: (2) character select icons overlap, (3) HUD pushed up / cut at top (both at 32:9), (4) stud counter
  number below the coin (also at 21:9), stutter.
- Formula confirmed at 16:9 (1920x1080): world FOV [0xE06F20] = 0.65625, aspect 0.5625 -> Kx = Ky = 1, user: perfect.
  Caveat: right after a resolution change the camera copies are stale for a moment (first read gave 32:9 values ->
  wrong 0.7745 -> jump); 0xE5FF10 stayed stale longer. The .asi must compute K at each stud (inside the hook) from
  the live camera, never cache. World FOV by ratio: 16:9 0.65625, 21:9 0.5859, 32:9 0.5156.
- Repo `~/Documentos/repos/pirates-tweaks` (2026-11-30): PiratesTweaks 0.1 .asi with the flying-stud fix (stub calls C
  FixStudStart per stud, waits for SteamStub), README (AI notice first, status table), docs/RESEARCH.md, tools.
  Commits 406a854, 78e7e74, 97470b6 (no AI mention). NOT yet tested as .asi in game (needs dinput8.dll + .asi in the
  game folder and Steam launch option WINEDLLOVERRIDES="dinput8=n,b" %command%).

## HUD / character select investigation (2026-11-30, in progress)
- Working resolution 3840x1080; live stud fix set to Kx 1.549, Ky 0.775 (formula, after the camera updated).
- Hypothesis: the HUD (and character select icons) are placed in camera units and drawn with the WORLD camera
  projection; the game narrows the world FOV as the screen widens (0.65625 -> 0.5156), which zooms the HUD:
  +13 % at 21:9 (still fits), +29 % at 32:9 (cut at the top, icons overlap). Not yet proven.
- [0xE06F20] (camera fov copy) is not rewritten every frame, but poking 0.65625 is reverted within 1.5 s; a hardware
  write watchpoint on it did not fire (whole-struct copy from another source?). gdb stayed attached until SIGINT:
  always kill gdb with `pkill -INT -x gdb` after such tests.
- 0.65625 has no direct code references (float at 0xC7E24E, double at 0xC1F3B8 unused): FOV computed another way.
- FUN_0087eee0 (writes device +0x630) is a manual +/- adjust (debug/options), not the FOV computation.
- Viewport structs 0xF21B70 / 0xF22020: {W, H, 1/W, 1/H} floats, not a UI scale.
- Next ideas: (a) find the source camera struct of the fov (scan memory for 0.515625 at 32:9, then compare at 16:9);
  (b) decompile the HUD portrait draw (find via the P1 portrait position / HUD target (-0.67, 0.79) used by the
  flying studs: the HUD counter target is in HUD units, the portrait is drawn near it).
- FOV source: per-viewport params at 0x3811028 (+0x2C4 stride: 0x38112EC, 0x38115B8, 0x381187C, 0x3811B48),
  {aspect h/w, fov, 1.0}; the main one (0x3811028) is recomputed (poke reverted < 2 s), the others are unused
  (split screen). Hardware watchpoints did not catch the writer (other thread / gdb under Wine).
- HYPOTHESIS REJECTED: forcing the world FOV to 0.65625 at 32:9 (writes 1000/s, alternating 3 s on/off) made the
  WORLD flicker between two zooms but the HUD did not change at all. The HUD size does not depend on the world
  camera FOV. Next: find the HUD portrait draw itself.
- HUD layout table at 0xE25140: header {0,0, scaleX? [0xE25148]=1, [0xE2514C]=1, ...}; per-player blocks of 0x6C bytes
  from 0xE25158 (P1 top-left: -0.775, 0.745, 1.255, -0.65, -0.67, ...), P2 at 0xE251C4 (+0.775 ...), P3/P4 below.
  [0xE25148 + i*4] set to 1.0 by FUN_0080be20 etc.
- HUD draw: FUN_009467c0 (decomp ~/re/lpotc/decomp/0x946e04.c, 1254 lines). Scales are constant: local_328 =
  [0xE1AD48] 0.255 / 0.16 ([0xA73A20]), *0.875 in split screen; per-player FUN_007cc110 -> 1. Each element drawn by
  FUN_007c4350(alpha, 0, x, y, 0, z = depth*0.16, ..., size, size, ...): placed in CAMERA SPACE and projected.
  Sizes/positions fixed => the growth at 32:9 comes from the HUD projection used by FUN_007c4350 (not the world
  camera: proven). NEXT: decompile FUN_007c4350, find which projection/camera it uses for HUD elements and how its
  aspect/fov is built from the screen ratio; fix = keep the HUD vertical scale at its 16:9 value.
- FUN_007c4350 only dispatches: FUN_006ce180(x, y, z, size, size, size, ...) for icons/objects and FUN_006d97b0 for
  the character head; the projection is whatever HUD camera the renderer has active. FUN_0087e0d0 (reads device
  +0x630 at 0x87E0D9) computes a clamped 0..1 value (fade), not a projection.
- NEXT (fresh approach): find the HUD projection matrix by value. Snapshot candidate 4x4 matrices in memory at 32:9
  and 16:9 (or at 3840 vs 2560), look for one whose m00/m11 change with the ratio and that is set before the HUD pass
  (FUN_009467c0); or set a breakpoint in FUN_006ce180 and read the device's current projection (D3D
  SetTransform/SetVertexShaderConstantF from the renderer wrapper) at that moment.

## 2026-12-01 session
- Projection scan (find_proj.py): world proj copies sx/sy 1.0666/3.7925 (32:9) -> 1.6523/2.9375 (16:9). Matrix at
  0xE5E7A0 (0.7145/2.5405, fov 0.75, near .15 far 10000) is NOT recomputed and changing it did nothing. HUD table
  scale 0xE25148/C: no effect (tested 0.3).
- FUN_006ce180 (x,y,z,sx,sy,sz,...) draws the portrait ring and the stud counter coin. Live hook
  hud_icon_live.py (cave 0xA31900, K at 0xA319F0): x,y,size *= Ky (0.7745 at 32:9) -> ring/coin shrink and move
  as expected (confirms: HUD is projected with the world camera; fix = scale HUD by Ky = sy_hud/sy_world, which is
  the same as a 16:9-centred HUD).
- Stud target +0x40/+0x44 *= Ky added to the stud cave (KT at 0xA318F8): collected studs arrive at the moved coin
  (user confirmed).
- Remaining: other HUD elements (head FUN_006d97b0, hearts, digits, ...). Idea: camera structs with far 10000 at
  0x3128A70/0x3128EB0/0x3129250/0x312DE90 (fov 0.5156) may be the HUD camera: set fov 0.65625 and look (not yet run).
- NEW: hub (dock) stud counter coins overlap the digits: should be coin + digits + coin (same as LSW1/LSW2).
  x87 pattern from LSW1 (fld W; fmul 0.5; fchs) not found: compiler differs, search with SSE or trace.
- hud_live.py PID [KPOS]: stud cave + FUN_006ce180 (skipped when called from 7c4350) + FUN_007c4350 entry (ring+head:
  x=arg3,y=arg4,size=arg6). Positions *KP (0xA319F4), sizes *KH (0xA319F0), both Ky. User: ring, head, coin correct.
  Hooking FUN_006d97b0 directly CRASHED (other callers). Scaling the layout table 0xE25158 (4 blocks x 27 floats,
  backup hudtable_orig.bin) by Ky was wrong (ring vanished, head+hearts moved but still cut) -> reverted.
- hud_text_live.py: FUN_005af6b0 (text: txt,x,y,1,sx,sy,sz,...) only when called from 0x9467C0..0x949000. Moves the
  character NAME text shown when switching (and not "press X to start", hearts, counter). Tuned by eye at 32:9:
  x *0.49, y *0.975 (factors 0xA319F8 / 0xA31A78), size 1. Formula still to derive (0.49 ~ (16/9)/ratio=0.5?).
- Still: hearts, "press X to start" (P2) text over the ring, hub coin+digits+coin.
- TEXT formula (replaces the by-eye 0.49/0.975): HUD texts are in screen NDC -> x *= (16/9)/ratio, y *= 1. Applied to
  FUN_005af6b0 calls with ret 0x942000..0x949000 (HUD fn + helpers; 0x946402 = queued texts at 0xF808A0: "Press F2 to
  start", x 0xF808C8, y 0xF808C0). User: name correct; "Pulsa F2" left of P2 portrait = same as 16:9 (checked).
- HEARTS: FUN_007cd020 (thiscall ecx; [esp+4] char, +8 x, +0xC y, +0x10 spacing 0.195, +0x14 scale 1.0), called from
  HUD fn: x,y *= Ky, spacing *= Ky, scale untouched (scaling it made hearts small). hud_hearts_live.py. User: perfect.
- Live set at 32:9 (all confirmed by user): hud_live.py (studs+target, 6ce180, 7c4350), hud_text_live.py set 0.5 1 /
  y 1, hud_hearts_live.py apply. At 16:9 all factors 1.
- Remaining: hub stud counter coin+digits+coin; counter number below coin (levels, 21:9 too); character select; check
  the HUD inside a level and at 21:9; stutter.
- SPREAD (user choice, 32:9): HUD groups pushed outward instead of a strict 16:9 box, "85%": 3D elements
  x' = Ky*x + copysign(0.51, x) (0.51 = 0.85*Ky*0.775 camera units, DI at 0xA319EC; also stud target +0x40);
  texts x' = 0.5*x + (x>=0 ? 0.3315 : -0.324) NDC (table 0xA31A70, tuned by eye; ~0.65*DI). Scaling instead of
  shifting broke the portrait/hearts/text offsets. User: perfect. lpcommon.py has xs_esp/xs_esi/xs2_esp snippets.
  TODO for the mod: express shift as a fraction of the free side space so it works at any ratio (21:9 check).
- HUB COUNTER (FUN_006eb4d0: text at param_4 + coins at param_4 -/+ (W*0.5 + gap*size), W = [0xF57640], gap
  [0xE0D264]): W reads 0x6EB641/0x6EB6E3 -> call stub fld W; fmul ratio/(16/9) (2.0 at 32:9). Its 6ce180 calls
  (ret 0x6EB4D0..0x6EB800) are scaled by Ky but NOT shifted. User: coin + digits + coin correct.
- Stud target for the hub coin: record +0x40 is written each frame by FUN_006bff70 from [0xF6D1B0 + player*4] (also
  read by 0x75286D, 0x8178A8, 0x944EA6), stored in FUN_006eb4d0 before drawing -> stores 0x6EB667/0x6EB70B replaced
  by a stub storing Ky*value. Stud cave no longer touches +0x40 when it is 0 or equal to those globals. User: perfect.
  (gdb trace showed +0x40 is 0 at the start hook for those records.)
- All in hud_live.py PID 0.774549 0.510 (+ hud_hearts_live.py apply, hud_text_live.py apply 0.5 1 / shift .3315 .324).
- Next: check inside a level (level counter: number below coin, studs target), 21:9, character select, stutter.
- BUTTON PROMPT (compass "K" near Jack's dig spots): at 32:9 it follows the character left/right ("zones"), at 16:9
  it stays centred. Drawn by FUN_007bf320 (from FUN_007bf700, world pos from FUN_007bf500 = character pos + nearby
  points): icon via 7c4350 (ret 0x7BF4ED, x~0.003 y~0.21) and glyph text via FUN_005a8510 (ret 0x7BF39D, x~-0.006
  y~0.128). Forcing either x to 0 changed nothing -> the on-screen position comes from a transform, not these args.
  Test hooks left in place with factors 1 (7c4350 FP/FPY 0xA31CF8, prompt_text_live.py cave 0xA31F00). Open.
- 6ce180 callers: 0x9488C8 level counter coin (HUD fn), 0x9457FF 100% stud bar (FUN_009455c0, scale only, user OK).
- CRASH lesson: caves grew into data slots; layout now 0xA31800 stud | 0xA318F0 K | 0xA319E8.. factors | 0xA31A70
  text shift | 0xA31A80 text | 0xA31B00 hearts | 0xA31C00 W stub, 0xA31C20/40 target stubs, 0xA31CF0 FW/FP |
  0xA31D00 icon | 0xA31E40 7c4350 | 0xA31F00 prompt text, 0xA31FF0 its K. .text ends 0xA32000.
- apply_all.sh [PKX PKY] re-applies everything at the current resolution.
- CHARACTER SELECT (user: perfect, in a level): 7c4350 cave moved to 0xA31400 (caller table). Callers: 0x9475CA HUD
  portraits, 0x44FB71 HUD portraits while selecting (full); 0x7D0EC6 grid icons, 0x7D11C7 grid cursor (x*Kx, y/size
  *Ky); 0x44FDD9 big preview (scale); 0x403445 portrait<->grid move animation FUN_00403160 (esi=anim, x +0x14->+0x18,
  y +0x1C->+0x20): asm_anim.s maps each end (|y|>0.6 -> HUD full, else grid) and lerps with t from y (0.6 at
  0xA317F0). Name text under the preview (5af6b0 ret 0x44FE79, x=0) untouched and fine.
- FREE PLAY: corner portraits 0x9570A3/0x957123/0x923E57/0x923ED3 (full); big preview 0x44FDD9 flies to the
  portrait -> blend (asm_blend.s, Y0 0.375 start Ky); lineup 0x450A0D at y 0.19 then flies to the portrait -> blend
  starting above y 0.3 (start x*Kx); with Y0 below 0.19 the copysign shift made tiles jump when crossing x=0.
  User: all perfect (2026-12-01).
- Committed to pirates-tweaks (01b338d 03670d9 ): tools + docs (README status, RESEARCH section 4). .asi NOT updated yet (user:
  only when 100%).
- NEXT SESSION: re-apply with tools/research/apply_all.sh (after asm/build.sh); then: counter number below coin in
  levels, 21:9 check (text shift formula), button prompt, stutter, then port everything to src/piratestweaks.c.
- 21:9 (2560x1080) verified by the user (dock + level): everything correct with the general spread formula in
  apply_all.sh: Sndc = 0.748*(1-(16/9)/r); 3D shift = Sndc*1.455/sx_world (sx = 1/(tan(fov/2)*r)); text shift
  Sndc*0.886 (P2) / 0.866 (P1). Counter number next to the coin also fine there.
- BUTTON PROMPTS SOLVED: "(K)" text drawn by FUN_007e4770 (ret 0x7E4E95, FUN_005a8510) from the same effect records as
  flying studs (table 0x3727B50, 0x80 x 0xE0); its x/y come from FUN_007e3590 = our stud hook, which applied Kx/Ky to
  every record. Stud cave now only for flags&0xFFF == 0x12D (studs) or 0x0C7 (auto-aim marker, needs the same fix).
  Prompts are 0x087 (0x1087 "(K)", 0x2301087 glyph). User: prompts fixed, studs and aim correct.
- DECISION (user): support ratios 16:9..32:9 only (wider shows unmodelled level geometry). In the .asi: patch only
  when 16/9 < ratio <= 32/9 (+small epsilon), log and skip otherwise. 5120x1440 = 32:9 works the same.
- Chapter panel (dock): FUN_00819970 -> FUN_006ce3f0 (panel_live.py, callers 0x819970..0x81A600): x*Kx, size*Ky,
  y*Ky*0.949, compass (x>0) -0.01 at 32:9 (scaled by free space). User: perfect at 32:9; check 21:9 with the .asi.
- NEXT: stutter, starting with 3 spots in the dock.
- FUTURE (user request, after this game is done, then port to the other patches): INI with AspectRatio (auto | 16:9 |
  21:9 | 32:9 | w:h | number, as TrilogyTweaks / Widescreen Extra Fix) and optional Resolution / viewport separation
  (render e.g. 1920x1080 with a 32:9 aspect, like the LEGO Harry Potter patch). Aspect forcing is easy here (all
  formulas use one ratio); custom resolution needs adding modes to the game's list or scaling at present (Linux: FSR
  custom mode env var today).
- Cross-game future features (INI aspect/resolution, in-game options, complete-tweaks merge) moved to
  ~/re/odd/tasks/lego-mods-roadmap.md.

## Stutter (2026-12-01)
- Dock beach: perf (stutter/record2.sh) showed loader threads spiking every 1-2 s; area loads (FUN_007f0e90 per object
  type) alternate between exits 4 and 6 (preload logic FUN_007cadd0: nearest exit FUN_007c8520 -> FUN_00732620 list,
  one spare area buffer [0xF766F0]/+0x580, current [0xF76554], in-flight exit [0xF76548], loader busy [0xE55A60]).
- Hysteresis on exit distance (hyst_live.py, asm_hyst.s, hook 0x7328A4; 0x7328AE is a loop jump target - first hook
  there crashed) works while standing but walking really alternates sides; one crash with it unexplained. NOT used.
- CAUSE: frame limiter FUN_00477850: while the loader runs ([0xE55A60] != 0) the fps target becomes 60 (30 if
  [0xF457D4] < 6), eased with 0.15 -> 120 -> ~80 fps on every preload; invisible at 60 fps cap.
- FIX: 0x477904 `74 31` (je) -> `eb 31` (jmp) (limiter_live.py). User: "va como la mantequilla" at the beach.
- Next: the other two dock spots, then levels.
- User verified the limiter fix: 3 dock spots, the one level with stutter, loading transitions (enter level, back to
  dock with the character icons animation) all smooth. Commit amended: 2844670 "fix: remove stutter above 60 fps
  during area preloads".
- ALL FEATURES DONE LIVE. NEXT: port everything to src/piratestweaks.c (.asi), ratio range 16:9..32:9, then a full
  test (16:9, 21:9 incl. chapter panel, 32:9), README install/how-it-works, build + dist.
- Floating portraits (character to buy 0x401087 routine 0x41B740, donkey carrot 0x12011087 routine 0x40DE80) need the
  stud correction too. Stud cave selector now: skip if routine(+0xD0)==0x7BF320 (prompt glyph) or (routine==0 and no
  bit 0x400000) (prompt text); everything else corrected. User: carrot fixed, prompts still fine.
- Story-mode character wheel: FUN_00897050 (thiscall, centre +0xC/+0x10, radius x +0x14 (ratio-compressed), y +0x18)
  hooked at entry (cave 0xA31A00): centre Ky+shift, rx*Kx, ry*Ky; slot icons via 7c4350 ret 0x896CF9/0x896D84 and
  6ce180 from 0x896710..0x896F00: size*Ky. User: perfect (incl. animation).
- FOV (user request): gameplay camera fov = (1/ratio + 0.75) * 0.5 (FUN 0x7F8D80 / 0x7F9EA0, "*0.5" at 0x7F8D9B and
  0x7F9EB5; 0x81F050 writes another camera, not the visible one). Multiplier via fovmul_live.py (double 0.5*M at
  0xA317D0). [0xE06F20] follows it, so Ky from the live fov keeps the HUD/studs right. User tested 1.15, 1.3, 1.4.
  DECISION: INI option, default 1.0 (original); value is personal (screen height, taste).
- Buy key "(K)": drawn by the floating portrait routine (5a8510 ret 0x41B146, portrait via 7c4350 ret 0x41AF1C, same
  x) -> since the portrait record is corrected, the key text gets x*KF/Kx, y*KF/Ky (prompt_text_live.py). User: OK
  at FOV 1.0.
- Pause screen bottle: FUN_0081b120 (6ce3f0 from 0x81B396) added to panel hook range. User: perfect.
- Prompts (skip path) get x/y * KF = tan(fov/2)/tan(fov_game/2) for the FOV option: NOT yet verified with FOV != 1.
- apply_all.sh: FOV=<mul> env, includes fovmul + buy key.
- NOTE for the .asi: if the game's aspect option is 16:9 (e.g. after "reset" in options) the camera uses fov 0.656
  while [0xF46540] is still the real 3.556 -> wrong factors. Use the camera's own aspect ([0xE06F28] = 1/ratio the
  game uses) / only patch when the option is "screen" (getter FUN_0052d5e0 == 3), and log it.
- Aim: at 1920x1080 WITHOUT patches the arrows already lock when the cursor is half over the object (native lock
  radius, user screenshot). The "early lock" seen with FOV 1.4 was probably that. FOV 1.4 combo to retest: studs+
  marker = live Kx/Ky, cursor (ret 0x70E5CF) and arrows size (ret 0x410904) * KF (1.43).
- Bug fixed: a sed edit had commented out the KH/DI write in hud_live.py (HUD used stale factors).
- AIM SOLVED (user: perfect at 32:9, FOV 1.0 and 1.4): KF = tan(fov/2)/tan(fov_game/2), fov_game=(1/r+0.75)/2.
  cursor (6ce180 ret 0x70E5CF): x * r/(16/9) * KF, y * KF; target marker record (0x0C7) = stud factors (live Kx/Ky);
  arrows (6ce180 ret 0x410904): size * KF^2; prompts: nothing. FOV option feasible -> goes in the .asi, default 1.0.
- User: FOV x1.2 is the value they like (x1.4 too far). Default stays 1.0; README can suggest 1.2 for 32:9 at ~1080p
  height. Back to FOV 1.0 live.
