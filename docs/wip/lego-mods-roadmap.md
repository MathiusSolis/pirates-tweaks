# LEGO mods: cross-game roadmap (future, not started)

Scope: every LEGO mod in ~/Documentos/repos: complete-tweaks (The Complete Saga; replaces StudGrab + StutterFix),
trilogy-tweaks (LSW II), lsw-tweaks (LSW 2005; was lego-star-wars-2005-fix-widescreen-extra-fix), pirates-tweaks.
Naming rule (user): one "<game>-tweaks" mod per game; every new feature for a game goes into its tweaks mod. Planned after PiratesTweaks is complete. Nothing here
is being implemented yet.

## F1. Configuration via INI: aspect ratio and resolution
- Every mod reads an INI with `AspectRatio = auto | 16:9 | 21:9 | 32:9 | w:h | number` (as TrilogyTweaks and the
  Widescreen Extra Fix already do).
- Optional `Resolution` and a separate viewport/aspect: render at one resolution with another aspect (e.g. 1920x1080
  rendered with a 32:9 aspect and stretched to 3840x1080), like the LEGO Harry Potter patch.
- Notes: forcing the aspect is easy where all formulas use one ratio value. Custom resolutions need adding modes to
  the game's list or scaling at present time (on Linux today: WINE_FULLSCREEN_FSR_CUSTOM_MODE).
- Supported aspect range: 16:9..32:9 (wider shows unmodelled geometry); outside it, do nothing and log.

## F2. In-game options (better user experience)
- Try to expose the options inside the game's own options menu, as "Saga Tweaks" does for The Complete Saga, so a
  user only copies the .asi and configures everything in game. The INI stays as fallback / for values the menu
  cannot show.

## F3. The Complete Saga: merge StutterFix + StudGrab into one all-in-one mod
- New name: **complete-tweaks** (repo and .asi), includes both fixes; old repos point to it.
- Keep each fix switchable (INI and, if F2 works, in game).

## F4. Camera field of view option (zoom out) in every game
- As in PiratesTweaks (`FOV` multiplier in the INI, default 1.0): on wide screens the cameras are too close. Find each
  game's camera fov formula, multiply it, and make every HUD/effect correction follow the live fov.
- Per game: The Complete Saga, LSW II, LSW 2005 (on top of the widescreen fix), Pirates (done).

## Status
- [ ] F1  [ ] F2  [x] F3  [ ] F4 (Pirates done)  ;  F3 (built 2026-12-01: ~/Documentos/repos/complete-tweaks, not yet tested in game)
