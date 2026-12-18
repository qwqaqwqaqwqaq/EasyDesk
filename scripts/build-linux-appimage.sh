#!/usr/bin/env bash
# Builds EasyDesk (Moonlight-Qt fork + EasyTier) on Linux and packages a self-contained x86_64 AppImage.
# Works inside unprivileged/FUSE-less containers (e.g. Proxmox LXC / GitHub Actions) via APPIMAGE_EXTRACT_AND_RUN=1.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

MOONLIGHT_DIR="${MOONLIGHT_DIR:-${REPO_ROOT}/moonlight-qt}"
VENDOR_DIR="${VENDOR_DIR:-${REPO_ROOT}/vendor}"
TOOLS_DIR="${TOOLS_DIR:-${REPO_ROOT}/tools}"
BUILD_ROOT="${BUILD_ROOT:-${REPO_ROOT}/build/linux}"
DIST_DIR="${DIST_DIR:-${REPO_ROOT}/dist}"
VERSION="${VERSION:-1.1.0}"
ET_VERSION="${ET_VERSION:-v2.6.4}"
JOBS="${JOBS:-$(nproc)}"

fail() {
  echo "[ERROR] $*" >&2
  exit 1
}

command -v qmake6 >/dev/null 2>&1 || fail "qmake6 not found in PATH"
command -v python3 >/dev/null 2>&1 || fail "python3 not found in PATH"

mkdir -p "${VENDOR_DIR}" "${TOOLS_DIR}" "${BUILD_ROOT}" "${DIST_DIR}"

# 1. Run EasyDesk QtTest unit tests first
echo "=== [1/6] Building & Running EasyDesk Unit Tests ==="
TEST_BUILD="${BUILD_ROOT}/tests"
rm -rf "${TEST_BUILD}"
mkdir -p "${TEST_BUILD}"
pushd "${TEST_BUILD}" >/dev/null
qmake6 "${REPO_ROOT}/tests/tests.pro"
make -j"${JOBS}"
./test_easydesk -v2
popd >/dev/null

# 2. Ensure Moonlight-Qt checkout exists & apply EasyDesk overlay
echo "=== [2/6] Applying EasyDesk Overlay onto Moonlight-Qt ==="
if [[ ! -d "${MOONLIGHT_DIR}/app" ]]; then
  echo "[*] Cloning moonlight-stream/moonlight-qt into ${MOONLIGHT_DIR}..."
  git clone --depth 1 --recurse-submodules --shallow-submodules \
    https://github.com/moonlight-stream/moonlight-qt.git "${MOONLIGHT_DIR}"
fi

python3 "${REPO_ROOT}/scripts/apply-easydesk-overlay.py" \
  --moonlight-dir "${MOONLIGHT_DIR}" \
  --overlay-dir "${REPO_ROOT}/overlay"

# 3. Ensure EasyTier Linux binaries exist
echo "=== [3/6] Ensuring EasyTier ${ET_VERSION} Binaries ==="
if [[ ! -x "${VENDOR_DIR}/easytier-core" || ! -x "${VENDOR_DIR}/easytier-cli" ]]; then
  TMP_ET="$(mktemp -d)"
  curl -fL "https://github.com/EasyTier/EasyTier/releases/download/${ET_VERSION}/easytier-linux-x86_64-${ET_VERSION}.zip" \
    -o "${TMP_ET}/easytier.zip"
  unzip -qo "${TMP_ET}/easytier.zip" -d "${TMP_ET}/unpack"
  find "${TMP_ET}/unpack" -name easytier-core -exec install -m 0755 {} "${VENDOR_DIR}/easytier-core" \;
  find "${TMP_ET}/unpack" -name easytier-cli -exec install -m 0755 {} "${VENDOR_DIR}/easytier-cli" \;
  rm -rf "${TMP_ET}"
fi

# 4. Ensure linuxdeploy + qt plugin exist
echo "=== [4/6] Ensuring AppImage Packaging Tools ==="
export PATH="${TOOLS_DIR}:${PATH}"
export APPIMAGE_EXTRACT_AND_RUN=1

for tool_pair in \
  "linuxdeploy-x86_64.AppImage|https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" \
  "linuxdeploy-plugin-qt-x86_64.AppImage|https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" \
  "appimagetool-x86_64.AppImage|https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage" \
  "runtime-x86_64|https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64"; do
  TOOL_NAME="${tool_pair%%|*}"
  TOOL_URL="${tool_pair##*|}"
  if [[ ! -s "${TOOLS_DIR}/${TOOL_NAME}" ]]; then
    curl -fL "${TOOL_URL}" -o "${TOOLS_DIR}/${TOOL_NAME}"
    chmod +x "${TOOLS_DIR}/${TOOL_NAME}"
  fi
done

# 5. Compile EasyDesk (Moonlight-Qt fork)
echo "=== [5/6] Compiling EasyDesk with ${JOBS} threads ==="
APP_BUILD="${BUILD_ROOT}/app-release"
DEPLOY_DIR="${BUILD_ROOT}/AppDir"
rm -rf "${APP_BUILD}" "${DEPLOY_DIR}"
mkdir -p "${APP_BUILD}" "${DEPLOY_DIR}"

