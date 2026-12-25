#!/usr/bin/env bash
set -euo pipefail

VERSION="${VERSION:-1.0.0}"
VERSION="${VERSION#v}"
ARCH="$(uname -m)"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-appimage"
APPDIR="${ROOT_DIR}/AppDir"
TOOLS_DIR="${ROOT_DIR}/.appimage-tools"

mkdir -p "${TOOLS_DIR}"
rm -rf "${BUILD_DIR}" "${APPDIR}"

# Build & stage into AppDir
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF
cmake --build "${BUILD_DIR}" --parallel
DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}"

# Download linuxdeploy + Qt plugin for current architecture if missing
LD_BIN="${TOOLS_DIR}/linuxdeploy-${ARCH}.AppImage"
LD_QT="${TOOLS_DIR}/linuxdeploy-plugin-qt-${ARCH}.AppImage"
if [[ ! -x "${LD_BIN}" ]]; then
    curl -fsSL -o "${LD_BIN}" \
        "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${ARCH}.AppImage"
    chmod +x "${LD_BIN}"
fi
if [[ ! -x "${LD_QT}" ]]; then
    curl -fsSL -o "${LD_QT}" \
        "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-${ARCH}.AppImage"
    chmod +x "${LD_QT}"
fi

# Bundle Qt6 + libmpv + desktop + icon into AppImage
export APPIMAGE_EXTRACT_AND_RUN=1
export QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake)}"
export OUTPUT="Pet_Player-${VERSION}-${ARCH}.AppImage"

"${LD_BIN}" \
    --appdir "${APPDIR}" \
    --plugin qt \
    --desktop-file "${APPDIR}/usr/share/applications/io.github.alemran0.PetPlayer.desktop" \
    --icon-file "${APPDIR}/usr/share/icons/hicolor/256x256/apps/io.github.alemran0.PetPlayer.png" \
    --output appimage

echo "Built ${OUTPUT}"
