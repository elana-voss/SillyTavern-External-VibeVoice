#!/usr/bin/env bash
# start_bat_check.sh - checks that start.bat starts the model settings.txt names
# (Windows, Git Bash), in an installed folder with models/ filled:
#
#   tools/start_bat_check.sh <installed folder> [port]
#
# For each form of the settings line (spaces, case, tab, BOM, two lines,
# each model) it writes settings.txt, runs start.bat --port <port>, reads
# GET /status, stops the server and prints one line; exit code 0 when each
# answered with the model the line names. Removes settings.txt at the end.
set -u
dir=$(cd "$1" && pwd) port=${2:-8097}
fail=0
# want|settings.txt (a printf format): spaces, case, tab and BOM, two lines
# (the first counts)
for c in '0.5B|model=0.5B' '0.5B|model = 0.5B' '0.5B|Model=0.5B' \
         '0.5B|\xEF\xBB\xBFmodel\t=0.5B' '1.5B|model=1.5B\r\nmodel=0.5B' '1.5B|model=1.5B'; do
    want=${c%%|*} line=${c#*|}
    # shellcheck disable=SC2059  # the line is a printf format on purpose
    printf "$line\r\n" > "$dir/settings.txt"
    # run from the folder (a path with spaces or [ ] is never quoted for cmd),
    # as .\start.bat: NoDefaultCurrentDirectoryInExePath=1 hides a bare name
    (cd "$dir" && exec cmd //c '.\start.bat' --port "$port") < /dev/null > "$dir/start_bat_check.log" 2>&1 &
    job=$!
    s=
    for _ in $(seq 180); do s=$(curl -s "http://127.0.0.1:$port/status") && [ -n "$s" ] && break; kill -0 $job 2>/dev/null || break; sleep 1; done
    # only the server on this port, not one the user runs on another
    pid=$(netstat -ano | awk -v p=":$port" '$2 ~ p"$" && $4 == "LISTENING" {print $5; exit}')
    [ -n "$pid" ] && taskkill //F //PID "$pid" > /dev/null 2>&1
    sleep 1
    if echo "$s" | grep -q "\"model\":\"$want\""; then echo "PASS '$line' -> $s"
    else echo "FAIL '$line' -> ${s:-no answer}"; fail=1; fi
done
rm -f "$dir/settings.txt" "$dir/start_bat_check.log"
exit $fail
