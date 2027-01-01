# Changelog

All notable changes to **Pet Player** will be documented in this file.

## [1.0.1] - 2027-01-01

### Fixed
- **SubDL search (`HTTP 403`):** Passed `api_key` as a query parameter (required by SubDL's API), added `imdb_id`, `year` (with no-year retry), and `subs_per_page=30`.
- **Wyzie search (`HTTP 400 Invalid id`):** Automatically resolved IMDb IDs via SubDL or YTS when searching by movie title (Wyzie requires an IMDb/TMDb ID), read `fileName`/`media`/`release`/`downloadCount` fields, and allowlisted `sub.wyzie.ru`.
- **YTS search (`0 results` on release-style filenames):** Cleaned dots, brackets, and release tags before searching, retried without trailing year on zero hits, handled direct IMDb IDs (`tt...`), and preferred exact title matches over sequels.
- **Subtitle dialog UX:** Surfaced concise provider warnings (e.g., missing/invalid API key, network errors) in `OpenSubtitlesDialog` without exposing API keys or URLs, and connected Enter in the query box to Search.

## [1.0.0] - 2026-12-25

### Added
- Initial public open-source release of **Pet Player** (`GPL-3.0-or-later`).
- Portable **CMake + Ninja** build system (`CMakeLists.txt`) with `GNUInstallDirs` and `CTest` automated C++ test suite (`tests/cpp/test_pet_player.cpp`).
- Original **Pet Player** vector icon (`SVG` + `64/128/256/512` PNG exports), reverse-DNS desktop entry (`io.github.alemran0.PetPlayer.desktop`), and AppStream metadata (`io.github.alemran0.PetPlayer.metainfo.xml`).
- Multi-distro packaging manifests: Debian/Ubuntu, Fedora/openSUSE RPM, Arch AUR (`pet-player` and `pet-player-bin`), Flatpak, AppImage, Snap, and Nix flake.
- GitHub Actions CI (`ci.yml`) and tag-driven multi-distro release pipeline (`release.yml`).
- Customizable **auto-play next video in same folder** in Preferences (F5) → Playback: enable/disable toggle, sort order (natural numeric, reverse, date modified, file size), and end-of-folder loop toggle.
- Dual-action bottom navigation buttons: left-click `>|`/`|<` skips `±10s`; right-click plays next/previous video (playlist or folder).

### Fixed
- Cleared `libmpv` `pause` state inside `MpvController::loadFile()` so auto-played next videos start playing instead of staying paused at EOF under `keep-open=yes`.
- Prevented right-clicks on bottom bar `|<`, `>|`, and `3D` buttons from bubbling to `MainWindow::mouseReleaseEvent()` and opening the main context menu.
- Fixed startup idle placeholder visibility and Play/Pause button state against `libmpv`'s initial `pause=0` event.
- Replaced emoji-based control-bar icons (Volume, Online Subtitles, Fullscreen) with `QPainter` vector icons for clean rendering on minimal distros without emoji fonts.
- Fixed control-bar button padding inheritance (`padding: 0px`) and non-wrapping fixed-font time display width to eliminate `S/W` overlap and label clipping.
- Escaped `&` as `&&` in Qt `QGroupBox`, `QMenu`, and `QAction` labels so mnemonics no longer render as `_`.

### Changed / Dependencies Reduced
- Replaced `curl` (remote M3U fetching) and `python3` helper scripts (`channel_checker.py`, `subtitle_fetcher.py`) with native C++ `Qt6::Network` + `zlib` ZIP extraction (`SubtitleFetcher`), reducing required runtime dependencies to **Qt 6 + libmpv + libX11 + zlib**.
- Demoted `ffmpeg` CLI to optional (`Recommends` / `optdepends`) with friendly fallbacks (including saving raw `.mkv` if `ffmpeg` is absent during MP4/GIF/WebP recording).

### Security
- Enforced redirect-host allowlisting, 10 MiB download caps, and zip-slip rejection in `SubtitleFetcher`; removed Python script subprocesses and CLI API-key flags.
