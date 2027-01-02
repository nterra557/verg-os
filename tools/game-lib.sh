# Shared helpers for the ISO wrapper. Sourced by build-iso.sh.
#
# A game on the same PC should keep the processor. The wrapper polls
# game_running and lowers the builder container's CPU share while a game
# is open.

game_running() {
    # Steam, gamescope, and a few common launchers. Match the process name
    # so a path that merely contains "steam" does not count.
    if pgrep -x steam >/dev/null 2>&1; then
        return 0
    fi
    if pgrep -x steamwebhelper >/dev/null 2>&1; then
        return 0
    fi
    if pgrep -x gamescope >/dev/null 2>&1; then
        return 0
    fi
    if pgrep -x lutris >/dev/null 2>&1; then
        return 0
    fi
    if pgrep -x heroic >/dev/null 2>&1; then
        return 0
    fi
    if pgrep -x bottles >/dev/null 2>&1; then
        return 0
    fi
    # A Windows game under Wine or Proton keeps wineserver and a .exe.
    if pgrep -x wineserver >/dev/null 2>&1 && pgrep -f '\.exe( |$)' >/dev/null 2>&1; then
        return 0
    fi
    return 1
}
