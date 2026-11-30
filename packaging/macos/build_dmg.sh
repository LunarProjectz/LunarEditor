#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
VERSION="${LUNAR_VERSION:-0.1.0}"
ARCH="$(uname -m)"
BUILD_DIR="${ROOT_DIR}/out/build/macos-arm64-release"
DIST_DIR="${ROOT_DIR}/dist"
DMG_PATH="${DIST_DIR}/LunarEditor-${VERSION}-macOS-${ARCH}.dmg"

# Stage outside ~/Documents to avoid macOS FileProvider/iCloud xattr & codesign detritus interference.
WORK_DIR="$(mktemp -d /tmp/lunar-dmg.XXXXXX)"
trap 'rm -rf "${WORK_DIR}"' EXIT

APP_BUNDLE="${WORK_DIR}/LunarEditor.app"
DMG_STAGING="${WORK_DIR}/dmg-staging"
TEMP_DMG="${WORK_DIR}/LunarEditor-${VERSION}-macOS-${ARCH}.dmg"

echo "==> Building macOS Release binary..."
cmake --build --preset macos-arm64-release --target lunar_studio --parallel

BIN_SRC="${BUILD_DIR}/apps/lunar_studio/lunar_studio"
if [[ ! -x "${BIN_SRC}" ]]; then
    echo "ERROR: Built executable not found at ${BIN_SRC}" >&2
    exit 1
fi

MACDEPLOYQT="${MACDEPLOYQT:-}"
if [[ -z "${MACDEPLOYQT}" ]]; then
    for cand in /opt/homebrew/opt/qtbase/bin/macdeployqt /opt/homebrew/bin/macdeployqt "$(command -v macdeployqt 2>/dev/null || true)"; do
        if [[ -n "${cand}" && -x "${cand}" ]]; then
            MACDEPLOYQT="${cand}"
            break
        fi
    done
fi
if [[ -z "${MACDEPLOYQT}" ]]; then
    echo "ERROR: macdeployqt not found." >&2
    exit 1
fi

echo "==> Assembling ${APP_BUNDLE}..."
mkdir -p "${APP_BUNDLE}/Contents/MacOS" "${APP_BUNDLE}/Contents/Resources"

cp -X "${BIN_SRC}" "${APP_BUNDLE}/Contents/MacOS/LunarEditor"
chmod +x "${APP_BUNDLE}/Contents/MacOS/LunarEditor"
cp -X "${ROOT_DIR}/packaging/macos/Info.plist" "${APP_BUNDLE}/Contents/Info.plist"
cp -X "${ROOT_DIR}/packaging/macos/AppIcon.icns" "${APP_BUNDLE}/Contents/Resources/AppIcon.icns"
cp -RX "${ROOT_DIR}/shaders" "${APP_BUNDLE}/Contents/Resources/shaders"

echo "==> Deploying Qt6 frameworks via ${MACDEPLOYQT}..."
"${MACDEPLOYQT}" "${APP_BUNDLE}" -always-overwrite -no-strip

# LunarEditor renders all icons natively with QPainter; drop unused SVG plugins if QtSvg wasn't bundled.
if [[ ! -d "${APP_BUNDLE}/Contents/Frameworks/QtSvg.framework" ]]; then
    rm -f "${APP_BUNDLE}/Contents/PlugIns/iconengines/libqsvgicon.dylib"
    rm -f "${APP_BUNDLE}/Contents/PlugIns/imageformats/libqsvg.dylib"
fi

echo "==> Verifying zero external Homebrew links..."
if otool -L "${APP_BUNDLE}/Contents/MacOS/LunarEditor" | grep -q "/opt/homebrew"; then
    echo "ERROR: External Homebrew dependency remained in LunarEditor binary!" >&2
    otool -L "${APP_BUNDLE}/Contents/MacOS/LunarEditor" >&2
    exit 1
fi

echo "==> Verifying bundled shaders and cocoa platform plugin..."
test -d "${APP_BUNDLE}/Contents/Resources/shaders/fx"
test -f "${APP_BUNDLE}/Contents/PlugIns/platforms/libqcocoa.dylib"

echo "==> Stripping extended attributes & ad-hoc code signing ${APP_BUNDLE}..."
xattr -cr "${APP_BUNDLE}"
codesign --force --deep --sign - "${APP_BUNDLE}"
codesign --verify --deep --strict "${APP_BUNDLE}"

echo "==> Smoke-testing standalone bundle outside source tree..."
"${APP_BUNDLE}/Contents/MacOS/LunarEditor" --help >/dev/null
echo "    Standalone bundle binary & Qt6 frameworks initialized cleanly."

echo "==> Creating compressed DMG..."
mkdir -p "${DMG_STAGING}" "${DIST_DIR}"
ditto --norsrc "${APP_BUNDLE}" "${DMG_STAGING}/LunarEditor.app"
ln -s /Applications "${DMG_STAGING}/Applications"

hdiutil create \
    -volname "LunarEditor" \
    -srcfolder "${DMG_STAGING}" \
    -ov \
    -format UDZO \
    -imagekey zlib-level=9 \
    "${TEMP_DMG}"

echo "==> Verifying DMG integrity..."
hdiutil verify "${TEMP_DMG}"

rm -rf "${DIST_DIR}/LunarEditor.app" "${DMG_PATH}"
cp "${TEMP_DMG}" "${DMG_PATH}"

echo "==> Done! Created:"
ls -lh "${DMG_PATH}"
