#!/bin/bash
# Try out the macOS text-to-speech voices for the team radio (developer tool, not part of the game).
# Each voice says its own name and a radio line, through the game's radio filter.
#
#   tools/voices.sh              English voices, with the radio filter
#   tools/voices.sh --raw        without the filter (plain `say`)
#   tools/voices.sh --fun        also the novelty voices (Bells, Boing, Zarvox, ...)
#   tools/voices.sh --all        every language, not only English
#   tools/voices.sh --list       only print the names, play nothing
#   tools/voices.sh Moira Daniel only these voices ("Reed" plays both Reed (English (UK)) and (US))
#
# Ctrl+C stops it.

cd "$(dirname "$0")/.." || exit 1

raw=0 fun=0 all=0 list=0
only=()
for arg in "$@"; do
    case "$arg" in
        --raw) raw=1 ;;
        --fun) fun=1 ;;
        --all) all=1 ;;
        --list) list=1 ;;
        *) only+=("$arg") ;;
    esac
done

if [ "$raw" = 0 ] && [ "$list" = 0 ] && [ ! -x ./tinyf1 ]; then
    make -s || exit 1
fi

novelty="Albert|Bad News|Bahh|Bells|Boing|Bubbles|Cellos|Good News|Jester|Organ|Superstar|Trinoids|Whisper|Wobble|Zarvox"
line="Copy. Box, box this lap. Great move on Leclerc, P5."
tmp="$(mktemp -t tinyf1_voice).wav"
trap 'rm -f "$tmp"; exit' INT TERM EXIT

seen="|"
say -v '?' | while IFS= read -r entry; do
    # "Eddy (English (UK)) en_GB    # Hello! ..."  ->  name "Eddy (English (UK))", locale "en_GB"
    name=$(printf '%s\n' "$entry" | sed -E 's/^(.*[^ ]) +[a-z]{2,3}_[A-Za-z0-9]+ +#.*$/\1/')
    locale=$(printf '%s\n' "$entry" | sed -E 's/^.* ([a-z]{2,3}_[A-Za-z0-9]+) +#.*$/\1/')
    [ -z "$name" ] && continue
    case "$seen" in *"|$name|"*) continue ;; esac   # some voices are listed twice
    seen="$seen$name|"

    [ "$all" = 0 ] && [[ "$locale" != en_* ]] && continue
    if [ ${#only[@]} -gt 0 ]; then
        match=0
        for o in "${only[@]}"; do [[ "$name" == "$o" || "$name" == "$o ("* ]] && match=1; done  # "Moira" = "Moira (English (Ireland))"
        [ "$match" = 0 ] && continue
    else
        [ "$fun" = 0 ] && [[ "$name" =~ ^($novelty)$ ]] && continue
    fi

    printf '%-28s %s\n' "$name" "$locale"
    [ "$list" = 1 ] && continue

    short="${name%% (*}"   # "Eddy (English (UK))" -> "Eddy"
    text="This is $short. $line"
    if [ "$raw" = 1 ]; then
        say -v "$name" "$text" < /dev/null
    elif ./tinyf1 --voice "$name" --radio-wav "$tmp" "$text" < /dev/null; then
        afplay "$tmp" < /dev/null
    fi
    sleep 0.4
done
