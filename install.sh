#!/usr/bin/env bash
# Universal installer for Pet Player (Linux)
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash
#   curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash -s -- --appimage
#   curl -fsSL https://raw.githubusercontent.com/alemran0/pet-player/main/install.sh | bash -s -- --uninstall

set -euo pipefail

REPO="alemran0/pet-player"
APP_ID="io.github.alemran0.PetPlayer"
VERSION="${VERSION:-}"
FORCE_APPIMAGE=0
UNINSTALL=0
PREFIX="${PREFIX:-$HOME/.local}"

usage() {
    cat <<'EOF'
Pet Player Universal Installer

Usage:
  install.sh [options]

Options:
  --appimage        Install the universal AppImage to ~/.local/bin (no sudo required)
  --prefix <dir>    Install prefix for AppImage mode (default: ~/.local)
  --version <ver>   Install a specific release version (e.g. 1.0.0 or v1.0.0)
  --uninstall       Uninstall Pet Player (package or user AppImage install)
  -h, --help        Show this help message

Environment variables:
  VERSION           Same as --version
  PREFIX            Same as --prefix
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --appimage) FORCE_APPIMAGE=1; shift ;;
        --uninstall) UNINSTALL=1; shift ;;
        --prefix)
            [[ $# -ge 2 ]] || { echo "Error: --prefix requires a directory argument" >&2; exit 1; }
            PREFIX="$2"; shift 2 ;;
        --version)
            [[ $# -ge 2 ]] || { echo "Error: --version requires a value" >&2; exit 1; }
            VERSION="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Error: unknown option '$1' (try --help)" >&2; exit 1 ;;
    esac
done

log()  { printf "\033[1;36m==>\033[0m %s\n" "$*"; }
warn() { printf "\033[1;33mWarning:\033[0m %s\n" "$*" >&2; }
die()  { printf "\033[1;31mError:\033[0m %s\n" "$*" >&2; exit 1; }

need_cmd() {
    command -v "$1" >/dev/null 2>&1
}

fetch() {
    local url="$1" out="$2"
    if need_cmd curl; then
        curl -fSL --retry 3 -o "$out" "$url"
    elif need_cmd wget; then
        wget -qO "$out" "$url"
    else
        die "Neither curl nor wget is installed. Please install one and retry."
    fi
}

fetch_stdout() {
    local url="$1"
    if need_cmd curl; then
        curl -fsSL --retry 3 "$url"
    elif need_cmd wget; then
        wget -qO- "$url"
    else
        die "Neither curl nor wget is installed. Please install one and retry."
    fi
}

as_root() {
    if [[ "$(id -u)" -eq 0 ]]; then
        "$@"
    elif need_cmd sudo; then
        sudo "$@"
    else
        die "Root privileges (or sudo) are required to run: $*"
    fi
}

if [[ "$UNINSTALL" -eq 1 ]]; then
    log "Uninstalling Pet Player..."
    removed=0
    if need_cmd dpkg && dpkg -s pet-player >/dev/null 2>&1; then
        as_root apt-get remove -y pet-player || as_root dpkg -r pet-player
        removed=1
    elif need_cmd rpm && rpm -q pet-player >/dev/null 2>&1; then
        if need_cmd dnf; then
            as_root dnf remove -y pet-player
        elif need_cmd zypper; then
            as_root zypper --non-interactive remove pet-player
        else
            as_root rpm -e pet-player
        fi
        removed=1
    fi

    for p in "${PREFIX}/bin/pet-player" \
             "${PREFIX}/share/applications/${APP_ID}.desktop" \
             "${PREFIX}/share/icons/hicolor/256x256/apps/${APP_ID}.png"; do
        if [[ -e "$p" || -L "$p" ]]; then
            rm -f "$p"
            removed=1
        fi
    done

    if need_cmd update-desktop-database; then
        update-desktop-database "${PREFIX}/share/applications" 2>/dev/null || true
    fi

    if [[ "$removed" -eq 1 ]]; then
        log "Pet Player uninstalled."
    else
        log "Pet Player does not appear to be installed."
    fi
    exit 0
fi

[[ "$(uname -s)" == "Linux" ]] || die "This installer supports Linux only."

RAW_ARCH="$(uname -m)"
case "$RAW_ARCH" in
    x86_64|amd64)  APP_ARCH="x86_64"; DEB_ARCH="amd64" ;;
    aarch64|arm64) APP_ARCH="aarch64"; DEB_ARCH="arm64" ;;
    *) die "Unsupported CPU architecture: ${RAW_ARCH} (supported: x86_64, aarch64)" ;;
