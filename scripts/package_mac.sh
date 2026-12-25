#!/usr/bin/env bash
#
# Build a macOS installer (.pkg) for Particle Delay from an existing Release build.
#
#   AU   -> /Library/Audio/Plug-Ins/Components/Particle Delay.component
#   VST3 -> /Library/Audio/Plug-Ins/VST3/Particle Delay.vst3
#
# Steps: stage the bundles, codesign them (hardened runtime + secure timestamp),
# pkgbuild one component package per format, productbuild a signed product
# archive, then notarize and staple it.
#
# Signing and notarization are optional. Each step runs only when its env var is
# set; otherwise it is skipped with a message and the result is an unsigned .pkg
# that is fine for testing but will be blocked by Gatekeeper on other Macs.
#
#   DEVELOPER_ID_APP        "Developer ID Application: Your Name (TEAMID)"
#                           Signs the AU and VST3 bundles.
#   DEVELOPER_ID_INSTALLER  "Developer ID Installer: Your Name (TEAMID)"
#                           Signs the .pkg.
#   NOTARY_PROFILE          Keychain profile created once with:
#                             xcrun notarytool store-credentials <profile> \
#                               --apple-id <id> --team-id <TEAMID> --password <app-specific-pw>
#                           Requires both identities above.
#
# Optional:
#   BUILD_DIR     CMake build directory            (default: build)
#   BUILD_CONFIG  Build configuration              (default: Release)
#   VERSION       Version for the package          (default: project() VERSION in CMakeLists.txt)
#   OUT_DIR       Where the .pkg is written        (default: dist)
#
# Usage:
#   cmake -B build -G Xcode -DPARTICLEDELAY_COPY_AFTER_BUILD=OFF
#   cmake --build build --config Release
#   DEVELOPER_ID_APP="..." DEVELOPER_ID_INSTALLER="..." NOTARY_PROFILE="..." scripts/package_mac.sh

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_DIR="${BUILD_DIR:-build}"
BUILD_CONFIG="${BUILD_CONFIG:-Release}"
OUT_DIR="${OUT_DIR:-dist}"
VERSION="${VERSION:-$(sed -n 's/^project(ParticleDelay VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)}"
DEVELOPER_ID_APP="${DEVELOPER_ID_APP:-}"
DEVELOPER_ID_INSTALLER="${DEVELOPER_ID_INSTALLER:-}"
NOTARY_PROFILE="${NOTARY_PROFILE:-}"

PRODUCT="Particle Delay"
BUNDLE_ID="com.chieng.particledelay"
ARTEFACTS="$BUILD_DIR/ParticleDelay_artefacts/$BUILD_CONFIG"
AU_SRC="$ARTEFACTS/AU/$PRODUCT.component"
VST3_SRC="$ARTEFACTS/VST3/$PRODUCT.vst3"
PKG_NAME="ParticleDelay-$VERSION-macOS.pkg"

log()  { printf '==> %s\n' "$*"; }
skip() { printf '==> SKIPPED: %s\n' "$*"; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }

[[ -n "$VERSION" ]]   || die "could not read VERSION from CMakeLists.txt; set VERSION=x.y.z"
[[ -d "$AU_SRC" ]]    || die "missing '$AU_SRC' (build the plugin in $BUILD_CONFIG first)"
[[ -d "$VST3_SRC" ]]  || die "missing '$VST3_SRC' (build the plugin in $BUILD_CONFIG first)"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/particledelay-pkg.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

log "Packaging $PRODUCT $VERSION from $ARTEFACTS"

# --- Stage --------------------------------------------------------------------
mkdir -p "$WORK/root-au" "$WORK/root-vst3" "$WORK/pkgs" "$OUT_DIR"
ditto --noextattr --noqtn "$AU_SRC"   "$WORK/root-au/$PRODUCT.component"
ditto --noextattr --noqtn "$VST3_SRC" "$WORK/root-vst3/$PRODUCT.vst3"

# --- Codesign the bundles -----------------------------------------------------
if [[ -n "$DEVELOPER_ID_APP" ]]; then
    for bundle in "$WORK/root-au/$PRODUCT.component" "$WORK/root-vst3/$PRODUCT.vst3"; do
        log "Signing $(basename "$bundle")"
        codesign --force --sign "$DEVELOPER_ID_APP" --options runtime --timestamp "$bundle"
        codesign --verify --strict --verbose=2 "$bundle"
    done
