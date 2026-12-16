<p align="center">
  <img src="docs/pic1.png" alt="uma icon" width="88" />
</p>

<h1 align="center">uma</h1>

<p align="center">
  A lightweight Linux terminal emulator written in C with GTK 3 and VTE (~43 KB binary).<br />
  Features tabs in the header bar showing each tab's current path, plus custom background images.
</p>

## Screenshots

![uma maximized with multiple path tabs and a background image](docs/pic2.png)

![uma window on the Ubuntu desktop](docs/pic3.png)

## Features

- **Lightweight** — Single C file (`uma.c`), ~43 KB compiled binary (~77 KB total with icons).
- **Header-bar tabs** — Tabs sit on the same row as the window controls and automatically show each terminal's current directory (e.g., `~`, `~/project`).
- **Custom background image** — Set any JPEG/PNG/WebP image from the header bar or command line. Automatically remembered in `~/.config/uma/uma.conf`.
- **Standard shortcuts** — Copy with `Ctrl+Shift+C`, paste with `Ctrl+Shift+V`.
- **Desktop integration** — Installs an icon and `.desktop` entry so you can launch **uma terminal** from your app menu.

---

## Quick Install

### 1. Install build dependencies

| Distribution | Command |
| --- | --- |
| **Debian / Ubuntu** | `sudo apt install git curl build-essential pkg-config libgtk-3-dev libvte-2.91-dev` |
| **Fedora** | `sudo dnf install git curl gcc make pkgconf-pkg-config gtk3-devel vte291-devel` |
| **Arch Linux** | `sudo pacman -S --needed git curl base-devel gtk3 vte3` |
| **openSUSE** | `sudo zypper install git curl gcc make pkg-config gtk3-devel vte-devel` |
| **Alpine Linux** | `sudo apk add git curl build-base pkgconf gtk+3.0-dev vte3-dev` |

### 2. Install `uma`

**One-line install (recommended):**

```sh
curl -fsSL https://raw.githubusercontent.com/jimmy88-cyber/uma-terminal-for-linux/master/install.sh | bash
```

**Or from a cloned repository:**

```sh
git clone https://github.com/jimmy88-cyber/uma-terminal-for-linux.git
cd uma-terminal-for-linux
./install.sh
```

After installing, open your app menu (or press `Super`) and search for **uma terminal**.

### Install options

| Command | Effect |
| --- | --- |
| `./install.sh` | Install for current user (`~/.local`) |
| `sudo ./install.sh --system` | Install system-wide (`/usr/local`) |
| `./install.sh --desktop` | Also create a shortcut on `~/Desktop` |

---

## Usage

```sh
uma                              # Open with last saved background
uma /path/to/background.jpg      # Open with a specific background image
```

| Control / Shortcut | Action |
| --- | --- |
| **New Tab icon** (top-left) | Open a new terminal tab |
| **Image icon** (top-left) | Choose a new background image |
| **`×` on a tab** | Close that tab |
| `Ctrl+Shift+C` | Copy selected text |
| `Ctrl+Shift+V` | Paste from clipboard |

---

## Build Manually

```sh
gcc -O2 -Wall uma.c -o uma $(pkg-config --cflags --libs gtk+-3.0 vte-2.91)
./uma
```

---

## Uninstall

```sh
rm -f ~/.local/bin/uma ~/.local/share/applications/uma.desktop
rm -f ~/.local/share/icons/hicolor/*/apps/uma.png
rm -f ~/.local/share/icons/hicolor/scalable/apps/uma.svg
update-desktop-database ~/.local/share/applications
```

To also delete the saved background setting:

```sh
rm -rf ~/.config/uma
```

*(For a `--system` install, remove the same files under `/usr/local` with `sudo`.)*

---

## Project Files

| File | Description |
| --- | --- |
| `uma.c` | Complete source code |
| `icons/` | App icon (`uma.svg` and rendered PNG sizes) |
| `uma.desktop` | Desktop menu entry |
| `install.sh` | Build and install script |
| `docs/` | Screenshots and icon preview (`pic1.png`, `pic2.png`, `pic3.png`) |
| `~/.config/uma/uma.conf` | Saved background image path (created at runtime) |

---

## Troubleshooting

- **App doesn't show up in the menu:** Log out and back in, or run `update-desktop-database ~/.local/share/applications`.
- **`uma` command not found in terminal:** Make sure `~/.local/bin` is in your `$PATH`.
- **WebP image won't load:** Install the WebP `gdk-pixbuf` loader package for your distribution (JPEG and PNG work out of the box).
- **Compatibility:** Tested on Ubuntu 26.04 (Wayland & X11) with GTK 3.24 and VTE 0.84. Requires the GTK 3 flavour of VTE (`vte-2.91`, not `vte-2.91-gtk4`).
