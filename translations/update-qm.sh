#!/bin/sh
# Regenerate the bundled Qt translation catalogs after editing the TS files.
set -eu
cd "$(dirname "$0")"
LRELEASE=${LRELEASE:-}
if [ -z "$LRELEASE" ]; then
    for candidate in /opt/essora/qt6/bin/lrelease /usr/lib/qt6/bin/lrelease lrelease-qt6 lrelease; do
        if command -v "$candidate" >/dev/null 2>&1; then
            LRELEASE=$candidate
            break
        fi
    done
fi
[ -n "$LRELEASE" ] || { echo "Install Qt Linguist tools or set LRELEASE." >&2; exit 1; }
for ts in luvarek-editor_*.ts; do
    "$LRELEASE" "$ts" -qm "${ts%.ts}.qm"
done
