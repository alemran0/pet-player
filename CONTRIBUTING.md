# Contributing to Pet Player

Thanks for your interest in contributing to **Pet Player**!

## Development Setup

Install build dependencies:
- **Debian / Ubuntu:** `sudo apt install cmake ninja-build g++ pkg-config qt6-base-dev libmpv-dev libx11-dev zlib1g-dev desktop-file-utils appstream`
- **Fedora:** `sudo dnf install cmake ninja-build gcc-c++ pkgconf-pkg-config qt6-qtbase-devel mpv-devel libX11-devel zlib-devel desktop-file-utils libappstream-glib`
- **Arch Linux:** `sudo pacman -S cmake ninja gcc pkgconf qt6-base mpv libx11 zlib desktop-file-utils appstream`

Build and run tests:
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
PET_PLAYER_BIN="$PWD/build/pet-player" python3 -m unittest discover -s tests -v
```

Validate desktop & AppStream metadata:
```bash
desktop-file-validate packaging/io.github.alemran0.PetPlayer.desktop
appstreamcli validate --no-net packaging/io.github.alemran0.PetPlayer.metainfo.xml
```

## Coding Guidelines
- **C++20**, `-Wall -Wextra -Wno-unused-parameter`, zero new compiler warnings.
- Keep `CMakeLists.txt` distro-agnostic (no hardcoded `/usr/include/x86_64-linux-gnu` or user home paths).
- Avoid blocking UI calls or modal `exec()` dialogs when modeless behavior is expected.
- Keep `Qt::WindowShortcut` scoping on main-window shortcuts so F5/F7/F8 dialogs keep normal keyboard navigation.
- Never pass secrets/API keys on command-line arguments — use environment variables.
- Always shut down `libmpv` while `VideoWidget` is still mapped (`MpvController::shutdown()`).

## Pull Requests
- Keep PRs focused and small.
- Describe the problem, fix, and how you tested it (including X11 vs Wayland and distro).
- By submitting a contribution, you agree to license it under `GPL-3.0-or-later`.

## Release Checklist (Maintainers)
1. Bump version in `CMakeLists.txt`, `src/main.cpp`, `packaging/io.github.alemran0.PetPlayer.metainfo.xml`, `packaging/debian/*`, `packaging/rpm/pet-player.spec`, `packaging/aur/*`, and `CHANGELOG.md`.
2. Push `vX.Y.Z-rc1` tag first and confirm `.github/workflows/release.yml` succeeds.
3. Smoke-test `.deb`, `.rpm`, and `.AppImage` artifacts.
4. Tag `vX.Y.Z` to publish the final release, then update AUR `PKGBUILD` / `.SRCINFO`, Flathub, COPR, and Snap.
