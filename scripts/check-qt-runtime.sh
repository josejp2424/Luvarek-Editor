#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Validate a staged executable against the custom Qt SDK it was built with.
set -eu
binary=$1
prefix=$(readlink -f "$2")
if ! result=$(LC_ALL=C env -u LD_LIBRARY_PATH -u LD_PRELOAD ldd "$binary" 2>&1); then
    printf '%s\n' "$result" >&2
    echo "Unable to verify the installed executable's runtime libraries." >&2
    exit 1
fi
if printf '%s\n' "$result" | grep -q 'not found'; then
    printf '%s\n' "$result" >&2
    echo "The installed executable has unresolved runtime libraries." >&2
    exit 1
fi
qt_libraries=$(printf '%s\n' "$result" | awk '$1 ~ /^libQt6/ && $2 == "=>" { print $1, $3 }')
if ! printf '%s\n' "$qt_libraries" | grep -q '^libQt6Core\.so\.6 '; then
    echo "Could not verify the selected shared Qt6 Core runtime." >&2
    exit 1
fi
while IFS=' ' read -r name location; do
    resolved=$(readlink -f "$location")
    case "$resolved" in
        "$prefix"/*) ;;
        *)
            echo "Qt runtime mismatch: $name resolved to $resolved instead of $prefix." >&2
            echo "Reconfigure with the correct Qt SDK before packaging." >&2
            exit 1 ;;
    esac
done <<EOF_LIBS
$qt_libraries
EOF_LIBS
printf '%s\n' "Verified Qt runtime: $prefix"
