#!/usr/bin/env bash
# start.sh - starts the VibeVoice server for SillyTavern on Linux: the first
# time it asks for the model (saved in settings.txt); at a later start it
# names the model and for 5 seconds the other model's number (1 or 2)
# switches to it and saves that (no wait when input or output is not a
# terminal). Then it downloads what that model needs (models.txt lists it) into models/ with curl: each file to <file>.part, resumed where
# it stopped (-C -), renamed when complete, with a bar showing percent and
# time left. HF_TOKEN, when set, is sent as "Authorization: Bearer";
# HF_ENDPOINT replaces https://huggingface.co (a mirror). Then the server
# runs until Ctrl+C. Options after start.sh go to the server (--port N).
set -u
cd "$(dirname "$0")" || exit 1

endpoint="${HF_ENDPOINT:-https://huggingface.co}"
endpoint="${endpoint%/}"

# ---------- the model ----------
asked=0
if [ ! -f settings.txt ]; then
    echo "Which VibeVoice model?"
    echo "  1) 1.5B: better voice, takes any WAV as a voice (3.2 GB download, about 4 GB of graphics memory)"
    echo "  2) 0.5B: faster, two built-in voices only (1.7 GB download, about 2 GB of graphics memory)"
    read -r -p "Choose 1 or 2 [1]: " answer
    if [ "${answer// /}" = "2" ]; then choice=0.5B; else choice=1.5B; fi
    echo "model=$choice" > settings.txt
    echo "Saved in settings.txt. To change it later, press its number while the server starts."
    asked=1
fi
# The key and the value in any case, a UTF-8 BOM dropped, as start.ps1 reads
# it on Windows.
model=$(sed -n '1s/^\xEF\xBB\xBF//; s/^[[:space:]]*model[[:space:]]*=[[:space:]]*\([^[:space:]]*\).*/\1/Ip' settings.txt | head -n 1)
model=${model^^}
if [ "$model" != "1.5B" ] && [ "$model" != "0.5B" ]; then
    echo "settings.txt: model=$model is not 1.5B or 0.5B"
    exit 1
fi

# ---------- what each model needs: model url file size-in-bytes, from models.txt ----------
[ -f models.txt ] || { echo "models.txt is missing: unpack the zip again."; exit 1; }
rows=()
while read -r need _role repo rev path bytes _ || [ -n "${need:-}" ]; do
    need=${need%$'\r'}; bytes=${bytes%$'\r'}  # a list saved with Windows line ends
    case "$need" in '' | '#'*) continue ;; esac
    case "$bytes" in '' | *[!0-9]*) echo "models.txt: no size in bytes in: $need $_role $repo $rev $path"; exit 1 ;; esac
    rows+=("$need $endpoint/$repo/resolve/$rev/$path ${path##*/} $bytes")
done < models.txt

size_of() { stat -L -c %s "$1" 2>/dev/null || echo 0; }  # -L: a model linked into models/ counts by its target

# Sets the first model= line of settings.txt to $1 (in the forms read above:
# a BOM, spaces, tab, any case), keeping the other lines and their line ends.
set_model() {
    # the BOM passed as a string: mawk, Debian's awk, may not read \x in a regex
    awk -v to="$1" -v bom="$(printf '\357\273\277')" 'NR == 1 { sub("^" bom, "") }
        !done && tolower($0) ~ /^[[:space:]]*model[[:space:]]*=/ {
            print "model=" to (/\r$/ ? "\r" : ""); done = 1; next }
        { print }' settings.txt > settings.txt.new && mv -f settings.txt.new settings.txt && return 0
    rm -f settings.txt.new
    return 1
}

# ---------- the other model: its number within 5 seconds switches ----------
if [ "$asked" = 0 ] && [ -t 0 ] && [ -t 1 ]; then
    if [ "$model" = 1.5B ]; then other=0.5B key=2; else other=1.5B key=1; fi  # as in the first-start question
    missing=0  # what the download will fetch: absent files less their .part (a wrong-size file is download()'s error)
    for r in "${rows[@]}"; do
        read -r need _url name bytes <<< "$r"
        [ "$need" = "$other" ] && [ ! -e "models/$name" ] || continue
        part=$(size_of "models/$name.part")
        [ "$part" -gt "$bytes" ] && part=0  # download() starts it again
        missing=$((missing + bytes - part))
    done
    size=""
    [ "$missing" -gt 0 ] && size=$(LC_ALL=C awk -v b="$missing" 'BEGIN { printf " (%.1f GB download)", b / 1e9 }')
    while read -r -s -n 1 -t 0.01 _; do :; done  # keys pressed before the question
    echo "Loading $model. Press $key within 5 seconds to use $other instead$size."
    end=$((SECONDS + 5))
    while [ "$SECONDS" -lt "$end" ]; do
        read -r -s -n 1 -t $((end - SECONDS)) k
        rc=$?  # the status decides, not the key: Enter reads as ''
        [ "$rc" -gt 128 ] && continue  # timed out
        [ "$rc" -ne 0 ] && break  # input closed
        if [ "$k" = "$key" ]; then  # any other key is ignored
            model=$other
            if set_model "$other"; then echo "Saved in settings.txt: $model from now on."
            else echo "Could not save settings.txt (read-only?): $model only this time."; fi
            break
        fi
    done
fi

files=()
for r in "${rows[@]}"; do
    read -r need url name bytes <<< "$r"
    if [ "$need" = all ] || [ "$need" = "$model" ]; then files+=("$url $name $bytes"); fi
done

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
