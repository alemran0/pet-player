# Third-Party Notices

Pet Player (`GPL-3.0-or-later`) dynamically links against and interacts with the following third-party open-source software and optional external services:

## Linked Libraries
- **Qt 6** (`Qt6Core`, `Qt6Gui`, `Qt6Widgets`, `Qt6Network`) — © The Qt Company Ltd. and contributors, licensed under LGPL-3.0-only / GPL-3.0-only. https://www.qt.io/
- **libmpv** — © mpv developers, licensed under LGPL-2.1-or-later (or GPL-2.0-or-later depending on distro build options). https://mpv.io/
- **libX11** — © X.Org Foundation, MIT-style license. https://www.x.org/
- **zlib** — © Jean-loup Gailly and Mark Adler, zlib license (in-memory ZIP decompression for subtitle archives). https://zlib.net/

## Runtime / Optional External Tools
- **FFmpeg** *(optional)* — © FFmpeg developers, LGPL-2.1-or-later / GPL-2.0-or-later (invoked only for embedded subtitle extraction, MP4/GIF/WebP recording transcodes, thumbnail storyboards, and Whisper audio prep). https://ffmpeg.org/
- **yt-dlp** *(optional)* — Unlicense (used by `libmpv` when installed for online streams).
- **openai-whisper** *(optional)* — MIT License (invoked via CLI only when user requests offline transcription).

## Optional Online Subtitle Providers
Users may optionally query third-party subtitle providers natively via `Qt6::Network` (`SubtitleFetcher`):
- **SubDL** (requires user-provided `SUBDL_API_KEY`)
- **Wyzie Subs** (optional user-provided `WYZIE_API_KEY`)
- **YTS Subtitles**
- **Shooter**

No API keys are bundled with Pet Player.

## Trademark Disclaimer
Pet Player is an independent open-source project and is not affiliated with, endorsed by, or sponsored by Kakao Corp. or Daum PotPlayer.
