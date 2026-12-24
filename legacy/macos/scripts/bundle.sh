#!/bin/bash
# Build Bloodroot.app (and optionally Bloodroot.dmg) in dist/.
#
#   scripts/bundle.sh            # ad-hoc signed: runs on this Mac
#   scripts/bundle.sh --dmg      # ...plus a drag-to-Applications disk image
#
# For other people's Macs it must be signed with a Developer ID and notarized:
#   BLOODROOT_SIGN_ID="Developer ID Application: Your Name (TEAMID)" \
#   BLOODROOT_NOTARY_PROFILE=bloodroot-notary scripts/bundle.sh --dmg
# where the profile was saved once with
#   xcrun notarytool store-credentials bloodroot-notary --apple-id you@example.com --team-id TEAMID
set -euo pipefail
cd "$(dirname "$0")/.."

DMG=false
case "${1:-}" in
    "") ;;
    --dmg) DMG=true ;;
    *) echo "usage: scripts/bundle.sh [--dmg]" >&2; exit 2 ;;
esac
if [[ $(uname -sm) != "Darwin arm64" ]]; then
    echo "Building Bloodroot requires an Apple silicon Mac running macOS 15 or later." >&2
    exit 1
fi
VERSION=$(awk -F'"' '/^[[:space:]]*version:/ {print $2; exit}' package.blood)
TOOLCHAIN=$(awk -F'"' '/^[[:space:]]*toolchain:/ {print $2; exit}' package.blood)
COMPILER_VERSION=$(blood --version)
if [[ -z "$VERSION" || -z "$TOOLCHAIN" || "$COMPILER_VERSION" != "blood $TOOLCHAIN "* ]]; then
    echo "Check package.blood and install the pinned Blood toolchain ($TOOLCHAIN)." >&2
    exit 1
fi
BUILD=${BLOODROOT_BUILD_NUMBER:-$(git rev-list --count HEAD 2>/dev/null || echo 1)}
mkdir -p dist
STAGE=$(mktemp -d dist/.bloodroot.XXXXXX)
trap 'rm -rf "$STAGE"' EXIT
APP="$STAGE/Bloodroot.app"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
blood build --release bloodroot.main -o "$APP/Contents/MacOS/bloodroot"
CLI_VERSION=$("$APP/Contents/MacOS/bloodroot" --version)
if [[ "$CLI_VERSION" != "bloodroot $VERSION" ]]; then
    echo "Version mismatch. Run node scripts/sync-version.mjs before bundling." >&2
    exit 1
fi
[[ -f packaging/AppIcon.icns ]] || python3 scripts/make-icon.py packaging
cp packaging/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
sed -e "s/__VERSION__/$VERSION/" -e "s/__BUILD__/$BUILD/" packaging/Info.plist > "$APP/Contents/Info.plist"
plutil -lint "$APP/Contents/Info.plist" >/dev/null

if [[ -n "${BLOODROOT_SIGN_ID:-}" ]]; then
    codesign --force --options runtime --timestamp --entitlements packaging/Bloodroot.entitlements --sign "$BLOODROOT_SIGN_ID" "$APP"
else
    # Ad-hoc: fine on this Mac. Note that macOS ties Full Disk Access to the signature,
    # so an ad-hoc build may need access granted again after each rebuild.
    codesign --force --sign - "$APP"
fi
codesign --verify --strict "$APP"
rm -rf dist/Bloodroot.app
mv "$APP" dist/Bloodroot.app
echo "built dist/Bloodroot.app ($VERSION, build $BUILD)"

if $DMG; then
    cp -R dist/Bloodroot.app "$STAGE/"
    ln -s /Applications "$STAGE/Applications"
    hdiutil create -quiet -volname Bloodroot -srcfolder "$STAGE" -ov -format UDZO dist/Bloodroot.dmg
    [[ -n "${BLOODROOT_SIGN_ID:-}" ]] && codesign --force --sign "$BLOODROOT_SIGN_ID" dist/Bloodroot.dmg
    echo "built dist/Bloodroot.dmg"
    if [[ -n "${BLOODROOT_NOTARY_PROFILE:-}" ]]; then
        xcrun notarytool submit dist/Bloodroot.dmg --keychain-profile "$BLOODROOT_NOTARY_PROFILE" --wait
        xcrun stapler staple dist/Bloodroot.dmg
        echo "notarized and stapled dist/Bloodroot.dmg"
    fi
fi
