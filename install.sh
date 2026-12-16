#!/usr/bin/env bash
# Install uma (binary, icon and desktop entry).
#
# Usage:
#   ./install.sh              install for the current user (~/.local)
#   ./install.sh --system     install system-wide (/usr/local, needs root)
#   ./install.sh --desktop    also add a shortcut on ~/Desktop
#
# Environment:
#   PREFIX=/some/prefix       override the install prefix
set -euo pipefail

PREFIX="${PREFIX:-$HOME/.local}"
ADD_DESKTOP_SHORTCUT=0

usage() {
    sed -n '2,11p' "$0" | sed 's/^# \{0,1\}//'
}

for arg in "$@"; do
    case "$arg" in
        --system)  PREFIX="/usr/local" ;;
        --desktop) ADD_DESKTOP_SHORTCUT=1 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

if ! command -v gcc >/dev/null 2>&1 || ! command -v pkg-config >/dev/null 2>&1; then
    echo "error: gcc and pkg-config are required" >&2
    exit 1
fi
if ! pkg-config --exists gtk+-3.0 vte-2.91; then
    echo "error: missing development files for GTK3 and/or VTE 2.91" >&2
    echo "       see README.md for the package names on your distribution" >&2
    exit 1
fi

echo "==> Building uma"
gcc -O2 -Wall uma.c -o uma $(pkg-config --cflags --libs gtk+-3.0 vte-2.91)

echo "==> Installing to $PREFIX"
install -Dm755 uma "$PREFIX/bin/uma"
install -Dm644 icons/uma.svg "$PREFIX/share/icons/hicolor/scalable/apps/uma.svg"
for size in 16 24 32 48 64 128 256 512; do
    install -Dm644 "icons/uma-${size}.png" \
        "$PREFIX/share/icons/hicolor/${size}x${size}/apps/uma.png"
done

mkdir -p "$PREFIX/share/applications"
sed "s|^Exec=.*|Exec=\"$PREFIX/bin/uma\" %f|" uma.desktop \
    > "$PREFIX/share/applications/uma.desktop"
chmod 644 "$PREFIX/share/applications/uma.desktop"

update-desktop-database "$PREFIX/share/applications" 2>/dev/null || true
gtk-update-icon-cache -f -t "$PREFIX/share/icons/hicolor" 2>/dev/null || true

if [ "$ADD_DESKTOP_SHORTCUT" -eq 1 ]; then
    mkdir -p "$HOME/Desktop"
    cp "$PREFIX/share/applications/uma.desktop" "$HOME/Desktop/uma.desktop"
    chmod +x "$HOME/Desktop/uma.desktop"
    gio set "$HOME/Desktop/uma.desktop" metadata::trusted true 2>/dev/null || true
    echo "==> Desktop shortcut: $HOME/Desktop/uma.desktop"
fi

echo "==> Done. Run: $PREFIX/bin/uma"
case ":$PATH:" in
    *":$PREFIX/bin:"*) ;;
    *) echo "    note: $PREFIX/bin is not in PATH; use the full path or add it" ;;
esac
case "$PREFIX" in
    "$HOME/.local"|/usr|/usr/local) ;;
    *) echo "    note: $PREFIX/share may not be in XDG_DATA_DIRS, so the app may not appear in menus" ;;
esac
echo "==> Open your app menu or press Super and search for \"uma terminal\"."
