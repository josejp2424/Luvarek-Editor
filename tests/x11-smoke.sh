#!/bin/sh
# Real X session: type, save with Ctrl+S, quit with Ctrl+Q; then unsaved changes must block the quit.
BIN="$1"
for c in Xvfb xdotool nvim; do command -v $c >/dev/null || exit 77; done
T=$(mktemp -d); export HOME="$T" XDG_CONFIG_HOME="$T/c" XDG_STATE_HOME="$T/s" XDG_DATA_HOME="$T/d"
export QT_QPA_PLATFORM=xcb LC_ALL=C.UTF-8
D=:$((90 + $$ % 500)); Xvfb $D -screen 0 1280x800x24 >/dev/null 2>&1 & X=$!
export DISPLAY=$D
trap 'kill $X $A 2>/dev/null; rm -rf "$T"' EXIT
sleep 1
"$BIN" & A=$!
sleep 3
W=$(xdotool search --onlyvisible --name '^Luvarek Editor$' | head -1)
[ -n "$W" ] || { echo "welcome window missing"; exit 1; }
xdotool windowfocus --sync "$W"; xdotool key ctrl+n; sleep 1
xdotool getwindowname "$W" | grep -q 'Untitled' || { echo "new document did not leave welcome"; exit 1; }
xdotool key ctrl+w; sleep 1
[ "$(xdotool getwindowname "$W")" = "Luvarek Editor" ] || { echo "closing last tab did not return to welcome"; exit 1; }
xdotool key ctrl+q; sleep 2
kill -0 $A 2>/dev/null && { echo "could not quit from welcome"; exit 1; }
"$BIN" "$T/a.txt" & A=$!
sleep 3
W=$(xdotool search --onlyvisible --name 'Luvarek Editor' | head -1); [ -n "$W" ] || exit 1
xdotool windowfocus --sync $W; sleep 0.3
xdotool type --delay 40 'hello <luvarek>'; sleep 0.5
xdotool key ctrl+s; sleep 1
[ "$(cat "$T/a.txt")" = 'hello <luvarek>' ] || { echo "save failed: $(cat "$T/a.txt")"; exit 1; }
xdotool key ctrl+a; sleep 0.5; xdotool key ctrl+c; sleep 0.5; xdotool key End Return ctrl+v; sleep 0.8
xdotool key ctrl+q; sleep 1.5
kill -0 $A 2>/dev/null || { echo "quit with unsaved changes"; exit 1; }
xdotool key Escape; sleep 0.5
xdotool windowfocus --sync $W; xdotool key ctrl+s; sleep 1
cat "$T/a.txt"
[ "$(grep -c 'hello <luvarek>' "$T/a.txt")" -ge 2 ] || { echo "copy/paste failed"; exit 1; }
xdotool key ctrl+q; sleep 2
kill -0 $A 2>/dev/null && { echo "did not quit"; exit 1; }
# A mouse selection followed by a tab change must leave the editor writable.
echo 'select me please' > "$T/s.txt"; echo uno > "$T/b.txt"
"$BIN" "$T/s.txt" "$T/b.txt" & A=$!
sleep 3
W=$(xdotool search --onlyvisible --name 'Luvarek Editor' | head -1)
xdotool windowmove $W 0 0 windowsize $W 700 420 windowfocus --sync $W; sleep 0.5
xdotool mousemove 40 99 mousedown 1; sleep 0.2; xdotool mousemove 140 99; sleep 0.3; xdotool mouseup 1; sleep 0.5
xdotool key ctrl+Tab; sleep 0.8; xdotool type hola; sleep 0.5; xdotool key ctrl+s; sleep 1
grep -q hola "$T/b.txt" || { echo "typing lost after tab change: $(cat "$T/b.txt")"; exit 1; }
[ "$(cat "$T/s.txt")" = 'select me please' ] || { echo "other document changed"; exit 1; }
xdotool key ctrl+q; sleep 1.5
exit 0
