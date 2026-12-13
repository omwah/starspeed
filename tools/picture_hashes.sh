#!/bin/bash
# The hash of every picture a few workloads of the Long Ebb present, so that two builds can be compared byte for
# byte: a change to how pictures are drawn that should leave them as they were (a faster composite, a faster mesh
# painter) must leave these files as they were.
#   tools/picture_hashes.sh [-b BINARY] [-d GAME_DIR] [-o OUT_DIR] [-n TICKS] [compare DIR]
# Each workload is a recording played with no window (`--replay`) at a fixed seed, with the keys at fixed ticks and a
# mark at every tick, so that a picture is made, and hashed (`--picture-hashes`: its size, pixels and colours), after
# each tick. The workloads:
#   cockpit     the practice fight (--fight 2), the tug turning and under thrust
#   cinematic   the same, with the cinematic view (F2) from tick 30
#   chart       the same, with the star chart (N) from tick 30
#   engine_room the same, with the engine room (Tab) from tick 30
#   menu        the title page, the choice moved down at ticks 20 and 40
# The pictures are made by the software mesh painter (nothing here opens a GPU). One file for each workload, named
# WORKLOAD.txt, is written to OUT_DIR (default: build/picture_hashes), a line of `NAME TICK
# HASH` to a picture; and a line for each workload is printed: its name, the number of pictures and a digest of its file.
# With `compare DIR` the files are then compared with those in DIR (an earlier run's), and the exit status is 1 where one
# differs, with the first picture that does.
cd "$(dirname "$0")/.." || exit 2
binary=""
game=games/long_ebb
out=""
ticks=150
while getopts "b:d:o:n:" opt; do
    case $opt in
        b) binary=$OPTARG ;;
        d) game=$OPTARG ;;
        o) out=$OPTARG ;;
        n) ticks=$OPTARG ;;
        *) sed -n 2,3p "$0"; exit 2 ;;
    esac
done
shift $((OPTIND - 1))
against=""
if [ "${1:-}" = compare ]; then
    against=${2:?compare needs a directory}
fi
if [ -z "$binary" ]; then
    for candidate in build/play/app/starspeed build/release/app/starspeed; do
        [ -x "$candidate" ] && { binary=$candidate; break; }
    done
fi
[ -x "$binary" ] || { echo "no starspeed binary at build/play or build/release (give one with -b)" >&2; exit 2; }
[ -n "$out" ] || out=build/picture_hashes
mkdir -p "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy

# cockpit_keys TICK KEY: the recording of a fight, the tug under thrust and turning, with KEY (if any) pressed at TICK and
# let go at the next; a mark at every tick.
cockpit_keys() {
    echo "starspeed-input 1"
    echo "seed 1"
    echo "intro 0"
    for t in $(seq 0 $((ticks - 1))); do
        [ "$t" = 5 ] && echo "$t down key:="
        [ "$t" = 8 ] && echo "$t down key:left"
        [ "$t" = 12 ] && echo "$t down key:w"
        [ "$t" = 60 ] && echo "$t up key:left"
        [ "$t" = 66 ] && echo "$t down key:right"
        [ "$t" = 100 ] && echo "$t up key:right"
        [ "$t" = 110 ] && echo "$t up key:w"
        if [ -n "$2" ]; then
            [ "$t" = "$1" ] && echo "$t down $2"
            [ "$t" = "$(($1 + 1))" ] && echo "$t up $2"
        fi
        echo "$t mark t$t"
    done
    echo "$ticks end"
}
cockpit_keys 0 "" > "$work/cockpit.input"
cockpit_keys 30 key:f2 > "$work/cinematic.input"
cockpit_keys 30 key:n > "$work/chart.input"
cockpit_keys 30 key:tab > "$work/engine_room.input"
{
    echo "starspeed-input 1"
    echo "seed 1"
    echo "intro 0"
    for t in $(seq 0 $((ticks - 1))); do
        [ "$t" = 20 ] || [ "$t" = 40 ] && echo "$t down key:down"
        [ "$t" = 21 ] || [ "$t" = 41 ] && echo "$t up key:down"
        echo "$t mark t$t"
    done
    echo "$ticks end"
} > "$work/menu.input"

status=0
for name in cockpit cinematic chart engine_room menu; do
    fight=(--fight 2)
    [ "$name" = menu ] && fight=()
    "$binary" --data "$game" --no-sound --seed 1 "${fight[@]}" --replay "$work/$name.input" \
        --picture-hashes "$out/$name.txt" > "$work/$name.log" 2>&1 || {
        echo "$name: the replay failed:" >&2
        tail -5 "$work/$name.log" >&2
        status=1
        continue
    }
    printf '%-12s %4d pictures  %s\n' "$name" "$(wc -l < "$out/$name.txt")" "$(sha256sum < "$out/$name.txt" | cut -c1-16)"
    if [ -n "$against" ]; then
        if cmp -s "$out/$name.txt" "$against/$name.txt"; then
            echo "             identical to $against/$name.txt"
        else
            echo "             DIFFERS from $against/$name.txt, first at:"
            diff "$out/$name.txt" "$against/$name.txt" | head -3
            status=1
        fi
    fi
done
exit $status
