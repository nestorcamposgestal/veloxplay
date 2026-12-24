#!/bin/bash
# screens.sh <prefix> "<width> <height>" [keys...]: opens the app and saves <prefix>-0.png, then
# presses the keys of each argument ("Down+Return", "ctrl_o", "wait2") and saves one more picture.
# "mouse640x360" moves the mouse, "click" clicks and "click4" or "click5" turn its wheel.
# ARGS has the arguments of the app, XENV its environment variables, and SETTLE the seconds before
# the first picture. It ends by printing the QML warnings.
D=$(cd "$(dirname "$0")" && pwd); OUT=$1; SIZE=$2; shift 2; export DISPLAY="${DISPLAY:-:78}"
XENV= "$D/setting.sh" d3d11_startup_pending false
"$D/run.sh" 80 "$WINENV/build/gui/chiaki.exe" $ARGS > "$OUT.log" 2>&1 & P=$!
for i in $(seq 40); do sleep 0.5; [ -n "$(xdotool search --onlyvisible --name . 2>/dev/null)" ] && break; done
sleep 1
for w in $(xdotool search --onlyvisible --name .); do xdotool windowmove $w 0 0 windowsize $w $SIZE; xdotool windowfocus $w; done
sleep "${SETTLE:-3}"
shot() { import -window root -crop "${SIZE/ /x}+0+0" +repage "$OUT-$1.png"; }
shot 0; n=0
for keys in "$@"; do
	n=$((n+1))
	for key in ${keys//+/ }; do
		case $key in
			wait*) sleep "${key#wait}";;
			mouse*) xy=${key#mouse}; xdotool mousemove "${xy%x*}" "${xy#*x}";;
			click*) b=${key#click}; xdotool mousedown "${b:-1}" sleep 0.1 mouseup "${b:-1}";;
			*) xdotool key "${key//_/+}";; esac
		sleep 0.25
	done
	sleep 0.7; shot $n
done
pkill -P $P; kill $P 2>/dev/null; wait $P 2>/dev/null
# Qt sends its messages to OutputDebugString
grep -a "OutputDebugStringW L" "$OUT.log" | sed -E 's/^[0-9a-f]+:warn:seh:OutputDebugStringW L"//; s/\\n"$//' | grep "qrc:"
