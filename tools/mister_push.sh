#!/bin/sh
# Deploy an S32X test ROM to the mounted games SSD.
#   tools/mister_push.sh --name mister.office.local rom/s16.32x [dest-name]
#   tools/mister_push.sh --name mister.office.local -n rom/s16.32x
#   tools/mister_push.sh --name mister.office.local --mgl rom/s16.32x
#   tools/mister_push.sh --name mister.office.local --launch-only s16.32x
#
# --name chooses the rig. MISTER or MISTER_HOST can also select the host.
# The default launch uses the HTTP API and requires a fresh matching log.
# --mgl uses the MiSTer command pipe. Verify the result with a fresh shot.
# -n / --no-launch stages files only. --launch-only reuses a staged ROM.
# ROMs go under $GAMES_SSD/S32X/_LLM_TESTING. MGLs are opt-in and live
# only under /media/fat/_LLM_TESTING. There is no SD fallback.

set -e

launch=1
copy=1
mgl=0
name_opt=""
while [ $# -gt 0 ]; do
    case "$1" in
        --name) [ $# -ge 2 ] || { echo "$0: --name requires a host" >&2; exit 2; }; name_opt="$2"; shift 2 ;;
        --name=*) name_opt="${1#--name=}"; shift ;;
        -n|--no-launch) launch=0; shift ;;
        --mgl) mgl=1; shift ;;
        --launch-only) copy=0; shift ;;
        -h|--help) sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        --) shift; break ;;
        -*) echo "$0: unknown option $1" >&2; exit 2 ;;
        *) break ;;
    esac
done

if [ -n "$name_opt" ]; then
    MISTER="root@$name_opt"
    MISTER_HOST="$name_opt"
fi
# THERE IS NO DEFAULT RIG, ON PURPOSE (2026-09-27). mister.office.local is the
# DECOMPILE thread's and mister.tv.local is the BUILDER's. A default sends every
# un-flagged invocation at one of them, which is how the wrong rig got a rom
# more than once -- and the push that misfires is invisible from here, because
# the launch API answers "game started" whichever machine it was. Naming the rig
# is one word; guessing it wrong costs somebody else's session. So: name it.
if [ -z "$MISTER" ] && [ -z "$MISTER_HOST" ]; then
    echo "$0: name the rig -- there is no default." >&2
    echo "  --name mister.tv.local      the BUILDER's rig" >&2
    echo "  --name mister.office.local  the DECOMPILE thread's rig" >&2
    exit 2
fi
MISTER="${MISTER:-root@$MISTER_HOST}"
MISTER_HOST="${MISTER_HOST:-${MISTER#*@}}"
if [ "${MISTER#*@}" != "$MISTER_HOST" ]; then
    echo "$0: SSH and launch hosts must match" >&2
    exit 2
fi
if [ -n "${MISTER_DIR:-}" ]; then
    echo "$0: unset MISTER_DIR. Test storage is selected on the rig." >&2
    exit 2
fi

if [ $# -lt 1 ] || [ $# -gt 2 ] ||
   { [ "$copy" = 0 ] && [ "$#:$launch" != 1:1 ]; }; then
    echo "usage: $0 --name host [-n] [--mgl] <rom> [dest-name] or --launch-only <name>" >&2
    exit 2
fi

rom="$1"
if [ "$copy" = 0 ]; then
    name=$rom
else
    if [ ! -f "$rom" ]; then
        echo "$0: no such file: $rom" >&2
        exit 1
    fi
    name="${2:-$(basename "$rom")}"
fi
case "$name" in
    ''|.*|-*|*[!a-zA-Z0-9_.-]*|*.[mM][gG][lL])
        echo "$0: expected a safe ROM basename, e.g. probe.32x" >&2
        exit 2 ;;
esac
if [ "$mgl" = 1 ] && [ "${name%.32x}" = "$name" ]; then
    echo "$0: --mgl requires a .32x destination" >&2
    exit 2
fi

remote() { ssh -o BatchMode=yes -o ConnectTimeout=8 "$MISTER" "$1"; }
resolver=$(cat "$(dirname "$0")/mister_storage.sh")
# The resolver ends in the checked test directory. A stale link or a
# directory with the target name could redirect scp elsewhere.
resolver="$resolver
test ! -L '$name' && test ! -d '$name'"
dir=$(remote "$resolver") || exit 1
case "$dir" in
    /media/usb[0-9]/games/S32X/_LLM_TESTING) ;;
    *) echo "$0: invalid SSD response" >&2; exit 1 ;;
esac
dest="$dir/$name"
echo "rig     $MISTER_HOST"
if [ "$copy" = 1 ]; then
    echo "deploy  $rom -> $MISTER:$dest  ($(wc -c < "$rom" | tr -d ' ') bytes)"
    scp -q -o BatchMode=yes -o ConnectTimeout=8 "$rom" "$MISTER:$dest"
    digest=$(shasum -a 256 < "$rom" | awk '{print $1}')
    actual=$(remote "sha256sum '$dest'")
    if [ -z "$digest" ] || [ "${actual%% *}" != "$digest" ]; then
        echo "$0: ROM verification failed" >&2
        exit 1
    fi
    echo "verified $dest $digest"