else
    skip "DEVELOPER_ID_APP is not set; the AU and VST3 keep their ad-hoc build signature."
fi

# --- Component packages -------------------------------------------------------
# Mark the bundles as non-relocatable so the installer always writes to the
# standard plug-in folders, even if an older copy was moved elsewhere.
component_pkg() {
    local root="$1" id="$2" location="$3" out="$4"
    local plist="$WORK/$(basename "$out" .pkg).plist"
    pkgbuild --analyze --root "$root" "$plist" > /dev/null
    # Recent pkgbuild versions omit the key instead of writing true, so replace it.
    /usr/libexec/PlistBuddy -c "Delete :0:BundleIsRelocatable" "$plist" > /dev/null 2>&1 || true
    /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "$plist"
    pkgbuild --root "$root" \
             --component-plist "$plist" \
             --identifier "$id" \
             --version "$VERSION" \
             --install-location "$location" \
             "$out"
}

log "Building component packages"
component_pkg "$WORK/root-au"   "$BUNDLE_ID.au"   "/Library/Audio/Plug-Ins/Components" "$WORK/pkgs/ParticleDelay-AU.pkg"
component_pkg "$WORK/root-vst3" "$BUNDLE_ID.vst3" "/Library/Audio/Plug-Ins/VST3"       "$WORK/pkgs/ParticleDelay-VST3.pkg"

# --- Product archive ----------------------------------------------------------
cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$PRODUCT $VERSION</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
    <volume-check>
        <allowed-os-versions><os-version min="10.15"/></allowed-os-versions>
    </volume-check>
    <choices-outline>
        <line choice="au"/>
        <line choice="vst3"/>
    </choices-outline>
    <choice id="au" title="Audio Unit" description="Installs $PRODUCT.component into /Library/Audio/Plug-Ins/Components.">
        <pkg-ref id="$BUNDLE_ID.au"/>
    </choice>
    <choice id="vst3" title="VST3" description="Installs $PRODUCT.vst3 into /Library/Audio/Plug-Ins/VST3.">
        <pkg-ref id="$BUNDLE_ID.vst3"/>
    </choice>
    <pkg-ref id="$BUNDLE_ID.au" version="$VERSION">ParticleDelay-AU.pkg</pkg-ref>
    <pkg-ref id="$BUNDLE_ID.vst3" version="$VERSION">ParticleDelay-VST3.pkg</pkg-ref>
</installer-gui-script>
EOF

PKG="$OUT_DIR/$PKG_NAME"
rm -f "$PKG"
productbuild_args=(--distribution "$WORK/distribution.xml" --package-path "$WORK/pkgs" --version "$VERSION")
if [[ -n "$DEVELOPER_ID_INSTALLER" ]]; then
    log "Building signed product archive"
    productbuild "${productbuild_args[@]}" --sign "$DEVELOPER_ID_INSTALLER" --timestamp "$PKG"
    pkgutil --check-signature "$PKG"
else
    skip "DEVELOPER_ID_INSTALLER is not set; building an unsigned .pkg."
    productbuild "${productbuild_args[@]}" "$PKG"
fi

# --- Notarize and staple ------------------------------------------------------
if [[ -z "$NOTARY_PROFILE" ]]; then
    skip "NOTARY_PROFILE is not set; the .pkg is not notarized."
elif [[ -z "$DEVELOPER_ID_APP" || -z "$DEVELOPER_ID_INSTALLER" ]]; then
    skip "notarization needs DEVELOPER_ID_APP and DEVELOPER_ID_INSTALLER as well as NOTARY_PROFILE."
else
    log "Submitting $PKG_NAME for notarization (this can take a few minutes)"
    result="$WORK/notary.json"
    xcrun notarytool submit "$PKG" --keychain-profile "$NOTARY_PROFILE" \
        --wait --output-format json > "$result"
    status="$(plutil -extract status raw -o - "$result")"
    if [[ "$status" != "Accepted" ]]; then
        id="$(plutil -extract id raw -o - "$result" 2>/dev/null || true)"
        printf 'error: notarization status: %s\n' "$status" >&2
        [[ -n "$id" ]] && xcrun notarytool log "$id" --keychain-profile "$NOTARY_PROFILE" >&2 || true
        exit 1
    fi
    log "Stapling notarization ticket"
    xcrun stapler staple "$PKG"
    xcrun stapler validate "$PKG"
fi

log "Done: $PKG"