pushd "${APP_BUILD}" >/dev/null
qmake6 "${MOONLIGHT_DIR}/moonlight-qt.pro" \
  CONFIG+=release \
  CONFIG+=disable-wayland \
  CONFIG+=disable-libdrm \
  PREFIX="${DEPLOY_DIR}/usr" \
  DEFINES+=APP_IMAGE
make -j"${JOBS}" release
make install
popd >/dev/null

# Stage isolated EasyDesk EasyTier binaries & Linux host setup helper inside AppDir
install -m 0755 "${VENDOR_DIR}/easytier-core" "${DEPLOY_DIR}/usr/bin/easydesk-et-core"
install -m 0755 "${VENDOR_DIR}/easytier-cli" "${DEPLOY_DIR}/usr/bin/easydesk-et-cli"
install -d "${DEPLOY_DIR}/usr/share/easydesk"
install -m 0755 "${REPO_ROOT}/deploy/linux-host-install.sh" "${DEPLOY_DIR}/usr/share/easydesk/linux-host-install.sh"

# Brand desktop entry as EasyDesk while keeping Moonlight icon compatibility
DESKTOP_FILE="$(find "${DEPLOY_DIR}/usr/share/applications" -name '*.desktop' | head -n 1 || true)"
if [[ -n "${DESKTOP_FILE}" ]]; then
  sed -i 's/^Name=.*/Name=EasyDesk/' "${DESKTOP_FILE}"
  sed -i 's/^Comment=.*/Comment=P2P Remote Desktop (Moonlight + EasyTier)/' "${DESKTOP_FILE}"
fi

# Custom AppRun: expose bundled usr/bin (easytier-core/easytier-cli) in PATH
APP_RUN="${BUILD_ROOT}/AppRun"
cat > "${APP_RUN}" <<'EOF'
#!/usr/bin/env bash
APPDIR="${APPDIR:-$(dirname "$(readlink -f "$0")")}"
export PATH="${APPDIR}/usr/bin:${PATH}"
export QT_PLUGIN_PATH="${APPDIR}/usr/plugins${QT_PLUGIN_PATH:+:${QT_PLUGIN_PATH}}"
export QML2_IMPORT_PATH="${APPDIR}/usr/qml${QML2_IMPORT_PATH:+:${QML2_IMPORT_PATH}}"
exec "${APPDIR}/usr/bin/moonlight" "$@"
EOF
chmod +x "${APP_RUN}"

# 6. Package AppImage via linuxdeploy
echo "=== [6/6] Packaging EasyDesk-${VERSION}-x86_64.AppImage ==="
export QMAKE=qmake6
export QML_SOURCES_PATHS="${MOONLIGHT_DIR}/app/gui:${MOONLIGHT_DIR}/app/easydesk/qml"
export VERSION="${VERSION}"

pushd "${DIST_DIR}" >/dev/null
rm -f EasyDesk*.AppImage Moonlight*.AppImage

"${TOOLS_DIR}/linuxdeploy-x86_64.AppImage" \
  --appdir "${DEPLOY_DIR}" \
  --plugin qt \
  --custom-apprun "${APP_RUN}" \
  --exclude-library="libva.so*" \
  --exclude-library="libva-drm.so*" \
  --exclude-library="libva-wayland.so*" \
  --exclude-library="libva-x11.so*"

# Ensure OpenSSL unversioned symlinks exist for Qt6 TLS backend plugin
BUNDLED_SSL="$(basename "$(ls "${DEPLOY_DIR}"/usr/lib/libssl.so.* 2>/dev/null | head -n 1 || true)")"
BUNDLED_CRYPTO="$(basename "$(ls "${DEPLOY_DIR}"/usr/lib/libcrypto.so.* 2>/dev/null | head -n 1 || true)")"
if [[ -n "${BUNDLED_SSL}" && -n "${BUNDLED_CRYPTO}" ]]; then
  ln -sf "${BUNDLED_SSL}" "${DEPLOY_DIR}/usr/lib/libssl.so"
  ln -sf "${BUNDLED_CRYPTO}" "${DEPLOY_DIR}/usr/lib/libcrypto.so"
fi

# Ensure .DirIcon exists cleanly
if [[ ! -e "${DEPLOY_DIR}/.DirIcon" && -f "${DEPLOY_DIR}/moonlight.svg" ]]; then
  ln -sf moonlight.svg "${DEPLOY_DIR}/.DirIcon"
fi

ARCH=x86_64 "${TOOLS_DIR}/appimagetool-x86_64.AppImage" \
  --no-appstream \
  --runtime-file "${TOOLS_DIR}/runtime-x86_64" \
  "${DEPLOY_DIR}" \
  "${DIST_DIR}/EasyDesk-${VERSION}-x86_64.AppImage"

chmod +x "${DIST_DIR}/EasyDesk-${VERSION}-x86_64.AppImage"
ls -lh "${DIST_DIR}/EasyDesk-${VERSION}-x86_64.AppImage"
popd >/dev/null

echo "[OK] Linux AppImage build finished successfully!"
