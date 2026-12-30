#!/bin/sh
# OpenQL Olympics local client: loads oly_stadium with the mode on, in its own home
# so another install's game modules never load. Quake Live's own data (pak00.pk3)
# is found through Steam. Lives next to current/ in the install; set ROOT to it.
ROOT=${OLY_ROOT:-$(cd "$(dirname "$0")" && pwd)}
HOME_DIR="$ROOT/home"
mkdir -p "$HOME_DIR/baseq3"
cd "$ROOT/current" || exit 1
[ $# -eq 0 ] && set -- +map oly_stadium race
exec ./openql.x86_64 +set fs_homepath "$HOME_DIR" +set oly_enable 1 +set sv_cheats 0 "$@"
