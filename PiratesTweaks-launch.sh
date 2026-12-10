#!/bin/sh
# PiratesTweaks-launch.sh: Linux/Proton launcher. Steam launch options:
#     /path/to/game/PiratesTweaks-launch.sh %command%
# Proton only offers its own list of full-screen modes. This reads Resolution from PiratesTweaks.ini (next to
# LEGOPirates.exe) and adds that mode to Proton's list (WINE_FULLSCREEN_FSR_CUSTOM_MODE) before starting the game.
# With Resolution = auto (or no INI) it changes nothing. It also sets WINEDLLOVERRIDES for the ASI loader.
dir=$(dirname "$0")
for a in "$@"; do
    case "$a" in *[Ll][Ee][Gg][Oo][Pp]irates.exe|*LEGOPirates.exe) dir=$(dirname "$a") ;; esac
done
ini="$dir/PiratesTweaks.ini"
if [ -f "$ini" ]; then
    res=$(sed -n 's/^[[:space:]]*Resolution[[:space:]]*=[[:space:]]*\([0-9]\{3,5\}[xX][0-9]\{3,5\}\).*/\1/p' "$ini" | head -n 1)
    if [ -n "$res" ]; then
        export WINE_FULLSCREEN_FSR=1
        export WINE_FULLSCREEN_FSR_CUSTOM_MODE=$(echo "$res" | tr X x)
    fi
fi
case ",$WINEDLLOVERRIDES," in *dinput8=*) ;; *) export WINEDLLOVERRIDES="dinput8=n,b${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}" ;; esac
exec "$@"
