#!/bin/sh
# Prepares an application's AppDir (after cmake --install) for linuxdeploy and appimagetool: renames
# the desktop file and icon to the application ID, so they match the AppStream metadata
# (usr/share/metainfo/<id>.metainfo.xml), and puts the PNG icon in the top level of the AppDir,
# where appimagetool makes .DirIcon from it. The SVG icon is removed: linuxdeploy would otherwise
# pick it for the top level, which appimagetool doesn't accept.
#
#   prepare-appdir.sh <AppDir> <desktop file name, without .desktop> <icon name> <application ID>
#
# Afterwards: linuxdeploy --desktop-file <AppDir>/usr/share/applications/<id>.desktop
#                         --icon-file <AppDir>/usr/share/icons/hicolor/512x512/apps/<id>.png
set -eu
[ $# -eq 4 ] || { echo "usage: prepare-appdir.sh <AppDir> <desktop name> <icon name> <app ID>" >&2; exit 1; }
APPDIR=$1 DESKTOP=$2 ICON=$3 ID=$4
SHARE="$APPDIR/usr/share"

mv "$SHARE/applications/$DESKTOP.desktop" "$SHARE/applications/$ID.desktop"
sed -i "s/^Icon=.*/Icon=$ID/" "$SHARE/applications/$ID.desktop"
mv "$SHARE/icons/hicolor/512x512/apps/$ICON.png" "$SHARE/icons/hicolor/512x512/apps/$ID.png"
rm -rf "$SHARE/icons/hicolor/scalable"
cp "$SHARE/icons/hicolor/512x512/apps/$ID.png" "$APPDIR/$ID.png"