esac

if [[ -z "$VERSION" ]]; then
    log "Resolving latest Pet Player release..."
    API_JSON="$(fetch_stdout "https://api.github.com/repos/${REPO}/releases/latest")" \
        || die "Failed to query latest release from GitHub API. Try specifying --version <ver>."
    TAG="$(printf '%s' "$API_JSON" | tr ',' '\n' | sed -n 's/^[[:space:]]*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
    [[ -n "$TAG" ]] || die "Could not parse latest release tag from GitHub API."
else
    TAG="v${VERSION#v}"
fi
VER="${TAG#v}"
BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"
RAW_URL="https://raw.githubusercontent.com/${REPO}/${TAG}"

OS_ID=""
OS_ID_LIKE=""
OS_VER=""
OS_CODENAME=""
UBUNTU_CODENAME=""
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    OS_ID="${ID:-}"
    OS_ID_LIKE="${ID_LIKE:-}"
    OS_VER="${VERSION_ID:-}"
    OS_CODENAME="${VERSION_CODENAME:-}"
    UBUNTU_CODENAME="${UBUNTU_CODENAME:-}"
fi

# Decide installation method: native .deb/.rpm where an exact CI build exists, else AppImage
ASSET=""
METHOD="appimage"

if [[ "$FORCE_APPIMAGE" -eq 0 ]]; then
    if [[ "$OS_ID" == "ubuntu" || "$OS_ID_LIKE" == *"ubuntu"* || "$UBUNTU_CODENAME" == "noble" || "$UBUNTU_CODENAME" == "jammy" ]]; then
        if [[ "$APP_ARCH" == "arm64" || "$APP_ARCH" == "aarch64" ]]; then
            ASSET="pet-player_${VER}_ubuntu-24.04-arm64.deb"
            METHOD="deb"
        elif [[ "$UBUNTU_CODENAME" == "jammy" || "$OS_CODENAME" == "jammy" || "$OS_VER" == "22.04" ]]; then
            ASSET="pet-player_${VER}_ubuntu-22.04-amd64.deb"
            METHOD="deb"
        elif [[ "$UBUNTU_CODENAME" == "noble" || "$OS_CODENAME" == "noble" || "$OS_VER" == 24.* || "$OS_VER" == 25.* ]]; then
            ASSET="pet-player_${VER}_ubuntu-24.04-amd64.deb"
            METHOD="deb"
        fi
    elif [[ "$OS_ID" == "debian" && "$DEB_ARCH" == "amd64" ]]; then
        if [[ "$OS_VER" == "13" || "$OS_CODENAME" == "trixie" ]]; then
            ASSET="pet-player_${VER}_debian-13-amd64.deb"
            METHOD="deb"
        fi
    elif [[ "$OS_ID" == "fedora" || "$OS_ID_LIKE" == *"fedora"* ]]; then
        if need_cmd dnf; then
            ASSET="pet-player-${VER}-fedora-42-${APP_ARCH}.rpm"
            METHOD="rpm-dnf"
        fi
    elif [[ "$OS_ID" == "opensuse-tumbleweed" || "$OS_ID" == "opensuse-slowroll" ]]; then
        if [[ "$APP_ARCH" == "x86_64" ]] && need_cmd zypper; then
            ASSET="pet-player-${VER}-opensuse-tumbleweed-x86_64.rpm"
            METHOD="rpm-zypper"
        fi
    fi
