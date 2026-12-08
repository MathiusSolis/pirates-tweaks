# PiratesTweaks: INI resolution/aspect + in-game menu

Objective: Resolution, AspectRatio and FOV settable both in PiratesTweaks.ini and in an in-game "PiratesTweaks"
menu (pause + title menus), menu changes written back to the INI, applied on "Accept" (no polling timer).
Engram mirror: disabled (user request). Route: inline for research steps; writer delegation if 2+ source files.

Decisions (user, 2026-12-01)
- INI read once at start; menu applies on Accept and saves to the INI.
- Replace the 10 ms factor thread with recalculation when the camera changes (event, no polling).
- Resolution=auto default; explicit resolution kept only if it fits the current monitor and is available,
  otherwise auto for that run (INI untouched, logged). AspectRatio=auto derives from the resolution in use.
- Fullscreen; on Linux a launch script reads the INI and sets WINE_FULLSCREEN_FSR_CUSTOM_MODE (one mode).
  In-game change to a mode Proton lacks: saved, applied on restart. Viewport/resolution separation: future.

Tasks
- [x] T1 Proton test: behaviour with a mode outside the list (with/without the custom-mode variable), launch script
- [ ] T2 INI Resolution/AspectRatio/FOV + start-up validation; event-driven factor update
- [x] T3 Research the game's menu system (options/pause/title) and how resolution changes are applied
- [ ] T4 PiratesTweaks menu (native entry or overlay, decided after T3)
- [ ] T5 Docs (README EN, then ES at commit), tests by the user

Progress
- T1 done (2026-12-01): proton-cachyos 11 supports WINE_FULLSCREEN_FSR_CUSTOM_MODE (win32u "found custom size").
  Without it, pcconfig 2560x720 -> Proton refuses, the game picks 2560x1080 (21:9) and rewrites pcconfig (no
  640x480). With PiratesTweaks-launch.sh (reads Resolution from the INI, sets FSR=1 + CUSTOM_MODE, adds
  dinput8=n,b) 2560x720 works full width, ratio 3.5556, user confirmed. Game config: %APPDATA%\
  DisneyInteractiveStudios\LEGOPirates\pcconfig.txt (ScreenWidth/ScreenHeight/AspectRatio 3; -Windowed flag exists).
- T2 plan: at start (before the game reads pcconfig) the mod validates Resolution (fits the current desktop mode,
  present in EnumDisplaySettings list) and writes ScreenWidth/Height into pcconfig.txt, or leaves the game's value
  (auto); AspectRatio override via the ratio getter; factor update on camera change instead of the 10 ms thread.
- T2 implemented (commit above, not pushed): ApplyStartupConfig in DllMain rewrites pcconfig ScreenWidth/Height
  (Resolution fits desktop + EnumDisplaySettings offers it; auto keeps the game's unless it exceeds the desktop),
  AspectRatio override patches the ratio getter 0x416980 (fld [ratio]; ret) and sets pcconfig AspectRatio 3,
  factors recomputed by a hook at FUN_00493be0 (camera apply) when dest == 0xE06EE0 and fov/aspect changed.
  Test: log "Resolution: 2560x720 (INI), desktop 3840x1080", ratio 3.5556, factors OK. Under Proton the desktop is
  the current mode (user uses 3840x1080 over HDMI @120 Hz), not 5120x1440.
- User: the native video menu only lists Proton's modes -> the PiratesTweaks menu must list all wide modes; modes
  not offered: save to INI + "restart to apply" notice.
- T3 (menus): option texts PCSTRING_* loaded into globals (0x663CE5..0x664524, e.g. [0xF679BC] screen res label);
  video menu FUN_006654B0 iterates existing widgets (ids DAT_00F677B4 res, ..B8 refresh, ..BC, ..C0, ..CC, ..D0,
  ..D4), sets text (+0xF8) / value; layout apparently data-driven (DAT files). Native entry = big unknown.
  DECISION (user): option B, own menu drawn with the game's font (FUN_005af6b0), only in pause and title screens,
  opened with a key, arrows/Enter/Esc, Accept applies + saves INI, restart notice when needed.
- T4 sub-steps: [ ] T4a pause/title state detection  [ ] T4b per-frame draw hook + text  [ ] T4c input + blocking the
  game's menu input  [ ] T4d runtime resolution change (video menu routine)  [ ] T4e apply/save INI, restart notice
- T4a: [0xDFF1C8] = menu stack depth (0 playing, 1 pause; records 0xE0 at 0xF56794); title screen not checked yet.
- T4b: pause menu items drawn by FUN_005b4420 (cdecl, 16 args, wraps FUN_005af6b0) from 0x5B48CE; captured args
  for "Reanudar": (text, x 0, y 0.16, 1.0, 0.6, 0.6, 0.6, 0, r, g, b (bytes; selected ff/ff/ff, others 1f/be/ff),
  1.25f, 1, 0, 0, 0x80). Pause title "En pausa" comes from the HUD function (ret 0x94771F). Next: a per-frame hook
  after the menu draw that also runs on the title screen; then input (DirectInput) + blocking.
- Title screen: menu depth stays 0; front-end render FUN_005bcef0 draws widget layers with FUN_005afa00. PoC: hook
  at 0x5AFA00 (cave 0xA31900, string 0xA319B0) calling FUN_005b4420 draws text with the game's font: user sees it.
  Menu label decided: "Pirates Tweaks" (with a space). Spacing must match the game's menu items.
- FUTURE (user, 2026-12-01): (1) menu texts in the game's language (English for now); (2) native menu effects:
  move/select sounds and the selected item's pulsing highlight (pause menu selection colour varies per frame, e.g.
  0xFF -> 0xAF) - check last, after the menu works.
