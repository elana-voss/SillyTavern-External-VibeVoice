#!/usr/bin/env bash
# server_check.sh - checks an installed server folder end to end with curl:
#
#   tools/server_check.sh <installed folder> <1.5B|0.5B> [port]
#
# The folder is what `cmake --install` made, with models/ filled (hard links
# are enough). Starts bin/st-vibevoice-server there, then: GET /status,
# GET /voices, OPTIONS preflight, a render of one sentence per listed voice
# (WAV duration and peak level), a voice upload (1.5B: saved and listed,
# then rendered; 0.5B: refused), a bad name and an unknown voice. The rendered
# WAVs and the table go to <folder>/check/; prints one line per check and a
# summary. Exit code 0 when every check passed.
set -u
dir=$1 model=$2 port=${3:-8095}
url="http://127.0.0.1:$port"
out="$dir/check"
mkdir -p "$out"
table="$out/table.txt"
: > "$table"
pass=0 fail=0
py=python; command -v python > /dev/null || py=python3  # Linux has python3 only
say() { echo "$1" | tee -a "$table"; }
ok() { if [ "$1" = 0 ]; then pass=$((pass + 1)); say "PASS $2"; else fail=$((fail + 1)); say "FAIL $2"; fi; }

wavinfo() {  # file -> "seconds peak" or "bad"
    "$py" -c "
import sys, wave, array
try:
    w = wave.open(sys.argv[1]); n = w.getnframes(); a = array.array('h', w.readframes(n))
    print(f'{n / w.getframerate():.1f} {max(abs(x) for x in a) / 32768:.2f}')
except Exception as e:
    print('bad', e)" "$1"
}

(cd "$dir" && exec ./bin/st-vibevoice-server --model "$model" --port "$port") > "$out/server.log" 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT
t0=$SECONDS
until grep -q " ready: " "$out/server.log" 2>/dev/null; do
    kill -0 $pid 2>/dev/null || { say "FAIL server exited: $(tail -3 "$out/server.log")"; exit 1; }
    [ $((SECONDS - t0)) -gt 300 ] && { say "FAIL server not ready after 300 s"; exit 1; }
    sleep 1
done
say "server ready after $((SECONDS - t0)) s: $(grep ready "$out/server.log")"

status=$(curl -s "$url/status")
echo "$status" | grep -q "\"model\":\"$model\""; ok $? "status $status"
voices=$(curl -s "$url/voices")
say "voices $voices"
pre=$(curl -s -o /dev/null -w '%{http_code}' -X OPTIONS -H 'Origin: http://x' \
      -H 'Access-Control-Request-Headers: authorization,content-type' "$url/render")
cors=$(curl -s -D - -o /dev/null "$url/status" | tr -d '\r' | grep -i '^access-control-allow-origin: \*')
[ "$pre" = 204 ] && [ -n "$cors" ]; ok $? "OPTIONS $pre, $cors"

render() {  # voice file -> 0 when a WAV of sound came back
    local t=$SECONDS code info
    code=$(curl -s -o "$2" -w '%{http_code} %{content_type}' -H 'Content-Type: application/json' \
           -d "{\"text\": \"The quick brown fox jumps over the lazy dog, and then it rests.\", \"voice\": \"$1\"}" \
           "$url/render")
    info=$(wavinfo "$2")
    say "  render $1: $code, $info, $((SECONDS - t)) s"
    [ "${code%% *}" = 200 ] && [ "${code#* }" = audio/wav ] && [ "${info%% *}" != bad ] &&
        awk -v i="$info" 'BEGIN { split(i, f, " "); exit !(f[1] > 2 && f[2] > 0.05) }'
}

# one id per line: a voice name may hold spaces
while IFS= read -r v; do
    render "$v" "$out/$v.wav"; ok $? "render $v"
done < <(echo "$voices" | "$py" -c "import sys, json; print('\n'.join(x['voice_id'] for x in json.load(sys.stdin)))" | tr -d '\r')  # Python on Windows ends lines with CR LF

if [ "$model" = 1.5B ]; then
    first=$(ls "$dir/voices/"*.wav | head -n 1)
    code=$(curl -s -o "$out/up.json" -w '%{http_code}' -F "name=Check Voice" -F "file=@$first" "$url/voices")
    [ "$code" = 201 ] && [ -f "$dir/voices/Check Voice.wav" ] &&
        curl -s "$url/voices" | grep -q '"Check Voice"'
    ok $? "upload $code $(cat "$out/up.json")"
    render "Check Voice" "$out/upload.wav"; ok $? "render the uploaded voice"
    rm -f "$dir/voices/Check Voice.wav"
    code=$(curl -s -o "$out/bad.json" -w '%{http_code}' -F "name=../evil" -F "file=@$first" "$url/voices")
    [ "$code" = 400 ] && [ ! -e "$dir/evil.wav" ]; ok $? "bad name $code $(cat "$out/bad.json")"
else
    code=$(curl -s -o "$out/up.json" -w '%{http_code}' -F "name=Check" -F "file=@$out/$(echo "$voices" | "$py" -c "import sys, json; print(json.load(sys.stdin)[0]['voice_id'])").wav" "$url/voices")
    [ "$code" = 400 ] && grep -q 1.5B "$out/up.json"; ok $? "upload refused $code $(cat "$out/up.json")"
fi
code=$(curl -s -o "$out/nf.json" -w '%{http_code}' -H 'Content-Type: application/json' \
       -d '{"text": "Hi.", "voice": "nobody"}' "$url/render")
[ "$code" = 404 ]; ok $? "unknown voice $code $(cat "$out/nf.json")"

say "$pass passed, $fail failed ($model); table and WAVs in $out"
[ "$fail" = 0 ]
