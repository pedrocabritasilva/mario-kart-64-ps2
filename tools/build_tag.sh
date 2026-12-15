#!/usr/bin/env sh
# Release & RC Version Tag Resolver (DO NOT REMOVE — used by Makefile, ISO naming,
# boot stamp, Select menu version label, and crash diagnostic screen).
#
# Contract:
#   - Clean git working tree (release commit): returns `git rev-parse --short HEAD`.
#   - Dirty working tree (uncommitted work): returns `YYYYMMDD_RC<N>`, scanning
#     `releases/` so RC1, RC2, RC3... never overwrite a previous test ISO.
set -eu

if [ -z "$(git status --porcelain 2>/dev/null || true)" ]; then
    git rev-parse --short HEAD 2>/dev/null || echo "dev"
    exit 0
fi

TODAY="$(date +%Y%m%d)"
MAX_RC=0
for f in releases/SLUS_999.99.MarioKart64PS2_"${TODAY}"_RC*.iso; do
    [ -e "$f" ] || continue
    stem="${f##*_"${TODAY}"_RC}"
    num="${stem%%[_.]*}"
    case "$num" in
        ''|*[!0-9]*) ;;
        *) [ "$num" -gt "$MAX_RC" ] && MAX_RC="$num" ;;
    esac
done

NEXT_RC=$((MAX_RC + 1))
printf '%s_RC%d\n' "$TODAY" "$NEXT_RC"