- Menu v1 state: hint "F1  Pirates Tweaks" bottom right (title main menu only: >= 4 front-end texts per frame;
  pause: >= 3 pause item texts per HUD pass), menu centred (title: -0.30 below the logo), saves to INI (works),
  restart notice only if the resolution in use changes.
- Input fix verified by the user: keys used in the Tweaks menu no longer reach the game's menu (DirectInput state +
  buffered events of any keyboard device + window messages WM_KEYDOWN/WM_CHAR subclassed; keys held at close stay
  hidden until released).
- Title main menu detection: frame texts contain "[[cross]]" (select hint) and not "[[circle]]" (every submenu has
  "Atras [[circle]]"); language independent. Pause: >= 3 pause item texts, drawn once per frame (HUD runs per view).
- Hint "F1  Pirates Tweaks" at the button-hint row (y -0.85), x 0.52 (estimated from a screenshot; to tune).
- User (2026-12-01): hint hidden on loading/autosave/submenus (verified). Hint positions: title (-0.24,-0.80),
  pause (-0.35,-0.32); pause menu base +0.22 in the dock (dock = FUN_006eb4d0 drawn recently), 0 in levels.
  Restart notice compares with the startup resolution (Proton's desktop mode is not the game's).
- NEXT: runtime resolution change for modes the system offers (find the video menu's apply routine).
- TODO (user, 2026-12-01) resolution sync, both directions: Tweaks change to an offered mode -> applied at once and
  shown by the native video menu; native change -> Tweaks shows the game's real resolution (read [0xF46530] index
  into the mode list [0xF4652C], 16-byte entries) and the INI follows (ultrawide: that WxH; otherwise auto), so a
  restart does not undo it. Non-ultrawide current mode: Tweaks shows it as "<WxH (game)>", lists only ultrawide.
- Mode data: [0xF4652C] mode list (w, h, ...), [0xF46530] mode in use, [0xF46574] native menu selection,
  FUN_004f2e00 returns the current size, FUN_004edc30 creates the back buffer from the mode in use.
- DECISION (user, 2026-12-08): no permanent hint at all. MenuKey in the INI (default F1). The menu opens in three
  places: title main menu (not "press a key", not submenus), pause, and in game without pause (changes apply at
  once). Same strategy for the other games' tweaks mods. Implemented on wip/ini-menu (not tested: games drive not
  connected). In game the menu is drawn in the first HUD pass of each frame (QPC < 2 ms = same frame); dock +0.22.
- User (2026-12-08): the key opens the menu in ANY title-screen menu (main, load, options, dialogs), not the "press
  a key" screen; Accept/Cancel return to the native menu where it was. Front-end check: [[cross]] seen in the frame.
- User (2026-12-08): menu key blocked on Load game / New game and their dialogs (front-end frames with 12+ texts:
  save-slot list); allowed in the other title menus, in game and in pause. Built, installed for test after this.
- HUD issues still open (README "Known issues", to fix later): (1) end-of-chapter stud/coin results screen drawn
  unpatched (broken); (2) Jack's compass treasure finder off-centre, leaves the HUD; (3) "find characters/objects"
  icons at the top stacked vertically, off screen.
- A crash in a level on 2026-12-05 could not be explained (Steam logs have no detail, mod log normal); not
  reproduced with the new build. Use PROTON_LOG=1 if it happens again (~/steam-311770.log, look for "Unhandled
  exception" and the faulting address/module). Possibly the Bluetooth controller.
- 2026-12-08: menu opens in Options (adjust hint [[padleft]] accepted), blocked in the quit dialog (back hint with
  <= 6 texts). Stutter fix toggle: FixStutter = on/off in the INI and "Stutter fix" in the menu (0x477904 je/jmp),
  applies on Accept. User tested all: OK. Known issues added to README (dock minikit text, gold brick counter).
