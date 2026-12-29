# Executed on the MiSTer by mister_push.sh. Non-login SSH sessions do not
# normally source /root/.profile, which is where the rig sets GAMES_SSD.
set -e
games=
for mount in $(awk '$2 ~ /^\/media\/usb[0-9]$/ && $4 ~ /^rw(,|$)/ {print $2}' /proc/mounts); do
    candidate="$mount/games"
    [ -z "${GAMES_SSD:-}" ] || [ "${GAMES_SSD%/}" = "$candidate" ] || continue
    [ -d "$candidate/S32X" ] || continue
    if [ -n "$games" ]; then
        echo "Multiple mounted S32X libraries. Cannot identify the games SSD." >&2
        exit 1
    fi
    games=$candidate
done
if [ -z "$games" ]; then
    echo "No writable mounted games SSD with games/S32X. Refusing SD fallback." >&2
    exit 1
fi

# Hold the filesystem as our cwd while creating the one permitted subfolder.
# Reject redirections, including a symlink back to the SD card.
cd -P "$games/S32X"
[ "$(pwd -P)" = "$games/S32X" ] || exit 1
[ ! -L _LLM_TESTING ] || exit 1
mkdir -p _LLM_TESTING
cd -P _LLM_TESTING
[ "$(pwd -P)" = "$games/S32X/_LLM_TESTING" ] || exit 1
printf '%s\n' "$games/S32X/_LLM_TESTING"
