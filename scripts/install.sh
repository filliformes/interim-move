#!/bin/bash
# Upload to a side folder, then rename into place: copying straight over a .so
# that Schwung has loaded can crash the Move. The new version is heard once the
# module is loaded again (or after a power cycle).
set -e
MODULE_ID="interim"
MOVE_HOST="${MOVE_HOST:-move.local}"
DEST="/data/UserData/schwung/modules/audio_fx/$MODULE_ID"
NEW="/data/UserData/$MODULE_ID.new"
cd "$(dirname "$0")/.."

# never install a build older than its sources
STALE="$(find src -type f -newer "dist/$MODULE_ID/$MODULE_ID.so" ! -name "*.md")"
[ -z "$STALE" ] || { echo "dist/ is older than: $STALE"; echo "Run scripts/build.sh first."; exit 1; }
cmp -s src/module.json "dist/$MODULE_ID/module.json" && cmp -s src/help.json "dist/$MODULE_ID/help.json" || { echo "dist/ does not match src/: run scripts/build.sh"; exit 1; }

echo "Installing $MODULE_ID to $MOVE_HOST..."
ssh "root@$MOVE_HOST" "rm -rf $NEW && mkdir -p $NEW $DEST"
scp dist/$MODULE_ID/* "root@$MOVE_HOST:$NEW/"
ssh "root@$MOVE_HOST" "chmod 755 $NEW/$MODULE_ID.so && chmod 644 $NEW/*.json && chown -R ableton:users $NEW $DEST && for f in $NEW/*; do mv -f \$f $DEST/; done && rmdir $NEW && ls -la $DEST"
echo "Done. Reload the module (or power-cycle the Move)."
