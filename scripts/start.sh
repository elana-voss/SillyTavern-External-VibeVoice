#!/usr/bin/env bash
# start.sh - starts the VibeVoice server for SillyTavern on Linux: the first
# time it asks for the model (saved in settings.txt); at a later start it
# names the model and for 5 seconds the other model's number (1 or 2)
# switches to it and saves that (no wait when input or output is not a
# terminal). Then it downloads what that model needs (models.txt lists it;
# the server's --downloads mode reads it and settings.txt and rewrites
# settings.txt) into models/ with curl: each file to <file>.part, resumed
# where it stopped (-C -), renamed when complete, with a bar showing percent and
# time left. HF_TOKEN, when set, is sent as "Authorization: Bearer";
# HF_ENDPOINT replaces https://huggingface.co (a mirror). Then the server
# runs until Ctrl+C. Options after start.sh go to the server (--port N).
set -u
cd "$(dirname "$0")" || exit 1

# The server's --downloads lines (its head says which) into $lines:
# models.txt and settings.txt are read there; on a fault its one line and exit.
get_lines() {
    lines=$(./bin/st-vibevoice-server --downloads "$@") || { [ -n "$lines" ] && echo "$lines"; exit 1; }
}
field() {  # the fields after the first word of the line starting with $1
    local l
    while read -r l; do case "$l" in "$1 "*) echo "${l#"$1 "}"; return ;; esac; done <<< "$lines"
}

size_of() { stat -L -c %s "$1" 2>/dev/null || echo 0; }  # -L: a model linked into models/ counts by its target

# ---------- the model ----------
asked=0
if [ ! -f settings.txt ]; then
    get_lines
    gb15=$(field "size 1.5B") gb05=$(field "size 0.5B")
    echo "Which VibeVoice model?"
    echo "  1) 1.5B: better voice, takes any WAV as a voice ($gb15 GB download, about 4 GB of graphics memory)"
    echo "  2) 0.5B: faster, two built-in voices only ($gb05 GB download, about 2 GB of graphics memory)"
    read -r -p "Choose 1 or 2 [1]: " answer
    if [ "${answer// /}" = "2" ]; then choice=0.5B; else choice=1.5B; fi
    echo "model=$choice" > settings.txt
    echo "Saved in settings.txt. To change it later, press its number while the server starts."
    asked=1
fi
get_lines

# ---------- the other model: its number within 5 seconds switches ----------
if [ "$asked" = 0 ] && [ -t 0 ] && [ -t 1 ]; then
    model=$(field model)
    read -r other key gb <<< "$(field other)"
    size=""
    [ -n "$gb" ] && size=" ($gb GB download)"
    while read -r -s -n 1 -t 0.01 _; do :; done  # keys pressed before the question
    echo "Loading $model. Press $key within 5 seconds to use $other instead$size."
    end=$((SECONDS + 5))
    while [ "$SECONDS" -lt "$end" ]; do
        read -r -s -n 1 -t $((end - SECONDS)) k
        rc=$?  # the status decides, not the key: Enter reads as ''
        [ "$rc" -gt 128 ] && continue  # timed out
        [ "$rc" -ne 0 ] && break  # input closed
        if [ "$k" = "$key" ]; then  # any other key is ignored
            get_lines --model "$other" --save
            if [ "$(field saved)" = yes ]; then echo "Saved in settings.txt: $other from now on."
            else echo "Could not save settings.txt (read-only?): $other only this time."; fi
            break
        fi
    done
fi

model=$(field model)
# no model line: settings.txt could not be written at the first start
[ -n "$model" ] || { echo "settings.txt: model= is not 1.5B or 0.5B"; exit 1; }
files=()
while read -r word rest; do
    [ "$word" = file ] && files+=("$rest")
done <<< "$lines"

human() {  # bytes -> "1.23 GB" or "45.6 MB"
    awk -v b="$1" 'BEGIN { if (b >= 1073741824) printf "%.2f GB", b / 1073741824;
                           else printf "%.1f MB", b / 1048576 }'
}

