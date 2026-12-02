# Work in progress (branch wip/ini-menu)

Tracking notes for the work after PiratesTweaks 1.0. Not for main: commits will be picked or rewritten later.

- `pirates-ini-menu.md`: Resolution / AspectRatio settings, Linux launch script, in-game "Pirates Tweaks" menu (F1),
  decisions, findings, next steps (runtime resolution change and two-way sync with the game's video menu).
- `pirates-asi.md`: how 1.0 was ported from the live patches.
- `lpotc-widescreen-stutter.md`: the full research log of the wide-screen and stutter work.
- `lego-mods-roadmap.md`: cross-game roadmap (INI aspect/resolution, in-game options, FOV in every game, naming).

State: menu works on the title and pause screens (FOV and aspect apply at once, resolution on restart, saved to the
INI). Next: record the native video menu changing resolution to find the apply routine.
