# PiratesTweaks .asi (port of the live patches)

Objective: one PiratesTweaks.asi with every live-tested fix (widescreen HUD/menus/effects 16:9..32:9, stutter
limiter, FOV option), INI with FOV, log. Engram mirror: disabled by user request (local file only).
Route: inline (one C file + generated header; docs). TDD: not configured (manual in-game checks by the user).

Tasks
- [x] T1 tools/research/dump_caves.py: dump the tested caves (0xA31400..0xA32000) + hook sites from the live
      patched game -> src/caves.h (data addresses inside are overwritten by the factor thread)
- [x] T2 src/piratestweaks.c: wait for SteamStub, write caves + hooks, factor thread (ratio from camera aspect
      [0xE06F28], fov [0xE06F20]; neutral outside 16:9..32:9 or game aspect option != screen), FOV option, limiter, log
- [x] T3 INI + README (install, options, what it fixes) + RESEARCH patch layout; make dist
- [x] T4 user test: 32:9, 21:9 (chapter panel, select, wheel, portraits, aim), 16:9, FOV 1.2, stutter spots
Acceptance: user confirms in game with only the .asi installed.

Progress
- T1 done: src/caves.h generated from the live game (3072 bytes caves, 13 sites). Route: inline.
- T2 done: src/piratestweaks.c (factor thread every 10 ms, ratio from camera aspect, neutral outside 16:9..32:9,
  FOV option, wait for SteamStub, refuses if the slack is not empty). Built clean. Commit a16b904.
- Installed in the game folder: dinput8.dll (Ultimate ASI Loader, copied from the Saga folder), PiratesTweaks.asi/.ini.
  Steam launch options need WINEDLLOVERRIDES="dinput8=n,b" (user sets it).
- Next: T4 user test, then T3 README/dist.
- T3 done: README (what it fixes, install, INI FOV, how it works), RESEARCH section 6 (the mod), dist zip
  PiratesTweaks-1.0.zip (asi, ini, README, LICENSE). Commit 471f1e3.
- T4: user confirmed the .asi works ("Perfecto, funciona"), auto ratio on resolution change. Further HUD issues will
  be handled as they appear.
