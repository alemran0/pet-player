# Pet Player

A fast, lightweight, native Linux media player built with **C++20**, **Qt 6**, and **libmpv**.

<p align="center">
  <img src="resources/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png" width="128" height="128" alt="Pet Player logo">
</p>

> *Independent open-source Linux media player powered by `libmpv` and Qt 6. Not affiliated with Kakao Corp. or Daum PotPlayer.*

---

## Features

- **Native performance:** C++20 + Qt 6 + `libmpv` with hardware decoding (`auto-safe`, `vaapi`, `nvdec`, `vulkan`) and low idle GPU memory usage.
- **Custom dark frameless UI:** Always-on-top pin (EWMH `_NET_WM_STATE_ABOVE`), crisp `QPainter` vector icons, hover-stable seekbar with chapter/bookmark ticks, and neon-green OSD (`Tab` technical HUD).
- **Automatic folder playback:** When a video inside a folder finishes, Pet Player automatically plays the next video in natural numeric order (`1, 2, 10`) while skipping non-video files. Customizable under **Preferences (F5) → Playback** (enable/disable, sort order, loop at end of folder).
- **Dual-action bottom navigation buttons:**
  - **Next (`>|`):** Left-click skips **+10s**; right-click plays the **next video** (playlist or folder).
  - **Previous (`|<`):** Left-click skips **-10s**; right-click plays the **previous video** (playlist or folder).
- **Audio & Video DSP:** 0.1x–16.0x speed control, frame stepping (`D` / `F`), A-B repeat (`[` / `]` / `\`), 10-band equalizer, dynamic normalizer, crossfeed, rotation/flip, deinterlacing, deband, sharpen, stereoscopic 3D (`stereo3d`), and 360° VR view.
- **Playlists & IPTV (F8):** Multi-album tabs, M3U/M3U8 parsing, live category filter & search, non-repeating shuffle, and background channel health checks.
- **Subtitles & tools:** Online subtitle search (SubDL, Wyzie Subs, YTS, Shooter), Subtitle Explorer/Editor (`Alt+E`), optional offline AI transcription (`openai-whisper`), modeless recording (`Ctrl+G`), thumbnail storyboards, sleep timer with cancelable countdown, screenshots (`Ctrl+E`), and burst capture.

---

## Installing

### One-line Universal Installer (Recommended)
Automatically detects your distro and CPU architecture, downloads the matching release package (`.deb`, `.rpm`, or universal AppImage fallback), and verifies its SHA-256 checksum:
```bash
curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash
```

Options:
```bash
# Force user-local AppImage install to ~/.local/bin (no sudo required)
curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash -s -- --appimage

# Uninstall
curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash -s -- --uninstall

# Or download and inspect first
curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh -o install.sh
less install.sh && bash install.sh
```

### Universal — AppImage
Download `Pet_Player-<version>-x86_64.AppImage` (or `aarch64`) from [GitHub Releases](https://github.com/alemran0/pet-player/releases):
```bash
chmod +x Pet_Player-*.AppImage
./Pet_Player-*.AppImage
```

### Universal — Flatpak *(planned Flathub submission)*
```bash
flatpak install flathub io.github.alemran0.PetPlayer
flatpak run io.github.alemran0.PetPlayer
```

### Debian / Ubuntu / Linux Mint / Pop!_OS (`.deb`)
Download the matching `.deb` from [GitHub Releases](https://github.com/alemran0/pet-player/releases) (`ubuntu-22.04` / Debian 12 or `ubuntu-24.04` / Debian 13):
```bash
sudo apt install ./pet-player_*.deb
```

### Fedora / openSUSE (`.rpm`)
Download the matching `.rpm` from [GitHub Releases](https://github.com/alemran0/pet-player/releases):
```bash
# Fedora
sudo dnf install ./pet-player-*.rpm

# openSUSE
sudo zypper install ./pet-player-*.rpm
```

### Arch Linux / Manjaro / EndeavourOS *(AUR manifests in `packaging/aur/`)*
```bash
yay -S pet-player      # builds from source
# or
yay -S pet-player-bin  # prebuilt release binary
```

### Nix / NixOS
```bash
nix run github:alemran0/pet-player
```

### Portable Tarball
Extract `pet-player-<version>-linux-x86_64.tar.gz` and install `bin/pet-player` and `share/` into `/usr/local` or `~/.local` (requires system Qt 6, `libmpv`, `libX11`, and `zlib`).

---

## Building from Source

Dependencies:
- **Debian / Ubuntu:** `sudo apt install cmake ninja-build g++ pkg-config qt6-base-dev libmpv-dev libx11-dev zlib1g-dev`
- **Fedora:** `sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel mpv-devel libX11-devel zlib-devel`
- **Arch Linux:** `sudo pacman -S cmake ninja gcc pkgconf qt6-base mpv libx11 zlib`

Configure, build, test, and install:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

For a user-local install without `sudo`:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build
cmake --install build
```

A thin `Makefile` wrapper (`make`, `make test`, `make install`, `make package`, `make clean`) is also provided.

---

## Configuration & Runtime Notes

- **Wayland:** Because `libmpv` embeds via X11 `wid`, Pet Player automatically sets `QT_QPA_PLATFORM=xcb` when `WAYLAND_DISPLAY` is set and `QT_QPA_PLATFORM` is unset.
- **Online subtitles API keys:** Set `SUBDL_API_KEY` / `WYZIE_API_KEY` in **Preferences (F5) → Subtitles** (requests are handled natively in C++ via `Qt6::Network` — no Python or `curl` required).
- **Optional runtime tools:** `ffmpeg` (embedded subtitle extraction, MP4/GIF/WebP recording transcodes, storyboards, Whisper audio prep; raw MKV recording works without it), `yt-dlp` (online stream extraction), and `openai-whisper` (offline AI subtitle generation).
- **Config location:** `~/.config/PetPlayerLinux/PetPlayer.conf` (one-time automatic copy from legacy `PotPlayerLinux/PotPlayer.conf` if present).

---

## Key Shortcuts

| Shortcut | Action |
| :--- | :--- |
| **Space** | Play / Pause |
| **Ctrl + Space** | Stop |
| **Left / Right** | Jump backward / forward (configurable in F5) |
| **D / F** | Single-frame step backward / forward |
| **Z / X / C** | Slower / 1.0x / Faster playback speed |
| **[ / ] / \\** | A-B Repeat: Set A / Set B / Clear |
| **Up / Down** or **Wheel** | Volume ±2% |
| **M** | Mute / Unmute |
| **Enter** | Toggle Fullscreen |
| **Tab** | Toggle technical info OSD |
| **F5 / F7 / F8** | Preferences / Control Panel / Playlist |
| **Ctrl + O / F / U / V** | Open File / Folder / URL / Clipboard |
| **Ctrl + E / Ctrl + G** | Screenshot / Recording dialog |
| **Ctrl + F1** | Media & Codec Info |

---

## Contributing & Security

- See [CONTRIBUTING.md](CONTRIBUTING.md) for development and PR guidelines.
- See [SECURITY.md](SECURITY.md) for reporting vulnerabilities.
- See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for library and service attributions.

## License

Pet Player is licensed under the **GNU General Public License v3.0 or later (`GPL-3.0-or-later`)**. See [LICENSE](LICENSE).
