#!/usr/bin/env bash
# start_bat_check.sh - checks that start.bat starts the model settings.txt names
# (Windows, Git Bash), in an installed folder with models/ filled:
#
#   tools/start_bat_check.sh <installed folder> [port]
#
# For each form of the settings line ("model=0.5B", "model = 0.5B",
# "model=1.5B") it writes settings.txt, runs start.bat --port <port>, reads
# GET /status, stops the server and prints one line; exit code 0 when each
# answered with the model the line names. Removes settings.txt at the end.
set -u
dir=$(cd "$1" && pwd) port=${2:-8097}
bat=$(cygpath -w "$dir/start.bat")
fail=0
for line in "model=0.5B" "model = 0.5B" "model=1.5B"; do
    printf '%s\r\n' "$line" > "$dir/settings.txt"
    cmd //c "$bat --port $port" < /dev/null > "$dir/start_bat_check.log" 2>&1 &
    s=
    for _ in $(seq 60); do s=$(curl -s "http://127.0.0.1:$port/status") && [ -n "$s" ] && break; sleep 1; done
    taskkill //F //IM st-vibevoice-server.exe > /dev/null 2>&1
    sleep 1
    want=${line##*=}; want=${want// /}
    if echo "$s" | grep -q "\"model\":\"$want\""; then echo "PASS '$line' -> $s"
    else echo "FAIL '$line' -> ${s:-no answer}"; fail=1; fi
done
rm -f "$dir/settings.txt" "$dir/start_bat_check.log"
exit $fail
