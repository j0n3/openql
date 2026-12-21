#!/bin/bash
# Showcase ffmpeg wrapper. Installed as `ffmpeg` next to the showcase game binary,
# where the engine's `video` command looks for it (code/client/cl_avi.c).
#
# Without a control file it is plain ffmpeg. With SHOWCASE_CTL naming a readable file
# (written by shoot.py before each `video`), it keeps the engine's input side as it is
# (raw AVI on stdin, I420 already in BT.709 limited range, the engine's -vf) and
# replaces the output side: shoot.py's codec, an optional pre-roll trim, an exact
# frame count (ffmpeg stops reading; the engine then stops the video by itself),
# and shoot.py's output path (.mkv under takes/).
#
# Control file: shell assignments, sourced here:
#   OUT=/abs/path.mkv  CODEC="-c:v ..."  FRAMES=N  TRIM=K  ARGS_LOG=/abs/path
#   AUDIO="-c:a flac -ar 48000" ATRIM=seconds   (optional: keep the game sound, pre-roll cut)
REAL=/usr/bin/ffmpeg
if [ -z "$SHOWCASE_CTL" ] || [ ! -r "$SHOWCASE_CTL" ]; then
  exec "$REAL" "$@"
fi
# shellcheck disable=SC1090
. "$SHOWCASE_CTL"
in_args=() vf=""
while [ $# -gt 0 ]; do
  case "$1" in
    -i) in_args+=(-i "$2"); shift 2 ;;
    -f) in_args+=(-f "$2"); shift 2 ;;
    -vf) vf="$2"; shift 2 ;;
    *) shift ;;   # the engine's codec options and output: replaced below
  esac
done
if [ -n "$TRIM" ] && [ "$TRIM" -gt 0 ]; then
  vf="${vf:+$vf,}trim=start_frame=${TRIM},setpts=PTS-STARTPTS"
fi
cmd=("$REAL" -hide_banner -loglevel warning "${in_args[@]}")
[ -n "$vf" ] && cmd+=(-vf "$vf")
[ -n "$FRAMES" ] && cmd+=(-frames:v "$FRAMES")
# shellcheck disable=SC2206
cmd+=($CODEC -colorspace bt709 -color_primaries bt709 -color_trc bt709)
if [ -n "$AUDIO" ]; then
  # shellcheck disable=SC2206
  cmd+=(-af "atrim=start=${ATRIM:-0},asetpts=PTS-STARTPTS" $AUDIO -shortest)
else
  cmd+=(-an)
fi
cmd+=(-y "$OUT")
[ -n "$ARGS_LOG" ] && printf '%q ' "${cmd[@]}" > "$ARGS_LOG"
exec "${cmd[@]}"
