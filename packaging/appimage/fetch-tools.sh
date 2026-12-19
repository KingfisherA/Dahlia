#!/bin/sh
# Downloads linuxdeploy, its AppImage plugin and its GTK plugin for an architecture into a folder
# (once; delete the folder to update them), made runnable under qemu when the architecture is not
# the machine's (see the end). Prints nothing on success.
#
#   fetch-tools.sh --arch arm64|x64 <dir>
set -eu
[ "${1:-}" = --arch ] && [ $# -eq 3 ] || { echo "usage: fetch-tools.sh --arch arm64|x64 <dir>" >&2; exit 1; }
case "$2" in
    arm64) A=aarch64 ;;
    x64) A=x86_64 ;;
    *) echo "fetch-tools.sh: unknown architecture '$2'" >&2; exit 1 ;;
esac
DIR=$3
mkdir -p "$DIR"
get() {
    [ -f "$DIR/$2" ] && return 0
    wget -q -O "$DIR/$2.part" "$1"
    chmod +x "$DIR/$2.part"
    mv "$DIR/$2.part" "$DIR/$2"
}
get "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$A.AppImage" \
    "linuxdeploy-$A.AppImage"
get "https://github.com/linuxdeploy/linuxdeploy-plugin-appimage/releases/download/continuous/linuxdeploy-plugin-appimage-$A.AppImage" \
    "linuxdeploy-plugin-appimage-$A.AppImage"
get "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh" \
    linuxdeploy-plugin-gtk.sh
# linuxdeploy finds its plugins on PATH under these names
ln -sf "linuxdeploy-plugin-appimage-$A.AppImage" "$DIR/linuxdeploy-plugin-appimage"
ln -sf linuxdeploy-plugin-gtk.sh "$DIR/linuxdeploy-plugin-gtk"

# Under qemu (the x64 tools on an ARM64 machine), blank the AppImage marker ("AI\2" in the ELF
# header's padding, bytes 8-10). qemu-user-binfmt's rule only matches an ELF header with that padding
# zero, so the kernel would not run the AppImages, and sh would read them as scripts instead
# ("ELFAI: not found"). The AppImage runtime does not check the marker. Done for tools already
# downloaded too, and again harmlessly.
case "$(uname -m)" in
    aarch64 | arm64) HOST=aarch64 ;;
    *) HOST=x86_64 ;;
esac
if [ "$A" != "$HOST" ]; then
    for f in "$DIR/linuxdeploy-$A.AppImage" "$DIR/linuxdeploy-plugin-appimage-$A.AppImage"; do
        printf '\000\000\000' | dd of="$f" bs=1 seek=8 count=3 conv=notrunc status=none
    done
fi