else
    remote "test -f '$dest'"
fi

if [ "$mgl" = 1 ]; then
    # The file path is relative to the core's games/S32X directory, even
    # when the MGL itself lives in a different menu folder.
    links=/media/fat/_LLM_TESTING
    link="$links/${name%.32x}.mgl"
    xml="<mistergamedescription>
  <rbf>_Console/S32X</rbf>
  <file delay=\"3\" type=\"f\" index=\"0\" path=\"../../../${dest#/media/}\"/>
</mistergamedescription>"
    remote "set -e
        test ! -L '$links'
        mkdir -p '$links'
        test ! -L '$link'
        printf '%s\n' '$xml' > '$link'"
    echo "mgl     $link"
    [ "$launch" = 1 ] || exit 0
    remote "test -p /dev/MiSTer_cmd && timeout 8 sh -c 'echo load_core $link > /dev/MiSTer_cmd'"
    echo "MGL launch requested. Verify with a fresh ROM-named screenshot."
    exit 0
fi
[ "$launch" = 1 ] || exit 0

# Quote ssh command arguments independently of the local shell.
shell_quote() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\''/g")"; }

# Capture the boundary BEFORE the API request. Neither old matching lines nor
# ACTIVEGAME prove that this invocation launched anything. stat is BusyBox/GNU.
baseline=$(ssh -o ConnectTimeout=5 "$MISTER" \
    "if [ -f /tmp/remote.log ]; then stat -c '%d:%i:%s' /tmp/remote.log; else printf 'missing\\n'; fi") || {
    echo "$0: cannot establish launch-log boundary; launch not requested" >&2
    exit 1
}
case "$baseline" in
    missing) identity=missing; offset=0 ;;
    *:*:*) identity=${baseline%:*}; offset=${baseline##*:}
           printf '%s\n' "$baseline" | LC_ALL=C grep -Eq '^[0-9]+:[0-9]+:[0-9]+$' || {
               echo "$0: invalid launch-log boundary" >&2; exit 1;
           } ;;
    *) echo "$0: invalid launch-log boundary" >&2; exit 1 ;;
esac

# Keep JSON encoding separate from remote-shell quoting.
json_dest=$(printf '%s' "$dest" | sed 's/\\/\\\\/g; s/"/\\"/g')
echo "launch  http://$MISTER_HOST:8182/api/games/launch"
if ! curl -fsS -X POST "http://$MISTER_HOST:8182/api/games/launch" \
     -H 'Content-Type: application/json' \
     -d "{\"path\":\"$json_dest\"}" >/dev/null; then
    echo "$0: launch API request failed" >&2
    exit 1
fi

# Read only bytes appended after the boundary, rejecting a replaced/truncated
# log rather than accidentally accepting a historical launch after rotation.
# Fresh bytes are scanned locally, so a ROM name is never shell/regex code.
read_fresh='log=/tmp/remote.log
[ -f "$log" ] || exit 3
before=$(stat -c "%d:%i:%s" "$log") || exit 3
ident=${before%:*}; size=${before##*:}
[ "$1" = missing ] || [ "$ident" = "$1" ] || exit 4
[ "$size" -ge "$2" ] || exit 4
tail -c +$(($2 + 1)) "$log" || exit 3
# The sentinel joins an unterminated line; the local reader drops that last line.
printf "__MISTER_PUSH_END__\n"
after=$(stat -c "%d:%i:%s" "$log") || exit 3
[ "${after%:*}" = "$ident" ] && [ "${after##*:}" -ge "$size" ] || exit 4'
i=0
while [ $i -lt 10 ]; do
    sleep 1
    if fresh=$(ssh -o ConnectTimeout=5 "$MISTER" \
        "sh -c $(shell_quote "$read_fresh") sh $(shell_quote "$identity") $(shell_quote "$offset")"); then
        line=$(printf '%s\n' "$fresh" | sed '$d' | MISTER_EXPECTED_NAME="$name" awk '
            index($0, "game started:") {
                path = substr($0, index($0, "game started:") + length("game started:"))
                sub(/^[ \t]+/, "", path)
                sub(/\r$/, "", path)
                # mrext appends elapsed time to real launch-log paths.
                sub(/ \([0-9]+s\)$/, "", path)
                sub(/^.*\//, "", path)
                if (path == ENVIRON["MISTER_EXPECTED_NAME"]) found = $0
            }
            END { if (found != "") print found }')
        if [ -n "$line" ]; then
            echo "ok      launch log confirmed: $line"
            echo "        display and cold-boot state are not verified by this log"
            exit 0
        fi
    else
        echo "$0: fresh launch log unavailable, replaced or truncated; launch unconfirmed" >&2
        exit 1
    fi
    i=$((i + 1))
done

echo "WARN    no fresh matching 'game started:' entry after 10 polls; launch unconfirmed" >&2
exit 1