fi

if [[ "$METHOD" == "appimage" ]]; then
    ASSET="Pet_Player-${VER}-${APP_ARCH}.AppImage"
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

log "Installing Pet Player ${TAG} (${METHOD}: ${ASSET})..."
fetch "${BASE_URL}/${ASSET}" "${TMP_DIR}/${ASSET}"

# Verify SHA-256 checksum
log "Verifying SHA-256 checksum..."
fetch "${BASE_URL}/SHA256SUMS.txt" "${TMP_DIR}/SHA256SUMS.txt"
EXPECTED_SHA="$(awk -v f="$ASSET" '$2 == f || $2 == ("*" f) { print $1; exit }' "${TMP_DIR}/SHA256SUMS.txt")"
[[ -n "$EXPECTED_SHA" ]] || die "Checksum for ${ASSET} not found in SHA256SUMS.txt"
if need_cmd sha256sum; then
    ACTUAL_SHA="$(sha256sum "${TMP_DIR}/${ASSET}" | awk '{print $1}')"
elif need_cmd shasum; then
    ACTUAL_SHA="$(shasum -a 256 "${TMP_DIR}/${ASSET}" | awk '{print $1}')"
else
    die "Neither sha256sum nor shasum is available to verify the download."
fi
[[ "$EXPECTED_SHA" == "$ACTUAL_SHA" ]] || die "SHA-256 mismatch for ${ASSET} (expected ${EXPECTED_SHA}, got ${ACTUAL_SHA})"
log "Checksum verified."

case "$METHOD" in
    deb)
        as_root apt-get update -qq
        as_root apt-get install -y "${TMP_DIR}/${ASSET}"
        ;;
    rpm-dnf)
        as_root dnf install -y "${TMP_DIR}/${ASSET}"
        ;;
    rpm-zypper)
        as_root zypper --non-interactive install --allow-unsigned-rpm "${TMP_DIR}/${ASSET}"
        ;;
    appimage)
        BIN_DIR="${PREFIX}/bin"
        APP_DIR="${PREFIX}/share/applications"
        ICON_DIR="${PREFIX}/share/icons/hicolor/256x256/apps"
        TARGET_BIN="${BIN_DIR}/pet-player"

        mkdir -p "$BIN_DIR" "$APP_DIR" "$ICON_DIR"
        install -m 755 "${TMP_DIR}/${ASSET}" "$TARGET_BIN"

        if fetch "${RAW_URL}/packaging/${APP_ID}.desktop" "${TMP_DIR}/${APP_ID}.desktop" 2>/dev/null; then
            sed "s|^Exec=pet-player|Exec=${TARGET_BIN}|" "${TMP_DIR}/${APP_ID}.desktop" > "${APP_DIR}/${APP_ID}.desktop"
        fi
        fetch "${RAW_URL}/resources/icons/hicolor/256x256/apps/${APP_ID}.png" "${ICON_DIR}/${APP_ID}.png" 2>/dev/null || true

        if need_cmd update-desktop-database; then
            update-desktop-database "$APP_DIR" 2>/dev/null || true
        fi
        if need_cmd gtk-update-icon-cache; then
            gtk-update-icon-cache -q -t -f "${PREFIX}/share/icons/hicolor" 2>/dev/null || true
        fi

        if [[ ":${PATH}:" != *":${BIN_DIR}:"* ]]; then
            warn "${BIN_DIR} is not in your PATH. Add this to your shell profile:"
            printf '    export PATH="%s:$PATH"\n' "$BIN_DIR" >&2
        fi
        ;;
esac

log "Pet Player ${TAG} installed successfully! Launch with 'pet-player' or from your app menu."
