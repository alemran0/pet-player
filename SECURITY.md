# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `1.0.x` | Yes |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities.
Instead, use GitHub's private vulnerability reporting on `https://github.com/alemran0/pet-player/security/advisories/new` (or contact the maintainer directly via GitHub).

Include:
- Affected version and Linux distribution
- Reproduction steps or proof of concept
- Impact assessment

## Security Design Notes
- Subtitle downloads are handled natively in C++ (`SubtitleFetcher`) with strict domain allowlisting (including redirect targets), 10 MiB download limits, and zip-slip rejection.
- API keys (`subtitles/subdlApiKey`, `subtitles/wyzieApiKey`) are sent only in HTTPS headers/queries to their provider endpoints, never passed on command-line arguments.
- Media playback delegates decoding/demuxing to system `libmpv` / FFmpeg libraries; keep your distribution packages up to date.
- IPTV channel health checks (`PlaylistWindowF8`) open outbound network connections only when triggered from the Playlist (F8) window.