clock() {  # seconds -> m:ss or h:mm:ss
    local s=$1
    if [ "$s" -ge 3600 ]; then printf '%d:%02d:%02d' $((s / 3600)) $((s % 3600 / 60)) $((s % 60))
    else printf '%d:%02d' $((s / 60)) $((s % 60)); fi
}

bar() {  # name have size rate(bytes/s)
    local name=$1 have=$2 size=$3 rate=$4 width=30
    local pct=$((have * 100 / size)) done=$((have * width / size)) left="--:-- left"
    if [ "$have" -ge "$size" ]; then left="done"
    elif [ "$rate" -gt 0 ]; then left="$(clock $(((size - have) / rate))) left"; fi
    local fill
    fill="$(printf '%*s' "$done" '' | tr ' ' '#')$(printf '%*s' $((width - done)) '' | tr ' ' '-')"
    local text="$name [$fill] $(printf '%3d' "$pct")%  $(human "$have") / $(human "$size")  $left"
    # padded to the longest line drawn for this file, so a shorter one leaves no letters behind
    [ "${#text}" -gt "$bar_w" ] && bar_w=${#text}
    printf '\r%-*s' "$bar_w" "$text"
}

curl_pid=""
bar_w=0  # the longest bar line of the current file
trap '[ -n "$curl_pid" ] && kill "$curl_pid" 2>/dev/null; echo; echo "Stopped; start again to resume."; exit 1' INT TERM

download() {  # url name size; returns 0 when models/name is complete
    local url=$1 name=$2 size=$3
    bar_w=0
    local dest="models/$name" part="models/$name.part"
    if [ -f "$dest" ]; then
        [ "$(size_of "$dest")" -eq "$size" ] && return 0
        echo "models/$name has the wrong size; delete it and start again."
        return 1
    fi
    [ "$(size_of "$part")" -gt "$size" ] && rm -f "$part"
    local start auth=()
    start=$(size_of "$part")
    if [ "$start" -eq "$size" ]; then  # complete, stopped before the rename
        mv "$part" "$dest"
        return 0
    fi
    [ -n "${HF_TOKEN:-}" ] && auth=(-H "Authorization: Bearer $HF_TOKEN")
    curl -sS -L --fail -C - -w '%{http_code}' -o "$part" ${auth[@]+"${auth[@]}"} "$url" \
        > models/curl-out.txt 2> models/curl-err.txt &
    curl_pid=$!
    local t0=$SECONDS have rate
    while kill -0 "$curl_pid" 2>/dev/null; do
        have=$(size_of "$part")
        rate=0
        [ $((SECONDS - t0)) -ge 2 ] && rate=$(((have - start) / (SECONDS - t0)))
        bar "$name" "$have" "$size" "$rate"
        sleep 0.5
    done
    wait "$curl_pid"
    local rc=$?
    curl_pid=""
    have=$(size_of "$part")
    bar "$name" "$have" "$size" 0
    echo
    local code why
    code=$(cat models/curl-out.txt 2>/dev/null)
    why=$(cat models/curl-err.txt 2>/dev/null)
    rm -f models/curl-out.txt models/curl-err.txt
    if [ "$rc" -eq 0 ] && [ "$have" -eq "$size" ]; then
        mv "$part" "$dest"
        return 0
    fi
    case "$code" in
    *429*)
        echo "Hugging Face answered 429 Too Many Requests: it counts downloads without login per"
        echo "address and 5 minutes. Wait a few minutes, or set HF_TOKEN (see README), then start again." ;;
    *401* | *403*)
        echo "Hugging Face refused the download ($code): check HF_TOKEN (see README)." ;;
    *)
        echo "Download of $name stopped (curl exit $rc, HTTP $code): $why"
        echo "Start again to resume it." ;;
    esac
    return 1
}

command -v curl > /dev/null || { echo "curl is missing: install it (for example: sudo apt install curl)."; exit 1; }
mkdir -p models
for f in "${files[@]}"; do
    # shellcheck disable=SC2086  # url, name and size hold no spaces
    download $f || exit 1
done
trap - INT TERM
exec ./bin/st-vibevoice-server --model "$model" "$@"
