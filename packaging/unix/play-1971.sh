#!/bin/sh
# Starts 1971: The Last Ferry, a 3D sample game. Options of maze_player can follow, for example --fullscreen.
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 1
# macOS marks downloaded files and refuses to start them. Starting this script is the permission to remove the mark.
if [ "$(uname)" = Darwin ]; then xattr -dr com.apple.quarantine "$here" 2>/dev/null; fi
exec "$here/maze_player" "$here/samples/1971" "$@"
