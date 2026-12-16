# uma

A small terminal emulator built with GTK 3 and VTE. It supports multiple tabs
and lets you put an image behind the terminal text.

![uma running with two tabs and a background image](docs/screenshot.png)

## Quick install

On Debian or Ubuntu, install the build packages once:

```sh
sudo apt install git curl build-essential pkg-config libgtk-3-dev libvte-2.91-dev
```

Then install with one command:

```sh
curl -fsSL https://raw.githubusercontent.com/jimmy88-cyber/uma-terminal-for-linux/master/install.sh | bash
```

Or clone the repository and run the script:

```sh
git clone https://github.com/jimmy88-cyber/uma-terminal-for-linux.git
cd uma-terminal-for-linux
./install.sh
```

Both install to `~/.local`. After that, open your app menu or press `Super`
and type **uma terminal**; the app appears under that name. See
[Install](#install) for other distributions and options.

## Features

- Multiple tabs, created with the **New Tab** button; a tab closes when its
  shell exits, and closing the last tab closes the window.
- Any image supported by gdk-pixbuf can be used as the terminal background.
  The image is scaled to cover the window.
- Choose the background from the header bar or pass a file when starting the
  program. The last image is remembered in `~/.config/uma/uma.conf` and
  loaded again next time.
- Copy and paste with `Ctrl+Shift+C` and `Ctrl+Shift+V`.
- Runs the shell from `$SHELL`, falling back to `/bin/sh`.
- Ships with an icon and a desktop entry, so it appears in the application
  menu and in desktop search as **uma terminal**.
- Includes a one-command install script.

## Requirements

- GTK 3 (3.24 or newer is recommended)
- VTE 2.91 (the GTK 3 flavour, `pkg-config` name `vte-2.91`)
- GLib and gdk-pixbuf (installed as GTK dependencies)
- A C compiler and `pkg-config`

### Packages by distribution

Debian / Ubuntu:

```sh
sudo apt install git curl build-essential pkg-config libgtk-3-dev libvte-2.91-dev
```

Fedora:

```sh
sudo dnf install gcc make pkgconf-pkg-config gtk3-devel vte291-devel
```

Arch Linux:

```sh
sudo pacman -S --needed base-devel gtk3 vte3
```

openSUSE:

```sh
sudo zypper install gcc make pkg-config gtk3-devel vte-devel
```

Alpine Linux (enable the community repository first):

```sh
sudo apk add build-base pkgconf gtk+3.0-dev vte3-dev
```

NixOS:

```sh
nix-shell -p gcc pkg-config gtk3 vte
```

On other distributions, install the development packages that provide
`gtk+-3.0` and `vte-2.91` to `pkg-config`.

## Build

```sh
gcc uma.c -o uma $(pkg-config --cflags --libs gtk+-3.0 vte-2.91)
```

For a smaller binary:

```sh
gcc -Os uma.c -o uma $(pkg-config --cflags --libs gtk+-3.0 vte-2.91)
strip uma
```

## Run

```sh
./uma
./uma /path/to/background.jpg
```

The second form sets the background image when the window opens. You
can change it later with the image button in the header bar. Every image
that loads successfully is saved as the default, so the next `./uma`
opens with it; if the file has been moved or deleted, uma starts without
a background and clears the saved value.

The image is redrawn by uma itself, so no compositor is required for it to
appear. JPEG and PNG work on every distribution; other formats depend on the
gdk-pixbuf loaders that are installed.

## Install

To install for the current user:

```sh
./install.sh
```

This builds the program and installs it to `~/.local`:

- `~/.local/bin/uma`
- `~/.local/share/applications/uma.desktop`
- `~/.local/share/icons/hicolor/.../apps/uma.png` and `uma.svg`

To install system-wide (requires root):

```sh
sudo ./install.sh --system
```

To also place a shortcut on the desktop:

```sh
./install.sh --desktop
```

On GNOME, the first launch from the desktop may show an "Allow Launching"
prompt. The install script marks the shortcut as trusted when the system
supports it.

To uninstall a user install:

```sh
rm -f ~/.local/bin/uma ~/.local/share/applications/uma.desktop
rm -f ~/.local/share/icons/hicolor/*/apps/uma.png
rm -f ~/.local/share/icons/hicolor/scalable/apps/uma.svg
update-desktop-database ~/.local/share/applications
```

To also forget the remembered background image:

```sh
rm -rf ~/.config/uma
```

For a system install, remove the same files under `/usr/local` with `sudo`.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Ctrl+Shift+C` | Copy the selection |
| `Ctrl+Shift+V` | Paste |

## Files

| Path | Purpose |
| --- | --- |
| `uma.c` | Program source |
| `icons/` | Source SVG icon and rendered PNG sizes |
| `uma.desktop` | Desktop entry |
| `install.sh` | Build and install script |
| `docs/screenshot.png` | Screenshot used in this README |
| `~/.config/uma/uma.conf` | Created at runtime; remembers the background image path |

## Compatibility

Tested on Ubuntu 26.04 with GTK 3.24 and VTE 0.84.0 on X11. The program is
expected to build and run on any distribution that provides GTK 3 and VTE
2.91, including Debian 12 and newer, Ubuntu 22.04 and newer, Fedora, Arch
Linux, openSUSE and Alpine Linux.

Notes:

- The GTK 4 flavour of VTE (`vte-2.91-gtk4`) is not compatible. The build
  must use the `vte-2.91` `pkg-config` target, which is the GTK 3 flavour.
- The VTE functions used here are old and stable (`vte_terminal_spawn_async`
  exists since VTE 0.48, and `vte_terminal_set_clear_background` is still
  present in VTE 0.84).
- The window uses client-side decorations through `GtkHeaderBar`. This works
  on GNOME, KDE Plasma and Xfce, but the header bar may look different from
  the rest of the desktop.
- The header bar icons are looked up at runtime. The program tries
  `tab-new-symbolic`, `list-add-symbolic` and `document-new-symbolic` for the
  New Tab button, and `image-x-generic-symbolic`, `emblem-photos-symbolic`,
  `folder-pictures-symbolic` and `preferences-desktop-wallpaper-symbolic` for
  the background button, then tries the corresponding non-symbolic names. At
  least one of each is present in the Adwaita theme; other themes may vary.
- Wayland is expected to work but has not been tested. The background is
  drawn inside the window, so it does not depend on compositor transparency
  settings.

## Troubleshooting

**The background image does not appear.**
Make sure the terminal widget is still configured with a transparent
background (`vte_terminal_set_color_background` with alpha 0 and
`vte_terminal_set_clear_background(FALSE)`); those calls are already in the
source. If you changed the VTE theme, restore the default one.

**The image does not load.**
Check that the file is a format supported by gdk-pixbuf. For WebP, install the
WebP loader for gdk-pixbuf on your distribution.

**The application does not appear in the menu.**
Log out and back in, or run `update-desktop-database ~/.local/share/applications`.
Also make sure `~/.local/bin` is in your `PATH` if you want to start `uma`
from a shell.

**An icon is missing.**
Install the Adwaita icon theme, or check that your icon theme provides at
least one of the fallback names listed above.
