#!/usr/bin/env bash
# KRONOSFALL Linux x64 / SteamOS Release Builder (for WSL Ubuntu or native Linux).
set -euo pipefail

VERSION="${1:-2.0.0}"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_DIR="${2:-${REPO_ROOT}/dist}"
BUILD_DIR="${BUILD_DIR:-/tmp/kronosfall-build-linux}"
STAGE_DIR="${OUT_DIR}/kronosfall-v${VERSION}-linux-x64"
ARCHIVE="${OUT_DIR}/kronosfall-v${VERSION}-linux-x64.tar.gz"

echo "=== KRONOSFALL Linux Release Build v${VERSION} ==="
echo "Repo:   ${REPO_ROOT}"
echo "OutDir: ${OUT_DIR}"

if command -v apt-get >/dev/null 2>&1; then
  MISSING=()
  for pkg in cmake ninja-build g++ pkg-config libgl1-mesa-dev libx11-dev libxrandr-dev \
             libxinerama-dev libxcursor-dev libxi-dev libasound2-dev libwayland-dev libxkbcommon-dev; do
    dpkg -s "${pkg}" >/dev/null 2>&1 || MISSING+=("${pkg}")
  done
  if [ "${#MISSING[@]}" -gt 0 ]; then
    echo "Installing missing packages: ${MISSING[*]}"
    sudo apt-get update
    sudo apt-get install -y "${MISSING[@]}"
  fi
fi

mkdir -p "${OUT_DIR}"
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)" --target darknet darknet_tests

"${BUILD_DIR}/darknet_tests"

RUN_TMP="$(mktemp -d)"
trap 'rm -rf "${RUN_TMP}"' EXIT
cp -r "${REPO_ROOT}/content" "${RUN_TMP}/content"
cp -r "${REPO_ROOT}/resources" "${RUN_TMP}/resources"
(cd "${RUN_TMP}" && "${BUILD_DIR}/darknet" --headless --autotest --test-seconds=60 --seed=7)

rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}"
cp "${BUILD_DIR}/darknet" "${STAGE_DIR}/darknet"
chmod +x "${STAGE_DIR}/darknet"
cp -r "${REPO_ROOT}/content" "${STAGE_DIR}/content"
cp -r "${REPO_ROOT}/resources" "${STAGE_DIR}/resources"
cp "${REPO_ROOT}/README.md" "${STAGE_DIR}/README.md"
cp "${REPO_ROOT}/LICENSE" "${STAGE_DIR}/LICENSE"

tar -czf "${ARCHIVE}" -C "${OUT_DIR}" "kronosfall-v${VERSION}-linux-x64"
rm -rf "${STAGE_DIR}"

(cd "${OUT_DIR}" && sha256sum "$(basename "${ARCHIVE}")" > "SHA256SUMS-linux.txt")
echo "Created: ${ARCHIVE}"
cat "${OUT_DIR}/SHA256SUMS-linux.txt"
